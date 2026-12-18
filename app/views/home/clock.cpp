#include "clock.h"
#include <assets/fonts/clock_22.h>
#include <graphics/text.h>
#include <graphics/theme.h>
#include <views/format.h>
#include <mooncake_ui/kit/builder.h>
#include <algorithm>
#include <cmath>

namespace tab5 {

bool HomeClock::update(uint32_t now, std::time_t wallTime, bool snap)
{
    using namespace mcui::kit;
    const bool tick = !_flow.initialized || wallTime != _second;
    if (!tick && !_flow.active) return false;

    int value = int(_flow.last_value);
    if (tick) {
        const auto* local = std::localtime(&wallTime);
        if (!local) return false;
        _date     = format_date(*local);
        _previous = value;
        value     = local->tm_hour * 10000 + local->tm_min * 100 + local->tm_sec;
        // Do not replay missed seconds after boot, a frozen card, or an RTC adjustment.
        snap |= !_flow.initialized || std::difftime(wallTime, _second) != 1 || _flow.active;
        _second = wallTime;
    }
    if (snap) {
        _flow.SnapTo(value, 0, 6);
        return true;
    }

    // Advance NumberFlow only here. A redraw or backdrop capture must replay the same pose.
    const uint32_t dt = tick ? 0 : now - _last_step;
    if (!tick && dt < 15) return false;
    _last_step = now;
    PageBuilder page({.dt_ms = dt});
    page.NumberFlow({.id                 = 2,
                     .value              = double(value),
                     .min_integer_digits = 6,
                     .direction          = NumberFlowDirection::kUp,
                     .stagger_ms         = 20,
                     .spring             = {.stiffness = 470, .damping = 32, .rest_epsilon = .005f},
                     .state              = &_flow,
                     .motion             = MotionMode::kEnabled});
    return true;
}

bool HomeClock::draw(mcui::render::Canvas& canvas) const
{
    using namespace mcui::render;
    if (!_flow.initialized) return true;
    constexpr uint32_t orange = 0xc64d21;
    constexpr auto advance    = [](uint32_t ch) {
        return std::ranges::find(Clock22Glyphs, ch, &Glyph::codepoint)->x_advance;
    };
    constexpr int width = advance('0'), colon = advance(':');
    constexpr int height = Clock22.line_height, top = 111 - height / 2;
    constexpr int left = 975 - 3 * width - colon;
    bool ok            = label(canvas, 3, 975, 137, _date, Montserrat18, orange);
    if (!canvas.PushClip({left, top, 6 * width + 2 * colon, height})) return false;
    ok &= canvas.Text(2, {left + 2 * width, top}, ":", Clock22, Color::FromHex(orange));
    ok &= canvas.Text(25, {left + 4 * width + colon, top}, ":", Clock22, Color::FromHex(orange));
    int before = _previous, after = int(_flow.last_value);
    // NumberFlow stores the least significant digit first. Keep separators fixed
    // and map each carry to one step, so 59 -> 00 never scrolls through 60..99.
    for (int i = 0; i < 6; ++i) {
        const int col    = 5 - i;
        const int16_t x  = left + col * width + col / 2 * colon;
        const auto& slot = _flow.int_slots[i];
        const int from = before % 10, to = after % 10;
        before /= 10;
        after /= 10;
        const int travel     = (to - from + 10) % 10;
        const float progress = slot.IsActive() && travel ? (slot.roll.value - from) / travel : 1.f;
        const int offset     = std::lround(height * progress);
        const auto digit     = [&](int id, int n, int y) {
            const char text[] = {char('0' + n), 0};
            // Match NumberFlow's crossfade at the clipped ends of a roll.
            const auto alpha = 255 - 166 * std::abs(y - top) / height;
            return canvas.Text(id, {x, int16_t(y)}, text, Clock22, Color::FromHex(orange, alpha));
        };
        if (offset < height) ok &= digit(26 + 2 * i, from, top - offset);
        if (offset > 0) ok &= digit(27 + 2 * i, to, top + height - offset);
    }
    canvas.PopClip();
    return ok;
}

}  // namespace tab5
