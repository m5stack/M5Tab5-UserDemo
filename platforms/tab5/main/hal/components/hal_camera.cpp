/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "hal/hal_esp32.h"
#include <cstdio>
#include <inttypes.h>
#include <hal/camera_session.h>
#include <frame_pool.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/errno.h>
#include "bsp/esp-bsp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_check.h"
#include "esp_log.h"
#include "linux/videodev2.h"
#include "esp_video_init.h"
#include "esp_video_ioctl.h"
#include "esp_video_device.h"
#include "driver/ppa.h"
#include "driver/i2c_master.h"

static constexpr int CAMERA_WIDTH  = hal::CameraFrame::width;
static constexpr int CAMERA_HEIGHT = hal::CameraFrame::height;

static const char* TAG = "camera";

#define EXAMPLE_VIDEO_BUFFER_COUNT  2
#define MEMORY_TYPE                 V4L2_MEMORY_MMAP
#define CAM_DEV_PATH                ESP_VIDEO_MIPI_CSI_DEVICE_NAME
#define CAMERA_TASK_STACK_SIZE      (8 * 1024)
#define CAMERA_TASK_PRIORITY        5
#define CAMERA_INVALID_LOG_INTERVAL 30
#ifndef ARRAY_SIZE
#define ARRAY_SIZE(arr) (sizeof(arr) / sizeof(arr[0]))
#endif

typedef struct cam {
    int fd;
    uint32_t width;
    uint32_t height;
    uint32_t pixel_format;
    uint32_t bytes_per_line;
    uint32_t size_image;
    uint8_t* buffer[EXAMPLE_VIDEO_BUFFER_COUNT];
    size_t buffer_length[EXAMPLE_VIDEO_BUFFER_COUNT];
    uint32_t buffer_count;
    bool buffers_requested;
    bool streaming;
} cam_t;

typedef enum {
    EXAMPLE_VIDEO_FMT_RAW8   = V4L2_PIX_FMT_SBGGR8,
    EXAMPLE_VIDEO_FMT_RAW10  = V4L2_PIX_FMT_SBGGR10,
    EXAMPLE_VIDEO_FMT_GREY   = V4L2_PIX_FMT_GREY,
    EXAMPLE_VIDEO_FMT_RGB565 = V4L2_PIX_FMT_RGB565,
    EXAMPLE_VIDEO_FMT_RGB888 = V4L2_PIX_FMT_RGB24,
    EXAMPLE_VIDEO_FMT_YUV420 = V4L2_PIX_FMT_YUV420,
} example_fmt_t;

static hal::CameraSession capture;

static int app_video_open(const char* dev, example_fmt_t init_fmt)
{
    struct v4l2_format default_format = {};
    struct v4l2_capability capability = {};
    const int type                    = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    int fd = open(dev, O_RDONLY);
    if (fd < 0) {
        ESP_LOGE(TAG, "Open %s failed: errno=%d (%s)", dev, errno, strerror(errno));
        return -1;
    }

    if (ioctl(fd, VIDIOC_QUERYCAP, &capability) != 0) {
        ESP_LOGE(TAG, "Failed to get capability: errno=%d (%s)", errno, strerror(errno));
        goto fail;
    }

    ESP_LOGI(TAG, "version: %d.%d.%d", (uint16_t)(capability.version >> 16), (uint8_t)(capability.version >> 8),
             (uint8_t)capability.version);
    ESP_LOGI(TAG, "driver:  %s", capability.driver);
    ESP_LOGI(TAG, "card:    %s", capability.card);
    ESP_LOGI(TAG, "bus:     %s", capability.bus_info);

    default_format.type = type;
    if (ioctl(fd, VIDIOC_G_FMT, &default_format) != 0) {
        ESP_LOGE(TAG, "Failed to get format: errno=%d (%s)", errno, strerror(errno));
        goto fail;
    }

    ESP_LOGI(TAG, "width=%" PRIu32 " height=%" PRIu32, default_format.fmt.pix.width, default_format.fmt.pix.height);

    if (default_format.fmt.pix.pixelformat != init_fmt) {
        struct v4l2_format format  = {};
        format.type                = type;
        format.fmt.pix.width       = default_format.fmt.pix.width;
        format.fmt.pix.height      = default_format.fmt.pix.height;
        format.fmt.pix.pixelformat = init_fmt;

        if (ioctl(fd, VIDIOC_S_FMT, &format) != 0) {
            ESP_LOGE(TAG, "Failed to set format: errno=%d (%s)", errno, strerror(errno));
            goto fail;
        }
    }

    return fd;

fail:
    close(fd);
    return -1;
}

