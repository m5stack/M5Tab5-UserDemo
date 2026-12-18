#pragma once

#include <display/scanout.h>
#include <algorithm>
#include <vector>

namespace scanout_test {
using namespace mcui::render;
using Pixels = std::vector<uint16_t>;

// Keep each source live until the fake completion, just as a DMA reader would.
class Panel final : public tab5::Scanout {
public:
    explicit Panel(bool usePpa = true)
    {
        if (usePpa)
            configure(frame.data(), back.data(), staging[0].data(), staging[1].data());
        else
            configure(frame.data(), back.data());
    }

    const uint16_t* submitted = nullptr;
    Pixels frame              = Pixels(tab5::framePixels);
    Pixels back               = Pixels(tab5::framePixels);
    Pixels staging[2]{Pixels(tab5::stripPixels), Pixels(tab5::stripPixels)};
    int submissions = 0, waits = 0, flips = 0, scales = 0, reject = -1, stalled = -1;
    bool rejectScale = false;
    bool bad = false, failSubmit = false, scanning = false;

private:
    struct Transfer {
        const uint16_t* data = nullptr;
        Rect target{};
        Pixels snapshot;
    } active[2];

    bool scale(const SurfaceView& src, float factor) override
    {
        ++scales;
        if (rejectScale) return false;
        if (active[0].data || active[1].data || back_buffer() != back.data() || src.width * factor != 1280 ||
            src.height * factor != 720)
            bad = true;
        const auto* pixels = static_cast<const uint16_t*>(src.data);
        for (int y = 0; y < 720; ++y)
            for (int x = 0; x < 1280; ++x)
                back_buffer()[(1279 - x) * 720 + y] = pixels[int(y / factor) * src.width + int(x / factor)];
        return true;
    }

    bool start(int slot, const uint16_t* data, Rect target) override
    {
        if (active[slot].data || data != staging[slot].data() || back_buffer() != back.data()) bad = true;
        if (++submissions == reject) return false;
        active[slot] = {data, target, Pixels(data, data + target.Area())};
        return true;
    }

    bool wait(int slot) override
    {
        ++waits;
        auto& op = active[slot];
        if (!op.data || !std::equal(op.snapshot.begin(), op.snapshot.end(), op.data)) bad = true;
        if (stalled == slot) return false;
        const auto r = op.target;
        for (int y = 0; y < r.width; ++y) {
            for (int x = 0; x < r.height; ++x) {
                back_buffer()[(r.Bottom() - 1 - x) * 720 + r.x + y] = op.snapshot[y * r.height + x];
            }
        }
        op = {};
        return true;
    }

    bool submit(uint16_t* page) override
    {
        submitted = page;
        ++flips;
        if (page != back.data() || active[0].data || active[1].data) bad = true;
        return !failSubmit;
    }

    bool wait_for_scanout() override
    {
        if (scanning) return false;
        frame.swap(back);
        return true;
    }
};

static bool matches(const Panel& panel, const Pixels& image)
{
    // A warp may have queued its page and deferred the wait until the
    // next frame. Compare the actual submitted page in either case.
    if (panel.bad || !panel.presented() || !panel.submitted) return false;
    for (int y = 0; y < 720; ++y) {
        for (int x = 0; x < 1280; ++x) {
            if (panel.submitted[(1279 - x) * 720 + y] != image[y * 1280 + x]) return false;
        }
    }
    return true;
}

}  // namespace scanout_test
