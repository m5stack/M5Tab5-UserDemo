#pragma once

#ifdef ESP_PLATFORM
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#endif

namespace tab5 {

// Only the UI task submits work. Join before the PPA reads the mask or
// MooncakeUI consumes the completed card. No queue of stale animation frames.
class WarpWork {
public:
    template <class Draw>
    static void split(int first, int last, int alignment, Draw draw, int minimum = 128)
    {
        int mid = (first + last + alignment) / (2 * alignment) * alignment;
        if (mid <= first || mid >= last || last - first < minimum) {
            draw(first, last);
            return;
        }
#ifdef ESP_PLATFORM
        auto& other = worker();
        if (!other.task) {
            draw(first, last);
            return;
        }
        auto right    = [&] { draw(mid, last); };
        other.context = &right;
        other.invoke  = [](void* ctx) { (*static_cast<decltype(right)*>(ctx))(); };
        xTaskNotifyGive(other.task);
        draw(first, mid);
        xSemaphoreTake(other.done, portMAX_DELAY);
#else
        draw(first, mid);
        draw(mid, last);
#endif
    }

#ifdef ESP_PLATFORM
private:
    TaskHandle_t task      = nullptr;
    SemaphoreHandle_t done = xSemaphoreCreateBinary();
    void* context          = nullptr;
    void (*invoke)(void*)  = nullptr;

    static WarpWork& worker()
    {
        static WarpWork instance;
        return instance;
    }
    WarpWork()
    {
        if (!done) return;
        auto run = [](void* arg) {
            auto& self = *static_cast<WarpWork*>(arg);
            for (;;) {
                ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
                self.invoke(self.context);
                xSemaphoreGive(self.done);
            }
        };
        if (xTaskCreatePinnedToCore(run, "card", 4096, this, 2, &task, 1) != pdPASS) {
            vSemaphoreDelete(done);
            task = nullptr;
        }
    }
#endif
};

}  // namespace tab5
