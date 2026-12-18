#include "presenter.h"
#include <audio/tones.h>
#include <views/format.h>
#include <views/panels/styles.h>
#include <algorithm>
#include <cmath>
#include <utility>

namespace tab5 {

using enum HomeView::Control;

HomePresenter::HomePresenter(hal::HalBase& devices, bool reducedMotion)
    : _devices(devices), _reduced_motion(reducedMotion)
{
    _state.brightness.text = std::to_string(_devices.getDisplayBrightness());
    _state.volume.text     = std::to_string(_devices.getSpeakerVolume());
    _state.panelIc         = "LCD IC: " + _devices.getDisplayPanelIc();
    read_switches(0);
}

bool HomePresenter::input(const hal::Input& event)
{
    if (_magic) {
        if (!_magic->input(event)) _magic.reset();
        return true;
    }
    if (event.contact) return false;
    const auto hit = _view.hit({event.x, event.y});
    // Only the original tap area can dismiss through the moving content. In
    // particular, the MBUS buttons can overlap part of the GPIO launcher.
    constexpr int tap_slop = 24;
    const bool repeat =
        std::abs(event.x - _activation_point.x) <= tap_slop && std::abs(event.y - _activation_point.y) <= tap_slop;
    const auto wifi_hit = hit == Antenna          ? Popup::Hit::ExtraContent
                          : hit == Wifi && repeat ? Popup::Hit::Trigger
                                                  : Popup::Hit::Bounds;
    if (_notices.intercept(event) || _wifi.intercept(event, wifi_hit)) {
        _pressed_control = None;
        return true;
    }
    if (_panel && _panel->popup().active()) {
        _panel->input(event, repeat && hit == _panel_control);
        _pressed_control = None;
        return true;
    }
    if (_wifi.active() && hit != Antenna) {
        _pressed_control = None;
        return false;
    }
    switch (event.kind) {
        case hal::Input::Down:
            _pressed_control = hit;
            break;
        case hal::Input::Move:
            if (hit != _pressed_control) {
                _pressed_control = None;
            }
            break;
        case hal::Input::Up:
            if (std::exchange(_pressed_control, None) == hit && hit != None) {
                _activation_point = {event.x, event.y};
                activate(hit, event.timeMs);
                return true;
            }
            break;
        case hal::Input::Cancel:
            _pressed_control = None;
            break;
        default:
            break;
    }
    return false;
}

void HomePresenter::activate(Control control, uint32_t now)
{
    const auto motion = _panel && control == _panel_control ? _panel->popup().motion() : mcui::core::SpringState{};
    switch (control) {
        case Brighter:
        case Dimmer:
        case Louder:
        case Quieter:
            return adjust(control, now);
        case Charge:
        case QuickCharge:
        case External5V:
        case Usb5V:
        case Port1:
            return toggle(control, now);
        case Antenna:
        case Wifi:
            if (_panel) _backdrop.switchCard();
            _panel.reset();
            return toggle(control, now);
        case Rtc:
            _panel = rtcPanel(_devices, _notices, now);
            break;
        case Off:
            _panel = powerPanel(_devices, _notices, now, PowerAction::Off);
            break;
        case Touch:
            _panel = powerPanel(_devices, _notices, now, PowerAction::Touch);
            break;
        case Shake:
            _panel = powerPanel(_devices, _notices, now, PowerAction::Shake);
            break;
        case Alarm:
            _panel = powerPanel(_devices, _notices, now, PowerAction::Alarm);
            break;
        case Sd:
            _panel = sdPanel(_devices, _notices, now);
            break;
        case I2c:
            _panel = i2cPanel(_devices, _notices, now);
            break;
        case Gpio:
            _panel = gpioPanel(_devices, _notices, now);
            break;
        case Serial:
            _panel = serialPanel(_devices, _notices, now);
            break;
        case Headphone:
        case Mic:
            _panel = micPanel(_devices, _notices, now, control == Headphone);
            break;
        case Music:
            _panel = musicPanel(_devices, _notices, now);
            break;
        case Camera:
            _panel = cameraPanel(_devices, _notices, now);
            break;
        case Imu:
            _panel = imuPanel(_devices, _notices, now);
            break;
        case P4:
        case Psram:
        case Flash:
            _panel = chipPanel(_devices, _notices, now,
                               control == P4      ? p4Style
                               : control == Psram ? psramStyle
                                                  : flashStyle,
                               [this] { _magic = std::make_unique<MagicView>(_devices, _reduced_motion); });
            break;
        case None:
        case ControlCount:
            return;
    }
    if (_panel_control != control || _wifi.state() == Popup::Closing) {
        _backdrop.switchCard();
    }
    if (_wifi.state() == Popup::Closing) {
        _wifi = {};
    }
    _panel_control = control;
    if (motion.active) {
        _panel->resume(motion, now);
    }
}

void HomePresenter::Feedback::start(uint32_t now, bool up, int& offset)
{
    changed = now;
    offset = kick = up ? -8 : 8;
}

bool HomePresenter::Feedback::step(uint32_t now, int& offset) const
{
    if (!offset) {
        return false;
    }
    const auto elapsed = std::min<uint32_t>(200, now - changed);
    const int next     = kick * (200 - int(elapsed)) / 200;
    return std::exchange(offset, next) != next;
}

void HomePresenter::adjust(Control control, uint32_t now)
{
    const bool light = control == Brighter || control == Dimmer;
    const bool up    = control == Brighter || control == Louder;
    auto& label      = light ? _state.brightness : _state.volume;
    (light ? _brightness_feedback : _volume_feedback).start(now, up, label.offset);
    const int before = light ? _devices.getDisplayBrightness() : _devices.getSpeakerVolume();
    const int target = std::clamp(before + (up ? 20 : -20), light ? 20 : 0, 100);
    if (target == before) {
        if (up || light) {
            audio::play_tone_from_midi(up ? 96 : 76);
        }
    } else if (light) {
        audio::play_tone_from_midi(up ? 88 : 84);
        _devices.setDisplayBrightness(target);
    } else {
        // Leave the falling tone audible when going from 20 to mute.
        if (!up) {
            audio::play_tone_from_midi(84);
        }
        _devices.setSpeakerVolume(target);
        if (up) {
            audio::play_tone_from_midi(88);
        }
    }
    label.text = std::to_string(light ? _devices.getDisplayBrightness() : _devices.getSpeakerVolume());
}

void HomePresenter::Motion::target(int position, uint32_t now, int current)
{
    if (to == position) {
        return;
    }
    from  = current;
    to    = position;
    start = now;
}

bool HomePresenter::Motion::step(uint32_t now, int& value) const
{
    const float progress = std::min(1.f, float(now - start) / duration);
    const int next       = std::lround(from + (to - from) * progress);
    return std::exchange(value, next) != next;
}

bool HomePresenter::update(uint32_t now, std::time_t wallTime)
{
    if (_magic) return _magic->update(now);
    // Keep the backdrop's momentum when a different card takes over.
    const auto& popup = _panel ? _panel->popup() : _wifi;
    if (popup.state() != Popup::Closed) {
        popup.follow(_depth, now);
    }
    bool changed = _wifi.update(now);
    if (changed && _wifi.state() == Popup::Open && !_ap_requested) {
        _ap_requested = _devices.startWifiAp();
        if (!_ap_requested) _notices.show("Failed to start Wi-Fi AP", now);
    }
    if (_panel) {
        changed |= _panel->update(now, wallTime);
        if (_panel->popup().state() == Popup::Closed) {
            _panel.reset();
        }
    }
    changed |= _notices.update(now);
    if (_panel || _wifi.state() != Popup::Closed) {
        // A second tap during dismissal may already change a readout.
        // Keep the background and its shadow source on the same sample.
        if (!_frozen) {
            _state.clock.update(now, wallTime, true);
            _frozen = _state;
        }
        return changed;
    }
    changed |= _state.clock.update(now, wallTime, _reduced_motion || _frozen.has_value());
    if (_frozen) {
        _frozen.reset();
        _backdrop                = {};
        _depth                   = {};
        _last_sensor_update      = now - 100;
        _last_temperature_update = now - 1000;
        _last_switch_update      = now - 200;
    }
    changed |= _brightness_feedback.step(now, _state.brightness.offset);
    changed |= _volume_feedback.step(now, _state.volume.offset);
    changed |= _dot_x.step(now, _state.dotX);
    changed |= _dot_y.step(now, _state.dotY);
    changed |= _dot_size.step(now, _state.diameter);

    if (_first_update || now - _last_sensor_update >= 100) {
        _devices.updatePowerMonitorData();
        const auto& power = _devices.powerMonitorData;
        _state.voltage    = format_power(power.busVoltage, 'V');
        _state.current    = format_power(power.shuntCurrent, 'A');
        _state.charging   = power.shuntCurrent >= 0;
        _devices.updateImuData();
        const auto& imu = _devices.imuData;
        _state.axes     = {format_axis('X', imu.accelX), format_axis('Y', imu.accelY), format_axis('Z', imu.accelZ)};
        _dot_x.target(std::clamp(int(imu.accelX * 50), -50, 50), now, _state.dotX);
        _dot_y.target(std::clamp(int(imu.accelY * 50), -50, 50), now, _state.dotY);
        const auto motion = std::max({std::abs(imu.accelX), std::abs(imu.accelY), std::abs(imu.accelZ),
                                      std::abs(imu.gyroX), std::abs(imu.gyroY), std::abs(imu.gyroZ)});
        _dot_size.target(22 + int(36 * std::clamp(motion - 1.f, 0.f, 1.f)), now, _state.diameter);
        _last_sensor_update = now;
        changed             = true;
    }
    if (_first_update || now - _last_temperature_update >= 1000) {
        _state.temperature       = std::to_string(_devices.getCpuTemp());
        _last_temperature_update = now;
        changed                  = true;
    }
    if (_first_update || now - _last_switch_update >= 200) {
        if (!_first_update) {
            read_switches(now);
        }
        _last_switch_update = now;
        changed             = true;
    }
    _first_update = false;
    return changed;
}

bool HomePresenter::draw(mcui::render::Canvas& canvas) const
{
    if (_magic) return _magic->draw(canvas);
    const auto& popup    = _panel ? _panel->popup() : _wifi;
    const auto secondary = popup.secondaryDestination();
    const auto motion    = popup.motion();
    Backdrop::Focus focus{popup.bounds(),
                          secondary.Empty() ? secondary : popup.bounds(secondary),
                          cardRadius,
                          motion.value / 1000.f,
                          popup.opacity() == 255,
                          motion.velocity / 1000.f,
                          popup.state() == Popup::Closing,
                          popup.destination(),
                          secondary,
                          popup.warp(),
                          secondary.Empty() ? CardWarp{} : popup.warp(true)};
    const bool home = _frozen ? _backdrop.draw(canvas, _depth.value / 1000.f, focus,
                                               [&](auto& body, auto) { return _view.draw(body, *_frozen); })
                              : _view.draw(canvas, _state);
    return home && _view.drawWifi(canvas, _wifi, _state.externalAntenna) && (!_panel || _panel->draw(canvas)) &&
           _notices.draw(canvas);
}

}  // namespace tab5
