#include "backdrop.h"
#include "renderer.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <new>
#ifdef TAB5_WEBGL
#include <web/popup.h>
#endif

namespace tab5 {

namespace {
using namespace mcui::render;
using Focus          = Backdrop::Focus;
constexpr int _width = screen.width, _height = screen.height;
// A soft black shadow and a much smaller amount of defocus in its footprint.
constexpr int _offset         = _height / 80;
constexpr int _shadow_sigma   = 2 * _offset;
constexpr float _shadow_alpha = 0.5f;
constexpr float _blur_sigma   = 0.2f * _offset;
constexpr int _radius         = int(4 * _blur_sigma) + 1;

Rect footprint(const Focus& focus, int x, int y, bool secondary = false)
{
    const auto& warp = secondary ? focus.secondaryWarp : focus.warp;
    if (warp) return warp.slice(warp.horizontal ? x : y);
    return secondary ? focus.secondary : focus.primary;
}

// A rounded rectangle is a box minus four corner cutouts. Cache the Gaussian
// integral of one cutout so the moving card can reuse it at any size.
class Shadow {
public:
    bool prepare(int radius)
    {
        if (radius == _radius && _corner) return true;
        _radius = radius;
        _side   = 2 * _extent + radius;
        _corner.reset(new (std::nothrow) float[_side * _side]{});
        if (!_corner) return false;
        auto cdf = [](float x) { return 0.5f * std::erfc(-x / (_shadow_sigma * std::sqrt(2.f))); };
        for (int x = -_extent; x < _extent; ++x) _edge[x + _extent] = cdf(x + 0.5f);
        for (int row = 0; row < radius; ++row) {
            const float dy    = radius - row - 0.5f;
            const float inset = radius - std::sqrt(radius * radius - dy * dy);
            for (int x = 0; x < _side; ++x) {
                const float left  = x - _extent + 0.5f;
                const float strip = cdf(left) - cdf(left - inset);
                for (int y = 0; y < _side; ++y) {
                    const int top = y - _extent - row;
                    _corner[y * _side + x] += strip * (edge(top) - edge(top - 1));
                }
            }
        }
        return true;
    }

    float coverage(const Focus& focus, int x, int y) const
    {
        if (focus.primary.Empty()) return 0;
        const auto first = coverage(footprint(focus, x, y - _offset), x, y - _offset);
        if (focus.secondary.Empty()) return first;
        return std::max(first, coverage(footprint(focus, x, y - _offset, true), x, y - _offset));
    }

    float coverage(Rect box, int x, int y) const
    {
        const int left = x - box.x, right = box.width - 1 - left;
        const int top = y - box.y, bottom = box.height - 1 - top;
        if (std::min({left, right, top, bottom}) < -_extent) return 0;
        const float area = (edge(left) + edge(right) - 1) * (edge(top) + edge(bottom) - 1);
        return std::max(0.f,
                        area - cutout(left, top) - cutout(right, top) - cutout(left, bottom) - cutout(right, bottom));
    }

private:
    static constexpr int _extent = 4 * _shadow_sigma;
    int _radius = 0, _side = 0;
    std::array<float, 2 * _extent> _edge{};
    std::unique_ptr<float[]> _corner;

    float edge(int d) const
    {
        if (d < -_extent) return 0;
        if (d >= _extent) return 1;
        return _edge[d + _extent];
    }

    float cutout(int x, int y) const
    {
        if (x >= _extent + _radius || y >= _extent + _radius) return 0;
        return _corner[(y + _extent) * _side + x + _extent];
    }
};

// Small, normalized Gaussian kernels for the backdrop itself, in source pixels.
struct Kernel {
    int radius = 0;
    std::array<float, _radius + 1> weights{};

    void init(float sigma)
    {
        radius     = int(std::ceil(4 * sigma));
        weights[0] = 1;
        float sum  = 1;
        for (int i = 1; i <= radius; ++i) {
            weights[i] = std::exp(-0.5f * i * i / (sigma * sigma));
            sum += 2 * weights[i];
        }
        for (auto& w : weights) w /= sum;
    }
};

struct Rgb {
    float r, g, b;

