#include "overlay.h"
#include <graphics/text.h>
#include <graphics/theme.h>
#include <algorithm>
#include <cmath>
#include <utility>

namespace tab5 {

using namespace mcui::render;

namespace {
// Shorten the card motion by 10% while preserving its damping ratio.
constexpr float _speed = 1.f / 0.9f;
constexpr mcui::core::SpringConfig _popup_spring{171.35f * _speed * _speed, 20.94f * _speed, 0.5f};
constexpr mcui::core::SpringConfig _notice_spring{171.35f, 18.33f, 0.5f};

bool contains(Rect rect, const hal::Input& event)
{
    return rect.Contains({event.x, event.y, 1, 1});
}
}  // namespace

bool Popup::open(PopupStyle style, uint32_t now)
{
    if (active()) {
        return false;
    }
    _style = style;
    resume(_motion, now);
    return true;
}

void Popup::resume(mcui::core::SpringState motion, uint32_t now)
{
    _state   = Opening;
    _capture = None;
    _last    = now;
    _motion  = motion;
    _motion.SetTarget(1000);
}

bool Popup::close(uint32_t now)
{
    if (!active()) {
        return false;
    }
    _state = Closing;
    _last  = now;
    _motion.SetTarget(0);
    invalidatePreview();
    return true;
}

void Popup::follow(mcui::core::SpringState& spring, uint32_t now) const
{
    spring.SetTarget(_motion.target);
    spring.Step(now - _last, _popup_spring);
}

bool Popup::update(uint32_t now)
{
    if (_state != Opening && _state != Closing) {
        return false;
    }
    const bool moving_out = _motion.velocity > 0;
    _motion.Step(now - _last, _popup_spring);
    _last = now;
    if (_state == Closing) {
        // A tap can reverse the spring within the first pixel while it is still moving out.
        if (_motion.value <= 0 || (!moving_out && _motion.value <= _popup_spring.rest_epsilon)) {
            _motion.SnapTo(0);
            _state = Closed;
        }
    } else if (!_motion.active && _capture == None) {
        // Do not start the device while a dismissal is still held down.
        if (!_style.retainPreview) {
            invalidatePreview();
        }
        _state = Open;
    }
    return true;
}

Rect Popup::bounds(Rect target) const
{
    const auto blend = [&](int a, int b) { return int16_t(std::lround(a + (b - a) * _motion.value / 1000)); };
    const auto a     = _style.source;
    const auto b     = target.Empty() ? _style.target : target;
    return {blend(a.x, b.x), blend(a.y, b.y), blend(a.width, b.width), blend(a.height, b.height)};
}

Point Popup::offset(Rect target) const
{
    if (target.Empty()) {
        target = _style.target;
    }
    const auto box = bounds(target);
    return {int16_t(box.x + box.width / 2 - target.x - target.width / 2),
            int16_t(box.y + box.height / 2 - target.y - target.height / 2)};
}

Point Popup::pressOffset(const hal::Input& event) const
{
    if (auto shape = warp()) {
        const bool second = !_style.secondary.Empty() && !shape.contains(event.x, event.y);
        if (second) shape = warp(true);
        const auto point = shape.contentPoint(event.x, event.y, second ? _style.secondary : _style.target);
        return {int16_t(event.x - point.x), int16_t(event.y - point.y)};
    }
    if (!_style.secondary.Empty() && !contains(bounds(), event)) return offset(_style.secondary);
    return offset();
}

Popup::Target Popup::target(const hal::Input& event, Hit hit) const
{
    if (!active() || hit == Hit::ExtraContent) {
        return None;
    }
    // The expanding surface can still cover the tap that launched it.
    if (_state == Opening && hit == Hit::Trigger) {
        return Background;
    }
    if (const auto shape = warp()) {
        if (_style.closeDot) {
            const auto p = shape.contentPoint(event.x, event.y, _style.target);
            if (std::abs(p.x - (_style.target.Right() - 30)) < 40 && std::abs(p.y - (_style.target.y + 26)) < 40)
                return Dot;
        }
        if (!shape.contains(event.x, event.y)) {
            const auto second = warp(true);
            if (!second || !second.contains(event.x, event.y)) return Background;
        }
        return openingSkeleton() ? Consume : None;
    }
    auto box = bounds();
    if (_style.closeDot && contains({int16_t(box.Right() - 70), int16_t(box.y - 14), 80, 80}, event)) {
        return Dot;
    }
    if (!contains(box, event) && (_style.secondary.Empty() || !contains(bounds(_style.secondary), event)))
        return Background;
    return openingSkeleton() ? Consume : None;
}

bool Popup::intercept(const hal::Input& event, Hit hit)
{
    if (event.kind == hal::Input::Down) {
        _capture = target(event, hit);
        _down    = {event.x, event.y};
    }
    if (_capture == None) {
        return false;
    }
    // A moving edge passing under a stationary finger must not steal its tap.
    if ((std::abs(event.x - _down.x) > 6 || std::abs(event.y - _down.y) > 6) && target(event, hit) != _capture) {
        _capture = Consume;
    }
    if (event.kind == hal::Input::Up || event.kind == hal::Input::Cancel) {
        const auto previous = std::exchange(_capture, None);
        if (event.kind == hal::Input::Up && (previous == Dot || previous == Background)) {
            close(event.timeMs);
        }
    }
    return true;
}

uint8_t Popup::opacity() const
{
    return uint8_t(255 * std::clamp(_motion.value / 120.f, 0.f, 1.f));
}

bool Popup::draw(Canvas& canvas, uint32_t id, const Snapshot::Paint& content, bool secondary) const
{
    if (_state == Closed) return true;

    const auto target  = secondary ? _style.secondary : _style.target;
    auto& preview      = _previews[secondary];
    const auto opacity = this->opacity();
    // Bake on the near-invisible launch sample without submitting an empty
    // card. During the fade, avoid blending an entire RGB565 preview.
    if (opacity < 16 && openingSkeleton()) {
#ifdef TAB5_DEVICE_DISPLAY
        if (content && deferPreview(canvas, content, secondary)) return true;
#endif
        if (content) preview.freeze(canvas, target, _style.fill, content);
        return true;
    }
    auto& layer      = _layers[secondary];
    const auto shape = warp(secondary);
#ifdef TAB5_DEVICE_DISPLAY
    if (shape && layer.pixels && drawWarped(canvas, id, content, shape, secondary)) return true;
#else
    if (shape) return drawWarped(canvas, id, content, shape, secondary);
    if (!layer.source.empty()) layer = {};
#endif
    const auto box = bounds(target);
    auto fill      = Color::FromHex(_style.fill);
    auto border    = Color::FromHex(_style.border);
    fill.a = border.a = opacity;
    if (!canvas.RoundRect(id, box, cardRadius, fill, 1, border)) {
        return false;
    }

    if (_state == Closing || openingSkeleton()) {
        return !content || drawSkeleton(canvas, id, box, secondary, opacity);
    }

    if (content) {
        if (_state == Open && !preview.ready()) {
            if (!content(canvas, target)) {
                return false;
            }
        } else {
            if (!canvas.PushClip({int16_t(box.x + contentInset), int16_t(box.y + contentInset),
                                  int16_t(box.width - 2 * contentInset), int16_t(box.height - 2 * contentInset)})) {
                return false;
            }
            const bool ok = preview.draw(canvas, id + 2, target, offset(target), opacity, _style.fill, content);
            canvas.PopClip();
            if (!ok) {
                return false;
            }
        }
    }

    if (_style.closeDot && box.width >= 60 && box.height >= 52) {
        auto color = Color::FromHex(0xff5f57);
        color.a    = opacity;
        return canvas.RoundRect(id + 1, {int16_t(box.Right() - 40), int16_t(box.y + 16), 20, 20}, 10, color);
    }
    return true;
}

Rect Notices::Item::bounds() const
{
    const auto width = int16_t(std::lround(w.value));
    return {int16_t(364 - width / 2), int16_t(std::lround(y.value)), width, 80};
}

void Notices::Item::close()
{
    closing = true;
    y.SetTarget(-100);
    w.SetTarget(320);
}

void Notices::stack()
{
    int depth = 0;
    for (size_t i = _count; i > 0; --i) {
        auto& item = _items[i - 1];
        if (item.closing) {
            continue;
        }
        item.y.SetTarget(16 + depth * (12 - 2 * depth));
        item.w.SetTarget(640 - depth * 40);
        ++depth;
    }
}

void Notices::show(std::string message, uint32_t now, uint32_t duration)
{
    if (message.empty()) {
        return;
    }
    if (_count == _items.size()) {
        std::move(_items.begin() + 1, _items.end(), _items.begin());
        --_count;
    }
    auto& item = _items[_count++];
    item       = {};
    if (++_key == 0) {
        ++_key;
    }
    item.key      = _key;
    item.last     = now;
    item.width    = Montserrat24.MeasureText(message.data(), message.size()).width;
    item.message  = std::move(message);
    item.duration = duration;
    if (item.width > 580) {
        item.duration = std::max<uint32_t>(duration, 1200 + (item.width - 580) * 12);
    }
    item.y.SnapTo(-100);
    item.w.SnapTo(320);
    stack();
}

bool Notices::update(uint32_t now)
{
    bool changed = false;
    for (size_t i = 0; i < _count;) {
        auto& item       = _items[i];
        const auto delta = now - item.last;
        item.last        = now;
        changed |= item.y.Step(delta, _notice_spring);
        changed |= item.w.Step(delta, _notice_spring);
        if (item.closing && !item.y.active && !item.w.active) {
            std::move(_items.begin() + i + 1, _items.begin() + _count, _items.begin() + i);
            _items[--_count] = {};
            stack();
            changed = true;
            continue;
        }
        if (!item.closing) {
            if (!item.settled && !item.y.active && !item.w.active) {
                item.settled = true;
                item.opened  = now;
            }
            if (item.settled) {
                const auto elapsed = now - item.opened;
                if (elapsed >= item.duration) {
                    item.close();
                    changed = true;
                } else if (item.width > 580 && elapsed > 600) {
                    const auto offset = std::min<int>((elapsed - 600) / 12, item.width - 580);
                    changed |= std::exchange(item.offset, offset) != offset;
                }
            }
        }
        ++i;
    }
    return changed;
}

uint32_t Notices::hit(const hal::Input& event) const
{
    for (size_t i = _count; i > 0; --i) {
        if (contains(_items[i - 1].bounds(), event)) {
            return _items[i - 1].key;
        }
    }
    return 0;
}

bool Notices::intercept(const hal::Input& event)
{
    const auto key = hit(event);
    if (event.kind == hal::Input::Down) {
        _capture = key;
        _dragged = false;
    }
    if (!_capture) {
        return false;
    }
    if (event.kind == hal::Input::Move && key != _capture) {
        _dragged = true;
    }
    if (event.kind == hal::Input::Up || event.kind == hal::Input::Cancel) {
        if (!_dragged && event.kind == hal::Input::Up && key == _capture) {
            for (auto& item : _items) {
                if (item.key == key) {
                    item.close();
                }
            }
        }
        _capture = 0;
    }
    return true;
}

bool Notices::draw(Canvas& canvas) const
{
    for (size_t i = 0; i < _count; ++i) {
        const auto& item = _items[i];
        const auto box   = item.bounds();
        if (box.Bottom() <= 0) {
            continue;
        }
        const auto id = uint32_t(0xff0000 + i * 2);
        if (!canvas.RoundRect(id, box, 24, Color::FromHex(0x383838), 1, Color::FromHex(0x222222))) {
            return false;
        }
        const auto width = int16_t(std::min<int>(580, box.width - 24));
        const Rect clip{int16_t(364 - width / 2), box.y, width, box.height};
        if (!canvas.PushClip(clip)) {
            return false;
        }
        const int x   = item.width > 580 ? 74 - item.offset : 364 - item.width / 2;
        const bool ok = label(canvas, id + 1, x, box.y + 40, item.message, Montserrat24, 0xf4f3f3, Align::Left);
        canvas.PopClip();
        if (!ok) {
            return false;
        }
    }
    return true;
}

}  // namespace tab5
