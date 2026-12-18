#pragma once

#include "clock.h"
#include <widgets/overlay.h>
#include <mooncake_ui/core/hit_test.h>
#include <array>
#include <string>

namespace tab5 {

struct HomeState {
    struct Readout {
        std::string text;
        int offset = 0;
    };

    Readout brightness;
    Readout volume;
    std::string panelIc;
    HomeClock clock;
    std::string temperature;
    std::string voltage;
    std::string current;
    std::array<std::string, 3> axes;

    int dotX     = 0;
    int dotY     = 0;
    int diameter = 22;

    bool charging        = false;
    bool chargeEnabled   = false;
    bool quickCharge     = false;
    bool ext5v           = false;
    bool usb5v           = false;
    bool externalAntenna = false;
    bool extPort1        = false;
    bool usbC            = false;
    bool usbA            = false;
    bool headphone       = false;
};

class HomeView {
public:
    enum Control : uint32_t {
        None,
        Brighter,
        Dimmer,
        Louder,
        Quieter,
        Charge,
        QuickCharge,
        External5V,
        Usb5V,
        Antenna,
        Port1,
        Wifi,
        Rtc,
        Off,
        Touch,
        Shake,
        Alarm,
        Sd,
        I2c,
        Gpio,
        Serial,
        Mic,
        Headphone,
        Music,
        Camera,
        P4,
        Psram,
        Flash,
        Imu,
        ControlCount
    };

    HomeView();
    HomeView(const HomeView&)            = delete;
    HomeView& operator=(const HomeView&) = delete;
    Control hit(mcui::render::Point point) const;
    bool draw(mcui::render::Canvas& canvas, const HomeState& state) const;
    bool drawWifi(mcui::render::Canvas& canvas, const Popup& wifi, bool externalAntenna) const;

    static constexpr PopupStyle wifiStyle{
        .source        = centered(-309, -187, 60, 60),
        .target        = centered(34, -70, 602, 332),
        .skeleton      = Skeleton::Fields,
        .fill          = 0x483333,
        .closeDot      = true,
        .retainPreview = true,
    };

private:
    std::array<mcui::core::HitEntry, ControlCount - 1> _buttons{};
    mcui::core::HitRegistry _hits{_buttons.data(), _buttons.size()};
};

}  // namespace tab5
