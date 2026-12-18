#pragma once

#include <mooncake_ui/render/canvas.h>
#include <functional>
#include <memory>

namespace tab5 {

// A single frozen RGB565 layer. The painter uses the same screen coordinates
// as the live view. Its commands and strings are consumed before capture returns.
class Snapshot {
public:
    using Paint = std::function<bool(mcui::render::Canvas&, mcui::render::Rect)>;

    // Rasterize an independent list without publishing a preview version.
    static std::unique_ptr<uint16_t[]> rasterize(const mcui::render::DisplayList& list, mcui::render::Rect target,
                                                 uint32_t fill);

    bool ready() const
    {
        return _pixels != nullptr;
    }

    bool draw(mcui::render::Canvas& canvas, uint32_t id, mcui::render::Rect target, mcui::render::Point offset,
              uint8_t opacity, uint32_t fill, const Paint& paint);
    const uint16_t* freeze(mcui::render::Canvas& canvas, mcui::render::Rect target, uint32_t fill, const Paint& paint);

private:
    bool capture(mcui::render::Rect target, uint32_t fill, const Paint& paint, mcui::render::FrameArena* arena);

    std::unique_ptr<uint16_t[]> _pixels;
    uint32_t _version = 0;
    bool _attempted   = false;
};

}  // namespace tab5