static esp_err_t camera_stream_off(cam_t* camera)
{
    if (camera == nullptr || !camera->streaming) {
        return ESP_OK;
    }

    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(camera->fd, VIDIOC_STREAMOFF, &type) != 0) {
        ESP_LOGE(TAG, "VIDIOC_STREAMOFF failed: errno=%d (%s)", errno, strerror(errno));
        camera->streaming = false;
        return ESP_FAIL;
    }
    camera->streaming = false;
    return ESP_OK;
}

static esp_err_t delete_cam(cam_t** camera_ptr)
{
    if (camera_ptr == nullptr || *camera_ptr == nullptr) {
        return ESP_OK;
    }

    cam_t* camera    = *camera_ptr;
    esp_err_t result = camera_stream_off(camera);

    for (uint32_t i = 0; i < camera->buffer_count && i < ARRAY_SIZE(camera->buffer); ++i) {
        if (camera->buffer[i] != nullptr) {
            if (munmap(camera->buffer[i], camera->buffer_length[i]) != 0) {
                ESP_LOGE(TAG, "munmap buffer %" PRIu32 " failed: errno=%d (%s)", i, errno, strerror(errno));
                result = ESP_FAIL;
            }
            camera->buffer[i]        = nullptr;
            camera->buffer_length[i] = 0;
        }
    }

    if (camera->buffers_requested && camera->fd >= 0) {
        struct v4l2_requestbuffers req = {};
        req.count                      = 0;
        req.type                       = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        req.memory                     = MEMORY_TYPE;
        if (ioctl(camera->fd, VIDIOC_REQBUFS, &req) != 0) {
            ESP_LOGE(TAG, "VIDIOC_REQBUFS(count=0) failed: errno=%d (%s)", errno, strerror(errno));
            result = ESP_FAIL;
        }
        camera->buffers_requested = false;
    }

    if (camera->fd >= 0) {
        if (close(camera->fd) != 0) {
            ESP_LOGE(TAG, "Close camera fd failed: errno=%d (%s)", errno, strerror(errno));
            result = ESP_FAIL;
        }
        camera->fd = -1;
    }

    free(camera);
    *camera_ptr = nullptr;
    return result;
}

