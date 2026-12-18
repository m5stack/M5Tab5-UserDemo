#pragma once

#include <hal/input.h>
#include <algorithm>
#include <array>
#include <mutex>

namespace tab5 {

// The pointer that started a drag keeps it until release or cancellation.
// HID reports may arrive on a different task while the UI reads touch.
class PointerInput final : public hal::InputSource {
public:
    struct Contact {
        int16_t x = 0;
        int16_t y = 0;
        bool down = false;
    };

    void resetContacts()
    {
        std::lock_guard guard(_lock);
        if (_contacts[0].down || _contacts[1].down) _touch.down = true;
        _contacts = {};
    }

    // Neither touch driver exposes tracking IDs. Match the two possible
    // assignments by distance, including when contact zero lifts first.
    void contacts(uint32_t now, std::array<Contact, 2> frame)
    {
        std::lock_guard guard(_lock);
        constexpr int limit = 145 * 145;
        auto cost           = [](Contact a, Contact b) {
            if (!a.down || !b.down) return a.down == b.down ? 0 : limit;
            const int dx = a.x - b.x, dy = a.y - b.y;
            return std::min(dx * dx + dy * dy, 2 * limit);
        };
        if (cost(_contacts[0], frame[1]) + cost(_contacts[1], frame[0]) <
            cost(_contacts[0], frame[0]) + cost(_contacts[1], frame[1]))
            std::swap(frame[0], frame[1]);
        for (uint8_t i = 0; i < 2; ++i) {
            const auto a = _contacts[i], b = frame[i];
            const bool same = a.down && b.down && cost(a, b) < limit;
            if (a.down && !same) push({hal::Input::Up, now, a.x, a.y, i});
            if (b.down && !same) push({hal::Input::Down, now, b.x, b.y, i});
            if (same && (a.x != b.x || a.y != b.y)) push({hal::Input::Move, now, b.x, b.y, i});
        }
        _contacts = frame;
    }
    bool poll(hal::Input& event) override
    {
        std::lock_guard guard(_lock);
        if (!_count) {
            return false;
        }
        event = _queue[_head];
        _head = (_head + 1) % _queue.size();
        --_count;
        return true;
    }

    void touch(uint32_t now, bool pressed, uint16_t rawX = 0, uint16_t rawY = 0)
    {
        std::lock_guard guard(_lock);
        if (_wake != Awake) {
            if (_wake == Release && !pressed) {
                _wake = Press;
            } else if (_wake == Press && pressed) {
                _wake = Lift;
            } else if (_wake == Lift && !pressed) {
                _wake = Ready;
            }
            return;
        }
        if (pressed && (rawX >= 720 || rawY >= 1280)) {
            cancel(now, _touch);
            _touch.down = true;  // Wait for a real release before accepting another press.
            return;
        }
        update(now, _touch, pressed, pressed ? 1279 - rawY : _touch.x, pressed ? rawX : _touch.y);
    }

    void touchError(uint32_t now)
    {
        std::lock_guard guard(_lock);
        cancel(now, _touch);
    }

    void mouse(uint32_t now, int dx, int dy, bool left)
    {
        std::lock_guard guard(_lock);
        const int16_t x = std::clamp(_mouse.x + dx, 0, 1279);
        const int16_t y = std::clamp(_mouse.y + dy, 0, 719);
        if (_wake != Awake) {
            _mouse = {x, y, left};
        } else {
            if (!_mouse_connected || x != _mouse.x || y != _mouse.y) {
                push({hal::Input::Cursor, now, x, y});
            }
            update(now, _mouse, left, x, y);
        }
        _mouse_connected = true;
    }

    void disconnect(uint32_t now)
    {
        std::lock_guard guard(_lock);
        cancel(now, _mouse);
        _mouse.down = false;
        if (_mouse_connected) {
            push({hal::Input::HideCursor, now});
        }
        _mouse_connected = false;
    }

    void suspend(uint32_t now)
    {
        std::lock_guard guard(_lock);
        _head = _count = 0;
        _owner         = nullptr;
        push({hal::Input::Cancel, now});
        _wake = Release;
    }

    bool wakeReady()
    {
        std::lock_guard guard(_lock);
        return _wake == Ready;
    }

    void resume(uint32_t now)
    {
        std::lock_guard guard(_lock);
        if (_wake != Ready) {
            return;
        }
        _touch.down = false;
        _wake       = Awake;
        if (_mouse_connected) {
            push({hal::Input::Cursor, now, _mouse.x, _mouse.y});
        }
    }

private:
    using Pointer = Contact;
    std::array<Contact, 2> _contacts{};

    void cancel(uint32_t now, Pointer& pointer)
    {
        if (_owner != &pointer) {
            return;
        }
        _owner = nullptr;
        push({hal::Input::Cancel, now});
    }

    void update(uint32_t now, Pointer& pointer, bool down, int16_t x, int16_t y)
    {
        const auto previous = pointer;
        pointer             = {x, y, down};
        if (!previous.down && down && !_owner) {
            _owner = &pointer;
            push({hal::Input::Down, now, x, y});
        } else if (_owner == &pointer) {
            if (!down) {
                _owner = nullptr;
                push({hal::Input::Up, now, x, y});
            } else if (previous.x != x || previous.y != y) {
                push({hal::Input::Move, now, x, y});
            }
        }
    }

    void push(hal::Input event)
    {
        if (_count == _queue.size()) {
            // Missing an edge must never turn an interrupted drag into a click.
            _owner           = nullptr;
            _head            = 0;
            _count           = 1;
            _queue[0]        = {hal::Input::Cancel, event.timeMs};
            _queue[_count++] = {_mouse_connected ? hal::Input::Cursor : hal::Input::HideCursor, event.timeMs, _mouse.x,
                                _mouse.y};
            if (event.kind != hal::Input::Cursor && event.kind != hal::Input::HideCursor) {
                return;
            }
        }
        _queue[(_head + _count++) % _queue.size()] = event;
    }

    enum Wake { Awake, Release, Press, Lift, Ready } _wake = Awake;

    std::mutex _lock;
    Pointer _mouse{640, 360};
    Pointer _touch;
    Pointer* _owner       = nullptr;
    bool _mouse_connected = false;
    std::array<hal::Input, 64> _queue{};
    size_t _head  = 0;
    size_t _count = 0;
};

}  // namespace tab5
