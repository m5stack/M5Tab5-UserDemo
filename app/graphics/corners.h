#pragma once

#include <mooncake_ui/render/canvas.h>
#include <array>

namespace tab5 {

inline constexpr int cardRadius = 36;

// Cover only the four corners of an image on a solid surface. The original
// RGB565 blit stays opaque, including when the source is a borrowed camera frame.
template <int Radius>
bool roundCorners(mcui::render::Canvas& canvas, uint32_t id, mcui::render::Rect box, mcui::render::Color surround)
{
    static constexpr auto corners = [] {
        std::array<std::array<uint8_t, Radius * Radius>, 4> masks{};
        // Four samples per axis, in eighth-pixel units.
        for (int y = 0; y < Radius; ++y) {
            for (int x = 0; x < Radius; ++x) {
                int outside = 0;
                for (int dy = 1; dy < 8; dy += 2) {
                    for (int dx = 1; dx < 8; dx += 2) {
                        const int u = x * 8 + dx, v = y * 8 + dy;
                        outside += u * u + v * v > 64 * Radius * Radius;
                    }
                }
                const int left = Radius - 1 - x, top = Radius - 1 - y;
                const uint8_t alpha           = (outside * 255 + 8) / 16;
                masks[0][top * Radius + left] = masks[1][top * Radius + x] = alpha;
                masks[2][y * Radius + left] = masks[3][y * Radius + x] = alpha;
            }
        }
        return masks;
    }();
    for (int i = 0; i < 4; ++i) {
        const int16_t x = i % 2 ? box.Right() - Radius : box.x;
        const int16_t y = i < 2 ? box.y : box.Bottom() - Radius;
        if (!canvas.AlphaMask(id + i, {x, y}, corners[i].data(), Radius, Radius, Radius, 8, surround)) return false;
    }
    return true;
}

}  // namespace tab5