static esp_err_t new_cam(int cam_fd, cam_t** ret_camera)
{
    if (cam_fd < 0 || ret_camera == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    *ret_camera = nullptr;

    // The driver defaults to portMAX_DELAY. Recheck cancellation even without a first frame.
    struct timeval timeout = {.tv_sec = 0, .tv_usec = 200000};
    if (ioctl(cam_fd, VIDIOC_S_DQBUF_TIMEOUT, &timeout) != 0) {
        ESP_LOGE(TAG, "Failed to set camera dequeue timeout: %s", strerror(errno));
        close(cam_fd);
        return ESP_FAIL;
    }

    struct v4l2_format format = {};
    format.type               = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(cam_fd, VIDIOC_G_FMT, &format) != 0) {
        ESP_LOGE(TAG, "Failed to get camera format: errno=%d (%s)", errno, strerror(errno));
        close(cam_fd);
        return ESP_FAIL;
    }

    cam_t* camera = static_cast<cam_t*>(calloc(1, sizeof(cam_t)));
    if (camera == nullptr) {
        close(cam_fd);
        return ESP_ERR_NO_MEM;
    }

    camera->fd             = cam_fd;
    camera->width          = format.fmt.pix.width;
    camera->height         = format.fmt.pix.height;
    camera->pixel_format   = format.fmt.pix.pixelformat;
    camera->bytes_per_line = format.fmt.pix.bytesperline;
    camera->size_image     = format.fmt.pix.sizeimage;
    ESP_LOGI(TAG,
             "Camera format: width=%" PRIu32 " height=%" PRIu32 " format=0x%08" PRIx32 " bytesperline=%" PRIu32
             " sizeimage=%" PRIu32,
             camera->width, camera->height, camera->pixel_format, camera->bytes_per_line, camera->size_image);

    struct v4l2_requestbuffers req = {};
    req.count                      = ARRAY_SIZE(camera->buffer);
    req.type                       = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory                     = MEMORY_TYPE;
    if (ioctl(camera->fd, VIDIOC_REQBUFS, &req) != 0 || req.count == 0) {
        ESP_LOGE(TAG, "Failed to request camera buffers: errno=%d (%s)", errno, strerror(errno));
        delete_cam(&camera);
        return ESP_FAIL;
    }
    camera->buffers_requested = true;
    camera->buffer_count      = req.count < ARRAY_SIZE(camera->buffer) ? req.count : ARRAY_SIZE(camera->buffer);

    for (uint32_t i = 0; i < camera->buffer_count; ++i) {
        struct v4l2_buffer buf = {};
        buf.type               = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory             = MEMORY_TYPE;
        buf.index              = i;
        if (ioctl(camera->fd, VIDIOC_QUERYBUF, &buf) != 0) {
            ESP_LOGE(TAG, "Failed to query camera buffer %" PRIu32 ": errno=%d (%s)", i, errno, strerror(errno));
            delete_cam(&camera);
            return ESP_FAIL;
        }

        void* mapped = mmap(nullptr, buf.length, PROT_READ | PROT_WRITE, MAP_SHARED, camera->fd, buf.m.offset);
        if (mapped == MAP_FAILED) {
            ESP_LOGE(TAG, "Failed to map camera buffer %" PRIu32 ": errno=%d (%s)", i, errno, strerror(errno));
            delete_cam(&camera);
            return ESP_FAIL;
        }
        camera->buffer[i]        = static_cast<uint8_t*>(mapped);
        camera->buffer_length[i] = buf.length;

        if (ioctl(camera->fd, VIDIOC_QBUF, &buf) != 0) {
            ESP_LOGE(TAG, "Failed to queue camera buffer %" PRIu32 ": errno=%d (%s)", i, errno, strerror(errno));
            delete_cam(&camera);
            return ESP_FAIL;
        }
    }

    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(camera->fd, VIDIOC_STREAMON, &type) != 0) {
        ESP_LOGE(TAG, "Failed to start camera stream: errno=%d (%s)", errno, strerror(errno));
        delete_cam(&camera);
        return ESP_FAIL;
    }
    camera->streaming = true;

    *ret_camera = camera;
    return ESP_OK;
}

static esp_err_t ensure_video_initialized()
{
    // Only the current producer enters this function.
    static bool initialized = false;
    if (initialized) return ESP_OK;

    static esp_video_init_csi_config_t csi_config = {
        .sccb_config =
            {
                .init_sccb  = false,
                .i2c_handle = nullptr,
                .freq       = 400000,
            },
        .reset_pin     = GPIO_NUM_NC,
        .pwdn_pin      = GPIO_NUM_NC,
        .dont_init_ldo = true,
    };
    csi_config.sccb_config.i2c_handle = bsp_i2c_get_handle();

    esp_video_init_config_t camera_config = {};
    camera_config.csi                     = &csi_config;

    ESP_LOGI(TAG, "Initializing esp_video");
    esp_err_t ret = esp_video_init_with_flags(&camera_config, ESP_VIDEO_INIT_FLAGS_ISP | ESP_VIDEO_INIT_FLAGS_MIPI_CSI);
    if (ret == ESP_OK) initialized = true;
    return ret;
}

