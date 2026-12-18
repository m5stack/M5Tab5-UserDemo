#include <hal/camera_session.h>
#include <frame_pool.h>
#include <latch>
#include <algorithm>
#include <atomic>
#include <thread>
#include <cstdio>

using namespace hal;
static std::atomic<int> allocated = 0;
static CameraBuffer buffer()
{
    ++allocated;
    return {new uint16_t[CameraFrame::bytes / 2], [](void* data) {
                delete[] static_cast<uint16_t*>(data);
                --allocated;
            }};
}

static bool write(CameraFrames& pool, uint16_t value)
{
    auto* data = pool.beginWrite();
    if (!data) return false;
    std::fill_n(data, CameraFrame::bytes / 2, value);
    return pool.publish();
}

static bool solid(const CameraFrame& frame)
{
    return std::all_of(frame.pixels(), frame.pixels() + CameraFrame::bytes / 2,
                       [&](auto v) { return v == frame.sequence(); });
}

static int reuse()
{
    using tab5::FramePool;
    static_assert(FramePool::bytes == CameraFrame::bytes);
    FramePool::prepare();
    auto card = FramePool::borrow();
    auto mask = FramePool::borrow();
    if (!card || !mask || card == mask || FramePool::borrow()) return 40;
    auto* first  = card.get();
    auto* second = mask.get();
    if (uintptr_t(first) % 128 || uintptr_t(second) % 128) return 41;
    card.reset();
    mask.reset();

    CameraSession session;
    auto id    = session.start();
    auto front = FramePool::acquire();
    auto back  = FramePool::acquire();
    if (front.get() != first || back.get() != second) return 42;
    auto* stream = session.stream(id, std::move(front), std::move(back));
    if (!stream || !write(*stream, 1)) return 43;
    auto held = session.take();
    if (!held || !session.stop() || FramePool::borrow()) return 44;
    auto overlap = FramePool::acquire();
    if (!overlap || overlap.get() == first || overlap.get() == second) return 45;
    if (!session.finish(id, true)) return 46;
    auto free = FramePool::borrow();
    if (free.get() != second || FramePool::borrow() || !solid(held)) return 47;
    held = {};
    return FramePool::borrow().get() == first ? 0 : 48;
}

static int lifecycle()
{
    CameraSession camera;
    auto first = camera.start();
    if (!first || !camera.active() || camera.start() || camera.take()) return 20;
    if (!camera.stop() || camera.stop() || camera.start() || !camera.stopping(first)) return 21;
    if (camera.stream(first, buffer(), buffer())) return 22;
    if (allocated || !camera.finish(first, true) || camera.active()) return 35;

    auto failed = camera.start();
    if (camera.stream(failed, buffer(), CameraBuffer(nullptr, std::free))) return 23;
    if (!camera.finish(failed, false) || !camera.failed() || camera.active() || allocated) return 24;

    auto retry   = camera.start();
    auto* stream = camera.stream(retry, buffer(), buffer());
    if (camera.failed() || !stream || !write(*stream, 1)) return 25;
    auto held = camera.take();
    if (!held || held.session() != retry || !solid(held)) return 26;
    // The UI stops while the producer still owns the second slot. Neither
    // waits for the borrowed frame or the delayed mirror operation.
    std::latch writing(1), complete(1);
    bool late = true;
    std::thread producer([&] {
        auto* data = stream->beginWrite();
        writing.count_down();
        complete.wait();
        if (!data) return;
        data[0] = 42;
        late    = stream->publish();
    });
    writing.wait();
    bool stopped = camera.stop() && !camera.stop() && !camera.start() && !camera.take();
    complete.count_down();
    producer.join();
    if (!stopped || late || !camera.finish(retry, true) || !solid(held) || allocated != 1) return 27;

    auto next = camera.start();
    if (next == retry || camera.finish(retry, false) || camera.stop(retry) || camera.stopping(next)) return 28;
    stream = camera.stream(next, buffer(), buffer());
    if (!stream || !stream->beginWrite() || camera.take()) return 29;
    // Simulate a failed PPA write. Its unfinished slot must not be delivered.
    if (!camera.stop(next) || camera.take() || !camera.finish(next, false) || !camera.failed()) return 30;
    if (!solid(held) || held.session() != retry || allocated != 1) return 31;
    held = {};

    for (int i = 0; i < 20; ++i) {
        auto id = camera.start();
        stream  = camera.stream(id, buffer(), buffer());
        if (!stream || !write(*stream, 1)) return 32;
        auto fresh = camera.take();
        if (!fresh || !solid(fresh) || fresh.session() != id || !camera.stop() || !camera.finish(id, true)) return 33;
    }
    return allocated || camera.active() || camera.failed() ? 34 : 0;
}

int main()
{
    CameraFrame held;
    {
        CameraFrames first(1, buffer(), buffer());
        first.stop();
        first.stop();
        if (first.beginWrite() || first.take() || first.publish()) return 1;
    }
    if (allocated) return 2;
    {
        CameraFrames frames(2, buffer(), buffer());
        if (!write(frames, 1) || !write(frames, 2)) return 3;
        held = frames.take();
        if (!held || held.sequence() != 2 || held.session() != 2 || !solid(held) || frames.take()) return 4;
        auto* address = held.pixels();
        if (!write(frames, 3) || frames.beginWrite() || !solid(held)) return 5;
        auto next = frames.take();
        if (!next || frames.beginWrite() || !solid(next)) return 6;
        held = {};
        if (!write(frames, 4)) return 7;
        held = frames.take();
        if (!held || held.pixels() != address || !solid(held)) return 8;
        next = {};
        if (!frames.beginWrite()) return 9;
        frames.stop();
        if (frames.publish() || frames.take()) return 10;
    }
    if (allocated != 1 || !solid(held)) return 11;
    {
        CameraFrames frames(3, buffer(), buffer());
        if (frames.take() || held.session() != 2) return 12;
        held = {};
        std::atomic<bool> done{false};
        std::thread producer([&] {
            for (uint16_t i = 1; i <= 120; ++i) {
                while (!write(frames, i)) std::this_thread::yield();
            }
            done = true;
        });
        uint32_t last = 0;
        bool valid    = true;
        do {
            auto frame = frames.take();
            if (!frame) {
                std::this_thread::yield();
                continue;
            }
            valid &= frame.session() == 3 && frame.sequence() > last && solid(frame);
            last = frame.sequence();
        } while (!done.load() || last < 120);
        producer.join();
        if (!valid || last != 120) return 13;
    }
    if (allocated) return 14;
    if (int error = reuse()) return error;
    return lifecycle();
}
