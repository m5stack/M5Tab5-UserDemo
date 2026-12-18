/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "hal/hal_esp32.h"
#include <input/device.h>
#include <esp_timer.h>
#include <cstring>
#include <mutex>
#include <usb/usb_host.h>
#include <usb/hid_host.h>
#include <usb/hid_usage_mouse.h>
#include <esp_log.h>

#define TAG "usba"

static std::mutex _usba_detect_mutex;
static unsigned connected_interfaces;
static hid_host_device_handle_t mouse;

QueueHandle_t app_event_queue = NULL;
typedef enum { APP_EVENT = 0, APP_EVENT_HID_HOST } app_event_group_t;

typedef struct {
    app_event_group_t event_group;
    struct {
        hid_host_device_handle_t handle;
        hid_host_driver_event_t event;
        void* arg;
    } hid_host_device;
} app_event_queue_t;

static const char* hid_proto_name_str[] = {"NONE", "KEYBOARD", "MOUSE"};

static uint32_t report_time()
{
    return esp_timer_get_time() / 1000;
}

static void mouse_report(hid_host_device_handle_t device, const uint8_t* data, size_t length)
{
    hid_mouse_input_report_boot_t report{};
    if (length < sizeof(report)) return;
    std::memcpy(&report, data, sizeof(report));
    std::lock_guard guard(_usba_detect_mutex);
    if (device != mouse) return;
    tab5::input().pointer.mouse(report_time(), report.x_displacement, report.y_displacement, report.buttons.button1);
}

void hid_host_interface_callback(hid_host_device_handle_t hid_device_handle, const hid_host_interface_event_t event,
                                 void* arg)
{
    uint8_t data[64]   = {0};
    size_t data_length = 0;
    hid_host_dev_params_t dev_params;
    ESP_ERROR_CHECK(hid_host_device_get_params(hid_device_handle, &dev_params));

    switch (event) {
        case HID_HOST_INTERFACE_EVENT_INPUT_REPORT:
            ESP_ERROR_CHECK(hid_host_device_get_raw_input_report_data(hid_device_handle, data, 64, &data_length));

            if (dev_params.sub_class == HID_SUBCLASS_BOOT_INTERFACE && dev_params.proto == HID_PROTOCOL_MOUSE)
                mouse_report(hid_device_handle, data, data_length);
            break;
        case HID_HOST_INTERFACE_EVENT_DISCONNECTED: {
            ESP_LOGI(TAG, "HID Device, protocol '%s' DISCONNECTED", hid_proto_name_str[dev_params.proto]);
            {
                std::lock_guard guard(_usba_detect_mutex);
                if (connected_interfaces) --connected_interfaces;
                if (mouse == hid_device_handle) {
                    tab5::input().pointer.disconnect(report_time());
                    mouse = nullptr;
                }
            }
            ESP_ERROR_CHECK(hid_host_device_close(hid_device_handle));
            break;
        }
        case HID_HOST_INTERFACE_EVENT_TRANSFER_ERROR: {
            std::lock_guard guard(_usba_detect_mutex);
            if (mouse == hid_device_handle) tab5::input().pointer.disconnect(report_time());
            ESP_LOGI(TAG, "HID Device, protocol '%s' TRANSFER_ERROR", hid_proto_name_str[dev_params.proto]);
            break;
        }
        default:
            ESP_LOGE(TAG, "HID Device, protocol '%s' Unhandled event", hid_proto_name_str[dev_params.proto]);
            break;
    }
}

