#pragma once

#include <mooncake_ui/render/canvas.h>
#include <array>
#include <span>

namespace tab5 {

// The original chart holds the last 512 samples. Emit one segment per
// horizontal pixel so both charts, overlays and cursor fit the display list.
class Waveform {
public:
    void append(std::span<const int16_t> data, size_t channel)
    {
        for (size_t i = 0; i + 3 < data.size(); i += 4) {
            _samples[_next] = data[i + channel];
            _next           = (_next + 1) % _samples.size();
        }
    }

    bool draw(mcui::render::Canvas& canvas, uint32_t id, int x, int y) const
    {
        using namespace mcui::render;
        bool ok = canvas.RoundRect(id, {int16_t(x - 121), int16_t(y - 60), 243, 120}, 12, Color::FromHex(0x383838));
        constexpr int columns = 222;
        auto point            = [&](int i) {
            auto sample = _samples[(_next + i * (_samples.size() - 1) / columns) % _samples.size()];
            return Point{int16_t(x - 111 + i), int16_t(y - 50 * int(sample) / 32768)};
        };
        auto previous = point(0);
        for (int i = 1; i <= columns; ++i) {
            auto current = point(i);
            ok &= canvas.Line(id + i, previous, current, 2, Color::FromHex(0x40ffa1));
            previous = current;
        }
        return ok;
    }

private:
    std::array<int16_t, 512> _samples{};
    size_t _next = 0;
};

inline bool draw_busy_ring(mcui::render::Canvas& canvas, uint32_t id, int x, int y, int radius, int width, uint32_t now,
                           uint32_t color)
{
    const int start = now % 1000 * 36 / 10;
    return canvas.Arc(id, {int16_t(x), int16_t(y)}, radius, width, start, start + 2000,
                      mcui::render::Color::FromHex(color));
}

}  // namespace tab5
