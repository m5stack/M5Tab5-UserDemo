#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <utility>

namespace hal {

// The camera writes mirrored RGB565 directly into these buffers. Each session
// allocates two slots up front. Passing a frame needs no allocation.
using CameraBuffer = std::unique_ptr<uint16_t, void (*)(void*)>;

class CameraFrame {
public:
    CameraFrame()                              = default;
    CameraFrame(const CameraFrame&)            = delete;
    CameraFrame& operator=(const CameraFrame&) = delete;
    CameraFrame(CameraFrame&& other) noexcept  = default;

    CameraFrame& operator=(CameraFrame&& other) noexcept
    {
        if (this != &other) {
            release();
            _slot = std::move(other._slot);
        }
        return *this;
    }

    ~CameraFrame()
    {
        release();
    }

    explicit operator bool() const
    {
        return bool(_slot);
    }

    const uint16_t* pixels() const
    {
        return _slot ? _slot->data.get() : nullptr;
    }

    uint32_t session() const
    {
        return _slot ? _slot->session : 0;
    }

    uint32_t sequence() const
    {
        return _slot ? _slot->sequence : 0;
    }

    static constexpr int width       = 1280;
    static constexpr int height      = 720;
    static constexpr int strideBytes = width * sizeof(uint16_t);
    static constexpr size_t bytes    = height * strideBytes;

private:
    friend class CameraFrames;

    struct Slot {
        Slot(uint32_t id, CameraBuffer pixels) : session(id), data(std::move(pixels))
        {
        }

        const uint32_t session;
        CameraBuffer data;
        uint32_t sequence = 0;
        std::atomic<bool> reading{false};
    };

    explicit CameraFrame(std::shared_ptr<Slot> slot) : _slot(std::move(slot))
    {
        _slot->reading.store(true, std::memory_order_release);
    }

    void release()
    {
        if (_slot) {
            _slot->reading.store(false, std::memory_order_release);
        }
    }

    std::shared_ptr<Slot> _slot;
};

// Single producer. A session is never restarted. Stop revokes publication
// immediately, even if a blocking mirror operation still owns the write slot.
class CameraFrames {
public:
    CameraFrames(uint32_t id, CameraBuffer first, CameraBuffer second)
        : _slots{std::make_shared<Slot>(id, std::move(first)), std::make_shared<Slot>(id, std::move(second))}
    {
    }

    uint16_t* beginWrite()
    {
        std::lock_guard lock(_mutex);
        if (_stopped || _writing) {
            return nullptr;
        }
        for (auto& slot : _slots) {
            if (slot == _ready || slot->reading.load(std::memory_order_acquire)) {
                continue;
            }
            _writing = slot;
            return slot->data.get();
        }
        return nullptr;
    }

    bool publish()
    {
        std::lock_guard lock(_mutex);
        auto completed = std::move(_writing);
        if (_stopped || !completed) {
            return false;
        }
        completed->sequence = ++_sequence;
        _ready              = std::move(completed);
        return true;
    }

    CameraFrame take()
    {
        std::lock_guard lock(_mutex);
        if (!_ready) {
            return {};
        }
        return CameraFrame(std::move(_ready));
    }

    void stop()
    {
        std::lock_guard lock(_mutex);
        _stopped = true;
        _ready   = nullptr;
    }

private:
    using Slot = CameraFrame::Slot;
    std::array<std::shared_ptr<Slot>, 2> _slots;
    std::mutex _mutex;
    std::shared_ptr<Slot> _writing;
    std::shared_ptr<Slot> _ready;
    uint32_t _sequence = 0;
    bool _stopped      = false;
};

}  // namespace hal
