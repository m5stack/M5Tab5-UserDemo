#include "panel_test.h"

using hal::Input;

struct Board : PanelBoard {
    int ports = 0, releases = 0, scans = 0;
    int gains = 0, captures = 0, stops = 0;
    int pins = 0, toggles = 0, cameras = 0;
    int dimmed = 0;

    void initPortAI2c() override
    {
        ++ports;
    }
    void deinitPortAI2c() override
    {
        ++releases;
    }
    std::vector<uint8_t> i2cScan(bool) override
    {
        ++scans;
        return {};
    }
    void setMicrophoneGain(float) override
    {
        ++gains;
    }
    void audioRecord(std::vector<int16_t>&, uint16_t, float) override
    {
        ++captures;
    }
    void stopPlayMusicTest() override
    {
        ++stops;
    }
    void gpioInitOutput(uint8_t) override
    {
        ++pins;
    }
    void gpioSetLevel(uint8_t, bool high) override
    {
        toggles += high;
    }
    void startCameraCapture() override
    {
        ++cameras;
    }
    void setDisplayBrightness(uint8_t) override
    {
        ++dimmed;
    }
};

int main(int, char** argv)
{
    // A press that started on a placeholder must not reach a button when
    // the preview replaces it. A new press at that position goes through.
    using tab5::Popup;
    Popup popup;
    popup.open({{100, 100, 75, 75}, {0, 0, 400, 400}, tab5::Skeleton::Pins}, 0);
    popup.update(23);
    if (!popup.intercept({Input::Down, 23, 130, 130})) return 14;
    popup.update(120);
    if (!popup.intercept({Input::Up, 120, 130, 130}) || popup.state() != Popup::Opening ||
        popup.intercept({Input::Down, 121, 130, 130}))
        return 15;

    // The antenna is an independent control, even while the AP card is moving.
    Popup ap;
    ap.open(tab5::HomeView::wifiStyle, 0);
    ap.update(23);
    if (ap.intercept({Input::Down, 23, 257, 170}, Popup::Hit::ExtraContent)) return 16;

    Board b;
    Replay r(b, argv);
    constexpr int x = TAB5_BOARD_TAB5X ? 42 : 135, y = TAB5_BOARD_TAB5X ? 540 : 589;
    const auto home = r.pixels;
    r.tap(1062, 132);
    r.advance(39);
    const auto rtc = r.pixels;
    r.event(Input::Down, 1062, 132);
    r.advance(0);
    if (r.pixels != rtc) return 9;
    r.event(Input::Cancel, 1062, 132);
    r.advance(900);
    if (r.pixels == home || r.pixels == rtc) return 10;
    r.dismiss();

    r.tap(x, y);
    r.advance(60);
    r.tap(1239, 536);
    r.advance(30);
    r.tap(865, 639);
    r.advance(70);
    r.tap(1239, 536);
    r.tap(1238, 370);
    r.advance(40);
    // This point is outside the moving window but inside its eventual bounds.
    r.event(Input::Down, 495, 275);
    r.advance(350);
    r.event(Input::Up, 495, 275);
    r.advance(600);
    if (b.ports || b.releases || b.scans || b.gains || b.captures || b.stops || b.cameras || b.dimmed ||
        r.pixels != home)
        return 1;

    r.tap(x, y);
    r.advance(1000);
    r.tap(1239, 536);
    if (b.ports != 1 || b.releases != 1 || b.scans != 1 || b.dimmed) return 2;
    // A second tap adjusts brightness while the I2C window is still closing.
    // Compare above the brightness readout so its feedback cannot mask a missing card.
    auto visible = [&] { return !std::equal(home.begin(), home.begin() + 1280 * 480, r.pixels.begin()); };
    r.tap(1239, 536);
    if (b.dimmed != 1 || b.releases != 1 || !visible()) return 3;

    // The RS485 button is still displaced to the right at 155 ms.
    r.tap(1137, 365);
    r.advance(154);
    const auto moving = r.pixels;
    r.event(Input::Down, 1003, 505);
    r.advance(0);
    if (r.pixels != moving) return 8;
    r.advance(25);
    r.event(Input::Up, 1003, 505);
    r.event(Input::Up, 1003, 505);
    if (b.uartMonitorData.txQueue.size() != std::string("Hello M5Stack!\n").size()) return 4;
    r.tap(10, 10);
    r.advance(45);
    r.tap(1053, 245);
    r.advance(154);
    // MBUS and Ext.Port1 share a clock but have different origins on this frame.
    r.tap(1023, 177);
    if (b.pins != 24 || b.toggles != 1) return 5;
    r.advance(900);
    if (b.pins != 24 || b.toggles != 1) return 13;
    r.tap(10, 10);
    r.advance(50);
    r.tap(1053, 245);
    r.advance(1000);
    if (b.pins != 48 || b.toggles != 1) return 6;
    r.dismiss();

    r.tap(331, 173);
    r.advance(50);
    r.tap(1239, 536);
    r.advance(40);
    r.tap(1239, 536);
    if (b.dimmed != 2 || !visible()) return 7;
    r.advance(900);

    // Reopen before the reversal finishes. Only the final opening can initialize GPIO.
    const int before = progressions;
    r.tap(1053, 245);
    r.advance(149);
    r.tap(1053, 245);
    r.advance(40);
    if (b.pins != 48 || b.toggles != 1 || progressions != before + 1) return 11;
    r.tap(1053, 245);
    r.advance(1000);
    if (b.pins != 72 || b.toggles != 1 || progressions != before + 2) return 12;
}
