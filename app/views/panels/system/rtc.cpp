#include <views/panels/panel.h>
#include <views/panels/styles.h>
#include <views/format.h>
#include <widgets/scroll.h>
#include <algorithm>
#include <chrono>

namespace tab5 {

namespace {

using namespace mcui::render;
using namespace std::chrono;

constexpr Rect _headers[] = {{486, 265, 164, 52}, {662, 265, 244, 52}};
constexpr Rect _apply_button{952, 597, 270, 56};
constexpr Rect _wheels{952, 317, 270, 260};
constexpr int _step             = _wheels.height / 5;
constexpr int _middle           = _wheels.y + _wheels.height / 2;
constexpr uint32_t _accent      = 0xff8658;
constexpr uint32_t _ink         = 0x32180e;
constexpr auto _field           = Color::FromHex(0x363638);
constexpr const char* _months[] = {"January", "February", "March",     "April",   "May",      "June",
                                   "July",    "August",   "September", "October", "November", "December"};

struct Grid {
    Rect bounds;
    int columns;
    int rows;

    constexpr Rect cell(int i) const
    {
        const int16_t w = bounds.width / columns;
        const int16_t h = bounds.height / rows;
        return {int16_t(bounds.x + w * (i % columns)), int16_t(bounds.y + h * (i / columns)), w, h};
    }
};

constexpr Grid day_grid(int first, int count)
{
    return {{486, 365, 420, 288}, 7, (first + count + 6) / 7};
}

// Keep the last year's selection clear of the scrollbar.
constexpr Rect _picker{486, 329, 420, 320};
constexpr Grid _years{{_picker.x, _picker.y, _picker.width - 12, _picker.height}, 4, 5};
constexpr Grid _month_grid{_picker, 3, 4};
constexpr int _year_rows = 100 / _years.columns;

constexpr Rect roller(int i)
{
    constexpr int16_t width = _wheels.width / 3;
    return {int16_t(_wheels.x + width * i), _wheels.y, width, _wheels.height};
}

int wrap(int column, int value)
{
    const int count = column == 0 ? 24 : 60;
    return (value % count + count) % count;
}

int nearest_row(int delta, int height)
{
    return (delta + (delta < 0 ? -height : height) / 2) / height;
}

std::string padded(int value)
{
    return (value < 10 ? "0" : "") + std::to_string(value);
}

class RtcSettingWindow final : public Panel {
public:
    RtcSettingWindow(hal::HalBase& devices, Notices& notices, uint32_t now)
        : Panel(devices, notices, rtcStyle, now, "RTC Setting")
    {
    }

private:
    enum class Page { Days, Years, Months };

    // The RX8130 stores a two-digit year relative to 2000.
    bool _initialized     = false;
    int _year             = 2000;
    int _month            = 1;
    int _day              = 1;
    int _time_values[3]   = {};
    Page _page            = Page::Days;
    int _year_row         = 0;
    int _wheel_shift      = 0;
    int _drag_start_value = 0;

    year_month selected_month() const
    {
        return year{_year} / unsigned(_month);
    }

    int days_in_month() const
    {
        return unsigned((selected_month() / last).day());
    }

    int first_column() const
    {
        return weekday{sys_days{selected_month() / 1}}.c_encoding();
    }

    int first_year() const
    {
        return 2000 + _year_row * _years.columns;
    }

    void scroll_years(int row)
    {
        _year_row = std::clamp(row, 0, _year_rows - _years.rows);
    }

    bool update(uint32_t now, std::time_t wallTime) override
    {
        if (!_initialized) {
            set_time(wallTime);
            _initialized = true;
        }
        return Panel::update(now, wallTime);
    }

    void set_time(std::time_t wallTime)
    {
        if (auto* local_time = std::localtime(&wallTime)) {
            _year           = std::clamp(local_time->tm_year + 1900, 2000, 2099);
            _month          = local_time->tm_mon + 1;
            _day            = std::min(local_time->tm_mday, days_in_month());
            _time_values[0] = local_time->tm_hour;
            _time_values[1] = local_time->tm_min;
            _time_values[2] = std::min(local_time->tm_sec, 59);
        }
    }

    void onPress(const hal::Input& event) override
    {
        _drag_start_value = _year_row;
        for (int i = 0; i < 3; ++i) {
            if (inside(roller(i), event)) _drag_start_value = _time_values[i];
        }
    }