void hid_host_device_event(hid_host_device_handle_t hid_device_handle, const hid_host_driver_event_t event, void* arg)
{
    hid_host_dev_params_t dev_params;
    ESP_ERROR_CHECK(hid_host_device_get_params(hid_device_handle, &dev_params));

    switch (event) {
        case HID_HOST_DRIVER_EVENT_CONNECTED: {
            ESP_LOGI(TAG, "HID Device, protocol '%s' CONNECTED", hid_proto_name_str[dev_params.proto]);

            const hid_host_device_config_t dev_config = {.callback = hid_host_interface_callback, .callback_arg = NULL};

            ESP_ERROR_CHECK(hid_host_device_open(hid_device_handle, &dev_config));
            if (HID_SUBCLASS_BOOT_INTERFACE == dev_params.sub_class) {
                ESP_ERROR_CHECK(hid_class_request_set_protocol(hid_device_handle, HID_REPORT_PROTOCOL_BOOT));
                if (HID_PROTOCOL_KEYBOARD == dev_params.proto) {
                    ESP_ERROR_CHECK(hid_class_request_set_idle(hid_device_handle, 0, 0));
                }
            }
            {
                std::lock_guard guard(_usba_detect_mutex);
                ++connected_interfaces;
                if (dev_params.sub_class == HID_SUBCLASS_BOOT_INTERFACE && dev_params.proto == HID_PROTOCOL_MOUSE) {
                    if (mouse) tab5::input().pointer.disconnect(report_time());
                    mouse = hid_device_handle;
                    tab5::input().pointer.mouse(report_time(), 0, 0, false);
                }
            }
            ESP_ERROR_CHECK(hid_host_device_start(hid_device_handle));
            break;
        }
        default:
            break;
    }
}

void hid_host_device_callback(hid_host_device_handle_t hid_device_handle, const hid_host_driver_event_t event,
                              void* arg)
{
    const app_event_queue_t evt_queue = {.event_group = APP_EVENT_HID_HOST,
                                         // HID Host Device related info
                                         .hid_host_device = {.handle = hid_device_handle, .event = event, .arg = arg}};

    if (app_event_queue) {
        xQueueSend(app_event_queue, &evt_queue, 0);
    }
}

static void tab5_usb_host_task(void* pvParameters)
{
    // BaseType_t task_created;
    app_event_queue_t evt_queue;
    // ESP_LOGI(TAG, "HID Host example");
    // task_created = xTaskCreatePinnedToCore(usb_lib_task, "usb_events", 4096, xTaskGetCurrentTaskHandle(), 2, NULL,
    // 0); assert(task_created == pdTRUE);

    ulTaskNotifyTake(false, 1000);
    const hid_host_driver_config_t hid_host_driver_config = {.create_background_task = true,
                                                             .task_priority          = 5,
                                                             .stack_size             = 4096,
                                                             .core_id                = 0,
                                                             .callback               = hid_host_device_callback,
                                                             .callback_arg           = NULL};

    app_event_queue = xQueueCreate(10, sizeof(app_event_queue_t));
    ESP_ERROR_CHECK(app_event_queue ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(hid_host_install(&hid_host_driver_config));

    ESP_LOGI(TAG, "Waiting for HID Device to be connected");

    while (1) {
        // Wait queue
        if (xQueueReceive(app_event_queue, &evt_queue, portMAX_DELAY)) {
            if (APP_EVENT == evt_queue.event_group) {
                // User pressed button
                usb_host_lib_info_t lib_info;
                ESP_ERROR_CHECK(usb_host_lib_info(&lib_info));
                if (lib_info.num_devices == 0) {
                    // End while cycle
                    break;
                } else {
                    ESP_LOGW(TAG, "To shutdown example, remove all USB devices and press button again.");
                    // Keep polling
                }
            }

            if (APP_EVENT_HID_HOST == evt_queue.event_group) {
                hid_host_device_event(evt_queue.hid_host_device.handle, evt_queue.hid_host_device.event,
                                      evt_queue.hid_host_device.arg);
            }
        }
    }
}

void HalEsp32::hid_init()
{
    ESP_LOGI(TAG, "hid init");
    xTaskCreatePinnedToCore(tab5_usb_host_task, "usba", 4096 * 2, NULL, 5, NULL, 0);
}

bool HalEsp32::usbADetect()
{
    std::lock_guard<std::mutex> lock(_usba_detect_mutex);
    return connected_interfaces != 0;
}
