#pragma once

#include "damage.h"
#include "warp_rows.h"
#include "occlusion.h"
#include <array>
#include <cstring>

namespace tab5 {

namespace render = mcui::render;

// Tab5 panels scan portrait RGB565. A landscape pixel (x, y) lands at (y, 1279 - x).
constexpr int nativeWidth  = screen.height;
constexpr int nativeHeight = screen.width;
constexpr int stripRows    = 32;
constexpr int fastRows     = 64;
constexpr int stripPixels  = screen.width * stripRows;
constexpr int fastWidth    = stripPixels / (2 * fastRows);
constexpr int framePixels  = nativeWidth * nativeHeight;

constexpr render::Rect physical(render::Rect area)
{
    return {area.y, static_cast<int16_t>(nativeHeight - area.Right()), area.height, area.width};
}

class Scanout : public Display, private render::IRasterizer {
public:
    Scanout()                          = default;
    Scanout(const Scanout&)            = delete;
    Scanout& operator=(const Scanout&) = delete;

    render::DisplayCaps Caps() const final
    {
        return {screen.width, screen.height, Damage::tile, Damage::tile};
    }

    void BeginFrame(const render::Rect&) final
    {
        _frame_ok = drain() && finish_flip();
        if (_frame_ok) {
            _updated = {};
        }
    }

    render::IRasterizer& rasterizer(render::SoftwareRasterizer&) final
    {
        return *this;
    }

    WarpRows* prepareFrame(bool continuous) final
    {
        _continuous = continuous;
        return _warp.begin();
    }

    bool presentDirect(const render::DisplayList& list) final
    {
        if (list.Count() != 1) return false;
        const auto& cmd = list.Data()[0];
        if (!_accelerated || cmd.type != render::CmdType::kBlitSurface || !cmd.clip.Contains(screen) ||
            cmd.alpha_mask || cmd.dither || cmd.blend_mode != render::BlendMode::kSrcOver)
            return false;
        const auto& blit = cmd.payload.blit_surface;
        const auto& src  = blit.src;
        const auto& m    = blit.transform;
        if (blit.opacity != 255 || blit.sample_mode != render::SampleMode::kBilinear ||
            blit.edge_mode != render::EdgeMode::kClamp || !src.Valid() || src.format != render::PixelFormat::kRgb565 ||
            src.stride_bytes != 2 * src.width || m.b || m.c || m.tx || m.ty || m.a != m.d || m.a <= 1 ||
            src.width * m.a != screen.width || src.height * m.d != screen.height)
            return false;

        BeginFrame(screen);
        if (!_frame_ok) return true;
        if (!scale(src, m.a)) return false;
        _updated.mark(physical(screen));
        EndFrame();
        return true;
    }

    void WaitSurfaceReady(const render::Surface& src) final
    {
        if (!_frame_ok) return;
        for (int slot = 0; slot < 2; ++slot) {
            if (src.pixels == _buffers[slot]) {
                _frame_ok = ready(slot);
                return;
            }
        }
    }

    void Present(const render::Rect& area, const render::Surface& src) final
    {
        if (!_frame_ok) {
            return;
        }
        if (!_back || !_front || !screen.Contains(area) || area.height > fastRows || !src.Valid() ||
            src.format != render::PixelFormat::kRgb565 || src.width != area.width || src.height != area.height) {
            _frame_ok = false;
            return;
        }

        if (_warp.fused) _warp.draw(src, {area.x, area.y}, area);
        const auto target = physical(area);
        if (!_updated.mark(target)) {
            _frame_ok = false;
            return;
        }
        if (_accelerated) {
            const int direct = src.pixels == _buffers[0] ? 0 : src.pixels == _buffers[1] ? 1 : -1;
            const int slot   = direct >= 0 ? direct : _next;
            if (!ready(slot)) {
                _frame_ok = false;
                return;
            }
            auto* pixels        = _buffers[slot];
            const auto rowBytes = area.width * sizeof(uint16_t);
            if (direct >= 0) {
                // Mooncake UI packs each tile at the start of the active surface.
                if (src.EffectiveStrideBytes() != static_cast<int>(rowBytes)) {
                    _frame_ok = false;
                    return;
                }
            } else if (src.EffectiveStrideBytes() == static_cast<int>(rowBytes)) {
                std::memcpy(pixels, src.BytesData(), rowBytes * area.height);
            } else {
                for (int y = 0; y < area.height; ++y) {
                    std::memcpy(pixels + y * area.width, src.RowBytes(y), rowBytes);
                }
            }
            if (start(slot, pixels, target)) {
                _pending[slot] = true;
                _next          = 1 - slot;
                return;
            }
            // A rejected submission owns no buffer. Retire all earlier writes before
            // switching the scanout to CPU access, even for disjoint rectangles.
            _accelerated = false;
            if (!drain()) {
                _frame_ok = false;
                return;
            }
        }

        const size_t stride = src.EffectiveStrideBytes() / 2;
        const auto* first   = src.RowPtr(0);
        for (int row = 0; row < target.height; ++row) {
            auto* out      = _back + (target.y + row) * nativeWidth + target.x;
            const auto* in = first + area.width - 1 - row;
            for (int x = 0; x < target.width; ++x) {
                out[x] = in[x * stride];
            }
        }
    }

