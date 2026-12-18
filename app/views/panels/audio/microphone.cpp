#include <views/panels/panel.h>
#include <views/panels/styles.h>
#include "waveform.h"

namespace tab5 {

namespace {

using namespace mcui::render;
using Board = hal::HalBase;

class MicTestWindow final : public Panel {
public:
    MicTestWindow(Board& devices, Notices& notices, uint32_t now, bool headphone)
        : Panel(devices, notices, headphone ? headphoneStyle : dualMicStyle, now, nullptr),
          _use_headphone(headphone),
          _record_button(headphone ? centered(-155, 111, 72, 72) : centered(52, -217, 72, 72))
    {
    }

private:
    bool _use_headphone;
    bool _headphone_connected = false;
    Rect _record_button;
    uint32_t _now = 0;
    Waveform _primary_waveform, _right_waveform;
    std::vector<int16_t> _samples;
    Board::MicTestState_t _state = Board::MIC_TEST_IDLE;

    Board::MicTestState_t state() const
    {
        return _use_headphone ? _devices.getHeadphoneMicRecordTestState() : _devices.getDualMicRecordTestState();
    }

    void onOpen(uint32_t now, std::time_t) override
    {
        onUpdate(now);
    }

    bool onUpdate(uint32_t now) override
    {
        _state = state();
        _now   = now;
        if (_use_headphone) {
            _headphone_connected = _devices.headPhoneDetect();
        }
        _devices.audioRecord(_samples, 4);
        _primary_waveform.append(_samples, _use_headphone ? 3 : 0);
        if (!_use_headphone) {
            _right_waveform.append(_samples, 2);
        }
        return true;
    }

    void onClick(const hal::Input& event) override
    {
        if (!inside(_record_button, event) || !inside(_record_button, _press_start) ||
            state() != Board::MIC_TEST_IDLE) {
            return;
        }
        ensureStarted(event.timeMs);
        if (_use_headphone) {
            _devices.startHeadphoneMicRecordTest();
        } else {
            _devices.startDualMicRecordTest();
        }
        _state = state();
    }

    bool onDraw(Canvas& canvas) const override
    {
        bool ok;
        if (_use_headphone) {
            ok = _primary_waveform.draw(canvas, 300, 296, 471);
            ok &= label(canvas, 210, 351, 560, _headphone_connected ? "Headphone Connected" : "Headphone Disconnected",
                        Montserrat18, _headphone_connected ? 0x2fc57b : 0xd04848);
        } else {
            ok = _primary_waveform.draw(canvas, 300, 236, 143);
            ok &= _right_waveform.draw(canvas, 600, 505, 143);
        }
        bool idle      = _state == Board::MIC_TEST_IDLE;
        bool recording = _state == Board::MIC_TEST_RECORDING;
        auto color     = idle ? 0xd04848 : recording ? 0xe17822 : 0x32cc72;
        const int x    = _record_button.x + 36;
        const int y    = _record_button.y + 36;
        ok &= canvas.RoundRect(211, _record_button, 36, Color::FromHex(color), 4, Color::FromHex(0x383838));
        ok &= label(canvas, 212, x, y - (idle ? 9 : 0), idle || recording ? "REC" : "PLAY", Montserrat16, 0xf4f3f3);
        if (idle) {
            ok &= label(canvas, 213, x, y + 9, "3S", Montserrat16, 0xf4f3f3);
        } else {
            ok &= draw_busy_ring(canvas, 214, x, y, 38, 3, _now, color);
        }
        return ok;
    }
};

}  // namespace

PanelPtr micPanel(hal::HalBase& devices, Notices& notices, uint32_t now, bool headphone)
{
    return std::make_unique<MicTestWindow>(devices, notices, now, headphone);
}

}  // namespace tab5
