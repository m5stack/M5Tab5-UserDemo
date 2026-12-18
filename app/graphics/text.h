#pragma once

#include <mooncake_ui/render/canvas.h>
#include <string>

namespace tab5 {

enum class Align { Left, Center, Right };

// The y coordinate follows the vertical center of the original label box.
inline bool label(mcui::render::Canvas& canvas, uint32_t id, int x, int y, const std::string& text,
                  const mcui::render::BitmapFont& font, uint32_t rgb, Align align = Align::Center)
{
    if (text.empty()) {
        return true;
    }
    if (align != Align::Left) {
        const int width = font.MeasureText(text.data(), text.size()).width;
        x -= align == Align::Right ? width : width / 2;
    }
    return canvas.Text(id, {int16_t(x), int16_t(y - font.line_height / 2)}, text.c_str(), font,
                       mcui::render::Color::FromHex(rgb));
}

}  // namespace tab5
