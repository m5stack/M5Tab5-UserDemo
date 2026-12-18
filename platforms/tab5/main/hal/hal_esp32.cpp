/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "hal/hal_esp32.h"
#include "hal/settings.h"
#include <algorithm>
extern "C" {
#include "utils/rx8130/rx8130.h"
}
#include <esp_log.h>
#include <esp_timer.h>
#include <esp_chip_info.h>
#include <esp_flash.h>
#include <esp_heap_caps.h>
#include <esp_psram.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <bsp/m5stack_tab5.h>
#include <input/device.h>

static constexpr char _tag[] = "hal";
namespace settings           = tab5::settings;

void HalEsp32::init()
{
    ESP_LOGI(_tag, "init");

    // The bootloader refuses images built for the other chip family, so a mismatch here means
    // the build-time variant logic is wrong, not the board.
    esp_chip_info_t chip_info;
    esp_chip_info(&chip_info);
    const bool chip_is_v3 = chip_info.revision >= 300;
    ESP_LOGI(_tag, "chip revision v%d.%d, board variant: %s", chip_info.revision / 100, chip_info.revision % 100,
             TAB5_BOARD_TAB5X ? "Tab5X" : "Tab5");
    if (chip_is_v3 != (TAB5_BOARD_TAB5X == 1)) {
        ESP_LOGW(_tag, "board variant does not match the chip revision");
    }

    // Keep the fixed board properties with the revision we already read at boot.
    _chip_info.revision = chip_info.revision;
    _chip_info.cores    = chip_info.cores;
    _chip_info.cpuMHz   = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ;
#if CONFIG_SPIRAM
    _chip_info.psramMHz   = CONFIG_SPIRAM_SPEED;
    _chip_info.psramBytes = esp_psram_get_size();
#endif
    if (esp_flash_get_physical_size(nullptr, &_chip_info.flashBytes) != ESP_OK) _chip_info.flashBytes = 0;

    ESP_LOGI(_tag, "camera init");
    bsp_cam_osc_init();

    ESP_LOGI(_tag, "i2c init");
    bsp_i2c_init();

    ESP_LOGI(_tag, "io expander init");
    i2c_master_bus_handle_t i2c_bus_handle = bsp_i2c_get_handle();
    bsp_io_expander_pi4ioe_init(i2c_bus_handle);

    setChargeQcEnable(true);
    delay(50);
    setChargeEnable(true);

    // The two 100 ms reset phases also cover the codec power-up delay. Finish
    // panel detection on the shared I2C bus before starting the DSI commands.
    bsp_reset_tp();
    bsp_display_get_panel_ic();

    StaticSemaphore_t ready;
    struct DisplayInit {
        bsp_lcd_handles_t* lcd;
        SemaphoreHandle_t done;
    } display{&_lcd, xSemaphoreCreateBinaryStatic(&ready)};
    auto start_display = [](void* arg) {
        auto& job = *static_cast<DisplayInit*>(arg);
        ESP_ERROR_CHECK(bsp_display_new_with_handles(nullptr, job.lcd));
        xSemaphoreGive(job.done);
        vTaskDelete(nullptr);
    };
    const bool parallel = xTaskCreatePinnedToCore(start_display, "lcd_init", 8192, &display, 2, nullptr, 0) == pdPASS;

    _nvs_ready = settings::init();
    if (_nvs_ready) {
        _current_lcd_brightness = settings::read(settings::brightness, 20).value_or(100);
        initSpeakerVolume();
    }

    ESP_LOGI(_tag, "codec init");
    bsp_codec_init();

    ESP_LOGI(_tag, "imu init");
    imu_init();

    ESP_LOGI(_tag, "ina226 init");
    ina226.begin(i2c_bus_handle, 0x41);
    ina226.configure(INA226_AVERAGES_16, INA226_BUS_CONV_TIME_1100US, INA226_SHUNT_CONV_TIME_1100US,
                     INA226_MODE_SHUNT_BUS_CONT);
    ina226.calibrate(0.005, 8.192);
    ESP_LOGI(_tag, "bus voltage: %.2f", static_cast<double>(ina226.readBusVoltage()));

    ESP_LOGI(_tag, "rx8130 init");
    rx8130.begin(i2c_bus_handle, 0x32);
    rx8130.initBat();
    clearRtcIrq();
    update_system_time();

    ESP_LOGI(_tag, "usb host init");
    bsp_usb_host_start(BSP_USB_HOST_POWER_MODE_USB_DEV, true);

    if (parallel) {
        xSemaphoreTake(display.done, portMAX_DELAY);
    } else {
        ESP_ERROR_CHECK(bsp_display_new_with_handles(nullptr, &_lcd));
    }
    vSemaphoreDelete(display.done);
    ESP_ERROR_CHECK(tab5::input().open());

    ESP_LOGI(_tag, "hid init");
    hid_init();

    ESP_LOGI(_tag, "rs485 init");
    rs485_init();

    ESP_LOGI(_tag, "set gpio output capability");
    set_gpio_output_capability();
}