    void EndFrame() final
    {
        if (!_frame_ok || !drain()) {
            _frame_ok = false;
            return;
        }
        _previous.restore(_back, _front, _updated);
        _flipping = submit(_back);
        // The next playfield or warp can be prepared in scratch while the
        // panel scans out. BeginFrame still fences the first DSI page write.
        if (_flipping && (_continuous || _warp.fused || _warp.previews[0] || _warp.previews[1])) {
            for (auto& preview : _warp.previews) {
                if (preview) preview();
                preview = {};
            }
            return;
        }
        _frame_ok = _flipping && finish_flip();
    }

    bool presented() const final
    {
        // All submitted strips have retired. A queued flip is owned
        // by the display and must complete before the next BeginFrame.
        return _frame_ok && !_pending[0] && !_pending[1];
    }

protected:
    void configure(uint16_t* front, uint16_t* back, uint16_t* first = nullptr, uint16_t* second = nullptr)
    {
        _front       = front;
        _back        = back;
        _buffers     = {first, second};
        _accelerated = first && second;
        _warp.lines.reset(new (std::nothrow) WarpRows::Row[screen.height]);
        _warp.rightLines.reset(new (std::nothrow) WarpRows::Row[screen.height]);
        _warp.columns.reset(new (std::nothrow) WarpRows::Column[screen.width]);
    }

    bool drain()
    {
        const bool first = ready(0);
        return ready(1) && first;
    }

    virtual bool scale(const render::SurfaceView&, float)                     = 0;
    virtual bool start(int slot, const uint16_t* pixels, render::Rect target) = 0;
    virtual bool wait(int slot)                                               = 0;
    virtual bool submit(uint16_t* frame)                                      = 0;
    virtual bool wait_for_scanout()                                           = 0;

    uint16_t* back_buffer() const
    {
        return _back;
    }

private:
    WarpRows _warp;
    Occlusion _occlusion;
    render::SoftwareRasterizer _software;
    render::RenderStatus PrepareFrame(const render::DisplayList& list, const render::Rect& viewport) override
    {
        // A notice or cursor after the card must still be composited. Only
        // replace the whole replay when the card is the topmost command.
        _warp.fused = _warp.home && (_warp.rightShadow.Empty() || _warp.rightReady) && list.Count() &&
                      _warp.matches(list.Data()[list.Count() - 1]);
        if (_warp.fused) {
            const auto layer = list.Data()[list.Count() - 1].z_layer;
            for (size_t i = 0; i + 1 < list.Count(); ++i)
                if (list.Data()[i].z_layer > layer) _warp.fused = false;
        }
        if (!_warp.fused && !_warp.rightCard.Empty()) _warp.resolveRight();
        _occlusion.prepare(list);
        return _software.PrepareFrame(list, viewport);
    }

    void FinishSurface(const render::Surface& dst) override
    {
        if (_warp.fused) return;
        if (_frame_ok) _software.FinishSurface(dst);
    }

    // WaitSurfaceReady has no return value. Skip every raster write on timeout,
    // including subsequent tiles, and let Renderer retry a full frame after drain().
    void FillRectRaw(const render::Surface& dst, const render::Point& origin, const render::Rect& clip,
                     render::Color color, const render::IMaskSpanProvider* mask) override
    {
        if (_warp.fused) return;
        if (_frame_ok) _software.FillRectRaw(dst, origin, clip, color, mask);
    }

    void Draw(const render::Surface& dst, const render::Point& origin, const render::Rect& clip,
              const render::DrawCmd& cmd, const render::IMaskSpanProvider* mask) override
    {
        if (!_frame_ok) return;
        if (_warp.fused) return;
        _occlusion.draw(cmd, clip, [&](render::Rect part) {
            if (_warp.matches(cmd)) return _warp.draw(dst, origin, part);
            _software.Draw(dst, origin, part, cmd, mask);
        });
    }

    bool finish_flip()
    {
        if (!_flipping) {
            return true;
        }
        // A timeout does not cancel the pending DSI switch. Neither page can
        // be written until the controller acknowledges the new scanout.
        if (!wait_for_scanout()) {
            return false;
        }
        std::swap(_front, _back);
        _previous = _updated;
        _flipping = false;
        return true;
    }

    bool ready(int slot)
    {
        if (_pending[slot] && !wait(slot)) {
            return false;
        }
        _pending[slot] = false;
        return true;
    }

    uint16_t* _front = nullptr;
    uint16_t* _back  = nullptr;
    Damage _previous;
    Damage _updated;
    bool _flipping   = false;
    bool _continuous = false;
    std::array<uint16_t*, 2> _buffers{};
    std::array<bool, 2> _pending{};
    int _next         = 0;
    bool _accelerated = false;
    bool _frame_ok    = false;
};

}  // namespace tab5
