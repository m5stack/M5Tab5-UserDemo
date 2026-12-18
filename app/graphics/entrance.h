#pragma once

#include "snapshot.h"

namespace tab5 {

// Project the TAB lettering independently of the sliding model suffix.
class LogoTurn {
public:
    bool draw(mcui::render::Canvas& canvas, mcui::render::Rect bounds, uint32_t ms, const Snapshot::Paint& paint);

private:
    Snapshot _source;
    std::unique_ptr<uint16_t[]> _pixels;
};

// Render one frozen home view throughout the entrance, including its last frame.
class HomeEntrance {
public:
    static constexpr uint32_t duration = 450;
    explicit HomeEntrance(bool bake);
    ~HomeEntrance();

    struct Logo {
        explicit Logo(uint32_t ms);
        float scale;
        uint8_t alpha;
    };
    static constexpr uint32_t logoDuration = 105;
    void prepareLogo(mcui::render::Canvas& canvas, mcui::render::Rect bounds, const Snapshot::Paint& paint);
    void prepareNext(int rows = 24);
    bool baked() const;
    bool advance(uint32_t elapsed);
    bool draw(mcui::render::Canvas& canvas, const Snapshot::Paint& paint);
    void release();
    uint32_t elapsed() const
    {
        return _elapsed;
    }

private:
    struct Cache;
    std::unique_ptr<Cache> _cache;
    uint32_t _elapsed = 0;
    bool _bake;
};

}  // namespace tab5
