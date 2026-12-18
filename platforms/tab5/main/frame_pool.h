#pragma once

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <memory>
#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif

namespace tab5 {

// The moving card and the camera use the same two DMA-capable frame slots.
// A slot can outlive its camera session while a reader is displaying a frame.
class FramePool {
public:
    static constexpr size_t bytes = 1280 * 720 * sizeof(uint16_t);
    using Buffer                  = std::unique_ptr<uint16_t, void (*)(void*)>;

    // After the boot animation, before the first popup or camera session.
    static void prepare()
    {
        for (auto& slot : slots)
            if (!slot) slot = allocate();
    }

    static Buffer borrow()
    {
        for (size_t i = 0; i < 2; ++i) {
            if (slots[i] && !busy[i].test_and_set(std::memory_order_acquire)) return {slots[i], release};
        }
        return {nullptr, release};
    }

    // A close can overlap the producer draining its last camera frame.
    static Buffer acquire()
    {
        auto buffer = borrow();
        if (buffer) return buffer;
        return {allocate(), std::free};
    }

private:
    static inline uint16_t* slots[2]{};
    static inline std::atomic_flag busy[2]{};

    static uint16_t* allocate()
    {
#ifdef ESP_PLATFORM
        return static_cast<uint16_t*>(heap_caps_aligned_alloc(128, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA));
#else
        return static_cast<uint16_t*>(std::aligned_alloc(128, bytes));
#endif
    }

    static void release(void* pixels)
    {
        busy[pixels != slots[0]].clear(std::memory_order_release);
    }
};

}  // namespace tab5
