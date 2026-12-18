#pragma once

#include "scanout.h"
#include <driver/ppa.h>
#include <esp_lcd_types.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace tab5 {

class DsiDisplay final : public Scanout {
public:
    ~DsiDisplay() override;
    esp_err_t open(esp_lcd_panel_handle_t panel);
    render::Surface surface(unsigned slot = 0) const;

private:
    esp_err_t enable_ppa(const void* front, const void* back);
    void release_ppa();
    bool scale(const render::SurfaceView& src, float factor) override;
    bool rotate(const render::SurfaceView& src, render::Rect target, float factor, SemaphoreHandle_t done);
    bool start(int slot, const uint16_t* pixels, render::Rect target) override;
    bool wait(int slot) override;
    bool submit(uint16_t* frame) override;
    bool wait_for_scanout() override;

    esp_lcd_panel_handle_t _panel = nullptr;
    SemaphoreHandle_t _scanned    = nullptr;
    int16_t _rows                 = stripRows;
    int16_t _width                = screen.width;
    uint16_t* _raster             = nullptr;
    ppa_client_handle_t _client   = nullptr;
    std::array<SemaphoreHandle_t, 2> _done{};
    std::array<uint16_t*, 2> _staging{};
};

}  // namespace tab5
