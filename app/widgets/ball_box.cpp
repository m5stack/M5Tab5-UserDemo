#include "ball_box.h"
#include <algorithm>
#include <cmath>

namespace tab5 {
namespace {
using Ball               = BallBox::Ball;
constexpr float dt       = 1.f / 120;
constexpr float maxSpeed = 950;

void wall(float& p, float& v, int r, int size)
{
    if (p < r || p > size - r) {
        if ((p < r && v < 0) || (p > size - r && v > 0)) v = std::abs(v) > 35 ? -.68f * v : 0;
        p = std::clamp(p, float(r), float(size - r));
    }
}

void collide(Ball& a, Ball& b)
{
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float radii = a.radius + b.radius;
    const float d2    = dx * dx + dy * dy;
    if (d2 >= radii * radii) return;
    const float d  = std::sqrt(d2);
    const float nx = d > 0 ? dx / d : 1, ny = d > 0 ? dy / d : 0;
    // Equal density discs. Split both the penetration and the contact
    // impulse in inverse proportion to mass, leaving tangential speed alone.
    const float ma = a.radius * a.radius, mb = b.radius * b.radius;
    const float wa = mb / (ma + mb), wb = 1 - wa;
    const float overlap = radii - d;
    a.x -= nx * overlap * wa;
    a.y -= ny * overlap * wa;
    b.x += nx * overlap * wb;
    b.y += ny * overlap * wb;
    const float closing = (a.vx - b.vx) * nx + (a.vy - b.vy) * ny;
    if (closing <= 0) return;
    const float impulse = closing > 35 ? 1.8f * closing : closing;
    a.vx -= nx * impulse * wa;
    a.vy -= ny * impulse * wa;
    b.vx += nx * impulse * wb;
    b.vy += ny * impulse * wb;
}
}  // namespace

void BallBox::grab(int x, int y)
{
    for (int i = 0; i < int(_balls.size()); ++i) {
        auto& b        = _balls[i];
        const float dx = b.x - x, dy = b.y - y;
        if (dx * dx + dy * dy > b.radius * b.radius) continue;
        _held    = i;
        _offsetX = dx;
        _offsetY = dy;
        drag(x, y);
        break;
    }
}

void BallBox::drag(int x, int y)
{
    if (_held < 0) return;
    auto& b  = _balls[_held];
    _targetX = std::clamp(x + _offsetX, float(b.radius), float(width - b.radius));
    _targetY = std::clamp(y + _offsetY, float(b.radius), float(height - b.radius));
    // Keep a quick swipe even when down and up arrive in the same frame.
    b.vx = (_targetX - b.x) * 28;
    b.vy = (_targetY - b.y) * 28;
}

void BallBox::release(bool cancel)
{
    if (_held >= 0 && cancel) _balls[_held].vx = _balls[_held].vy = 0;
    _held = -1;
}

void BallBox::step(float gx, float gy)
{
    for (int i = 0; i < int(_balls.size()); ++i) {
        auto& b = _balls[i];
        if (i == _held) {
            b.vx = (_targetX - b.x) * 28;
            b.vy = (_targetY - b.y) * 28;
        } else {
            b.vx += gx * dt;
            b.vy += gy * dt;
        }
        // Rolling resistance brings the balls to rest on a level tablet.
        // Limit travel to under 8 pixels per step, even after a hard flick.
        const float speed = std::sqrt(b.vx * b.vx + b.vy * b.vy);
        const float next  = std::clamp(speed * .99f - 22 * dt, 0.f, maxSpeed);
        const float ratio = speed > 0 ? next / speed : 0;
        b.vx *= ratio;
        b.vy *= ratio;
        b.x += b.vx * dt;
        b.y += b.vy * dt;
    }
    // Revisit contacts in a pile. Every ball is wider than the corner
    // radius, so an inset rectangle is the exact boundary for its center.
    for (int pass = 0; pass < 6; ++pass) {
        for (size_t i = 0; i < _balls.size(); ++i)
            for (size_t j = i + 1; j < _balls.size(); ++j) collide(_balls[i], _balls[j]);
        for (auto& b : _balls) {
            wall(b.x, b.vx, b.radius, width);
            wall(b.y, b.vy, b.radius, height);
        }
    }
}

bool BallBox::advance(uint32_t elapsed, float accelX, float accelY)
{
    // Keep the simulation independent of the display refresh rate. Avoid
    // replaying a long backlog when a hidden browser tab resumes.
    _remainder += std::min<uint32_t>(elapsed, 80) * 120;
    if (_remainder < 1000) return false;
    // IMU reports support force (+Z face up). Downhill is its opposite
    // projection on the display. Trim the small stationary noise near level.
    const float tilt  = std::sqrt(accelX * accelX + accelY * accelY);
    const float gain  = std::isfinite(tilt) && tilt > .01f ? -3400.f / std::max(1.f, tilt) : 0;
    const auto before = _balls;
    while (_remainder >= 1000) {
        step(gain ? gain * accelX : 0, gain ? gain * accelY : 0);
        _remainder -= 1000;
    }
    for (size_t i = 0; i < _balls.size(); ++i) {
        if (std::lround(_balls[i].x) != std::lround(before[i].x) ||
            std::lround(_balls[i].y) != std::lround(before[i].y))
            return true;
    }
    return false;
}
}  // namespace tab5
