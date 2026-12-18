#include <views/panels/panel.h>
#include <views/panels/styles.h>
#include <audio/tones.h>
#include <views/format.h>
#include <assets/images.h>
#include <graphics/corners.h>
#include <bitset>

namespace tab5 {

namespace {

using namespace mcui::render;

constexpr Rect _external_button{123, 190, 122, 52};
constexpr Rect _internal_button{323, 190, 122, 52};
constexpr Rect _power_button{41, 188, 62, 55};
// The RGB565 assets include padding. Round the artwork inside it, leaving the hit box intact.
constexpr Rect _table{44, 249, 480, 258};
constexpr Rect _power_face{44, 191, 56, 48};

class I2cScanWindow final : public Panel {
public:
    I2cScanWindow(hal::HalBase& devices, Notices& notices, uint32_t now)
        : Panel(devices, notices, i2cStyle, now, nullptr)
    {
    }

    ~I2cScanWindow() override
    {
        release();
    }

private:
    bool _port_initialized = false;
    bool _scan_internal    = true;
    bool _ext_5v_enabled   = false;
    bool _needs_scan       = true;
    uint32_t _last_scan    = 0;
    std::bitset<128> _detected_addresses;

    void release()
    {
        if (_port_initialized) {
            _devices.deinitPortAI2c();
        }
        _port_initialized = false;
    }

    void onClose(uint32_t) override
    {
        release();
    }

    void onOpen(uint32_t now, std::time_t) override
    {
        _devices.initPortAI2c();
        _port_initialized = true;
        onUpdate(now);
    }

    bool onUpdate(uint32_t now) override
    {
        bool powered = _devices.getExt5vEnable();
        if (!_scan_internal && powered != _ext_5v_enabled) {
            _needs_scan = true;
        }
        _ext_5v_enabled = powered;
        if (!_needs_scan && now - _last_scan < 300) {
            return false;
        }
        _last_scan  = now;
        _needs_scan = false;
        _detected_addresses.reset();
        if (_scan_internal || _ext_5v_enabled) {
            for (uint8_t address : _devices.i2cScan(_scan_internal)) {
                if (address < _detected_addresses.size()) {
                    _detected_addresses[address] = true;
                }
            }
        }
        return true;
    }

    void onClick(const hal::Input& event) override
    {
        auto hit = [&](Rect box) { return inside(box, _press_start) && inside(box, event); };
        if (hit(_internal_button) || hit(_external_button)) {
            _scan_internal = hit(_internal_button);
            audio::play_tone_from_midi(_scan_internal ? 87 : 84);
        } else if (!_scan_internal && hit(_power_button)) {
            _devices.setExt5vEnable(!_devices.getExt5vEnable());
            bool on = _devices.getExt5vEnable();
            audio::play_tone_from_midi(on ? 87 : 84);
            _notices.show(on ? "EXT 5V enabled" : "EXT 5V disabled", event.timeMs);
        } else {
            return;
        }
        _needs_scan = true;
        ensureStarted(event.timeMs);
    }

    bool onDraw(Canvas& canvas) const override
    {
        // The chart's rectangular padding would otherwise paint over the card corners.
        if (!pushClip(canvas, {_table.x, _power_button.y, _table.width, _table.Bottom() - _power_button.y}))
            return false;
        bool ok = canvas.BlitSurface(210, _scan_internal ? assets::internal_i2c_dev_chart : assets::porta_i2c_dev_chart,
                                     {34, 181});
        ok &= roundCorners<9>(canvas, 212, _table, Color::FromHex(i2cStyle.fill));
        if (!_scan_internal) {
            if (_ext_5v_enabled) {
                ok &= canvas.BlitSurface(211, assets::porta_i2c_ext5v_on, {_power_button.x, _power_button.y});
            }
            ok &= roundCorners<6>(canvas, 216, _power_face, Color::FromHex(i2cStyle.fill));
        }
        canvas.PopClip();
        for (int address = 0; address < 128; ++address) {
            if (_detected_addresses[address]) {
                ok &= label(canvas, 220 + address, 106 + 27 * (address % 16), 306 + 27 * (address / 16),
                            format_address(address), Montserrat16, 0x352b2a);
            }
        }
        return ok;
    }
};

}  // namespace

PanelPtr i2cPanel(hal::HalBase& devices, Notices& notices, uint32_t now)
{
    return std::make_unique<I2cScanWindow>(devices, notices, now);
}

}  // namespace tab5
