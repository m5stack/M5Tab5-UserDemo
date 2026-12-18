#include "overlay.h"
#include "ball_box.h"
#include <graphics/theme.h>
#include <algorithm>

namespace tab5 {

using namespace mcui::render;

bool Popup::drawSkeleton(Canvas& canvas, uint32_t id, Rect box, bool secondary, int alpha) const
{
    // Work in the panel's final pixel coordinates. At the handoff the
    // colored surfaces stay in place and only their labels need to appear.
    const auto target = secondary ? _style.secondary : _style.target;
    uint32_t key      = id * skeletonCapacity;
    bool ok           = true;
    auto block        = [&](int x, int y, int w, int h, int radius, uint32_t rgb, int opacity = 255) {
        const int left   = std::max(contentInset, box.width * x / target.width);
        const int top    = std::max(contentInset, box.height * y / target.height);
        const int width  = std::min(box.width - contentInset, box.width * (x + w) / target.width) - left;
        const int height = std::min(box.height - contentInset, box.height * (y + h) / target.height) - top;
        if (width <= 0 || height <= 0) return;
        const Rect r{int16_t(box.x + left), int16_t(box.y + top), int16_t(width), int16_t(height)};
        const int curve = std::min({width / 2, height / 2, radius * box.height / target.height});
        ok &= canvas.RoundRect(key++, r, curve, Color::FromHex(rgb, opacity * alpha / 255));
    };
    auto hint     = [&](int x, int y, int w, int h = 10) { block(x, y - h / 2, w, h, h / 2, 0xffffff, 46); };
    auto waveform = [&](int x, int y) {
        block(x - 121, y - 60, 243, 120, 12, 0x383838);
        block(x - 111, y - 1, 223, 2, 1, 0x40ffa1);
    };
    auto button = [&](int x, int y, int r, int border, uint32_t color) {
        block(x - r, y - r, r * 2, r * 2, r, 0x383838);
        r -= border;
        block(x - r, y - r, r * 2, r * 2, r, color);
    };

    switch (_style.skeleton) {
        case Skeleton::Imu:
            block(20, 20, BallBox::width, BallBox::height, cardRadius - 20, BallBox::paper);
            break;
        case Skeleton::Chip:
            block(60, 28, 108, 108, 22, TAB5_BOARD_TAB5X ? 0xc83000 : 0xd03400);
            hint(46, 172, 136, 16);
            hint(36, 205, 156, 8);
            hint(30, 266, 168);
            hint(54, 300, 120, 8);
            block(228, 28, 1, 288, 0, 0x48484a);
            for (int y : {38, 128}) {
                hint(252, y, 148);
                hint(460, y, 76);
                block(252, y + 21, 284, 10, 5, 0x49494b);
                hint(252, y + 51, 92, 8);
                hint(500, y + 51, 36, 8);
            }
            block(252, 208, 284, 1, 0, 0x48484a);
            for (int y : {238, 274, 310}) {
                hint(252, y, 70, 8);
                hint(456, y, 80);
            }
            break;
        case Skeleton::Dialog:
            hint(50, 59, 458, 20);
            hint(50, 116, 415, 12);
            block(50, 185, 292, 68, 16, _style.accent);
            block(361, 185, 292, 68, 16, 0xfafafa);
            break;
        case Skeleton::Fields:
            hint(33, 86, 132);
            hint(33, 166, 164);
            block(198, 61, 379, 51, 22, 0x725151);
            block(237, 141, 336, 51, 22, 0x725151);
            block(27, 224, 547, 77, 22, 0x5a4141);
            block(562, 16, 20, 20, 10, 0xff5f57);
            break;
        case Skeleton::Calendar:
            hint(347, 26, 106);
            block(32, 60, 164, 52, 14, 0x363638);
            block(208, 60, 244, 52, 14, 0x363638);
            block(475, 60, 1, 388, 0, 0x424244);
            block(498, 216, 270, 52, 14, 0x363638);
            block(498, 392, 270, 56, 16, 0xff8658);
            for (int i = 0; i < 7; ++i) hint(46 + 60 * i, 137, 32, 8);
            for (int i = 0; i < 3; ++i) hint(522 + 90 * i, 86, 42, 8);
            // Baked once. Keep the columns visible without inventing a date.
            for (int row = 0; row < 5; ++row) {
                for (int i = 0; i < 7; ++i) hint(52 + 60 * i, 189 + 57 * row, 20);
                for (int i = 0; i < 3; ++i) hint(531 + 90 * i, 138 + 52 * row, 24);
            }
            break;
        case Skeleton::List:
            hint(198, 26, 170);
            block(16, 51, 535, 345, 20, 0x393939);
            break;
        case Skeleton::Grid:
            block(95, 20, 122, 52, 12, 0xd5ced5);
            block(295, 20, 122, 52, 12, 0xffce00);
            block(16, 79, 480, 258, 9, 0xffde7b);
            block(65, 122, 431, 215, 8, 0xf2f0f2);
            break;
        case Skeleton::Pins: {
            const int rows = secondary ? 7 : 5;
            const int step = (target.height - 52 - 12) / rows;
            hint(24, 27, secondary ? 66 : 96);
            hint(target.width - 82, 27, 58, 7);
            block(24, 52, target.width - 48, 1, 0, 0x434343);
            for (int i = 0; i < rows; ++i) {
                const int y = 52 + i * step + step / 2;
                hint(24, y, 42);
                if (secondary) hint(280, y, 42);
                if (secondary) block(120, y - 22, 120, 44, 12, 0x363638);
                block(target.width - 144, y - 22, 120, 44, 12, 0x363638);
            }
            break;
        }
        case Skeleton::Console:
            block(21, 18, 600, 333, 16, 0x383838);
            block(292, 367, 314, 48, 18, 0x616161);
            hint(47, 378, 112, 8);
            hint(47, 400, 134, 8);
            break;
        case Skeleton::Music:
            block(25, 25, 243, 154, 12, 0x5a5a5a);
            waveform(146, 85);
            button(341, 102, 54, 6, 0x31d584);
            break;
        case Skeleton::Audio:
            waveform(146, 85);
            button(335, 85, 36, 4, 0xd04848);
            break;
        case Skeleton::Stereo:
            waveform(146, 85);
            waveform(415, 85);
            button(602, 85, 36, 4, 0xd04848);
            break;
        case Skeleton::Preview:
            block(20, 20, target.width - 40, target.height - 40, cardRadius - 20, 0x131313);
            break;
    }
    return ok;
}

}  // namespace tab5
