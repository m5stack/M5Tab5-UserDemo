#pragma once
#include <graphics/theme.h>
#include <array>
#include <cstdint>

namespace tab5 {

class BallBox {
public:
    static constexpr int width = 608, height = 308;
    static constexpr uint32_t paper = 0x1a1a1a;
    struct Ball {
        int radius;
        uint32_t color;
        float x, y;
        float vx, vy;
    };
    static constexpr std::array<Ball, 6> initial{{
        {65, theme::imuPink, 247, 147, 0, 0},
        {49, 0x559cff, 441, 96, 0, 0},
        {40, 0x39c8ac, 87, 210, 0, 0},
        {32, 0xffbb32, 358, 236, 0, 0},
        {25, 0xff8058, 526, 213, 0, 0},
        {20, 0x9977ed, 116, 70, 0, 0},
    }};
    auto const& balls() const
    {
        return _balls;
    }

    bool advance(uint32_t elapsed, float accelX, float accelY);
    void grab(int x, int y);
    void drag(int x, int y);
    void release(bool cancel);

private:
    std::array<Ball, initial.size()> _balls = initial;
    uint32_t _remainder                     = 0;
    int _held                               = -1;
    float _targetX = 0, _targetY = 0, _offsetX = 0, _offsetY = 0;
    void step(float gx, float gy);
};
}  // namespace tab5
