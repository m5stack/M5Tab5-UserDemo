#include "view.h"
#include <assets/fonts/readout_16.h>
#include <assets/fonts/readout_20.h>
#include <assets/images.h>
#include <graphics/text.h>
#include <graphics/theme.h>
#include <views/panels/styles.h>

namespace tab5 {

using namespace mcui::render;

HomeView::HomeView()
{
    // Button rectangles and label anchors are independent of the artwork extents.
    _hits.Register({Brighter, {1105, 494, 81, 85}});
    _hits.Register({Dimmer, {1199, 494, 81, 85}});
    _hits.Register({Louder, {1105, 632, 81, 85}});
    _hits.Register({Quieter, {1199, 632, 81, 85}});
    constexpr int newer = TAB5_BOARD_TAB5X;
    _hits.Register({Charge, centered(285, -73 + newer, 130, 75)});
    _hits.Register({QuickCharge, centered(285, -181 + 2 * newer, 130, 75)});
    _hits.Register({External5V, centered(-107, 64 + newer, 130, 75)});
    _hits.Register({Usb5V, centered(-202, -27 + 2 * newer, 130, 75)});
    _hits.Register({Antenna, centered(-383, -191 + newer, 130, 75)});
    _hits.Register({Wifi, wifiStyle.source});
#if TAB5_BOARD_TAB5X
    _hits.Register({Port1, centered(-495, 150, 100, 60)});
#endif
    _hits.Register({Rtc, centered(422, -228, 103, 95)});
    _hits.Register({Off, centered(562, -319, 146, 70)});
    _hits.Register({Touch, centered(562, -245, 146, 70)});
    _hits.Register({Shake, centered(562, -172, 146, 70)});
    _hits.Register({Alarm, centered(562, -98, 146, 70)});
    _hits.Register({Sd, centered(-46, 300, 100, 100)});
    _hits.Register({I2c, centered(newer ? -598 : -505, newer ? 180 : 229, 100, 100)});
    _hits.Register({Gpio, centered(413, -115, 100, 100)});
    _hits.Register({Serial, centered(497, 5, 100, 100)});
    _hits.Register({Mic, centered(-154, -311, 103, 95)});
    _hits.Register({Headphone, centered(-310, 301, 100, 100)});
    _hits.Register({Music, centered(225, 279, 100, 100)});
    _hits.Register({Camera, centered(598, 10, 83, 97)});
    // Include the P4 caption, and split the two small memory chips at their midpoint.
    _hits.Register({P4, centered(0, 175 + newer, 140, 148)});
    _hits.Register({Flash, centered(170, 160 + newer, 80, 47)});
    _hits.Register({Psram, centered(170, 207 + newer, 80, 47)});
    _hits.Register({Imu, imuStyle.source});
}

HomeView::Control HomeView::hit(Point point) const
{
    return static_cast<Control>(_hits.HitTest(point));
}

static bool draw_wifi(Canvas& canvas, Rect box, bool externalAntenna)
{
    const int x      = box.x + box.width / 2;
    const int y      = box.y + box.height / 2;
    const auto field = Color::FromHex(0x725151);
    bool ok          = label(canvas, 102, box.x + 33, y - 80, "Connect to:", Montserrat24, 0xffffff, Align::Left);
    ok &= label(canvas, 103, box.x + 33, y, "And open url:", Montserrat24, 0xffffff, Align::Left);
    ok &= canvas.RoundRect(104, {int16_t(x - 103), int16_t(y - 105), 379, 51}, 22, field);
    ok &= canvas.RoundRect(105, {int16_t(x - 64), int16_t(y - 25), 336, 51}, 22, field);
    ok &= canvas.RoundRect(106, {int16_t(x - 274), int16_t(y + 58), 547, 77}, 22, Color::FromHex(0x5a4141));
    ok &= label(canvas, 107, x + 87, y - 80, TAB5_BOARD_WIFI_AP_SSID, Montserrat24, 0xffffff);
    ok &= label(canvas, 108, x + 105, y, "http://192.168.4.1", Montserrat24, 0xffffff);
    if (externalAntenna) {
        ok &= label(canvas, 109, x, y + 83, "Using external antenna", theme::body, 0xffffff);
        ok &= label(canvas, 110, x, y + 109, "please make sure it's connected.", theme::body, 0xffffff);
    } else {
        ok &= label(canvas, 109, x, y + 96, "Using internal antenna.", theme::body, 0xffffff);
    }
    return ok;
}

bool HomeView::draw(Canvas& canvas, const HomeState& state) const
{
    constexpr bool newer = TAB5_BOARD_TAB5X;
    const int diameter   = state.diameter;
    const Rect dot{int16_t(1011 + state.dotX - diameter / 2), int16_t(558 + newer + state.dotY - diameter / 2),
                   int16_t(diameter), int16_t(diameter)};
    bool ok = canvas.BlitSurface(1, assets::launcher_bg, {});

    // Clock and display settings
    ok &= state.clock.draw(canvas);
    ok &= label(canvas, 4, 1235, 467 + state.brightness.offset, state.brightness.text, Montserrat36, 0xfefefe);
    ok &= label(canvas, 5, 1273, 434, state.panelIc, Montserrat16, 0x55866d, Align::Right);
    ok &= label(canvas, 6, 1246, 607 + state.volume.offset, state.volume.text, Montserrat24, 0xfefefe);

    // The printed V: and A: baselines are 31 px apart and 1 px lower on Tab5X.
    constexpr int voltageBaseline = 33 + newer;
    constexpr int voltageY        = voltageBaseline - Readout20.baseline + Readout20.line_height / 2;
    ok &= label(canvas, 7, 840, voltageY, state.voltage, Readout20, 0x333333, Align::Right);
    ok &= label(canvas, 8, 840, voltageY + 31, state.current, Readout20, 0x333333, Align::Right);
    ok &= label(canvas, 9, 615, 442, state.temperature, Montserrat18, 0x535353);

    // IMU
    ok &= label(canvas, 10, 1019, 513 + newer, state.axes[0], Readout16, 0x606060, Align::Left);
    ok &= label(canvas, 11, 951, 578 + newer, state.axes[1], Readout16, 0x606060, Align::Left);
    ok &= label(canvas, 12, 1019, 605 + newer, state.axes[2], Readout16, 0x606060, Align::Left);
    ok &= canvas.RoundRect(13, dot, diameter / 2, Color::FromHex(theme::imuPink));

    // Power and antenna switches
    if (state.charging) {
        ok &= canvas.BlitSurface(14, assets::chg_arrow_up, {916, 69 + newer});
        ok &= canvas.BlitSurface(15, assets::chg_arrow_down, {846, 86 + newer});
    }
    ok &= canvas.BlitSurface(16, state.chargeEnabled ? assets::sw_chg_on : assets::sw_chg_off, {888, 266 + newer});
    ok &= canvas.BlitSurface(17, state.quickCharge ? assets::sw_qc_on : assets::sw_qc_off, {888, 158 + 2 * newer});
    ok &= canvas.BlitSurface(18, state.ext5v ? assets::sw_on : assets::sw_off, {496, 403 + newer});
    ok &= canvas.BlitSurface(19, state.usb5v ? assets::sw_on : assets::sw_off, {401, 312 + 2 * newer});
    ok &= canvas.BlitSurface(20, state.externalAntenna ? assets::sw_rf_h : assets::sw_rf_l, {220, 148 + newer});
#if TAB5_BOARD_TAB5X
    ok &= canvas.BlitSurface(21, state.extPort1 ? assets::sw_s_on : assets::sw_s_off, {118, 495});
#endif

    // Connection indicators
    if (state.usbC) {
        ok &= canvas.BlitSurface(22, assets::arrow_state_on, {4, newer ? 325 : 347});
    }
    if (state.usbA) {
        ok &= canvas.BlitSurface(23, assets::arrow_state_on, {4, newer ? 173 : 172});
    }
    if (state.headphone) {
        ok &= canvas.BlitSurface(24, assets::arrow_state_on, {4, newer ? 449 : 498});
    }

    return ok;
}

bool HomeView::drawWifi(Canvas& canvas, const Popup& wifi, bool externalAntenna) const
{
    return wifi.draw(canvas, 100,
                     [externalAntenna](Canvas& body, Rect box) { return draw_wifi(body, box, externalAntenna); });
}

}  // namespace tab5
