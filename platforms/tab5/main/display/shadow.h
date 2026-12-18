#pragma once

#include "gaussian.h"
#include <frame_pool.h>
#include <graphics/backdrop.h>
#include <graphics/renderer.h>
#include <array>
#include <atomic>

namespace tab5 {

// The same RGB565 storage backs the clipped bands of both GPIO cards.
class CardShadow {
public:
    // Lower IDs belong to the frozen home, including both glyphs of each rolling digit.
    static constexpr uint32_t firstId = 40;

    // Only the narrow perimeter is stored. The two images share bounds
    // and are published together when the worker finishes both.
    struct Rest {
        Backdrop::Focus focus{};
        std::unique_ptr<uint16_t[]> pixels;
        std::array<render::Rect, 16> bands{};
        size_t count = 0;
        int area     = 0;
        void bake(Gaussian& blur, const std::atomic<bool>& cancel);
        bool draw(render::Canvas& canvas, bool full) const;
    };

    static void prepare();
    void switchCard();
    bool draw(render::Canvas& canvas, Gaussian& blur, FramePool::Buffer& scratch, float depth, Backdrop::Focus focus,
              float quality, const Rest* rest);

private:
    using Focus = Backdrop::Focus;
    Focus _last{}, _outgoing{};
    int _quality      = -1;
    int _strength     = -1;
    uint32_t _version = 0;
    std::array<render::Rect, 32> _bands{};
    size_t _count = 0;
    void add(render::Rect box, bool opaque);
};

}  // namespace tab5