static const gpio_num_t _driver_gpios[] = {
    // EXT I2C
    GPIO_NUM_0,
    GPIO_NUM_1,
    // esp-hosted esp32c6
    GPIO_NUM_8,
    GPIO_NUM_9,
    GPIO_NUM_10,
    GPIO_NUM_11,
    GPIO_NUM_12,
    GPIO_NUM_13,
    GPIO_NUM_15,
    // Display
    GPIO_NUM_22,
    GPIO_NUM_23,
    // Audio
    GPIO_NUM_26,
    GPIO_NUM_27,
    GPIO_NUM_28,
    GPIO_NUM_29,
    GPIO_NUM_30,
    // SYS I2C
    GPIO_NUM_31,
    GPIO_NUM_32,
    // uSD card
    GPIO_NUM_39,
    GPIO_NUM_40,
    GPIO_NUM_41,
    GPIO_NUM_42,
    GPIO_NUM_43,
    GPIO_NUM_44,
};

void HalEsp32::set_gpio_output_capability()
{
    for (auto gpio : _driver_gpios) {
        const auto ret = gpio_set_drive_capability(gpio, GPIO_DRIVE_CAP_0);
        if (ret != ESP_OK) ESP_LOGW(_tag, "GPIO %d drive capability: %s", gpio, esp_err_to_name(ret));
    }
}

/* -------------------------------------------------------------------------- */
/*                                   System                                   */
/* -------------------------------------------------------------------------- */
#include <driver/temperature_sensor.h>
static temperature_sensor_handle_t _temp_sensor = nullptr;

void HalEsp32::delay(uint32_t ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms));
}

uint32_t HalEsp32::millis()
{
    return esp_timer_get_time() / 1000;
}

hal::HalBase::ChipInfo HalEsp32::getChipInfo()
{
    return _chip_info;
}

hal::HalBase::SystemStatus HalEsp32::getSystemStatus()
{
    constexpr auto internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    SystemStatus status;
    status.uptimeSeconds = esp_timer_get_time() / 1000000;
    status.psramFree     = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    status.internalTotal = heap_caps_get_total_size(internal);
    status.internalFree  = heap_caps_get_free_size(internal);
    return status;
}

int HalEsp32::getCpuTemp()
{
    if (_temp_sensor == nullptr) {
        temperature_sensor_config_t temp_sensor_config = TEMPERATURE_SENSOR_CONFIG_DEFAULT(20, 100);
        temperature_sensor_install(&temp_sensor_config, &_temp_sensor);
        temperature_sensor_enable(_temp_sensor);
    }

    float temp = 0;
    temperature_sensor_get_celsius(_temp_sensor, &temp);

    return temp;
}

/* -------------------------------------------------------------------------- */
/*                                   Display                                  */
/* -------------------------------------------------------------------------- */
void HalEsp32::setBacklightEnabled(bool enabled)
{
    bsp_display_brightness_set(enabled ? _current_lcd_brightness : 0);
}

void HalEsp32::setDisplayBrightness(uint8_t brightness)
{
    const auto level = std::clamp<int>(brightness, 20, 100);
    if (_current_lcd_brightness == level) return;
    _current_lcd_brightness = level;
    setBacklightEnabled(true);
    if (_nvs_ready) settings::write(settings::brightness, level);
}

uint8_t HalEsp32::getDisplayBrightness()
{
    return _current_lcd_brightness;
}

std::string HalEsp32::getDisplayPanelIc()
{
    return std::string(bsp_display_get_panel_ic());
}

/* -------------------------------------------------------------------------- */
/*                                     RTC                                    */
/* -------------------------------------------------------------------------- */
void HalEsp32::clearRtcIrq()
{
    ESP_LOGI(_tag, "clear rtc irq");
    rx8130.clearIrqFlags();
    rx8130.disableIrq();
}

