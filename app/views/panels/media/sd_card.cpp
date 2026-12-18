#include <views/panels/panel.h>
#include <views/panels/styles.h>
#include <widgets/scroll.h>
#include <assets/file_icons.h>

namespace tab5 {

namespace {

using namespace mcui::render;

constexpr Rect _list_area{333, 249, 535, 345};
constexpr int _row_height = 42;

class SdCardScanWindow final : public Panel {
public:
    SdCardScanWindow(hal::HalBase& devices, Notices& notices, uint32_t now)
        : Panel(devices, notices, sdCardStyle, now, "SD-Card File Scan")
    {
    }

private:
    enum { Scanning, Missing, Loaded } _state = Scanning;

    std::vector<hal::HalBase::FileEntry_t> _files;
    ListScroll _scroll;

    int height() const
    {
        return _files.size() * _row_height + 12;
    }

    bool onUpdate(uint32_t now) override
    {
        if (_state != Scanning) {
            return _scroll.update(now);
        }
        if (!_devices.mountSdCard()) {
            _state = Missing;
            return true;
        }
        _files = _devices.scanSdCard("/");
        _devices.unmountSdCard();
        _state    = Loaded;
        int max_x = 0;
        for (const auto& file : _files) {
            const int text_width = Montserrat24.MeasureText(file.name.data(), file.name.size()).width;
            max_x                = std::max(max_x, text_width - 454);
        }
        _scroll.setRange(max_x, height() - _list_area.height);
        return true;
    }

    void onPress(const hal::Input& event) override
    {
        if (inside(_list_area, event)) _scroll.press(event);
    }

    void onDrag(const hal::Input& event) override
    {
        _scroll.drag(event);
    }

    void onRelease(const hal::Input& event) override
    {
        _scroll.release(event);
    }

    bool onDraw(Canvas& canvas) const override
    {
        bool ok = canvas.RoundRect(210, _list_area, 20, Color::FromHex(0x393939));
        if (_state == Missing) {
            return ok && label(canvas, 211, 600, 349, "SD Card not mounted.", Montserrat24, 0xfd4444) &&
                   label(canvas, 212, 600, 409, "Please insert SD Card and reboot.", Montserrat24, 0xfd4444);
        }
        if (_files.empty()) {
            return ok && label(canvas, 211, 600, 379,
                               _state == Scanning ? "Scanning SD Card ..." : "No files found on SD Card.", Montserrat24,
                               0xfafafa);
        }
        if (!pushClip(canvas, {341, 255, 513, 333})) {
            return false;
        }
        // Only emit visible rows. A horizontal drag reveals the end of a long name.
        int id      = 220;
        const int x = _scroll.x(), y = _scroll.y();
        for (int i = std::max(0, y / _row_height); i < int(_files.size()); ++i) {
            const int top = 261 + i * _row_height - y;
            if (top >= _list_area.Bottom()) {
                break;
            }
            const auto& entry = _files[i];
            auto color        = entry.isDir ? theme::folder : theme::file;
            ok &= canvas.AlphaMask(id++, {int16_t(357 - x), int16_t(top + 2)},
                                   entry.isDir ? assets::folder_icon : assets::file_icon, color);
            ok &= canvas.Text(id++, {int16_t(393 - x), int16_t(top)}, entry.name.c_str(), Montserrat24, color);
        }
        canvas.PopClip();
        return ok && scrollbar(canvas, 250, _list_area, height(), y, 16);
    }
};

}  // namespace

PanelPtr sdPanel(hal::HalBase& devices, Notices& notices, uint32_t now)
{
    return std::make_unique<SdCardScanWindow>(devices, notices, now);
}

}  // namespace tab5
