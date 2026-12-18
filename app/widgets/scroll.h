#pragma once

#include <hal/input.h>
#include <mooncake_ui/core/animator.h>
#include <mooncake_ui/render/canvas.h>
#include <algorithm>
#include <cmath>

namespace tab5 {

class ListScroll {
public:
    void setRange(int maxX, int maxY);
    // A press that stops motion belongs to the list, even over a button.
    bool press(const hal::Input& event);
    void drag(const hal::Input& event);
    void release(const hal::Input& event);
    bool update(uint32_t now);

    int x() const
    {
        return std::lround(_x.offset);
    }

    int y() const
    {
        return std::lround(_y.offset);
    }

private:
    mcui::core::ScrollState _x, _y;
    hal::Input _last{};
    bool _horizontal = false;
    float _velocity  = 0;
    uint32_t _tick   = 0;
};

inline bool scrollbar(mcui::render::Canvas& canvas, uint32_t id, mcui::render::Rect box, int height, int offset,
                      int endInset = 6)
{
    const int track = box.height - 2 * endInset;
    if (height <= box.height || track < 12) {
        return true;
    }
    const int size = std::max(12, int(track * int64_t(box.height) / height));
    offset         = std::clamp(offset, 0, height - box.height);
    const int top  = box.y + endInset + (track - size) * int64_t(offset) / (height - box.height);
    return canvas.RoundRect(id, {int16_t(box.Right() - 10), int16_t(top), 4, int16_t(size)}, 2,
                            mcui::render::Color::FromHex(0x515151));
}

}  // namespace tab5