#if CONFIG_ESP32P4_SELECTS_REV_LESS_V3 && CONFIG_CAMERA_SC202CS
// ESP32-P4 below rev 3.0 has no ISP black level correction (the IDF driver rejects it there),
// so the SC202CS black level pedestal stays in the RAW data. The default BLC target
// 0x3907[4:0]:0x3908 = 0x041 (10-bit) is about 16 in RAW8, the value the IPA tuning expects
// the ISP to subtract. The red/blue white balance and lens shading gains then lift R and B
// above G in dark and mid tones, which shows as a pink cast. Move the pedestal to 0 in the
// sensor instead. Rev 3.0+ (Tab5X) subtracts it in the ISP and keeps the sensor default.
//
// esp_video loads the sensor init table only in esp_video_init(); stream on/off does not
// reload it, so the value holds once written. It is written on every camera open anyway.
// Raise the target (e.g. 0x008) if the darkest areas look crushed or noisy.
#define SC202CS_SCCB_ADDRESS         0x36
#define SC202CS_CHIP_ID              0xeb52
#define SC202CS_REG_CHIP_ID_H        0x3107
#define SC202CS_REG_CHIP_ID_L        0x3108
#define SC202CS_REG_BLC_TARGET_H     0x3907  // Bits [4:0]; bits [7:5] are kept
#define SC202CS_REG_BLC_TARGET_L     0x3908
#define SC202CS_LEGACY_P4_BLC_TARGET 0x000
#define SC202CS_SCCB_FREQ_HZ         400000
#define SC202CS_SCCB_TIMEOUT_MS      50

static esp_err_t sc202cs_read_reg(i2c_master_dev_handle_t dev, uint16_t reg, uint8_t* value)
{
    const uint8_t addr[2] = {static_cast<uint8_t>(reg >> 8), static_cast<uint8_t>(reg & 0xff)};
    return i2c_master_transmit_receive(dev, addr, sizeof(addr), value, 1, SC202CS_SCCB_TIMEOUT_MS);
}

static esp_err_t sc202cs_write_reg(i2c_master_dev_handle_t dev, uint16_t reg, uint8_t value)
{
    const uint8_t buf[3] = {static_cast<uint8_t>(reg >> 8), static_cast<uint8_t>(reg & 0xff), value};
    return i2c_master_transmit(dev, buf, sizeof(buf), SC202CS_SCCB_TIMEOUT_MS);
}

static esp_err_t sc202cs_read_blc_target(i2c_master_dev_handle_t dev, uint8_t* high, uint16_t* target)
{
    uint8_t low = 0;
    ESP_RETURN_ON_ERROR(sc202cs_read_reg(dev, SC202CS_REG_BLC_TARGET_H, high), TAG, "read BLC target H");
    ESP_RETURN_ON_ERROR(sc202cs_read_reg(dev, SC202CS_REG_BLC_TARGET_L, &low), TAG, "read BLC target L");
    *target = static_cast<uint16_t>(((*high & 0x1f) << 8) | low);
    return ESP_OK;
}

