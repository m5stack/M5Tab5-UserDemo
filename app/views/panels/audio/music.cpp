#include <views/panels/panel.h>
#include <views/panels/styles.h>
#include "waveform.h"

namespace tab5 {

namespace {

using namespace mcui::render;
using Board = hal::HalBase;

constexpr Rect _button               = centered(371, 116, 108, 108);
constexpr uint32_t _pending_delay_ms = 250;

class MusicTestWindow final : public Panel {
public:
    MusicTestWindow(Board& devices, Notices& notices, uint32_t now) : Panel(devices, notices, musicStyle, now, nullptr)
    {
    }

    ~MusicTestWindow() override
    {
        stop();
    }

private:
    Waveform _aec_waveform;
    std::vector<int16_t> _samples;
    uint32_t _last_capture                = 0;
    uint32_t _requested_at                = 0;
    Board::MusicPlayState_t _button_state = Board::MUSIC_PLAY_IDLE;
    bool _active                          = false;

    void stop()
    {
        if (_active && _devices.getMusicPlayTestState() != Board::MUSIC_PLAY_STOPPING) {
            _devices.stopPlayMusicTest();
        }
        _active = false;
    }

    void onClose(uint32_t) override
    {
        stop();
    }

    void onOpen(uint32_t now, std::time_t) override
    {
        _devices.setMicrophoneGain(20);
        _active       = true;
        _last_capture = now - 20;
        _requested_at = now - _pending_delay_ms;
        onUpdate(now);
    }

    Board::MusicPlayState_t buttonState(uint32_t now) const
    {
        // Keep brief task transitions out of the label. Commands always use the live HAL state.
        const auto state = _devices.getMusicPlayTestState();
        if (now - _requested_at < _pending_delay_ms) {
            if (state == Board::MUSIC_PLAY_STARTING) return Board::MUSIC_PLAY_PLAYING;
            if (state == Board::MUSIC_PLAY_STOPPING) return Board::MUSIC_PLAY_IDLE;
        }
        return state;
    }

    bool onUpdate(uint32_t now) override
    {
        const auto previous = _button_state;
        _button_state       = buttonState(now);
        if (now - _last_capture < 20) {
            return _button_state != previous;
        }
        _last_capture = now;
        _devices.audioRecord(_samples, 4, 20);
        _aec_waveform.append(_samples, 1);
        return true;
    }

    void onClick(const hal::Input& event) override
    {
        if (!inside(_button, event) || !inside(_button, _press_start)) {
            return;
        }
        ensureStarted(event.timeMs);
        switch (_devices.getMusicPlayTestState()) {
            case Board::MUSIC_PLAY_IDLE:
            case Board::MUSIC_PLAY_ERROR:
                _devices.startPlayMusicTest();
                break;
            case Board::MUSIC_PLAY_STARTING:
            case Board::MUSIC_PLAY_PLAYING:
                _devices.stopPlayMusicTest();
                break;
            case Board::MUSIC_PLAY_STOPPING:
                return;
        }
        _requested_at = event.timeMs;
        _button_state = buttonState(event.timeMs);
    }

    bool onDraw(Canvas& canvas) const override
    {
        bool ok = canvas.RoundRect(210, {695, 399, 243, 154}, 12, Color::FromHex(0x5a5a5a));
        ok &= _aec_waveform.draw(canvas, 300, 816, 459);
        ok &= label(canvas, 211, 816, 535, "Speaker Output Capture", Montserrat16, 0xd6d6d6);
        const bool idle      = _button_state == Board::MUSIC_PLAY_IDLE;
        const bool error     = _button_state == Board::MUSIC_PLAY_ERROR;
        const uint32_t color = error ? 0xd04848 : 0x31d584;
        const char* message  = "PLAY";
        switch (_button_state) {
            case Board::MUSIC_PLAY_IDLE:
                break;
            case Board::MUSIC_PLAY_STARTING:
                message = "STARTING";
                break;
            case Board::MUSIC_PLAY_PLAYING:
                message = "STOP";
                break;
            case Board::MUSIC_PLAY_STOPPING:
                message = "STOPPING";
                break;
            case Board::MUSIC_PLAY_ERROR:
                message = "RETRY";
                break;
        }
        ok &= canvas.RoundRect(212, _button, _button.width / 2, Color::FromHex(color), 6, Color::FromHex(0x383838));
        const auto& font = _button_state == Board::MUSIC_PLAY_STARTING || _button_state == Board::MUSIC_PLAY_STOPPING
                               ? Montserrat16
                               : Montserrat18;
        ok &= label(canvas, 213, 1011, idle ? 465 : 476, message, font, error ? 0xffffff : 0x0b4d2c);
        if (idle) {
            ok &= label(canvas, 214, 1011, 487, "MUSIC", Montserrat18, 0x0b4d2c);
        } else if (!error) {
            ok &= draw_busy_ring(canvas, 215, 1011, 476, _button.width / 2 + 1, 4, _last_capture, color);
        }
        return ok;
    }
};

}  // namespace

PanelPtr musicPanel(hal::HalBase& devices, Notices& notices, uint32_t now)
{
    return std::make_unique<MusicTestWindow>(devices, notices, now);
}

}  // namespace tab5
