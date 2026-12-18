#include <graphics/card_contour.h>
#include <widgets/overlay.h>
#include <mooncake_ui/render/software_rasterizer.h>
#include <algorithm>
#include <cmath>
#ifdef TAB5_WEBGL
#include <web/popup.h>
#endif

namespace tab5 {
using namespace mcui::render;

namespace {
unsigned coverage(float distance)
{
    return unsigned(std::clamp(distance + .5f, 0.f, 1.f) * 256);
}

// The frozen preview is already in target coordinates. Expand it once
// without compositing a translated, opaque surface over an opaque fill.
uint32_t expand(uint16_t pixel)
{
    const unsigned r = pixel >> 11, g = (pixel >> 5) & 63, b = pixel & 31;
    return 0xff000000u | ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}

// Interpolate the two pairs of premultiplied channels in parallel.
uint32_t mix(uint32_t a, uint32_t b, unsigned weight)
{
    constexpr uint32_t mask = 0x00ff00ff;
    const auto pair         = [&](uint32_t u, uint32_t v) {
        return (((u & mask) * (256 - weight) + (v & mask) * weight + 0x00800080) >> 8) & mask;
    };
    return pair(a, b) | (pair(a >> 8, b >> 8) << 8);
}
}  // namespace

bool CardWarp::draw(Canvas& canvas, uint32_t id, Layer& layer, Rect target, uint8_t opacity) const
{
    const Rect dst = extent();
    const int w = target.width, h = target.height;
    const CardContour outer(*this);
    const int origin = horizontal ? dst.y : dst.x;
    if (layer.frame.empty()) layer.frame.reserve(target.Area());
    layer.frame.assign(dst.Area(), 0);
    for (int i = 0; i < (horizontal ? dst.width : dst.height); ++i) {
        const float pos   = (horizontal ? dst.x : dst.y) + i + .5f - axis.start;
        const float t     = pos / axis.size;
        const auto edge   = span(std::clamp(t, 0.f, 1.f));
        const int length  = horizontal ? dst.height : dst.width;
        const auto frame  = outer.row(pos, edge);
        const int first   = std::max(0, int(frame.left) - origin);
        const int last    = std::min(length, int(std::ceil(frame.right)) - origin);
        const float scale = (horizontal ? h : w) / edge.size;
        const float along = t * (horizontal ? w : h);
        for (int j = first; j < last; ++j) {
            const float cross  = origin + j + .5f;
            const float across = (cross - edge.start) * scale;
            const float x      = std::clamp((horizontal ? along : across) - .5f, 0.f, w - 1.f);
            const float y      = std::clamp((horizontal ? across : along) - .5f, 0.f, h - 1.f);
            const int ix = std::min(w - 2, int(x)), iy = std::min(h - 2, int(y));
            const auto* p = layer.source.data() + iy * w + ix;
            auto color    = p[0];
            if (color != p[1] || color != p[w] || color != p[w + 1]) {
                const unsigned fx = (x - ix) * 256, fy = (y - iy) * 256;
                color = mix(mix(p[0], p[1], fx), mix(p[w], p[w + 1], fx), fy);
            }
            const float depth = frame.inside(cross);
            if (depth < layer.inset + .5f) color = mix(layer.fill, color, coverage(depth - layer.inset));
            if (depth < 1.5f) {
                color = mix(layer.border, color, coverage(depth - 1.f));
                color = mix(0, color, coverage(depth));
            }
            if (opacity < 255) color = mix(0, color, opacity);
            layer.frame[horizontal ? j * dst.width + i : i * dst.width + j] = color;
        }
    }
    const auto surface = SurfaceView::FromArgb8888(layer.frame.data(), dst.width, dst.height, dst.width);
    // A reversed transition can reuse the previous layer's address and pixel bounds.
    // As with Snapshot::capture, the version must outlive the layer.
    static uint32_t frameVersion = 0;
    return canvas.BlitSurface(id, surface, {dst.x, dst.y}, ++frameVersion);
}

bool Popup::drawWarped(Canvas& canvas, uint32_t id, const Snapshot::Paint& content, CardWarp shape,
                       bool secondary) const
{
    const bool skeleton = _state == Closing || openingSkeleton();
    const auto target   = secondary ? _style.secondary : _style.target;
    auto& layer         = _layers[secondary];
    auto& preview       = _previews[secondary];
    const bool changed  = layer.source.empty() || skeleton != layer.skeleton || (!skeleton && !preview.ready());
    if (changed) {
        StaticDisplayList<skeletonCapacity> commands;
        auto& list = commands.List();
        Canvas local(list, target, canvas.GetFrameArena());
        layer.fill   = Color::FromHex(_style.fill).ToPremulArgb8888();
        layer.border = Color::FromHex(_style.border).ToPremulArgb8888();
        layer.inset  = _style.skeleton == Skeleton::Preview ? 20 : 4;
        const int w = target.width, h = target.height;
        layer.source.assign(w * h, layer.fill);
        if (skeleton || !content) {
            if (content && !drawSkeleton(local, id, target, secondary, 255)) return false;
        } else if (const auto* pixels = preview.freeze(canvas, target, _style.fill, content)) {
            for (int y = contentInset; y < h - contentInset; ++y) {
                const int start = y * w + contentInset;
                std::transform(pixels + start, pixels + start + w - 2 * contentInset, layer.source.data() + start,
                               expand);
            }
        } else {
            if (!local.PushClip({int16_t(target.x + contentInset), int16_t(target.y + contentInset),
                                 int16_t(target.width - 2 * contentInset), int16_t(target.height - 2 * contentInset)}))
                return false;
            const bool ok = preview.draw(local, id + 2, target, {}, 255, _style.fill, content);
            local.PopClip();
            if (!ok) return false;
        }
        if (_style.closeDot && !skeleton &&
            !local.RoundRect(id + 1, {int16_t(target.Right() - 40), int16_t(target.y + 16), 20, 20}, 10,
                             Color::FromHex(0xff5f57)))
            return false;
        layer.skeleton = skeleton;
        auto surface   = Surface::FromArgb8888(layer.source.data(), w, h, w);
        SoftwareRasterizer raster;
        for (size_t i = 0; i < list.Count(); ++i) {
            const auto& cmd = list.Data()[i];
            raster.Draw(surface, {target.x, target.y}, cmd.clip, cmd, nullptr);
        }
        raster.FinishSurface(surface);
    }
#ifdef TAB5_WEBGL
    if (web::popup.card(canvas, shape, layer, target, secondary, changed, opacity())) return true;
#endif
    return shape.draw(canvas, id, layer, target, opacity());
}

}  // namespace tab5
