#include "device.h"
#include <bsp/m5stack_tab5.h>
#include <bsp/touch.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <cstring>

namespace tab5 {

namespace {
uint32_t now_ms()
{
    return esp_timer_get_time() / 1000;
}

void IRAM_ATTR touch_ready(esp_lcd_touch_handle_t handle)
{
    static_assert(std::atomic_bool::is_always_lock_free);
    static_cast<std::atomic_bool*>(handle->config.user_data)->store(true, std::memory_order_relaxed);
}
}  // namespace

DeviceInput& input()
{
    static DeviceInput instance;
    return instance;
}

esp_err_t DeviceInput::open()
{
    if (_touch) {
        return ESP_ERR_INVALID_STATE;
    }
    const auto result = bsp_touch_new(nullptr, &_touch);
    if (result != ESP_OK) {
        return result;
    }
    _use_interrupt = std::strcmp(bsp_display_get_panel_ic(), "ILI9881C") != 0;
    if (_use_interrupt) {
        return esp_lcd_touch_register_interrupt_callback_with_data(_touch, touch_ready, &_notified);
    }
    return ESP_OK;
}

void DeviceInput::sample(uint32_t now, bool force)
{
    if (!_touch) {
        return;
    }
    if (_use_interrupt) {
        if (!_notified.exchange(false, std::memory_order_relaxed) && !force) {
            return;
        }
    } else if (!force && now - _last_sample < 20) {
        return;
    }
    _last_sample = now;
    esp_lcd_touch_point_data_t point{};
    uint8_t count = 0;
    if (esp_lcd_touch_read_data(_touch) != ESP_OK || esp_lcd_touch_get_data(_touch, &point, &count, 1) != ESP_OK) {
        pointer.touchError(now);
        return;
    }
    pointer.touch(now, count != 0, point.x, point.y);
}

bool DeviceInput::poll(hal::Input& event)
{
    if (pointer.poll(event)) {
        return true;
    }
    sample(now_ms());
    return pointer.poll(event);
}

void DeviceInput::waitForWake()
{
    pointer.suspend(now_ms());
    // The release that opened the dialog may have been the last ST712x interrupt.
    sample(now_ms(), true);
    while (!pointer.wakeReady()) {
        vTaskDelay(pdMS_TO_TICKS(20));
        sample(now_ms(), true);
    }
    pointer.resume(now_ms());
}

}  // namespace tab5
