#include "scroll.h"

namespace tab5 {

namespace {

constexpr mcui::core::ScrollConfig _motion{
    .min_velocity = 24.f, .max_overscroll = 32.f, .bounce_spring = {320.f, 28.f, 0.1f}};

// Resist only the part of a drag that pulls farther past an edge.
float resisted(const mcui::core::ScrollState& axis, float delta)
{
    const float edge   = delta > 0 ? axis.max_offset : axis.min_offset;
    const float beyond = axis.offset + delta - edge;
    if (beyond * delta <= 0) return delta;
    const float pull    = std::min(std::abs(delta), std::abs(beyond));
    const float room    = std::max(0.f, _motion.max_overscroll - (std::abs(beyond) - pull));
    const float stretch = room * pull / (2.f * _motion.max_overscroll + pull);
    return delta - std::copysign(pull - stretch, delta);
}

}  // namespace

void ListScroll::setRange(int maxX, int maxY)
{
    _x.SetRange(0, maxX);
    _y.SetRange(0, maxY);
}

bool ListScroll::press(const hal::Input& event)
{
    const bool moving = _x.active || _y.active;
    _x.BeginDrag();
    _y.BeginDrag();
    _last     = event;
    _velocity = 0;
    return moving;
}

void ListScroll::drag(const hal::Input& event)
{
    if (!_y.dragging) return;
    const int dx = _last.x - event.x;
    const int dy = _last.y - event.y;
    if (_last.kind == hal::Input::Down) {
        _horizontal = std::abs(dx) > std::abs(dy);
    }
    auto& axis      = _horizontal ? _x : _y;
    const int delta = _horizontal ? dx : dy;
    if (!delta || !axis.max_offset) return;

    axis.DragBy(resisted(axis, delta), _motion);
    // Estimate from recent motion. A stationary Up must not erase a flick.
    const auto elapsed = event.timeMs - _last.timeMs;
    if (elapsed) {
        const float sample = std::clamp(delta * 1000.f / elapsed, -2400.f, 2400.f);
        _velocity += std::min(1.f, elapsed / 40.f) * (sample - _velocity);
    }
    _last = event;
}

void ListScroll::release(const hal::Input& event)
{
    if (!_y.dragging) return;
    _tick            = event.timeMs;
    const auto& axis = _horizontal ? _x : _y;
    if (event.kind == hal::Input::Cancel || _tick - _last.timeMs > 80 || axis.offset < 0 ||
        axis.offset > axis.max_offset || std::abs(_velocity) < _motion.min_velocity) {
        _velocity = 0;
    }
    _x.EndDrag(_horizontal ? _velocity : 0);
    _y.EndDrag(_horizontal ? 0 : _velocity);
}

bool ListScroll::update(uint32_t now)
{
    if (!_x.active && !_y.active) return false;
    const int left = x(), top = y();
    const auto elapsed = now - _tick;
    _tick              = now;
    _x.Step(elapsed, _motion);
    _y.Step(elapsed, _motion);
    return x() != left || y() != top;
}

}  // namespace tab5
