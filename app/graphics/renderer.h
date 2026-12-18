#pragma once

#include <mooncake_ui/render/canvas.h>
#include <mooncake_ui/render/compositor.h>
#include <mooncake_ui/render/frame_arena.h>
#include <mooncake_ui/render/software_rasterizer.h>
#include <array>

namespace tab5 {

namespace render = mcui::render;

inline constexpr render::Rect screen{0, 0, 1280, 720};

#ifdef TAB5_DEVICE_DISPLAY
struct WarpRows;
#endif

class Display : public render::IDisplayBackend {
public:
    render::DisplayCaps Caps() const override
    {
        return {screen.width, screen.height};
    }

    // DMA-backed displays can guard writes until the previous transfer releases its surface.
    virtual render::IRasterizer& rasterizer(render::SoftwareRasterizer& fallback)
    {
        return fallback;
    }

    // A backend may consume the entire list directly, bypassing software composition.
    virtual bool presentDirect(const render::DisplayList&)
    {
        return false;
    }

#ifdef TAB5_DEVICE_DISPLAY
    // Only the device strip rasterizer understands deferred color spans.
    // Full-frame renderers and snapshot captures keep ordinary RGB565.
    virtual WarpRows* prepareFrame(bool /*continuous*/)
    {
        return nullptr;
    }
#endif

    // Presentation errors cannot be returned through IDisplayBackend::Present.
    virtual bool presented() const = 0;
};

// Allocate with the application, outside the UI task's stack. The backend owns the surfaces.
class Renderer {
public:
    Renderer(Display& display, render::Surface primary, render::Surface secondary = {})
        : _display(display),
          _current(_first_frame.commands.data(), _command_capacity, _first_frame.index.data(), _index_slots),
          // Keep disjoint GPIO damage local even when the two shadows exceed the default 65% cutoff.
          _compositor(display, display.rasterizer(_raster),
                      {
                          .mode                    = primary.height == screen.height ? render::RenderMode::kDirectBuffer
                                                                                     : render::RenderMode::kPartialStrip,
                          .primary_surface         = primary,
                          .secondary_surface       = secondary,
                          .prev_cmd_storage        = _second_frame.commands.data(),
                          .prev_cmd_capacity       = _command_capacity,
                          .clear_color             = render::Color::FromHex(0xffffff),
                          .dirty_config            = {.full_frame_threshold_percent = 100},
                          .prev_cmd_index_slots    = _second_frame.index.data(),
                          .prev_cmd_index_capacity = _index_slots,
                      })
    {
        invalidate();
    }

    void invalidate()
    {
        _compositor.InvalidateAll();
    }

    template <typename Draw>
    bool frame(Draw&& draw, [[maybe_unused]] bool continuous = false)
    {
        // An idle submit can leave the previous list in place. Follow the actual
        // command storage on swap so the previous frame's external strings stay live.
        auto& slot = _current.Data() == _first_frame.commands.data() ? _first_frame : _second_frame;
        slot.arena.Reset();
        _current.Clear();
        render::Canvas canvas(_current, screen, &slot.arena);
#ifdef TAB5_DEVICE_DISPLAY
        const auto previous = _activeRows;
        _activeRows         = _display.prepareFrame(continuous);
#endif
        const bool drawn = draw(canvas);
#ifdef TAB5_DEVICE_DISPLAY
        _activeRows = previous;
#endif
        if (!drawn || canvas.TruncatedTextCount() || canvas.IgnoredTransformCount()) {
            invalidate();
            _stats = {.status = render::RenderStatus::kScratchExhausted};
            return false;
        }
        if (_display.presentDirect(_current)) {
            // The compositor still remembers the last ordinary frame.
            invalidate();
            _stats = {.cmd_count        = uint32_t(_current.Count()),
                      .dirty_rect_count = 1,
                      .dirty_pixels     = screen.Area(),
                      .full_frame       = true};
            return _display.presented();
        }
        _stats = _compositor.RenderFrameSwap(_current);
        if (_stats.status == render::RenderStatus::kIdle) {
            return true;
        }
        if (_stats.status != render::RenderStatus::kOk || !_display.presented()) {
            invalidate();
            return false;
        }
        return true;
    }

#ifdef TAB5_DEVICE_DISPLAY
    static WarpRows* warpRows()
    {
        return _activeRows;
    }
#endif

    const render::FrameStats& stats() const
    {
        return _stats;
    }

private:
#ifdef TAB5_DEVICE_DISPLAY
    static inline thread_local WarpRows* _activeRows = nullptr;
#endif
    static constexpr size_t _command_capacity = 512;
    static constexpr size_t _index_slots      = render::DisplayList::RecommendedIndexCapacity(_command_capacity);

    struct Frame {
        std::array<render::DrawCmd, _command_capacity> commands;
        std::array<int32_t, _index_slots> index;
        std::array<std::byte, 16384> text;
        render::FrameArena arena{text.data(), text.size()};
    };

    Display& _display;
    Frame _first_frame;
    Frame _second_frame;
    render::DisplayList _current;
    render::SoftwareRasterizer _raster;
    render::Compositor _compositor;
    render::FrameStats _stats{};
};

}  // namespace tab5