    void onDrag(const hal::Input& event) override
    {
        const int delta = _press_start.y - event.y;
        if (_page == Page::Years && inside(_picker, _press_start)) {
            scroll_years(_drag_start_value + nearest_row(delta, _years.cell(0).height));
            return;
        }
        for (int i = 0; i < 3; ++i) {
            if (inside(roller(i), _press_start)) {
                const int steps = nearest_row(delta, _step);
                _time_values[i] = wrap(i, _drag_start_value + steps);
                _wheel_shift    = steps * _step - delta;
                return;
            }
        }
    }

    void onClick(const hal::Input& event) override
    {
        auto tapped = [&](Rect box) { return inside(box, _press_start) && inside(box, event); };
        if (tapped(_headers[0])) {
            _page = _page == Page::Years ? Page::Days : Page::Years;
            scroll_years((_year - 2000) / _years.columns - _years.rows / 2);
            return;
        }
        if (tapped(_headers[1])) {
            _page = _page == Page::Months ? Page::Days : Page::Months;
            return;
        }
        for (int i = 0; i < 3; ++i) {
            if (tapped(roller(i))) {
                const int row   = (event.y - _wheels.y) / _step - 2;
                _time_values[i] = wrap(i, _time_values[i] + row);
                return;
            }
        }
        if (_page != Page::Days) {
            const bool years = _page == Page::Years;
            const auto& grid = years ? _years : _month_grid;
            for (int i = 0; i < grid.columns * grid.rows; ++i) {
                if (!tapped(grid.cell(i))) continue;
                if (years) {
                    _year = first_year() + i;
                } else {
                    _month = i + 1;
                }
                _day = std::min(_day, days_in_month());
                break;
            }
            _page = Page::Days;
            return;
        }
        const int first = first_column(), count = days_in_month();
        const auto grid = day_grid(first, count);
        for (int i = 0; i < count; ++i) {
            if (tapped(grid.cell(first + i))) {
                _day = i + 1;
                return;
            }
        }
        if (!tapped(_apply_button)) return;
        const auto date = sys_days{selected_month() / unsigned(_day)};
        std::tm local_time{};
        local_time.tm_year  = _year - 1900;
        local_time.tm_mon   = _month - 1;
        local_time.tm_mday  = _day;
        local_time.tm_wday  = weekday{date}.c_encoding();
        local_time.tm_yday  = (date - sys_days{year{_year} / 1 / 1}).count();
        local_time.tm_hour  = _time_values[0];
        local_time.tm_min   = _time_values[1];
        local_time.tm_sec   = _time_values[2];
        local_time.tm_isdst = -1;
        _devices.setRtcTime(local_time);
        _notices.show("Set RTC time to " + format_date(local_time) + " " + format_time(local_time), event.timeMs);
    }

    bool drawHeaders(Canvas& canvas) const
    {
        bool ok = true;
        for (int i = 0; i < 2; ++i) {
            const auto box       = _headers[i];
            const int id         = 210 + 4 * i;
            const bool active    = _page == (i == 0 ? Page::Years : Page::Months);
            const uint32_t color = active ? _accent : 0xfafafa;
            const int16_t x = box.Right() - 26, y = box.y + box.height / 2;
            const int dy = active ? -4 : 4;
            ok &= canvas.RoundRect(id, box, 14, pressed(box) ? Color::FromHex(0x4a4a4c) : _field);
            ok &= label(canvas, id + 1, box.x + 20, y, i == 0 ? std::to_string(_year) : _months[_month - 1],
                        theme::body, color, Align::Left);
            ok &=
                canvas.Line(id + 2, {int16_t(x - 8), int16_t(y - dy)}, {x, int16_t(y + dy)}, 3, Color::FromHex(color));
            ok &=
                canvas.Line(id + 3, {x, int16_t(y + dy)}, {int16_t(x + 8), int16_t(y - dy)}, 3, Color::FromHex(color));
        }
        return ok;
    }

