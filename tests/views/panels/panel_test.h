#pragma once
#include <views/home/presenter.h>
#include <graphics/renderer.h>
#include <audio/tones.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

static int progressions;
static int random_tones;
static std::vector<int> tones;
void audio::play_tone_from_midi(int note, double)
{
    tones.push_back(note);
}
void audio::play_random_tone(int, double)
{
    ++random_tones;
}
void audio::play_next_tone_progression(double)
{
    ++progressions;
}
void audio::play_melody(const std::vector<int>&, double)
{
}

struct PanelBoard : hal::HalBase {
    PanelBoard()
    {
        powerMonitorData.busVoltage   = 7.86f;
        powerMonitorData.shuntCurrent = -0.48f;
    }
    bool getExt5vEnable() override
    {
        return true;
    }
    bool getUsb5vEnable() override
    {
        return true;
    }
    bool getChargeEnable() override
    {
        return true;
    }
    int getCpuTemp() override
    {
        return 45;
    }
    uint8_t getDisplayBrightness() override
    {
        return 100;
    }
    uint8_t getSpeakerVolume() override
    {
        return 60;
    }
    std::string getDisplayPanelIc() override
    {
        return "ILI9881C";
    }
};

struct Replay final : tab5::Display {
    using Rect                   = mcui::render::Rect;
    using Surface                = mcui::render::Surface;
    std::vector<uint16_t> pixels = std::vector<uint16_t>(tab5::screen.Area());
    std::unique_ptr<tab5::Renderer> renderer;
    std::vector<uint16_t> partial = std::vector<uint16_t>(tab5::screen.Area());
    std::vector<uint16_t> strip   = std::vector<uint16_t>(1280 * 32);
    std::unique_ptr<tab5::Renderer> strips;
    uint32_t peak = 0;
    tab5::HomePresenter home;
    uint32_t now     = 0;
    std::time_t wall = 1797300516;
    const char* prefix;
    Replay(hal::HalBase& board, char** argv) : home(board), prefix(argv[1])
    {
        auto surface = Surface::FromBytes(pixels.data(), 1280, 720, 2560, mcui::render::PixelFormat::kRgb565);
        renderer     = std::make_unique<tab5::Renderer>(*this, surface);
        auto scratch = Surface::FromBytes(strip.data(), 1280, 32, 2560, mcui::render::PixelFormat::kRgb565);
        strips       = std::make_unique<tab5::Renderer>(*this, scratch);
        advance(0);
    }
    ~Replay() override
    {
        std::printf("Peak commands %u\n", peak);
    }
    void Present(const Rect& area, const Surface& src) override
    {
        if (src.pixels == pixels.data()) return;
        for (int y = 0; y < area.height; ++y)
            std::copy_n(src.pixels + y * src.stride_px, area.width, partial.data() + (area.y + y) * 1280 + area.x);
    }
    bool presented() const override
    {
        return true;
    }
    void advance(unsigned ms)
    {
        now += ms;
        home.update(now, wall);
        auto draw = [&](auto& c) { return home.draw(c); };
        // Compare device-style partial strips with a fresh, full desktop frame,
        // including transitions, bound camera frames and overlapping notices.
        renderer->invalidate();
        if (!renderer->frame(draw) || !strips->frame(draw)) std::abort();
        peak = std::max(peak, strips->stats().cmd_count);
        if (partial != pixels) {
            auto pos = std::mismatch(partial.begin(), partial.end(), pixels.begin()).first - partial.begin();
            std::fprintf(stderr, "Strip mismatch at %ld,%ld after %u ms\n", long(pos % 1280), long(pos / 1280), now);
            std::abort();
        }
    }
    void event(hal::Input::Kind kind, int x, int y)
    {
        home.input({kind, now, int16_t(x), int16_t(y)});
    }
    void tap(int x, int y)
    {
        event(hal::Input::Down, x, y);
        event(hal::Input::Up, x, y);
        advance(1);
    }
    void swipe(int x, int y, int end)
    {
        event(hal::Input::Down, x, y);
        event(hal::Input::Move, x, end);
        event(hal::Input::Up, x, end);
        advance(1);
    }
    void open(int x, int y)
    {
        tap(x, y);
        for (int i = 0; i < 35; i++) advance(40);
    }
    void dismiss(int x = 10, int y = 12)
    {
        tap(x, y);
        advance(801);
    }
    void save(std::string name)
    {
        auto partial = pixels;
        renderer->invalidate();
        advance(0);
        if (partial != pixels) std::abort();
        if (!prefix) return;
        auto* f = std::fopen((prefix + ("-" + name + ".565")).c_str(), "wb");
        if (!f || std::fwrite(pixels.data(), 2, pixels.size(), f) != pixels.size() || std::fclose(f)) std::abort();
    }
};