// Best effort: on failure the camera keeps running with the sensor default (pinkish image).
static void legacy_p4_clear_sensor_black_level()
{
    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    if (bus == nullptr) {
        ESP_LOGW(TAG, "SC202CS black level: I2C bus not available");
        return;
    }

    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length     = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address      = SC202CS_SCCB_ADDRESS;
    dev_cfg.scl_speed_hz        = SC202CS_SCCB_FREQ_HZ;
    i2c_master_dev_handle_t dev = nullptr;
    esp_err_t ret               = i2c_master_bus_add_device(bus, &dev_cfg, &dev);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "SC202CS black level: failed to add I2C device: %s", esp_err_to_name(ret));
        return;
    }

    do {
        uint8_t id_h = 0;
        uint8_t id_l = 0;
        ret          = sc202cs_read_reg(dev, SC202CS_REG_CHIP_ID_H, &id_h);
        if (ret == ESP_OK) {
            ret = sc202cs_read_reg(dev, SC202CS_REG_CHIP_ID_L, &id_l);
        }
        const uint16_t chip_id = static_cast<uint16_t>((id_h << 8) | id_l);
        if (ret != ESP_OK || chip_id != SC202CS_CHIP_ID) {
            ESP_LOGW(TAG, "SC202CS black level: sensor ID 0x%04x (%s), not changed", chip_id, esp_err_to_name(ret));
            break;
        }

        uint8_t high    = 0;
        uint16_t before = 0;
        uint16_t after  = 0;
        ret             = sc202cs_read_blc_target(dev, &high, &before);
        if (ret == ESP_OK) {
            const uint8_t new_high = static_cast<uint8_t>((high & 0xe0) | ((SC202CS_LEGACY_P4_BLC_TARGET >> 8) & 0x1f));
            ret                    = sc202cs_write_reg(dev, SC202CS_REG_BLC_TARGET_H, new_high);
        }
        if (ret == ESP_OK) {
            ret = sc202cs_write_reg(dev, SC202CS_REG_BLC_TARGET_L, SC202CS_LEGACY_P4_BLC_TARGET & 0xff);
        }
        if (ret == ESP_OK) {
            ret = sc202cs_read_blc_target(dev, &high, &after);
        }
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "SC202CS black level: register access failed: %s", esp_err_to_name(ret));
        } else if (after != SC202CS_LEGACY_P4_BLC_TARGET) {
            ESP_LOGW(TAG, "SC202CS black level: target 0x%03x, read back 0x%03x", SC202CS_LEGACY_P4_BLC_TARGET, after);
        } else {
            // Keep the one-time calibration result visible at the default WARN log level.
            std::printf("[%s] SC202CS black level target 0x%03x -> 0x%03x (legacy P4 has no ISP BLC)\n", TAG,
                        static_cast<unsigned>(before), static_cast<unsigned>(after));
        }
    } while (0);

    i2c_master_bus_rm_device(dev);
}
#endif

