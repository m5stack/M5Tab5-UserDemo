#include <assets/fonts/clock_22.h>
#include <assets/images.h>
#include <audio/tones.h>
#include <views/panels/panel.h>
#include <views/panels/styles.h>
#include <algorithm>
#include <cstdio>

namespace tab5 {
namespace {

using namespace mcui::render;
constexpr auto box           = p4Style.target;
constexpr int divider        = box.x + 228;
constexpr int center         = (box.x + divider) / 2;
constexpr int left           = divider + 24;
constexpr int right          = box.Right() - 24;
constexpr auto rule          = Color::FromHex(0x48484a);
constexpr uint32_t white     = 0xfafafa;
constexpr uint32_t muted     = 0xbdbdbd;
constexpr uint32_t available = 0x65deb1;
constexpr int firmwareY      = box.y + 300;
constexpr Rect firmware{center - 88, firmwareY - 22, 176, 44};
constexpr char version[] = "Firmware " TAB5_FIRMWARE_VERSION;

std::string sizeText(uint32_t bytes)
{
    constexpr unsigned mib = 1024 * 1024;
    if (bytes < 1024) return std::to_string(bytes) + " B";
    if (bytes < mib) return std::to_string(bytes / 1024) + " KiB";
    if (bytes % mib == 0) return std::to_string(bytes / mib) + " MiB";
    char text[24];
    std::snprintf(text, sizeof(text), "%.1f MiB", double(bytes) / mib);
    return text;
}

std::string uptimeText(unsigned seconds)
{
    char time[24];
    std::snprintf(time, sizeof(time), "%02u:%02u:%02u", seconds / 3600 % 24, seconds / 60 % 60, seconds % 60);
    if (seconds >= 86400) return std::to_string(seconds / 86400) + "d " + time;
    return time;
}

std::string freePercent(uint32_t bytesFree, uint32_t total)
{
    const auto percent = (uint64_t(bytesFree) * 100 + total / 2) / total;
    if (percent == 0 && bytesFree) return "<1%";
    if (percent == 100 && bytesFree < total) return ">99%";
    return std::to_string(percent) + "%";
}

bool memory(Canvas& canvas, uint32_t id, int y, const char* name, uint32_t bytesFree, uint32_t total, int mhz = 0)
{
    bool ok = label(canvas, id, left, y, name, theme::body, white, Align::Left);
    ok &= label(canvas, id + 1, right, y, total ? sizeText(total) : "--", theme::body, white, Align::Right);
    const Rect track{left, int16_t(y + 21), right - left, 10};
    ok &= canvas.RoundRect(id + 2, track, 5, Color::FromHex(0x49494b));
    if (!total) return ok;
    if (mhz)
        ok &= label(canvas, id + 3, left + 94, y + 1, std::to_string(mhz) + " MHz", Montserrat16, muted, Align::Left);
    bytesFree = std::min(bytesFree, total);
    if (bytesFree) {
        auto fill  = track;
        fill.width = std::max<int>(1, uint64_t(bytesFree) * track.width / total);
        ok &= canvas.RoundRect(id + 4, fill, std::min(5, fill.width / 2), Color::FromHex(available));
    }
    ok &= label(canvas, id + 5, left, y + 51, sizeText(bytesFree) + " free", Montserrat18, available, Align::Left);
    ok &= label(canvas, id + 6, right, y + 51, freePercent(bytesFree, total), Montserrat18, available, Align::Right);
    return ok;
}

class ChipPanel final : public Panel {
public:
    ChipPanel(hal::HalBase& devices, Notices& notices, uint32_t now, PopupStyle style, OpenMagic openMagic)
        : Panel(devices, notices, style, now, nullptr), _open_magic(std::move(openMagic))
    {
    }

private:
    hal::HalBase::ChipInfo _chip;
    hal::HalBase::SystemStatus _status;
    int _temperature = 0;
    uint32_t _last   = 0;
    OpenMagic _open_magic;
    int _magic_count   = 0;
    uint32_t _last_tap = 0;

    void onPress(const hal::Input& event) override
    {
        if (!inside(firmware, event) || _popup.state() != Popup::Open) {
            _magic_count = 0;
            return;
        }
        audio::play_random_tone();
    }

