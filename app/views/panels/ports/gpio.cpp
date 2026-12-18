#include <views/panels/panel.h>
#include <views/panels/styles.h>
#include <widgets/scroll.h>
#include <audio/tones.h>

namespace tab5 {

namespace {

using namespace mcui::render;

constexpr Rect _panel_bounds[] = {gpioStyle.target, gpioStyle.secondary};
// Ext.Port1, then MBUS right and left columns, top to bottom.
constexpr std::array<uint8_t, 24> _gpio_pins = {49, 50, 0,  1,  54, 53, 18, 19, 5, 38, 7,  3,
                                                2,  47, 16, 17, 45, 52, 37, 6,  4, 48, 35, 51};

constexpr int _padding        = 24;
constexpr int _header         = 52;
constexpr int _gap            = 40;
constexpr int _bottom         = 12;
constexpr int _visible_rows[] = {5, 7};

constexpr int row_height(int group)
{
    return (_panel_bounds[group].height - _header - _bottom) / _visible_rows[group];
}

constexpr Rect list_area(int group)
{
    const auto box = _panel_bounds[group];
    return {box.x, int16_t(box.y + _header), box.width, int16_t(row_height(group) * _visible_rows[group])};
}

constexpr int height(int group)
{
    return row_height(group) * (group ? 9 : 6);
}

class GpioTestWindow final : public Panel {
public:
    GpioTestWindow(hal::HalBase& devices, Notices& notices, uint32_t now)
        : Panel(devices, notices, gpioStyle, now, nullptr)
    {
        for (int g = 0; g < 2; ++g) {
            _scroll[g].setRange(0, height(g) - list_area(g).height);
        }
    }

    ~GpioTestWindow() override
    {
        release();
    }

private:
    std::array<bool, _gpio_pins.size()> _pin_high{};
    bool _initialized = false;
    ListScroll _scroll[2];
    int _active_group = 0;
    bool _braking     = false;

    void onOpen(uint32_t, std::time_t) override
    {
        for (auto pin : _gpio_pins) {
            _devices.gpioReset(pin);
            _devices.gpioInitOutput(pin);
            _devices.gpioSetLevel(pin, false);
        }
        _initialized = true;
    }

    void release()
    {
        if (!_initialized) {
            return;
        }
        for (auto pin : _gpio_pins) {
            _devices.gpioReset(pin);
        }
        _initialized = false;
    }

    void onClose(uint32_t) override
    {
        release();
    }

    bool onUpdate(uint32_t now) override
    {
        bool changed = _scroll[0].update(now);
        changed |= _scroll[1].update(now);
        return changed;
    }

    Rect row(int i) const
    {
        const int group = i >= 6;
        const auto list = list_area(group);
        const int width = list.width - 2 * _padding;
        const int col   = group ? (width - _gap) / 2 : width;
        const int x     = list.x + _padding + (i >= 6 && i < 15 ? col + _gap : 0);
        const int y     = list.y + (group ? (i - 6) % 9 : i) * row_height(group) - _scroll[group].y();
        return {int16_t(x), int16_t(y), int16_t(col), int16_t(row_height(group))};
    }

    static Rect button(Rect r)
    {
        return {int16_t(r.Right() - 120), int16_t(r.y + r.height / 2 - 26), 120, 52};
    }

    void onPress(const hal::Input& event) override
    {
        _active_group = inside(_panel_bounds[1], event);
        _braking      = inside(list_area(_active_group), event) && _scroll[_active_group].press(event);
    }

    void onDrag(const hal::Input& event) override
    {
        _scroll[_active_group].drag(event);
    }

    void onRelease(const hal::Input& event) override
    {
        _scroll[_active_group].release(event);
    }

    void onClick(const hal::Input& event) override
    {
        const auto list = list_area(_active_group);
        if (_braking || !inside(list, _press_start) || !inside(list, event)) {
            return;
        }
        for (int i = _active_group ? 6 : 0; i < (_active_group ? 24 : 6); ++i) {
            auto hit = button(row(i));
            if (!inside(hit, event) || !inside(hit, _press_start)) {
                continue;
            }
            ensureStarted(event.timeMs);
            _pin_high[i] = !_pin_high[i];
            audio::play_tone_from_midi(_pin_high[i] ? 87 : 84);
            _devices.gpioSetLevel(_gpio_pins[i], _pin_high[i]);
            return;
        }
    }

    bool draw(Canvas& canvas) const override
    {
        bool ok = _popup.draw(
                      canvas, 205, [this](Canvas& body, Rect) { return draw_group(body, 1); }, true) &&
                  Panel::draw(canvas);
        // The scrollbars sit outside the rounded preview clip.
        if (_popup.state() == Popup::Open) {
            for (int g = 0; g < 2; ++g) {
                ok &= scrollbar(canvas, 212 + g, list_area(g), height(g), _scroll[g].y(), cardRadius - _bottom);
            }
        }
        return ok;
    }

    bool onDraw(Canvas& canvas) const override
    {
        return draw_group(canvas, 0);
    }

    bool draw_pin(Canvas& canvas, int i, Rect r) const
    {
        const int id    = 220 + i * 3;
        const bool high = _pin_high[i];
        const auto hit  = button(r);
        const bool held = !_braking && pressed(hit.Intersect(list_area(i >= 6)));
        const int y     = hit.y + hit.height / 2;
        const Rect face{hit.x, int16_t(y - 22), hit.width, 44};
        const uint32_t fill = high ? 0xff6066 : 0x363638;
        const uint32_t down = high ? 0xe84e56 : 0x4a4a4c;
        return label(canvas, id, r.x, y, "G" + std::to_string(_gpio_pins[i]), Montserrat24, 0xfafafa, Align::Left) &&
               canvas.RoundRect(id + 1, face, 12, Color::FromHex(held ? down : fill)) &&
               label(canvas, id + 2, face.x + face.width / 2, y, high ? "HIGH" : "LOW", Montserrat18,
                     high ? 0x30090e : 0xd8d8dc);
    }

    bool draw_group(Canvas& canvas, int g) const
    {
        const auto box  = _panel_bounds[g];
        const auto list = list_area(g);
        const int begin = g ? 6 : 0, end = g ? 24 : 6;
        const int high     = std::count(_pin_high.begin() + begin, _pin_high.begin() + end, true);
        const int16_t left = box.x + _padding, right = box.Right() - _padding;
        const int16_t middle = box.x + box.width / 2;
        const auto rule      = Color::FromHex(0x434343);
        bool ok =
            label(canvas, 210 + g, left, box.y + 27, g ? "MBUS" : "Ext.Port1", theme::body, 0xfafafa, Align::Left);
        ok &= label(canvas, 214 + g, right, box.y + 27, std::to_string(high) + " HIGH", Montserrat16,
                    high ? 0xff8086 : 0xb2b2b2, Align::Right);
        ok &= canvas.Line(216 + g, {left, list.y}, {right, list.y}, 1, rule);
        if (g) {
            ok &= canvas.Line(218, {middle, int16_t(list.y + 12)}, {middle, int16_t(list.Bottom() - 12)}, 1, rule);
        }
        if (!pushClip(canvas, list)) return false;
        for (int i = begin; i < end; ++i) {
            const auto r = row(i);
            if (r.Intersects(list)) ok &= draw_pin(canvas, i, r);
        }
        canvas.PopClip();
        return ok;
    }
};

}  // namespace

PanelPtr gpioPanel(hal::HalBase& devices, Notices& notices, uint32_t now)
{
    return std::make_unique<GpioTestWindow>(devices, notices, now);
}

}  // namespace tab5
