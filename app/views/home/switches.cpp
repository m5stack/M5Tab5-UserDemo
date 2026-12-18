#include "presenter.h"
#include <audio/tones.h>

namespace tab5 {

using enum HomeView::Control;

void HomePresenter::read_switches(uint32_t now)
{
    _state.chargeEnabled = _devices.getChargeEnable();
    _state.quickCharge   = _devices.getChargeQcEnable();
    _state.ext5v         = _devices.getExt5vEnable();
    _state.usb5v         = _devices.getUsb5vEnable();
    const bool antenna   = _devices.getExtAntennaEnable();
    if (antenna != _state.externalAntenna) {
        _state.externalAntenna = antenna;
        _wifi.invalidatePreview();
    }
    _state.extPort1   = TAB5_BOARD_TAB5X && _devices.getExtPort1PowerEnable();
    _state.usbC       = _devices.usbCDetect();
    const auto detect = [&](bool& last, bool present, const char* name) {
        if (!_first_update && last != present) {
            _notices.show(std::string(name) + (present ? " connected" : " disconnected"), now);
            if (present) {
                audio::play_melody({84, 88});
            } else {
                audio::play_melody({88, 84});
            }
        }
        last = present;
    };
    detect(_state.usbA, _devices.usbADetect(), "USB-A");
    detect(_state.headphone, _devices.headPhoneDetect(), "Headphone");
}

void HomePresenter::toggle(Control control, uint32_t now)
{
    using Board = hal::HalBase;
    audio::play_random_tone();
    auto power = [&](const char* name, auto read, auto write) {
        (_devices.*write)(!(_devices.*read)());
        _notices.show(std::string(name) + ((_devices.*read)() ? " enabled" : " disabled"), now);
    };
    switch (control) {
        case Charge:
            power("Battery charging", &Board::getChargeEnable, &Board::setChargeEnable);
            break;
        case QuickCharge:
            power("QC charging", &Board::getChargeQcEnable, &Board::setChargeQcEnable);
            break;
        case External5V:
            power("EXT 5V", &Board::getExt5vEnable, &Board::setExt5vEnable);
            break;
        case Usb5V:
            power("USB-A 5V", &Board::getUsb5vEnable, &Board::setUsb5vEnable);
            break;
#if TAB5_BOARD_TAB5X
        case Port1:
            power("Ext.Port1 power", &Board::getExtPort1PowerEnable, &Board::setExtPort1PowerEnable);
            break;
#endif
        case Antenna:
            _devices.setExtAntennaEnable(!_devices.getExtAntennaEnable());
            _notices.show(
                _devices.getExtAntennaEnable() ? "Switched to external antenna" : "Switched to internal antenna", now);
            [[fallthrough]];
        case Wifi:
            _wifi.open(HomeView::wifiStyle, now);
            break;
        default:
            return;
    }
    read_switches(now);
}

}  // namespace tab5
