#pragma once

#include "game.h"
#include "stage.h"
#include <graphics/snapshot.h>
#include <hal/devices.h>
#include <hal/input.h>
#include <mooncake_ui/render/canvas.h>

namespace tab5 {

class MagicView {
public:
    MagicView(hal::HalBase& devices, bool reducedMotion);
    ~MagicView();
    bool playing() const
    {
        return _state == Playing;
    }
    bool input(const hal::Input& event);
    bool update(uint32_t now);
    bool draw(mcui::render::Canvas& canvas) const;

private:
    enum State { Select, Playing, Paused, Results };
    enum Button { None, Back, Easy, Normal, Hard, Pause, Resume, Replay };
    Button hit(const hal::Input& event) const;
    void play(int level, uint32_t now);
    void stop();
    void summarize(State state);
    bool drawSelect(mcui::render::Canvas& canvas) const;
    bool drawPlay(mcui::render::Canvas& canvas) const;
    bool drawSummary(mcui::render::Canvas& canvas) const;

    hal::HalBase& _devices;
    uint32_t _start      = 0;
    uint32_t _splashTime = 0;
    bool _reduced;
    State _state    = Select;
    Button _pressed = None;
    int _time       = 0;
    int _level      = 0;
    bool _music     = false;
    magic::Game _game{0};
    mutable Snapshot _splash;
    mutable magic::Stage _stage;
};

}  // namespace tab5
