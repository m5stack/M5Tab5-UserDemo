#pragma once

#include "snapshot.h"
#include <graphics/card_warp.h>

namespace tab5 {

// One frozen home screen for an entire sequence of opens, reversals and closes.
class Backdrop {
public:
    struct Focus {
        mcui::render::Rect primary;
        mcui::render::Rect secondary;
        int radius;
        float progress;
        bool opaque;
        float velocity = 0;  // Card travel per second.
        bool closing   = false;
        mcui::render::Rect destination{}, secondaryDestination{};
        CardWarp warp{}, secondaryWarp{};
    };

    Backdrop();
    ~Backdrop();
    Backdrop& operator=(Backdrop&&) noexcept;
    void switchCard();
    bool draw(mcui::render::Canvas& canvas, float depth, Focus focus, const Snapshot::Paint& paint);

private:
    struct Cache;
    Snapshot _home;
    std::unique_ptr<Cache> _cache;
    uint32_t _version = 0;
};

}  // namespace tab5
