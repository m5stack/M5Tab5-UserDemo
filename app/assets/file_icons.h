#pragma once

#include <mooncake_ui/render/canvas.h>
#include <array>

namespace assets {

// A 24 x 24 icon slot aligned with the file list's 24 px text.
inline constexpr auto folder_pixels = [] {
    std::array<uint8_t, 24 * 3> rows{};
    for (int y = 3; y < 21; ++y) {
        rows[3 * y]     = y == 3 || y == 20 ? 0x7f : 0xff;
        rows[3 * y + 1] = y < 6 ? uint8_t(0xff << (9 - y)) : 0xff;
        rows[3 * y + 2] = y < 6 ? 0 : (y == 6 || y == 20 ? 0xfe : 0xff);
    }
    return rows;
}();

inline constexpr auto file_pixels = [] {
    std::array<uint8_t, 24 * 3> rows{};
    for (int y = 0; y < 24; ++y) {
        rows[3 * y]     = y == 0 || y == 23 ? 0x7f : 0xff;
        rows[3 * y + 1] = y < 7 ? 0xe0 : 0xff;
        rows[3 * y + 2] = y < 7 ? 0 : (y == 23 ? 0x80 : 0xc0);
        if (y > 0 && y < 6) rows[3 * y + 1] |= uint8_t(0x0f << (5 - y)) & 0x0f;
        if (y == 5) rows[3 * y + 2] = 0x80;
    }
    return rows;
}();

inline constexpr mcui::render::AlphaMaskAsset folder_icon{folder_pixels.data(), 24, 24, 3, 1};
inline constexpr mcui::render::AlphaMaskAsset file_icon{file_pixels.data(), 24, 24, 3, 1};

}  // namespace assets