    void onRelease(const hal::Input& event) override
    {
        if (event.kind == hal::Input::Cancel || !inside(firmware, event)) _magic_count = 0;
    }

    void onDrag(const hal::Input&) override
    {
        _magic_count = 0;
    }

    void onClick(const hal::Input& event) override
    {
        if (_popup.state() != Popup::Open || !inside(firmware, _press_start) || !inside(firmware, event)) return;
        if (event.timeMs - _last_tap > 900) _magic_count = 0;
        _last_tap = event.timeMs;
        if (++_magic_count != 10) return;
        _magic_count = 0;
        _open_magic();
    }

    bool update(uint32_t now, std::time_t wallTime) override
    {
        // Like RTC, populate the read-only preview before the opening animation captures it.
        if (_popup.state() == Popup::Opening) ensureStarted(now);
        return Panel::update(now, wallTime);
    }

    void onOpen(uint32_t now, std::time_t) override
    {
        _chip = _devices.getChipInfo();
        sample(now);
    }

    void sample(uint32_t now)
    {
        _status      = _devices.getSystemStatus();
        _temperature = _devices.getCpuTemp();
        _last        = now;
    }

    bool onUpdate(uint32_t now) override
    {
        if (now - _last < 1000) return false;
        sample(now);
        return true;
    }

    bool drawChip(Canvas& canvas) const
    {
        // Crop the mark inside the rounded corners of each board's launcher artwork.
        constexpr Rect mark = centered(0, 163 + TAB5_BOARD_TAB5X, 92, 92);
        bool ok             = canvas.RoundRect(210, {center - 54, box.y + 28, 108, 108}, 22,
                                               Color::FromHex(TAB5_BOARD_TAB5X ? 0xc83000 : 0xd03400));
        ok &= canvas.BlitSubSurface(211, assets::launcher_bg, mark, {center - 46, box.y + 36});
        ok &= label(canvas, 212, center, box.y + 172, "ESP32-P4", Montserrat28, white);
        std::string board = TAB5_BOARD_NAME;
        if (_chip.cores) {
            board += "  /  Rev " + std::to_string(_chip.revision / 100) + "." + std::to_string(_chip.revision % 100);
            const auto cpu = std::to_string(_chip.cores) + " cores  /  " + std::to_string(_chip.cpuMHz) + " MHz";
            ok &= label(canvas, 214, center, box.y + 266, cpu, Montserrat18, white);
        }
        ok &= label(canvas, 213, center, box.y + 205, board, Montserrat18, muted);
        const bool down = pressed(firmware) && _popup.state() == Popup::Open;
        if (down) ok &= canvas.RoundRect(217, firmware, 12, Color::FromHex(0x39393c));
        ok &= label(canvas, 215, center, firmwareY, version, Montserrat18, down ? white : muted);
        return ok;
    }

    bool onDraw(Canvas& canvas) const override
    {
        bool ok = drawChip(canvas);
        ok &= canvas.FillRect(216, {divider, box.y + 28, 1, box.height - 56}, rule);
        ok &= memory(canvas, 220, box.y + 38, "PSRAM", _status.psramFree, _chip.psramBytes, _chip.psramMHz);
        ok &= memory(canvas, 230, box.y + 128, "Internal heap", _status.internalFree, _status.internalTotal);

        ok &= canvas.FillRect(240, {left, box.y + 208, right - left, 1}, rule);
        auto field = [&](uint32_t id, int y, const char* name, const std::string& value,
                         const BitmapFont& font = theme::body) {
            ok &= label(canvas, id, left, box.y + y, name, Montserrat18, muted, Align::Left);
            ok &= label(canvas, id + 1, right, box.y + y, value, font, white, Align::Right);
        };
        field(251, 238, "Flash", _chip.flashBytes ? sizeText(_chip.flashBytes) : "--");
        field(253, 274, "CPU temp", _temperature ? std::to_string(_temperature) + " °C" : "--");
        field(255, 310, "Uptime", uptimeText(_status.uptimeSeconds), Clock22);
        return ok;
    }
};
}  // namespace

PanelPtr chipPanel(hal::HalBase& devices, Notices& notices, uint32_t now, PopupStyle style, OpenMagic openMagic)
{
    return std::make_unique<ChipPanel>(devices, notices, now, style, std::move(openMagic));
}
}  // namespace tab5