void HalEsp32::getRtcTime(tm* time)
{
    rx8130.getTime(time);
}

void HalEsp32::setRtcTime(tm time)
{
    ESP_LOGI(_tag, "set rtc time to %d/%d/%d %02d:%02d:%02d", time.tm_year + 1900, time.tm_mon + 1, time.tm_mday,
             time.tm_hour, time.tm_min, time.tm_sec);
    rx8130.setTime(&time);
    delay(50);

    update_system_time();
}

void HalEsp32::update_system_time()
{
    ESP_LOGI(_tag, "update system time");
    struct tm time;
    rx8130.getTime(&time);
    ESP_LOGI(_tag, "sync to rtc time: %d-%02d-%02d %02d:%02d:%02d", time.tm_year + 1900, time.tm_mon + 1, time.tm_mday,
             time.tm_hour, time.tm_min, time.tm_sec);
    struct timeval now;
    now.tv_sec  = mktime(&time);
    now.tv_usec = 0;
    settimeofday(&now, NULL);
}

/* -------------------------------------------------------------------------- */
/*                                   SD Card                                  */
/* -------------------------------------------------------------------------- */
#include <dirent.h>
#include <sys/types.h>

bool HalEsp32::mountSdCard()
{
    return bsp_sdcard_init("/sd", 25) == ESP_OK;
}

void HalEsp32::unmountSdCard()
{
    bsp_sdcard_deinit("/sd");
}

std::vector<hal::HalBase::FileEntry_t> HalEsp32::scanSdCard(const std::string& dirPath)
{
    std::vector<hal::HalBase::FileEntry_t> file_entries;
    std::string target_path = "/sd" + dirPath;
    DIR* dir                = opendir(target_path.c_str());
    if (dir == nullptr) {
        ESP_LOGE(_tag, "failed to open directory: %s", target_path.c_str());
        return file_entries;
    }

    struct dirent* entry;
    while ((entry = readdir(dir)) != nullptr) {
        if (std::string(entry->d_name) == "." || std::string(entry->d_name) == "..") {
            continue;
        }

        hal::HalBase::FileEntry_t file_entry;
        file_entry.name  = entry->d_name;
        file_entry.isDir = (entry->d_type == DT_DIR);
        file_entries.push_back(file_entry);
    }

    closedir(dir);

    return file_entries;
}

/* -------------------------------------------------------------------------- */
/*                                  Interface                                 */
/* -------------------------------------------------------------------------- */
bool HalEsp32::usbCDetect()
{
    return bsp_usb_c_detect();
    // return false;
}

bool HalEsp32::headPhoneDetect()
{
    return bsp_headphone_detect();
}

std::vector<uint8_t> HalEsp32::i2cScan(bool isInternal)
{
    i2c_master_bus_handle_t i2c_bus_handle;
    std::vector<uint8_t> addrs;

    if (isInternal) {
        i2c_bus_handle = bsp_i2c_get_handle();
    } else {
        i2c_bus_handle = bsp_ext_i2c_get_handle();
    }

    esp_err_t ret;
    uint8_t address;

    for (int i = 16; i < 128; i += 16) {
        for (int j = 0; j < 16; j++) {
            fflush(stdout);
            address = i + j;
            ret     = i2c_master_probe(i2c_bus_handle, address, 50);
            if (ret == ESP_OK) {
                addrs.push_back(address);
            }
        }
    }

    return addrs;
}

void HalEsp32::initPortAI2c()
{
    ESP_LOGI(_tag, "init port a i2c");
    bsp_ext_i2c_init();
}

void HalEsp32::deinitPortAI2c()
{
    ESP_LOGI(_tag, "deinit port a i2c");
    bsp_ext_i2c_deinit();
}

void HalEsp32::gpioInitOutput(uint8_t pin)
{
    gpio_set_pull_mode((gpio_num_t)pin, GPIO_PULLUP_ONLY);
    gpio_set_direction((gpio_num_t)pin, GPIO_MODE_OUTPUT);
}

void HalEsp32::gpioSetLevel(uint8_t pin, bool level)
{
    gpio_set_level((gpio_num_t)pin, level);
}

void HalEsp32::gpioReset(uint8_t pin)
{
    gpio_set_level((gpio_num_t)pin, false);
}
