#pragma once

#include <graphics/renderer.h>
#include <array>
#include <vector>

namespace tab5::magic {

// Resolve coverage once in RGB565, before the display is split into LCD strips.
class Stage {
public:
    void begin(float slope, float y, int span, int pulse);
    void span(int row, float left, float right, uint32_t rgb);
    void bar(float x, float y, float w, float h, uint32_t rgb, int alpha = 255);
    void rect(float x, float y, float w, float h, float stroke, uint32_t rgb, int alpha, float angle = 0);
    void hold(float x0, float y0, float w0, float x1, float y1, float w1, bool held, int fade);
    bool submit(render::Canvas& canvas) const;

private:
    static constexpr int alignment = 16;
    static constexpr int tileWidth = 5 * alignment, tileHeight = alignment;
    static constexpr int columns = screen.width / tileWidth;
    static constexpr int rows    = screen.height / tileHeight;
    static_assert(columns <= 16 && columns * tileWidth == screen.width && rows * tileHeight == screen.height);
    void cover(int x0, int y0, int x1, int y1);
    std::array<uint16_t, rows> _tiles{}, _lineOnly{};
    // Horizontal span within a tile, in LCD-aligned blocks from the left
    // edge of the screen. The end is exclusive.
    struct Extent {
        uint8_t left, right;
    };
    Extent _used[rows][columns]{};
    std::vector<uint16_t> _pixels;
    uint32_t _revision = 0, _lineRevision = 0;
    float _slope = 0, _lineY = -1;
};

}  // namespace tab5::magic