    void add(uint16_t p, float weight)
    {
        r += (p >> 11) * weight;
        g += ((p >> 5) & 63) * weight;
        b += (p & 31) * weight;
    }
};

Rgb sample(const uint16_t* source, int x, int y, const Kernel& kernel)
{
    Rgb color{};
    for (int v = -kernel.radius; v <= kernel.radius; ++v) {
        const auto* line = source + std::clamp(y + v, 0, _height - 1) * _width;
        const float wy   = kernel.weights[std::abs(v)];
        for (int u = -kernel.radius; u <= kernel.radius; ++u) {
            color.add(line[std::clamp(x + u, 0, _width - 1)], wy * kernel.weights[std::abs(u)]);
        }
    }
    return color;
}

uint16_t composite(Rgb rgb, float transmission, int x, int y)
{
    // Stationary R2 dithering keeps the dark tail smooth on RGB565.
    const uint32_t phase = 0xc13fa9a9u * x + 0x91e10da5u * y;
    const float bias     = ((phase >> 24) + 0.5f) / 256;
    auto encode          = [&](float channel) { return int(channel * transmission + bias); };
    return uint16_t((encode(rgb.r) << 11) | (encode(rgb.g) << 5) | encode(rgb.b));
}

bool same(Rect a, Rect b)
{
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

// Skip only the solid interior, leaving the border and antialiased corners intact.
bool covered(Rect box, int radius, int x, int y)
{
    const int dx = std::min(x - box.x, box.x + box.width - 1 - x);
    const int dy = std::min(y - box.y, box.y + box.height - 1 - y);
    return dx >= 1 && dy >= 1 && (dx >= radius || dy >= radius);
}
}  // namespace

struct Backdrop::Cache {
    Shadow shadow;
    std::array<Kernel, 129> kernels;
    std::unique_ptr<uint16_t[]> frame;
    Focus current{}, outgoing{};
    float depth = -1;

    bool build()
    {
        frame.reset(new (std::nothrow) uint16_t[screen.Area()]);
        if (!frame) return false;
        for (size_t i = 0; i < kernels.size(); ++i) kernels[i].init(_blur_sigma * i / (kernels.size() - 1));
        return true;
    }

    uint16_t shade(const uint16_t* source, int x, int y, float amount) const
    {
        const auto index = int(std::min(1.f, 2 * amount) * (kernels.size() - 1) + 0.5f);
        return composite(sample(source, x, y, kernels[index]), 1 - _shadow_alpha * amount, x, y);
    }

    // Walk one row (or column) of the curved silhouette at a time. The
    // Gaussian and its falloff are identical to those of a regular card.
    void warpedShadow(const uint16_t* source, const Focus& focus, float strength)
    {
        std::copy_n(source, screen.Area(), frame.get());
        if (strength <= 0) return;

        constexpr int reach = 4 * _shadow_sigma;
        const bool sideways = focus.warp.horizontal;
        const auto bounds   = focus.warp.extent();
        const int first     = std::max(0, (sideways ? bounds.x : bounds.y + _offset) - reach);
        const int last =
            std::min(sideways ? _width : _height, (sideways ? bounds.Right() : bounds.Bottom() + _offset) + reach);
        const int across = sideways ? _height : _width;
        // A corner can extend past its radius by at most the travel of
        // its side. As the card straightens, skip the covered pixels too.
        const auto a = focus.warp.nearEdge, b = focus.warp.farEdge;
        const float drift = std::max(std::abs(a.start - b.start), std::abs((a.start + a.size) - (b.start + b.size)));
        const int radius  = focus.radius + std::min(focus.radius, int(std::ceil(drift)));
        for (int i = first; i < last; ++i) {
            const auto card  = focus.warp.slice(i);
            const auto shape = sideways ? card : focus.warp.slice(i - _offset);
            const int lo     = std::max(0, (sideways ? shape.y + _offset : shape.x) - reach);
            const int hi     = std::min(across, (sideways ? shape.Bottom() + _offset : shape.Right()) + reach);
            auto band        = [&](int begin, int end) {
                for (int j = begin; j < end; ++j) {
                    const int x = sideways ? i : j, y = sideways ? j : i;
                    const float amount = strength * shadow.coverage(shape, x, y - _offset);
                    if (amount > 0) frame[y * _width + x] = shade(source, x, y, amount);
                }
            };
            const int distance =
                sideways ? std::min(i - card.x, card.Right() - 1 - i) : std::min(i - card.y, card.Bottom() - 1 - i);
            const int inset = distance < radius ? radius : 1;
            const int begin = (sideways ? card.y : card.x) + inset;
            const int end   = (sideways ? card.Bottom() : card.Right()) - inset;
            if (!focus.opaque || distance < 1 || begin >= end) {
                band(lo, hi);
            } else {
                band(lo, std::min(begin, hi));
                band(std::max(end, lo), hi);
            }
        }
    }

