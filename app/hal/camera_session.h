#pragma once

#include "camera.h"

namespace hal {

// Exactly one producer owns setup, streaming and teardown. Stopping revokes
// publication immediately. Only the matching producer can complete teardown.
class CameraSession {
public:
    uint32_t start()
    {
        std::lock_guard lock(_mutex);
        if (busy()) {
            return 0;
        }
        _state = State::Starting;
        if (++_id == 0) {
            ++_id;
        }
        return _id;
    }

    // The producer may keep this pointer until finish(id), even across stop().
    CameraFrames* stream(uint32_t id, CameraBuffer first, CameraBuffer second)
    {
        std::lock_guard lock(_mutex);
        if (id != _id || _state != State::Starting || !first || !second) {
            return nullptr;
        }
        _frames = std::make_unique<CameraFrames>(id, std::move(first), std::move(second));
        _state  = State::Streaming;
        return _frames.get();
    }

    CameraFrame take()
    {
        std::lock_guard lock(_mutex);
        return _state == State::Streaming ? _frames->take() : CameraFrame{};
    }

    bool stop(uint32_t id = 0)
    {
        std::lock_guard lock(_mutex);
        if ((id && id != _id) || !running()) {
            return false;
        }
        _state = State::Stopping;
        if (_frames) {
            _frames->stop();
        }
        return true;
    }

    bool stopping(uint32_t id) const
    {
        std::lock_guard lock(_mutex);
        return id != _id || !running();
    }

    bool finish(uint32_t id, bool success)
    {
        std::lock_guard lock(_mutex);
        if (id != _id || !busy()) {
            return false;
        }
        if (_frames) {
            _frames->stop();
        }
        _frames.reset();
        _state = success ? State::Closed : State::Failed;
        return true;
    }

    bool active() const
    {
        std::lock_guard lock(_mutex);
        return busy();
    }

    bool failed() const
    {
        std::lock_guard lock(_mutex);
        return _state == State::Failed;
    }

private:
    bool running() const
    {
        return _state == State::Starting || _state == State::Streaming;
    }

    bool busy() const
    {
        return running() || _state == State::Stopping;
    }

    enum class State { Closed, Starting, Streaming, Stopping, Failed };
    mutable std::mutex _mutex;
    State _state = State::Closed;
    uint32_t _id = 0;
    std::unique_ptr<CameraFrames> _frames;
};
}  // namespace hal
