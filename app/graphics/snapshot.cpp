#include "snapshot.h"
#include <mooncake_ui/render/frame_arena.h>
#include <mooncake_ui/render/software_rasterizer.h>
#include <new>

namespace tab5 {

using namespace mcui::render;

std::unique_ptr<uint16_t[]> Snapshot::rasterize(const DisplayList& list, Rect target, uint32_t fill)
{
    std::unique_ptr<uint16_t[]> pixels(new (std::nothrow) uint16_t[target.Area()]);
    if (!pixels) return {};
    const auto surface =
        Surface::FromBytes(pixels.get(), target.width, target.height, target.width * 2, PixelFormat::kRgb565);
    const Point origin{target.x, target.y};
    SoftwareRasterizer raster;
    raster.FillRectRaw(surface, origin, target, Color::FromHex(fill), nullptr);
    for (size_t i = 0; i < list.Count(); ++i) {
        const auto& cmd = list.Data()[i];
        raster.Draw(surface, origin, cmd.clip, cmd, nullptr);
    }
    raster.FinishSurface(surface);
    return pixels;
}

bool Snapshot::capture(Rect target, uint32_t fill, const Paint& paint, FrameArena* arena)
{
    // Keep the temporary display list off the device task's stack.
    using Commands = StaticDisplayList<512>;
    std::unique_ptr<Commands> commands(new (std::nothrow) Commands);
    if (!commands) {
        return false;
    }

    auto& list = commands->List();
    Canvas canvas(list, target, arena);
    if (!paint(canvas, target) || canvas.TruncatedTextCount() || canvas.IgnoredTransformCount()) {
        return false;
    }
    auto pixels = rasterize(list, target, fill);
    if (!pixels) return false;
    // The compositor can see the same allocation address on consecutive cards.
    static uint32_t version = 0;
    _version                = ++version;
    _pixels                 = std::move(pixels);
    return true;
}

const uint16_t* Snapshot::freeze(Canvas& canvas, Rect target, uint32_t fill, const Paint& paint)
{
    if (!_attempted) {
        _attempted            = true;
        auto* arena           = canvas.GetFrameArena();
        const auto checkpoint = arena ? arena->Checkpoint() : 0;
        capture(target, fill, paint, arena);
        if (arena) {
            arena->Rollback(checkpoint);
        }
    }
    return _pixels.get();
}

bool Snapshot::draw(Canvas& canvas, uint32_t id, Rect target, Point offset, uint8_t opacity, uint32_t fill,
                    const Paint& paint)
{
    if (const auto* pixels = freeze(canvas, target, fill, paint)) {
        auto source = SurfaceView::FromRgb565(pixels, target.width, target.height, target.width);
        auto shift  = Matrix2D::Translate(target.x + offset.x, target.y + offset.y);
        return canvas.BlitTransform(id, source, shift, SampleMode::kNearest, _version, BlendMode::kSrcOver, opacity);
    }

    // Low memory: replay the same frozen state without a pixel cache.
    if (!canvas.PushTransform(Matrix2D::Translate(offset.x, offset.y))) {
        return false;
    }
    const bool ok = paint(canvas, target);
    canvas.PopTransform();
    return ok;
}

}  // namespace tab5
