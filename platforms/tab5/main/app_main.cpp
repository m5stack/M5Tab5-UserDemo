/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include <display/backdrop.h>
#include <display/dsi_display.h>
#include <hal/hal_esp32.h>
#include <input/device.h>
#include <app.h>
#include <frame_pool.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <memory>
#include <new>

extern "C" void app_main(void)
{
    auto board     = std::make_unique<HalEsp32>();
    auto* hardware = board.get();
    hal::Inject(std::move(board));

    tab5::DsiDisplay display;
    ESP_ERROR_CHECK(display.open(hardware->lcd().panel));

    // Keep the command history and text arenas out of the main task stack and internal RAM.
    void* storage =
        heap_caps_aligned_alloc(alignof(tab5::Renderer), sizeof(tab5::Renderer), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(storage ? ESP_OK : ESP_ERR_NO_MEM);
    auto* renderer = new (storage) tab5::Renderer(display, display.surface(), display.surface(1));

    tab5::prepare_backdrop();
    tab5::App app(*hardware, tab5::input(), *renderer, tab5::BootView::BakedWindow);
    bool backlight_enabled = false;
    bool pool_ready        = false;
    while (app.update()) {
        if (!backlight_enabled && display.presented()) {
            hardware->setBacklightEnabled(true);
            backlight_enabled = true;
        }
        // Let the entrance release its pre-rendered frames before reserving
        // the two shared DMA slots, ahead of the first home interaction.
        if (!pool_ready && app.runningHome()) {
            tab5::FramePool::prepare();
            pool_ready = true;
        }
        vTaskDelay(1);
    }
    esp_restart();
}
