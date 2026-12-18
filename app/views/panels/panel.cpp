#include "panel.h"
#include <audio/tones.h>

namespace tab5 {

Panel::Panel(hal::HalBase& devices, Notices& notices, PopupStyle style, uint32_t now, const char* title)
    : _devices(devices), _notices(notices), _title(title)
{
    _popup.open(style, now);
    audio::play_next_tone_progression();
}

void Panel::dismiss(uint32_t now)
{
    _is_pressed = false;
    onClose(now);
}

void Panel::close(uint32_t now)
{
    if (_popup.close(now)) {
        dismiss(now);
    }
}

void Panel::ensureStarted(uint32_t now)
{
    // A visible control may need the device before the spring comes to rest.
    if (!_started) {
        _started = true;
        onOpen(now, _wall_time);
    }
}

void Panel::input(const hal::Input& raw, bool repeat)
{
    if (!_popup.active()) {
        return;
    }
    auto hit = containsExtraArea(raw) ? Popup::Hit::ExtraContent : Popup::Hit::Bounds;
    if (repeat && _popup.state() == Popup::Opening) {
        hit = Popup::Hit::Trigger;
    }
    if (_popup.intercept(raw, hit)) {
        if (_popup.state() == Popup::Closing) {
            dismiss(raw.timeMs);
        }
        return;
    }

    if (raw.kind == hal::Input::Down) {
        // Pin the whole gesture to the content that was under the finger.
        _popup.beginInteraction();
        _press_offset = contentOffset(raw);
    }
    auto event = raw;
    event.x -= _press_offset.x;
    event.y -= _press_offset.y;
    if (event.kind == hal::Input::Down) {
        _press_start = event;
        _is_pressed  = true;
        _has_moved   = false;
        onPress(event);
    } else if (_is_pressed && event.kind == hal::Input::Cancel) {
        _is_pressed = false;
        onRelease(event);
    } else if (_is_pressed && (event.kind == hal::Input::Move || event.kind == hal::Input::Up)) {
        _has_moved |= std::abs(event.y - _press_start.y) > 6 || std::abs(event.x - _press_start.x) > 6;
        if (_has_moved) {
            onDrag(event);
            _popup.invalidatePreview();
        }
        if (event.kind == hal::Input::Up) {
            _is_pressed = false;
            onRelease(event);
            if (!_has_moved) {
                onClick(event);
                _popup.invalidatePreview();
            }
        }
    }
}

bool Panel::update(uint32_t now, std::time_t wallTime)
{
    _wall_time   = wallTime;
    bool changed = _popup.update(now);
    if (_popup.state() == Popup::Open) {
        if (_started) {
            changed |= onUpdate(now);
        } else {
            ensureStarted(now);
        }
    }
    return changed;
}

bool Panel::draw(mcui::render::Canvas& canvas) const
{
    return _popup.draw(canvas, 200, [this](mcui::render::Canvas& body, auto box) {
        if (_title && !label(body, 202, box.x + box.width / 2, box.y + 26, _title, Montserrat18, 0xd8d8d8)) {
            return false;
        }
        return onDraw(body);
    });
}

}  // namespace tab5
