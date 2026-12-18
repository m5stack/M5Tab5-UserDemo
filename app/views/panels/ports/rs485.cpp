#include <views/panels/panel.h>
#include <views/panels/styles.h>
#include <widgets/scroll.h>
#include <audio/tones.h>

namespace tab5 {

namespace {

using namespace mcui::render;

constexpr Rect _log_area{400, 161, 600, 333};
constexpr Rect _send_button{671, 510, 314, 48};
constexpr int _line_height      = 23;
constexpr size_t _max_log_bytes = 4096;

class ComMonitorWindow final : public Panel {
public:
    ComMonitorWindow(hal::HalBase& devices, Notices& notices, uint32_t now)
        : Panel(devices, notices, serialStyle, now, nullptr)
    {
    }

private:
    std::string _text;
    std::vector<uint16_t> _lines{0};
    int _offset         = 0;
    int _initial_offset = 0;

    int height() const
    {
        return 20 + _line_height * _lines.size();
    }

    int bottom() const
    {
        return std::max(0, height() - _log_area.height);
    }

    void append(std::string_view data)
    {
        // Keep the newest bytes like the device queue. Treat CRLF as one line break.
        if (data.size() > _max_log_bytes) {
            data.remove_prefix(data.size() - _max_log_bytes);
        }
        for (unsigned char byte : data) {
            if (byte == '\r') {
                continue;
            }
            _text += byte == '\n' || (byte >= 32 && byte <= 126) ? char(byte) : '?';
        }
        if (_text.size() > _max_log_bytes) {
            _text.erase(0, _text.size() - _max_log_bytes);
        }
        _lines.resize(1);
        int width = 0;
        for (size_t i = 0; i < _text.size(); ++i) {
            if (_text[i] == '\n') {
                _lines.push_back(i + 1);
                width = 0;
                continue;
            }
            int glyph = Montserrat18.MeasureText(_text.data() + i, 1).width;
            if (width + glyph > 575) {
                _lines.push_back(i);
                width = 0;
            }
            width += glyph;
        }
        _offset = bottom();
    }

    bool onUpdate(uint32_t) override
    {
        auto bytes = _devices.uartMonitorRead();
        if (bytes.empty()) {
            return false;
        }
        append(bytes);
        return true;
    }

    void onPress(const hal::Input&) override
    {
        _initial_offset = _offset;
    }

    void onDrag(const hal::Input& event) override
    {
        if (inside(_log_area, _press_start)) {
            _offset = std::clamp(_initial_offset + _press_start.y - event.y, 0, bottom());
        }
    }

    void onClick(const hal::Input& event) override
    {
        if (!inside(_send_button, event) || !inside(_send_button, _press_start)) {
            return;
        }
        audio::play_next_tone_progression();
        append("<<< Hello M5Stack!\n");
        _devices.uartMonitorSend("Hello M5Stack!");
    }

    bool onDraw(Canvas& canvas) const override
    {
        bool ok = canvas.RoundRect(210, _log_area, 16, Color::FromHex(0x383838));
        ok &= canvas.RoundRect(211, _send_button, 18, Color::FromHex(0x616161));
        ok &= label(canvas, 212, 828, 534, "Send \"Hello M5Stack!\"", theme::body, 0xe7e7e7);
        ok &= label(canvas, 213, 426, 521, "Port: RS485", Montserrat18, 0xdedede, Align::Left);
        ok &= label(canvas, 214, 426, 543, "Baud: 115200", Montserrat18, 0xdedede, Align::Left);
        if (!pushClip(canvas, {410, 167, 578, 321})) {
            return false;
        }
        uint32_t id = 220;
        for (size_t i = _offset / _line_height; i < _lines.size(); ++i) {
            int y = 182 + int(i) * _line_height - _offset;
            if (y - 11 >= _log_area.Bottom()) {
                break;
            }
            size_t end = i + 1 < _lines.size() ? _lines[i + 1] : _text.size();
            if (end > _lines[i] && _text[end - 1] == '\n') {
                --end;
            }
            ok &= label(canvas, id++, 411, y, _text.substr(_lines[i], end - _lines[i]), Montserrat18, 0xfafafa,
                        Align::Left);
        }
        canvas.PopClip();
        return ok && scrollbar(canvas, 250, _log_area, height(), _offset, 12);
    }
};

}  // namespace

PanelPtr serialPanel(hal::HalBase& devices, Notices& notices, uint32_t now)
{
    return std::make_unique<ComMonitorWindow>(devices, notices, now);
}

}  // namespace tab5
