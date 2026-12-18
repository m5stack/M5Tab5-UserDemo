#include <app.h>
#include <common/simulated_hal.h>
#include <cmath>
#include <emscripten.h>
#include <wasm_backend.h>
#include <queue>
#include <graphics/card_warp.h>
#include "signals.h"
#ifdef TAB5_WEBGL
#include "webgl.h"
#include "popup.h"
#endif

namespace {
using namespace mcui::render;
using hal::Input;
using tab5::screen;

uint32_t ticks()
{
    return static_cast<uint32_t>(static_cast<uint64_t>(emscripten_get_now()));
}

// Each board has its own WASM instance. Standalone previews stay level.
float pitch = 0;
float yaw   = 0;

class WebHal final : public SimulatedHal {
public:
    std::string type() override
    {
        return "Web";
    }

    uint32_t millis() override
    {
        return ticks();
    }

    void prepareMagicMusic() override
    {
        EM_ASM({ Module['magic'].prepare(); });
    }

    bool startMagicMusic() override
    {
        EM_ASM({ Module['magic'].start($0); }, getSpeakerVolume());
        return true;
    }

    int magicMusicMs() override
    {
        return EM_ASM_INT({ return Module['magic'].position(); });
    }

    void pauseMagicMusic(bool paused) override
    {
        EM_ASM({ Module['magic'].pause($0); }, int(paused));
    }

    void stopMagicMusic() override
    {
        EM_ASM({ Module['magic'].stop(); });
    }

    void updatePowerMonitorData() override
    {
        const auto sample             = _signals.power(ticks(), getDisplayBrightness());
        powerMonitorData.busVoltage   = sample.voltage;
        powerMonitorData.shuntCurrent = sample.current;
    }

    void audioRecord(std::vector<int16_t>& data, uint16_t durationMs, float gain) override
    {
        const bool recording = getDualMicRecordTestState() == MIC_TEST_RECORDING;
        const auto volume    = getMusicPlayTestState() == MUSIC_PLAY_PLAYING ? getSpeakerVolume() : 0;
        _signals.capture(data, durationMs, gain, recording, volume);
    }

    void updateImuData() override
    {
        // Project world +Z (1 g, screen face up) into the tablet's local axes.
        // CSS applies Rz * Ry * Rx, so the outer rotation about Z drops out.
        const float cos_yaw = std::cos(yaw);
        imuData.accelX      = -std::sin(yaw);
        imuData.accelY      = cos_yaw * std::sin(pitch);
        imuData.accelZ      = cos_yaw * std::cos(pitch);
    }

    bool mountSdCard() override
    {
        return true;
    }

    std::vector<FileEntry_t> scanSdCard(const std::string&) override
    {
        std::vector<FileEntry_t> files{{"DCIM", true},
                                       {"Music", true},
                                       {"Recordings", true},
                                       {"Microphone_Test_2026-12-16_16-30-00_stereo.wav", false}};
        for (int i = 1; i <= 20; ++i) {
            files.push_back({"Capture_" + std::to_string(1000 + i) + ".jpg", false});
        }
        return files;
    }

private:
    tab5::web::Signals _signals{std::random_device{}()};
};

class WebDisplay final : public tab5::Display, public hal::InputSource {
public:
    Surface surface()
    {
        return Surface::FromBytes(_pixels.data(), screen.width, screen.height, screen.width * 2, PixelFormat::kRgb565);
    }

#ifdef TAB5_WEBGL
    WebGL gpu;

    bool presentDirect(const DisplayList& list) override
    {
        const bool popup = tab5::web::popup.painted();
        if (gpu.present(list)) return true;
        if (!popup) return false;
        // A GL failure invalidates the early popup draws. Replay the whole
        // frame in software on the next tick, including the frozen backdrop.
        push({Input::Expose, ticks()});
        return true;
    }
#endif

    void BeginFrame(const Rect& dirty) override
    {
        if (!_backend) _backend = std::make_unique<mcui::backend::WasmBackend>(Caps());
        _backend->BeginFrame(dirty);
    }

    void Present(const Rect& area, const Surface& src) override
    {
        _backend->Present(area, src);
    }

    void EndFrame() override
    {
        _backend->EndFrame();
        for (size_t i = 0; i < _backend->LastFrameDirtyRectCount(); ++i) {
            const auto& r = _backend->LastFrameDirtyRects()[i];
            EM_ASM(
                { Module['paint'](HEAPU8.buffer, $0, $1, $2, $3, $4); }, _backend->RgbaFramebuffer(), r.x, r.y, r.width,
                r.height);
        }
    }

    bool presented() const override
    {
        return !_backend || _backend->RgbaFramebuffer() != nullptr;
    }

    void push(Input event)
    {
        _events.push(event);
    }

    bool poll(Input& event) override
    {
        if (_events.empty()) return false;
        event = _events.front();
        _events.pop();
        return true;
    }

private:
    std::unique_ptr<mcui::backend::WasmBackend> _backend;
    std::array<uint16_t, screen.Area()> _pixels{};
    std::queue<Input> _events;
};

WebDisplay display;
#ifdef TAB5_WEBGL
tab5::App* session;
#endif
}  // namespace

extern "C" EMSCRIPTEN_KEEPALIVE void web_input(int kind, int x, int y, int contact)
{
    display.push({static_cast<Input::Kind>(kind), ticks(), int16_t(x), int16_t(y), uint8_t(contact)});
}

#ifdef TAB5_WEBGL
// The page owns the clock so it can stop scheduling an offstage board.
extern "C" EMSCRIPTEN_KEEPALIVE void web_frame(float pitch_rad, float yaw_rad)
{
    pitch = pitch_rad;
    yaw   = yaw_rad;
    tab5::web::popup.begin();
    session->update();
}
#endif

int main()
{
    hal::Inject(std::make_unique<WebHal>());
    static tab5::Renderer renderer(display, display.surface());
    const bool reduced      = EM_ASM_INT({ return window.matchMedia('(prefers-reduced-motion: reduce)').matches; });
    tab5::CardWarp::enabled = !reduced;
    static tab5::App app(*GetHAL(), display, renderer,
                         reduced ? tab5::BootView::ReducedMotion : tab5::BootView::Window);
    EM_ASM(
        { Module['magic'] = Module['bindPointer'](Module['_web_input'], $0, $1, $2, $3); }, Input::Down, Input::Move,
        Input::Up, Input::Cancel);
#ifdef TAB5_WEBGL
    session = &app;
    // Re-evaluate display filtering even when the visible panel is otherwise idle.
    EM_ASM(
        {
            const redraw = Module['_web_input'].bind(null, $0, 0, 0, 0);
            Module['canvas'].addEventListener('webglcontextlost', redraw);
            window.addEventListener('resize', redraw);
        },
        Input::Expose);
    display.gpu.open(TAB5_BOARD_TAB5X ? "#lcd-tab5x" : "#lcd-tab5");
#else
    emscripten_set_main_loop(
        [] {
            if (!app.update()) emscripten_cancel_main_loop();
        },
        0, false);
#endif
    return 0;
}
