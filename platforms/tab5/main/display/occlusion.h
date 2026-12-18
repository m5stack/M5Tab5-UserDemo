#pragma once

#include <graphics/renderer.h>

namespace tab5 {

// The GPIO windows move apart. Keep a separate cover for each opaque interior
// so the artwork and card fills behind both previews can be skipped.
class Occlusion {
public:
    void prepare(const render::DisplayList& list)
    {
        _count = 0;
        for (size_t i = list.Count(); i > 1 && _count < _covers.size();) {
            const auto& cmd = list.Data()[--i];
            if (cmd.alpha_mask || cmd.blend_mode > render::BlendMode::kSrc) continue;
            auto bounds = cmd.bounds;
            if (cmd.type == render::CmdType::kRoundRect) {
                const auto& shape = cmd.payload.round_rect;
                if (cmd.color.a != 255 || (shape.border_width && shape.border_color.a != 255)) continue;
                // Use the middle only. Keep the entire antialiased border.
                const int inset = std::max<int>(shape.radius, 1);
                if (bounds.height <= 2 * inset || bounds.width <= 2) continue;
                bounds = {int16_t(bounds.x + 1), int16_t(bounds.y + inset), int16_t(bounds.width - 2),
                          int16_t(bounds.height - 2 * inset)};
            } else if (cmd.type != render::CmdType::kBlitSurface || !cmd.opaque) {
                continue;
            }
            const auto area = bounds.Intersect(cmd.clip);
            if (area.Area() < 64 * 64) continue;
            size_t slot = _count++;
            while (slot && area.x < _covers[slot - 1].area.x) {
                _covers[slot] = _covers[slot - 1];
                --slot;
            }
            _covers[slot] = {&cmd, area};
        }
    }

    template <typename Draw>
    void draw(const render::DrawCmd& cmd, render::Rect clip, Draw paint) const
    {
        // Cut the home and rounded fill at the edges of an overlapping
        // preview, even when the cover starts in the middle of this strip.
        if (cmd.bounds.Contains(screen) || cmd.type == render::CmdType::kRoundRect) {
            int y = clip.y;
            while (y < clip.Bottom()) {
                int end = clip.Bottom();
                for (size_t i = 0; i < _count; ++i) {
                    const auto& area = _covers[i].area;
                    if (area.x >= clip.Right()) break;
                    if (area.Right() <= clip.x) continue;
                    if (area.y > y) end = std::min<int>(end, area.y);
                    if (area.Bottom() > y) end = std::min<int>(end, area.Bottom());
                }
                row(cmd, {clip.x, int16_t(y), clip.width, int16_t(end - y)}, paint);
                y = end;
            }
            return;
        }
        row(cmd, clip, paint);
    }

private:
    template <typename Draw>
    void row(const render::DrawCmd& cmd, render::Rect clip, Draw paint) const
    {
        int left = clip.x;
        for (size_t i = 0; i < _count; ++i) {
            const auto& [cover, area] = _covers[i];
            if (area.x >= clip.Right()) break;
            if (area.Right() <= left || area.y > clip.y || area.Bottom() < clip.Bottom() ||
                cover->z_layer != cmd.z_layer || cover <= &cmd)
                continue;
            if (area.x > left) paint({int16_t(left), clip.y, int16_t(area.x - left), clip.height});
            left = area.Right();
            if (left >= clip.Right()) return;
        }
        paint({int16_t(left), clip.y, int16_t(clip.Right() - left), clip.height});
    }

    struct Cover {
        const render::DrawCmd* command;
        render::Rect area;
    };
    // Two windows with a preview, a rounded fill and four shadow bands each.
    std::array<Cover, 12> _covers{};
    size_t _count = 0;
};
}  // namespace tab5