    bool compose(const uint16_t* source, float progress, Focus focus)
    {
        if (progress == depth && focus.progress == current.progress && same(focus.primary, current.primary) &&
            same(focus.secondary, current.secondary) && focus.radius == current.radius &&
            focus.opaque == current.opaque)
            return false;
        current = focus;
        depth   = progress;
        // A new spring starts at zero while the previous shadow fades.
        const float now      = std::min(depth, focus.progress);
        const float previous = outgoing.primary.Empty() ? 0.f : depth - now;
        int opaqueRadius     = focus.radius;
        if (focus.warp && !focus.secondaryWarp && previous <= 0) {
            warpedShadow(source, focus, now);
            return true;
        }
        // A circular fillet on an acute bend can extend past the nominal corner square.
        if (focus.warp) opaqueRadius = 2 * focus.radius;
#ifdef _OPENMP
#pragma omp parallel for num_threads(8) schedule(static)
#endif
        for (int y = 0; y < _height; ++y) {
            auto* row = frame.get() + y * _width;
            std::copy_n(source + y * _width, _width, row);
            for (int x = 0; x < _width; ++x) {
                if (focus.opaque && (covered(footprint(focus, x, y), opaqueRadius, x, y) ||
                                     covered(footprint(focus, x, y, true), opaqueRadius, x, y))) {
                    continue;
                }
                float amount = now * shadow.coverage(focus, x, y);
                if (previous > 0) amount += previous * shadow.coverage(outgoing, x, y);
                if (amount > 0) row[x] = shade(source, x, y, amount);
            }
        }
        return true;
    }
};

Backdrop::Backdrop()                               = default;
Backdrop::~Backdrop()                              = default;
Backdrop& Backdrop::operator=(Backdrop&&) noexcept = default;

void Backdrop::switchCard()
{
    if (_cache) _cache->outgoing = _cache->current;
}

bool Backdrop::draw(Canvas& canvas, float depth, Focus focus, const Snapshot::Paint& paint)
{
    const bool first   = !_home.ready();
    const auto* source = _home.freeze(canvas, screen, 0xffffff, paint);
    if (!source) return paint(canvas, screen);
    if (first) _cache.reset(new (std::nothrow) Cache);
    auto quantize  = [](float p) { return std::round(std::clamp(p, 0.f, 1.f) * 256) / 256; };
    focus.progress = quantize(focus.progress);
    depth          = quantize(depth);
#ifdef TAB5_WEBGL
    if (_cache && web::popup.backdrop(canvas, source, first, depth, focus, _cache->outgoing)) {
        _cache->current = focus;
        return true;
    }
#endif
    if (_cache && !_cache->frame && !_cache->build()) _cache.reset();
    if (_cache && !_cache->shadow.prepare(focus.radius)) _cache.reset();
    if (_cache && _cache->compose(source, depth, focus)) ++_version;
    const auto* pixels = _cache && depth > 0 ? _cache->frame.get() : source;
    return canvas.BlitSurface(1, SurfaceView::FromRgb565(pixels, _width, _height, _width), {}, _version);
}

}  // namespace tab5
