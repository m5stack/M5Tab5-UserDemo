#pragma once

#include <mooncake_ui/render/canvas.h>
#include <algorithm>
#include <vector>

namespace tab5 {

// A stack of horizontal spans for a vertical launch, or columns for a sideways one.
struct CardWarp {
    using Rect = mcui::render::Rect;
    struct Span {
        float start, size;
    };

    bool horizontal = false;
    bool reverse    = false;
    Span axis{}, nearEdge{}, farEdge{};

    explicit operator bool() const
    {
        return axis.size > 0;
    }

    struct Travel {
        bool horizontal;
        float distance;
    };
    static Travel travel(Rect source, Rect target);

    Span span(float t) const
    {
        // The cross section opens slowly near the trigger, then fans out.
        if (reverse) t = 1.f - t;
        const float blend = t * t * (2.f - t);
        return {nearEdge.start + (farEdge.start - nearEdge.start) * blend,
                nearEdge.size + (farEdge.size - nearEdge.size) * blend};
    }

    Rect slice(int position) const
    {
        const float t   = (position + .5f - axis.start) / axis.size;
        const auto edge = span(std::clamp(t, 0.f, 1.f));
        const Span u    = horizontal ? axis : edge;
        const Span v    = horizontal ? edge : axis;
        return {int16_t(u.start + .5f), int16_t(v.start + .5f), int16_t(u.size + .5f), int16_t(v.size + .5f)};
    }

#ifdef TAB5_DEVICE_DISPLAY
    static constexpr bool enabled = true;
    // Anchor the shadow to the destination once the bend is below one pixel.
    static constexpr float settle = .99f;

    bool straight() const
    {
        return nearEdge.start == farEdge.start && nearEdge.size == farEdge.size;
    }

    // Scratch belongs to the native backdrop for this frame only.
    struct Layer {
        uint16_t* pixels = nullptr;
        uint32_t version = 0;
    };
    Layer* output = nullptr;
#else
    static inline bool enabled    = true;
    static constexpr float settle = 1.f;

    struct Layer {
        std::vector<uint32_t> source, frame;
        uint32_t version = 0;
        bool skeleton    = false;
        uint32_t fill = 0, border = 0;
        int inset = 0;
    };

    bool draw(mcui::render::Canvas& canvas, uint32_t id, Layer& layer, Rect target, uint8_t opacity) const;
#endif

    Rect extent() const;
    mcui::render::Point contentPoint(int x, int y, Rect target) const;
    bool contains(int x, int y) const;
};

}  // namespace tab5