static void camera_capture(void* context)
{
    const uint32_t id                = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(context));
    esp_err_t result                 = ESP_OK;
    esp_err_t cleanup_result         = ESP_OK;
    cam_t* camera                    = nullptr;
    ppa_client_handle_t ppa_handle   = nullptr;
    hal::CameraFrames* frames        = nullptr;
    uint32_t invalid_frame_count     = 0;
    const size_t expected_line_size  = hal::CameraFrame::strideBytes;
    const size_t expected_frame_size = hal::CameraFrame::bytes;

    do {
        if (capture.stopping(id)) break;
        result = ensure_video_initialized();
        if (result != ESP_OK) {
            ESP_LOGE(TAG, "Camera initialization failed: %s", esp_err_to_name(result));
            break;
        }
        if (capture.stopping(id)) {
            break;
        }

        int camera_fd = app_video_open(CAM_DEV_PATH, EXAMPLE_VIDEO_FMT_RGB565);
        if (camera_fd < 0) {
            result = ESP_FAIL;
            ESP_LOGE(TAG, "Failed to open camera: %s", CAM_DEV_PATH);
            break;
        }

        result = new_cam(camera_fd, &camera);
        if (result != ESP_OK) {
            ESP_LOGE(TAG, "Camera setup failed: %s", esp_err_to_name(result));
            break;
        }
#if CONFIG_ESP32P4_SELECTS_REV_LESS_V3 && CONFIG_CAMERA_SC202CS
        legacy_p4_clear_sensor_black_level();
#endif

        if (camera->width != CAMERA_WIDTH || camera->height != CAMERA_HEIGHT ||
            camera->pixel_format != V4L2_PIX_FMT_RGB565) {
            ESP_LOGE(TAG, "Unexpected camera format: width=%" PRIu32 " height=%" PRIu32 " format=0x%08" PRIx32,
                     camera->width, camera->height, camera->pixel_format);
            result = ESP_ERR_INVALID_SIZE;
            break;
        }
        if (camera->bytes_per_line != 0 && camera->bytes_per_line != expected_line_size) {
            ESP_LOGE(TAG, "Unsupported camera stride: bytesperline=%" PRIu32 " expected=%u", camera->bytes_per_line,
                     static_cast<unsigned>(expected_line_size));
            result = ESP_ERR_INVALID_SIZE;
            break;
        }
        if (camera->size_image != 0 && camera->size_image < expected_frame_size) {
            ESP_LOGE(TAG, "Camera sizeimage is too small: sizeimage=%" PRIu32 " expected=%u", camera->size_image,
                     static_cast<unsigned>(expected_frame_size));
            result = ESP_ERR_INVALID_SIZE;
            break;
        }
        for (uint32_t i = 0; i < camera->buffer_count; ++i) {
            if (camera->buffer_length[i] < expected_frame_size) {
                ESP_LOGE(TAG, "Camera buffer %" PRIu32 " is too small: length=%u expected=%u", i,
                         static_cast<unsigned>(camera->buffer_length[i]), static_cast<unsigned>(expected_frame_size));
                result = ESP_ERR_INVALID_SIZE;
                break;
            }
        }
        if (result != ESP_OK || capture.stopping(id)) {
            break;
        }

        static_assert(hal::CameraFrame::bytes == tab5::FramePool::bytes);
        auto first  = tab5::FramePool::acquire();
        auto second = tab5::FramePool::acquire();
        if (!first || !second) {
            ESP_LOGE(TAG, "Failed to allocate two %u-byte camera buffers", unsigned(expected_frame_size));
            result = ESP_ERR_NO_MEM;
            break;
        }

        ppa_client_config_t ppa_config = {
            .oper_type             = PPA_OPERATION_SRM,
            .max_pending_trans_num = 1,
            .data_burst_length     = PPA_DATA_BURST_LENGTH_128,
            .flags                 = {},
        };
        result = ppa_register_client(&ppa_config, &ppa_handle);
        if (result != ESP_OK) {
            ESP_LOGE(TAG, "Failed to register PPA client: %s", esp_err_to_name(result));
            break;
        }
        frames = capture.stream(id, std::move(first), std::move(second));
        if (!frames) break;

        while (!capture.stopping(id)) {
            struct v4l2_buffer buf = {};
            buf.type               = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            buf.memory             = MEMORY_TYPE;

            if (ioctl(camera->fd, VIDIOC_DQBUF, &buf) != 0) {
                const int dq_errno = errno;
                if (dq_errno == ETIMEDOUT || dq_errno == EAGAIN || dq_errno == EINTR) {
                    continue;
                }
                ESP_LOGE(TAG, "VIDIOC_DQBUF failed: errno=%d (%s)", dq_errno, strerror(dq_errno));
                result = ESP_FAIL;
                break;
            }

            if (buf.index >= camera->buffer_count || camera->buffer[buf.index] == nullptr) {
                ESP_LOGE(TAG, "Driver returned invalid camera buffer index=%u count=%u",
                         static_cast<unsigned>(buf.index), static_cast<unsigned>(camera->buffer_count));
                result = ESP_ERR_INVALID_RESPONSE;
                break;
            }

            const size_t mapped_length   = camera->buffer_length[buf.index];
            const size_t dequeued_length = buf.length != 0 ? buf.length : mapped_length;
            const bool driver_error      = (buf.flags & V4L2_BUF_FLAG_ERROR) != 0;
            const bool invalid_length    = dequeued_length < expected_frame_size || dequeued_length > mapped_length ||
                                        buf.bytesused < expected_frame_size || buf.bytesused > dequeued_length;
            const bool frame_valid = !driver_error && !invalid_length;

            if (!frame_valid) {
                ++invalid_frame_count;
                if (invalid_frame_count == 1 || (invalid_frame_count % CAMERA_INVALID_LOG_INTERVAL) == 0) {
                    ESP_LOGW(TAG,
                             "Dropping invalid camera frame: count=%u index=%u flags=0x%08x bytesused=%u "
                             "expected=%u dequeued=%u mapped=%u",
                             static_cast<unsigned>(invalid_frame_count), static_cast<unsigned>(buf.index),
                             static_cast<unsigned>(buf.flags), static_cast<unsigned>(buf.bytesused),
                             static_cast<unsigned>(expected_frame_size), static_cast<unsigned>(dequeued_length),
                             static_cast<unsigned>(mapped_length));
                }
            } else if (auto* back_buffer = frames->beginWrite()) {
                ppa_srm_oper_config_t srm_config = {
                    .in =
                        {
                            .buffer         = camera->buffer[buf.index],
                            .pic_w          = CAMERA_WIDTH,
                            .pic_h          = CAMERA_HEIGHT,
                            .block_w        = CAMERA_WIDTH,
                            .block_h        = CAMERA_HEIGHT,
                            .block_offset_x = 0,
                            .block_offset_y = 0,
                            .srm_cm         = PPA_SRM_COLOR_MODE_RGB565,
                            .yuv_range      = PPA_COLOR_RANGE_FULL,
                            .yuv_std        = PPA_COLOR_CONV_STD_RGB_YUV_BT601,
                        },
                    .out =
                        {
                            .buffer         = back_buffer,
                            .buffer_size    = expected_frame_size,
                            .pic_w          = CAMERA_WIDTH,
                            .pic_h          = CAMERA_HEIGHT,
                            .block_offset_x = 0,
                            .block_offset_y = 0,
                            .srm_cm         = PPA_SRM_COLOR_MODE_RGB565,
                            .yuv_range      = PPA_COLOR_RANGE_FULL,
                            .yuv_std        = PPA_COLOR_CONV_STD_RGB_YUV_BT601,
                        },
                    .rotation_angle    = PPA_SRM_ROTATION_ANGLE_0,
                    .scale_x           = 1,
                    .scale_y           = 1,
                    .mirror_x          = true,
                    .mirror_y          = false,
                    .rgb_swap          = false,
                    .byte_swap         = false,
                    .alpha_update_mode = PPA_ALPHA_NO_CHANGE,
                    .alpha_fix_val     = 0,
                    .mode              = PPA_TRANS_MODE_BLOCKING,
                    .user_data         = nullptr,
                };
                result = ppa_do_scale_rotate_mirror(ppa_handle, &srm_config);
                if (result != ESP_OK) {
                    ESP_LOGE(TAG, "PPA processing failed: %s", esp_err_to_name(result));
                } else {
                    frames->publish();
                }
            }

            // Always return a valid driver slot, including after stop, a PPA error, or a busy preview.
            if (ioctl(camera->fd, VIDIOC_QBUF, &buf) != 0) {
                ESP_LOGE(TAG, "VIDIOC_QBUF failed: errno=%d (%s)", errno, strerror(errno));
                if (result == ESP_OK) {
                    result = ESP_FAIL;
                }
                break;
            }
            if (result != ESP_OK) {
                break;
            }
        }
    } while (false);

    capture.stop(id);
    if (camera != nullptr) {
        cleanup_result = camera_stream_off(camera);
        if (result == ESP_OK && cleanup_result != ESP_OK) {
            result = cleanup_result;
        }
    }

    if (ppa_handle != nullptr) {
        cleanup_result = ppa_unregister_client(ppa_handle);
        if (cleanup_result != ESP_OK) {
            ESP_LOGE(TAG, "Failed to unregister PPA client: %s", esp_err_to_name(cleanup_result));
            if (result == ESP_OK) {
                result = cleanup_result;
            }
        }
        ppa_handle = nullptr;
    }

    cleanup_result = delete_cam(&camera);
    if (result == ESP_OK && cleanup_result != ESP_OK) {
        result = cleanup_result;
    }

    capture.finish(id, result == ESP_OK);
    ESP_LOGI(TAG, "Camera session %" PRIu32 " finished: %s", id, esp_err_to_name(result));
    vTaskDelete(nullptr);
}

void HalEsp32::startCameraCapture()
{
    const uint32_t id = capture.start();
    if (!id) {
        ESP_LOGW(TAG, "Camera already starting, running or stopping");
        return;
    }
    auto* context = reinterpret_cast<void*>(static_cast<uintptr_t>(id));
    if (xTaskCreatePinnedToCore(camera_capture, "cam", CAMERA_TASK_STACK_SIZE, context, CAMERA_TASK_PRIORITY, nullptr,
                                0) != pdPASS) {
        capture.finish(id, false);
        ESP_LOGE(TAG, "Failed to create camera task");
    }
}

hal::CameraFrame HalEsp32::takeCameraFrame()
{
    return capture.take();
}

void HalEsp32::stopCameraCapture()
{
    capture.stop();
}

bool HalEsp32::isCameraCapturing()
{
    return capture.active();
}

bool HalEsp32::cameraFailed()
{
    return capture.failed();
}
