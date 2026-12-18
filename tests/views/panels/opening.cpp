#include "panel_test.h"
#include <string_view>

using namespace mcui::render;

struct Board : PanelBoard {
    int starts = 0, samples = 0;
    SystemStatus getSystemStatus() override
    {
        ++samples;
        return {};
    }
    void setRtcTime(tm) override
    {
        ++starts;
    }
    void startCameraCapture() override
    {
        ++starts;
    }
    void gpioInitOutput(uint8_t) override
    {
        ++starts;
    }
    bool mountSdCard() override
    {
        ++starts;
        return false;
    }
};

int main(int, char** argv)
{
    if (argv[1] && std::string_view(argv[1]) == "--reduced-motion") {
        tab5::CardWarp::enabled = false;
        ++argv;
    }
    struct Entry {
        int x, y;
        const char* name;
    };
    constexpr Entry panels[] = {
        {331, 173, "wifi"},   {1062, 132, "rtc"},
        {1202, 41, "off"},    {1202, 115, "touch"},
        {1202, 188, "shake"}, {1202, 262, "alarm"},
        {594, 660, "sd"},     {TAB5_BOARD_TAB5X ? 42 : 135, TAB5_BOARD_TAB5X ? 540 : 589, "i2c"},
        {1053, 245, "gpio"},  {1137, 365, "rs485"},
        {486, 49, "mic"},     {330, 661, "headphone"},
        {865, 639, "music"},  {1238, 370, "camera"},
        {640, 523, "p4"},     {810, 520, "flash"},
        {810, 567, "psram"},  {1011, 558, "imu"},
    };
    for (const auto& entry : panels) {
        Board board;
        board.imuData.accelZ = 1;
        Replay replay(board, argv);
        const auto home = replay.pixels;
        const auto name = std::string(entry.name);
        std::vector<DrawCmd> commands(512);
        DisplayList list(commands.data(), commands.size());
        std::array<std::byte, 16384> text;
        FrameArena arena(text.data(), text.size());
        auto record = [&] {
            list.Clear();
            arena.Reset();
            Canvas canvas(list, tab5::screen, &arena);
            return replay.home.draw(canvas) && list.Count() < (tab5::CardWarp::enabled ? 40 : 96);
        };
        // A moving card is a single transparent surface, including its rounded mask.
        auto warped = [&] {
            for (unsigned i = 0; i < (name == "gpio" ? 2u : 1u); ++i) {
                const auto* cmd = list.FindById(name == "wifi" ? 100 : 200 + i * 5);
                if (!cmd || cmd->type != CmdType::kBlitSurface) return false;
                const auto& src = cmd->payload.blit_surface.src;
                if (!src.Valid() || src.format != PixelFormat::kArgb8888 || src.width != cmd->bounds.width ||
                    src.height != cmd->bounds.height)
                    return false;
                const auto* pixels = static_cast<const uint32_t*>(src.data);
                const int stride   = src.stride_bytes / sizeof(uint32_t);
                const int last     = (src.height - 1) * stride;
                if (pixels[0] || pixels[src.width - 1] || pixels[last] || pixels[last + src.width - 1]) return false;
                const auto center = pixels[src.height / 2 * stride + src.width / 2];
                if (!(center >> 24)) return false;
            }
            return true;
        };
        auto preview = [&] {
            if (!record() || board.starts) return false;
            if (tab5::CardWarp::enabled) return warped();
            // Each opening window emits one cropped image, even for the two live waveforms.
            for (unsigned i = 0; i < (name == "gpio" ? 2u : 1u); ++i) {
                unsigned id       = name == "wifi" ? 100 : 200 + i * 5;
                const auto* box   = list.FindById(id);
                const auto* image = list.FindById(id + 2);
                if (!box || !image || image->type != CmdType::kBlitSurface || !box->bounds.Contains(image->clip) ||
                    image->clip.Intersect(image->bounds).Empty()) {
                    std::fprintf(stderr, "Missing preview for %s (%u) at %u ms\n", entry.name, id, replay.now);
                    return false;
                }
                // Every preview, including AP and the two GPIO groups, stays inside the card arc.
                if (box->type != CmdType::kRoundRect || box->payload.round_rect.radius != tab5::cardRadius)
                    return false;
                const int dx     = std::min(image->clip.x - box->bounds.x, box->bounds.Right() - image->clip.Right());
                const int dy     = std::min(image->clip.y - box->bounds.y, box->bounds.Bottom() - image->clip.Bottom());
                const int radius = tab5::cardRadius;
                if ((radius - dx) * (radius - dx) + (radius - dy) * (radius - dy) > radius * radius) return false;
                const auto& src    = image->payload.blit_surface.src;
                const auto* pixels = static_cast<const uint16_t*>(src.data);
                if (std::all_of(pixels, pixels + src.width * src.height,
                                [&](auto value) { return value == pixels[0]; }))
                    return false;
            }
            return true;
        };
        auto skeleton = [&] {
            if (!record()) return false;
            if (tab5::CardWarp::enabled) return warped();
            // Only the frozen home may still use a surface. Each card owns its following blocks.
            const DrawCmd* card = nullptr;
            unsigned cards = 0, blocks = 0;
            for (size_t i = 0; i < list.Count(); ++i) {
                const auto& cmd = list.Data()[i];
                if (cmd.id == 1) continue;
                if (cmd.type != CmdType::kRoundRect) return false;
                if (cmd.id == 100 || cmd.id == 200 || cmd.id == 205) {
                    if (card && !blocks) return false;
                    card   = &cmd;
                    blocks = 0;
                    ++cards;
                } else {
                    if (!card || !card->bounds.Contains(cmd.bounds)) return false;
                    ++blocks;
                }
            }
            return blocks && cards == (name == "gpio" ? 2u : 1u);
        };
        // Wi-Fi uses switch feedback. Every card should sound once at the start of each opening.
        auto sounds  = [] { return progressions + random_tones; };
        int expected = sounds();
        auto open    = [&] {
            replay.tap(entry.x, entry.y);
            ++expected;
            return sounds() == expected;
        };
        if (!open()) return 12;
        replay.advance(39);
        replay.save("early-" + name);
        if (!preview()) return 1;
        replay.advance(60);
        replay.save("opening-" + name);
        if (!preview()) return 2;
        replay.advance(80);
        replay.save("late-" + name);
        if (!preview()) return 3;
        replay.tap(10, 12);
        replay.advance(40);
        replay.save("closing-" + name);
        if (!skeleton() || board.starts) return 4;
        replay.advance(600);
        if (replay.pixels != home || board.starts || sounds() != expected) return 5;
        // A cancelled system preview reads status once without starting a peripheral.
        const bool system = name == "p4" || name == "flash" || name == "psram";
        if (board.samples != (system ? 1 : 0)) return 17;

        if (name == "rtc" || name == "gpio") {
            if (!open()) return 13;
            replay.advance(22);
            replay.save("fade-" + name);
            if (!skeleton() || board.starts) return 10;
            replay.tap(entry.x, entry.y);
            replay.advance(800);
            if (replay.pixels != home || board.starts || sounds() != expected) return 11;
        }

        // The expanding body can cover its own launcher on the second press.
        if (!open()) return 14;
        replay.advance(39);
        const auto moving = replay.pixels;
        replay.event(hal::Input::Down, entry.x + 3, entry.y + 2);
        replay.advance(0);
        if (replay.pixels != moving || !preview()) {
            std::fprintf(stderr, "Jump on second press of %s at 40 ms\n", entry.name);
            return 6;
        }
        replay.advance(30);
        replay.event(hal::Input::Up, entry.x + 3, entry.y + 2);
        replay.advance(40);
        if (!skeleton() || board.starts) return 7;
        replay.advance(800);
        if (replay.pixels != home || board.starts || sounds() != expected) {
            std::fprintf(stderr, "Double tap did not retract %s\n", entry.name);
            return 8;
        }

        if (!open()) return 15;
        replay.advance(1400);
        replay.tap(10, 12);
        replay.advance(60);
        if (sounds() != expected) return 16;
        replay.save("settled-closing-" + name);
        if (!skeleton()) {
            std::fprintf(stderr, "Missing skeleton after dismissing %s\n", entry.name);
            return 9;
        }
    }
}
