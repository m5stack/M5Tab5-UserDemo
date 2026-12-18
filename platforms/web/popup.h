#pragma once

#include <graphics/backdrop.h>

namespace tab5::web {

// Each board has its own Wasm module and GL context. Paint the frozen home
// and its expanding cards first, then let GLES draw live controls and notices.
class PopupPass {
public:
    void init(unsigned framebuffer);
    void shutdown();
    void begin();
    bool painted() const
    {
        return _canvas != nullptr;
    }

    bool backdrop(mcui::render::Canvas& canvas, const uint16_t* pixels, bool changed, float depth,
                  const Backdrop::Focus& focus, const Backdrop::Focus& outgoing);
    bool card(mcui::render::Canvas& canvas, CardWarp warp, CardWarp::Layer& layer, mcui::render::Rect target,
              bool secondary, bool changed, uint8_t opacity);

private:
    mcui::render::Canvas* _canvas = nullptr;
    unsigned _framebuffer         = 0;
    unsigned _shadow = 0, _warp = 0;
    unsigned _home = 0, _cards[2]{};
    uint32_t _versions[2]{};
    struct {
        int sections, weights, radius, opaque;
    } _backdrop{};
    struct {
        int axis, edges, arcs[2], inset, opacity, fill, border;
    } _card{};
};

inline PopupPass popup;
}  // namespace tab5::web