    bool drawChoice(Canvas& canvas, int id, Rect box, const std::string& value, bool selected) const
    {
        const int x = box.x + box.width / 2, y = box.y + box.height / 2;
        if (selected || pressed(box)) {
            const int16_t width = _page == Page::Days ? 44 : 90;
            const Rect mark{int16_t(x - width / 2), int16_t(y - 22), width, 44};
            if (!canvas.RoundRect(id, mark, _page == Page::Days ? 22 : 12,
                                  selected ? Color::FromHex(_accent) : _field)) {
                return false;
            }
        }
        return label(canvas, id + 1, x, y, value, theme::body, selected ? _ink : 0xfafafa);
    }

    bool drawCalendar(Canvas& canvas) const
    {
        bool ok = true;
        if (_page == Page::Days) {
            constexpr const char* names[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
            const int first = first_column(), count = days_in_month();
            const auto grid = day_grid(first, count);
            for (int i = 0; i < 7; ++i) {
                const auto cell = grid.cell(i);
                ok &= label(canvas, 220 + i, cell.x + cell.width / 2, 342, names[i], Montserrat18, 0xb5b5be);
            }
            for (int i = 0; i < count; ++i) {
                ok &= drawChoice(canvas, 230 + 2 * i, grid.cell(first + i), std::to_string(i + 1), i + 1 == _day);
            }
        } else if (_page == Page::Years) {
            for (int i = 0; i < _years.columns * _years.rows; ++i) {
                const int value = first_year() + i;
                ok &= drawChoice(canvas, 230 + 2 * i, _years.cell(i), std::to_string(value), value == _year);
            }
            const int height = _years.cell(0).height;
            ok &= scrollbar(canvas, 220, _picker, _year_rows * height, _year_row * height);
        } else {
            for (int i = 0; i < 12; ++i) {
                ok &= drawChoice(canvas, 230 + 2 * i, _month_grid.cell(i), std::string(_months[i], 3), i + 1 == _month);
            }
        }
        return ok;
    }

    bool drawTime(Canvas& canvas) const
    {
        constexpr const char* units[] = {"Hour", "Min", "Sec"};
        constexpr Rect band{_wheels.x, _middle - _step / 2, _wheels.width, _step};
        bool ok = canvas.RoundRect(300, band, 14, _field);
        for (int i = 0; i < 3; ++i) {
            const auto box = roller(i);
            const int x = box.x + box.width / 2, id = 310 + 10 * i;
            ok &= label(canvas, id, x, 291, units[i], Montserrat18, 0xb5b5be);
            if (i != 2) ok &= label(canvas, id + 1, box.Right(), _middle - 2, ":", Montserrat24, _accent);
            const int shift = _popup.state() == Popup::Open && dragging(box) ? _wheel_shift : 0;
            for (int row = -2; row <= 2; ++row) {
                const int offset   = row * _step + shift;
                const int distance = std::abs(offset);
                // Fade out the outer number before any part of its glyphs leaves the wheel.
                const int limit = (box.height - Montserrat24.line_height) / 2;
                if (distance >= limit) continue;
                uint32_t color = row == 0 ? _accent : std::abs(row) == 1 ? 0xc0c0c6 : 0x92929a;
                if (distance > 2 * _step) {
                    const int shade = (limit - distance) * (0x92 - 0x23) / (limit - 2 * _step);
                    color           = 0x232323 + shade * 0x010101;
                }
                ok &= label(canvas, id + 5 + row, x, _middle + offset, padded(wrap(i, _time_values[i] + row)),
                            Montserrat24, color);
            }
        }
        return ok;
    }

    bool onDraw(Canvas& canvas) const override
    {
        const bool ready = _page == Page::Days;
        const auto fill  = Color::FromHex(pressed(_apply_button) ? 0xe77046 : _accent);
        return drawHeaders(canvas) && drawCalendar(canvas) &&
               canvas.Line(299, {929, 265}, {929, 653}, 1, Color::FromHex(0x424244)) && drawTime(canvas) &&
               canvas.RoundRect(340, _apply_button, 16, ready ? fill : _field) &&
               label(canvas, 341, _apply_button.x + _apply_button.width / 2, _apply_button.y + _apply_button.height / 2,
                     "Apply", Montserrat24, ready ? _ink : 0xb5b5be);
    }
};

}  // namespace

PanelPtr rtcPanel(hal::HalBase& devices, Notices& notices, uint32_t now)
{
    return std::make_unique<RtcSettingWindow>(devices, notices, now);
}

}  // namespace tab5
