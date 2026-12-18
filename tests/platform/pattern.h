#pragma once
#include <graphics/renderer.h>
#include <graphics/theme.h>
#include <cstdio>

inline bool drawPattern(tab5::Renderer& renderer)
{
    using namespace mcui::render;
    bool narrow = false;
    auto draw   = [&](Canvas& c) {
        if (!c.Clear(1, tab5::theme::panel) ||
            !c.Text(2, {500, 340}, "TOP ^   RIGHT >", Montserrat36, tab5::theme::text))
            return false;
        for (int16_t y = 0; y < 720; y += 32) {
            char label[8];
            std::snprintf(label, sizeof(label), "%03d", y);
            if (!c.Text(10 + y, {70, y}, label, Montserrat16, tab5::theme::text) ||
                !c.FillRect(11 + y, {120, y, 320, 1}, tab5::theme::file))
                return false;
        }
        return c.FillRect(800, {0, 0, 56, 56}, Color::FromHex(0xff0000)) &&
               c.FillRect(801, {1224, 0, 56, 56}, Color::FromHex(0x00ff00)) &&
               c.FillRect(802, {0, 664, 56, 56}, Color::FromHex(0x0000ff)) &&
               c.FillRect(803, {1224, 664, 56, 56}, Color::FromHex(0xffffff)) &&
               (!narrow || c.FillRect(804, {1278, 717, 2, 3}, Color::FromHex(0x000000)));
    };
    if (!renderer.frame(draw) || !renderer.stats().full_frame) return false;
    narrow = true;
    return renderer.frame(draw) && !renderer.stats().full_frame;
}
