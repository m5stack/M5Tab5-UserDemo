#include "dsi_display.h"
#include <bsp/display.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_ops.h>
#include <esp_log.h>
#include <esp_private/esp_cache_private.h>

namespace tab5 {

namespace {
constexpr char _tag[]         = "display";
constexpr size_t _strip_bytes = stripPixels * sizeof(uint16_t);
constexpr size_t _frame_bytes = framePixels * sizeof(uint16_t);
constexpr uint32_t _dma_caps  = MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA;
static_assert(BSP_LCD_H_RES == nativeWidth && BSP_LCD_V_RES == nativeHeight && BSP_LCD_BITS_PER_PIXEL == 16);

bool IRAM_ATTR transfer_complete(ppa_client_handle_t, ppa_event_data_t*, void* data)
{
    if (!data) return false;
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR(static_cast<SemaphoreHandle_t>(data), &wake);
    return wake == pdTRUE;
}

bool IRAM_ATTR scan_complete(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t*, void* data)
{
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR(static_cast<SemaphoreHandle_t>(data), &wake);
    return wake == pdTRUE;
}
}  // namespace

esp_err_t DsiDisplay::open(esp_lcd_panel_handle_t panel)
{
    if (!panel) {
        return ESP_ERR_INVALID_ARG;
    }
    if (_raster) {
        return ESP_ERR_INVALID_STATE;
    }
    // The IDF DPI driver starts scanning buffer zero.
    void* front       = nullptr;
    void* back        = nullptr;
    const auto result = esp_lcd_dpi_panel_get_frame_buffer(panel, 2, &front, &back);
    if (result != ESP_OK) {
        return result;
    }
    if (!front || !back || front == back) {
        return ESP_ERR_INVALID_STATE;
    }

    _scanned = xSemaphoreCreateBinary();
    if (!_scanned) {
        return ESP_ERR_NO_MEM;
    }
    esp_lcd_dpi_panel_event_callbacks_t callbacks{};
    callbacks.on_frame_buf_complete = scan_complete;
    const auto registered           = esp_lcd_dpi_panel_register_event_callbacks(panel, &callbacks, _scanned);
    if (registered != ESP_OK) {
        return registered;
    }
    _panel         = panel;
    const auto ppa = enable_ppa(front, back);
    if (ppa != ESP_OK) {
        ESP_LOGW(_tag, "PPA unavailable (%s), using CPU rotation", esp_err_to_name(ppa));
        release_ppa();
    }
    if (!_client) {
        _raster = static_cast<uint16_t*>(heap_caps_malloc(_strip_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!_raster) return ESP_ERR_NO_MEM;
    }
    configure(static_cast<uint16_t*>(front), static_cast<uint16_t*>(back), _staging[0], _staging[1]);
    return ESP_OK;
}

render::Surface DsiDisplay::surface(unsigned slot) const
{
    if (slot >= _staging.size() || (_raster && slot)) return {};
    return render::Surface::FromBytes(_raster ? _raster : _staging[slot], _width, _rows, _width * 2,
                                      render::PixelFormat::kRgb565);
}

esp_err_t DsiDisplay::enable_ppa(const void* front, const void* back)
{
    size_t alignment  = 0;
    const auto result = esp_cache_get_alignment(_dma_caps, &alignment);
    if (result != ESP_OK) {
        return result;
    }
    if (!alignment || reinterpret_cast<uintptr_t>(front) % alignment || reinterpret_cast<uintptr_t>(back) % alignment ||
        _strip_bytes % alignment || _frame_bytes % alignment) {
        return ESP_ERR_INVALID_SIZE;
    }

    // Keep the same two 40 KiB SRAM slots. Taller tiles
    // reduce repeated invalidation of portrait scan lines by the PPA.
    auto reserve = [&](int width, int rows, uint32_t caps) {
        for (auto& strip : _staging) {
            strip = static_cast<uint16_t*>(heap_caps_aligned_alloc(alignment, rows * width * 2, caps));
            if (!strip) {
                for (auto& allocated : _staging) {
                    heap_caps_free(allocated);
                    allocated = nullptr;
                }
                return false;
            }
        }
        _width = width;
        _rows  = rows;
        return true;
    };
    constexpr size_t reserveBytes = 128 * 1024;
    constexpr size_t stagingBytes = 2 * fastRows * fastWidth * sizeof(uint16_t);
    const bool internal =
        heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) >= reserveBytes + stagingBytes &&
        reserve(fastWidth, fastRows, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!internal && !reserve(screen.width, stripRows, _dma_caps)) return ESP_ERR_NO_MEM;
    for (auto& done : _done) {
        done = xSemaphoreCreateBinary();
        if (!done) return ESP_ERR_NO_MEM;
    }
    ppa_client_config_t config{};
    config.oper_type             = PPA_OPERATION_SRM;
    config.max_pending_trans_num = _staging.size();
    config.data_burst_length     = PPA_DATA_BURST_LENGTH_64;
    const auto registered        = ppa_register_client(&config, &_client);
    if (registered != ESP_OK) {
        return registered;
    }
    ppa_event_callbacks_t callbacks{};
    callbacks.on_trans_done = transfer_complete;
    return ppa_client_register_event_callbacks(_client, &callbacks);
}

bool DsiDisplay::start(int slot, const uint16_t* pixels, render::Rect target)
{
    const auto src = render::SurfaceView::FromRgb565(pixels, target.height, target.width, target.height);
    return rotate(src, target, 1.f, _done[slot]);
}

bool DsiDisplay::scale(const render::SurfaceView& src, float factor)
{
    // PPA truncates fractional scales to multiples of 1/16. Never leave a stale edge.
    if (factor >= 256 || factor * 16 != int(factor * 16)) return false;
    // The caller owns this PSRAM frame. Complete the read before returning.
    return rotate(src, physical(screen), factor, nullptr);
}

bool DsiDisplay::rotate(const render::SurfaceView& src, render::Rect target, float factor, SemaphoreHandle_t done)
{
    // The IDF SRM driver writes back the input and invalidates the aligned output rows.
    ppa_srm_oper_config_t op{};
    op.in.buffer = src.data;
    op.in.pic_w = op.in.block_w = src.width;
    op.in.pic_h = op.in.block_h = src.height;
    op.in.srm_cm                = PPA_SRM_COLOR_MODE_RGB565;
    op.out.buffer               = back_buffer();
    op.out.buffer_size          = _frame_bytes;
    op.out.pic_w                = nativeWidth;
    op.out.pic_h                = nativeHeight;
    op.out.block_offset_x       = target.x;
    op.out.block_offset_y       = target.y;
    op.out.srm_cm               = PPA_SRM_COLOR_MODE_RGB565;
    op.rotation_angle           = PPA_SRM_ROTATION_ANGLE_90;
    op.scale_x = op.scale_y = factor;
    op.alpha_update_mode    = PPA_ALPHA_NO_CHANGE;
    op.mode                 = done ? PPA_TRANS_MODE_NON_BLOCKING : PPA_TRANS_MODE_BLOCKING;
    op.user_data            = done;
    const auto result       = ppa_do_scale_rotate_mirror(_client, &op);
    if (result == ESP_OK) {
        return true;
    }
    ESP_LOGW(_tag, "PPA rejected transfer (%s)", esp_err_to_name(result));
    return false;
}

bool DsiDisplay::wait(int slot)
{
    if (xSemaphoreTake(_done[slot], pdMS_TO_TICKS(500)) == pdTRUE) {
        return true;
    }
    ESP_LOGE(_tag, "PPA strip %d still in flight after 500 ms", slot);
    return false;
}

bool DsiDisplay::submit(uint16_t* frame)
{
    // Passing a DPI-owned buffer makes IDF flush CPU writes and select the
    // next DMA source without copying pixels into the active scanout.
    const auto result = esp_lcd_panel_draw_bitmap(_panel, 0, 0, nativeWidth, nativeHeight, frame);
    if (result != ESP_OK) {
        ESP_LOGE(_tag, "DPI frame submission failed (%s)", esp_err_to_name(result));
        return false;
    }
    // Discard any completion left by an earlier refresh. The DMA ISR selects
    // its next buffer before signalling frame completion on the panel's core.
    xSemaphoreTake(_scanned, 0);
    return true;
}

bool DsiDisplay::wait_for_scanout()
{
    if (xSemaphoreTake(_scanned, pdMS_TO_TICKS(100)) == pdTRUE) {
        return true;
    }
    ESP_LOGE(_tag, "DPI frame switch still pending after 100 ms");
    return false;
}

void DsiDisplay::release_ppa()
{
    if (_client && ppa_unregister_client(_client) != ESP_OK) {
        ESP_LOGE(_tag, "PPA still active, retaining DMA buffers and callbacks");
        return;
    }
    _client = nullptr;
    for (size_t i = 0; i < _staging.size(); ++i) {
        if (_done[i]) {
            vSemaphoreDelete(_done[i]);
        }
        heap_caps_free(_staging[i]);
        _staging[i] = nullptr;
        _done[i]    = nullptr;
    }
}

DsiDisplay::~DsiDisplay()
{
    esp_lcd_dpi_panel_event_callbacks_t callbacks{};
    if (_scanned && (!_panel || esp_lcd_dpi_panel_register_event_callbacks(_panel, &callbacks, nullptr) == ESP_OK)) {
        vSemaphoreDelete(_scanned);
    }
    heap_caps_free(_raster);
    // The ISR holds only a semaphore handle, never a pointer to this object.
    if (drain()) {
        release_ppa();
    } else {
        ESP_LOGE(_tag, "Unconfirmed DMA completion, retaining PPA buffers and callbacks");
    }
}

}  // namespace tab5
