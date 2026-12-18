#include "entrance.h"
#include "renderer.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <new>

namespace tab5 {

namespace {
using namespace mcui::render;
constexpr int _width = screen.width, _height = screen.height;

// Normalised edge positions and heights at 30 ms intervals. The near edge
// arrives first. The far edge keeps opening while the plane turns face on.
struct Pose {
    float left, right, nearHeight, farHeight;
};
constexpr Pose _poses[]  = {{-.17f, 0, .18f, .15f},       {-.11f, .055f, .26f, .21f},    {-.025f, .20f, .415f, .33f},
                            {.012f, .38f, .565f, .45f},   {.022f, .555f, .693f, .558f},  {.021f, .712f, .812f, .674f},
                            {.016f, .824f, .90f, .78f},   {.01f, .894f, .95f, .87f},     {.006f, .937f, .976f, .92f},
                            {.003f, .962f, .989f, .952f}, {.0015f, .979f, .995f, .972f}, {0, .989f, .998f, .985f},
                            {0, .995f, 1, .993f},         {0, .998f, 1, .997f},          {0, 1, 1, 1}};
constexpr uint32_t _land = (std::size(_poses) - 1) * 30;

// Leave five bits between channels so one multiply interpolates all three.
// Keep the horizontal results spread out for the vertical interpolation.
constexpr uint32_t _channels = 0x07e0f81f;

inline uint32_t spread(uint32_t pixel)
{
    return (pixel | (pixel << 16)) & _channels;
}

inline uint32_t interpolate(uint32_t a, uint32_t b, uint32_t weight)
{
    return (((a << 5) + (b - a) * weight + 0x02008010) >> 5) & _channels;
}

inline uint16_t pack(uint32_t pixel)
{
    return uint16_t(pixel | (pixel >> 16));
}

inline uint16_t mix(uint16_t a, uint16_t b, uint32_t weight)
{
    return pack(interpolate(spread(a), spread(b), weight));
}

// Prefilter fine traces and glyphs. Odd-sized artwork ends in white padding.
void downsample(const uint16_t* src, int w, int h, uint16_t* out)
{
    for (int y = 0; y + 1 < h; y += 2) {
        const auto* row = src + y * w;
        for (int x = 0; x + 1 < w; x += 2) {
            *out++ = mix(mix(row[x], row[x + 1], 16), mix(row[x + w], row[x + w + 1], 16), 16);
        }
    }
}

template <int Level>
uint16_t sample(const uint16_t* src, int u, int v, int w = _width >> Level, int h = _height >> Level)
{
    const int x       = std::clamp((u >> Level) - 16, 0, (w - 1) * 32 - 1);
    const int y       = std::clamp((v >> (Level + 11)) - 16, 0, (h - 1) * 32 - 1);
    const auto* p     = src + (y >> 5) * w + (x >> 5);
    const auto top    = interpolate(spread(p[0]), spread(p[1]), x & 31);
    const auto bottom = interpolate(spread(p[w]), spread(p[w + 1]), x & 31);
    return pack(interpolate(top, bottom, y & 31));
}

// Small crops share the screen with the wordmark. Once it is gone, the PPA
// expands a complete white-backed frame as it rotates it. Give larger frames
// a head start so restoring detail doesn't cost an extra refresh at the end.
struct Sample {
    uint32_t time;
    float scale   = 1.f;
    uint32_t lead = 0;
};
constexpr Sample _samples[] = {
    {17},           {34},           {51},           {68},           {85},           {105, 2.5f, 3},
    {122, 2.5f, 3}, {139, 2.5f, 3}, {156, 2.5f, 3}, {173, 2.5f, 3}, {190, 2.5f, 3}, {207, 2.5f, 3},
    {224, 2.5f, 3}, {241, 2.5f, 3}, {258, 2.f, 3},  {275, 2.f, 3},  {292, 2.f, 3},  {321, 1.25f, 17},
    {378, 1.f, 34},
};
constexpr uint32_t _landingLead = 25;

struct Image {
    std::unique_ptr<uint16_t[]> pixels;
    Rect box{};
};

struct Frame : Image {
    Image logo;
};

// Both entrances use the same plane, in coordinates local to the artwork.
struct Plane {
    struct Column {
        int u, v, step;
        int top, bottom, coverage;  // In 1/32 pixel units for antialiasing.
    };
    float left, right, near, far, cy;

    Plane(uint32_t ms, int w, int h)
    {
        const auto& a = _poses[ms / 30];
        const auto& b = _poses[ms / 30 + 1];
        const float t = (ms % 30) / 30.f;
        left          = std::lerp(a.left, b.left, t) * w;
        right         = std::lerp(a.right, b.right, t) * w;
        near          = std::lerp(a.nearHeight, b.nearHeight, t) * h;
        far           = std::lerp(a.farHeight, b.farHeight, t) * h;
        cy            = h * .5f + (h - near) * .04f;
    }

    int mipLevel(int sourceWidth) const
    {
        return std::clamp(int(32 * std::log2(.80f * sourceWidth / (right - left))), 0, 64);
    }

    Column column(int x, int srcWidth, int srcHeight) const
    {
        // Vertical sides give a single reciprocal depth and vertical step per column.
        const float s      = std::clamp((x + .5f - left) / (right - left), 0.f, 1.f);
        const float height = std::lerp(near, far, s);
        const float top    = cy - height * .5f;
        const float step   = srcHeight * 65536.f / height;
        return {int(s * far / height * srcWidth * 32 + .5f),
                int((.5f - top) * step),
                int(step + .5f),
                int(top * 32 + .5f),
                int((top + height) * 32 + .5f),
                int(std::min({1.f, x + 1 - left, right - x}) * 32 + .5f)};
    }
};

struct Projection {
    std::array<Plane::Column, _width> columns;
    int mip;

    Rect setup(uint32_t ms, float scale = 1.f)
    {
        const int w = int(_width / scale), h = int(_height / scale);
        const Plane plane(ms, w, h);
        // Blend neighbouring levels so there is no resolution step as the window opens.
        mip          = plane.mipLevel(_width);
        const int x0 = scale > 1 ? 0 : std::max(0, int(plane.left));
        const int x1 = scale > 1 ? w : std::min(w, int(std::ceil(plane.right)));
        const int y0 = scale > 1 ? 0 : std::max(0, int(plane.cy - plane.near * .5f));
        const int y1 = scale > 1 ? h : std::min(h, int(std::ceil(plane.cy + plane.near * .5f)));
        for (int x = x0; x < x1; ++x) {
            columns[x] = plane.column(x, _width, _height);
        }
        return {int16_t(x0), int16_t(y0), int16_t(x1 - x0), int16_t(y1 - y0)};
    }

    void paint(const uint16_t* src, const uint16_t* levels, Rect box, uint16_t* out) const
    {
        for (int y = box.y; y < box.Bottom(); ++y) {
            for (int x = box.x; x < box.Right(); ++x) {
                const auto& c      = columns[x];
                const int coverage = std::min({c.coverage, (y + 1) * 32 - c.top, c.bottom - y * 32});
                uint16_t pixel     = 0xffff;
                if (coverage > 0) {
                    const int u = c.u, v = c.v + y * c.step;
                    if (mip == 0 || !levels)
                        pixel = sample<0>(src, u, v);
                    else {
                        const auto half = sample<1>(levels, u, v);
                        if (mip < 32)
                            pixel = mix(sample<0>(src, u, v), half, mip);
                        else
                            pixel = mix(half, sample<2>(levels + screen.Area() / 4, u, v), mip - 32);
                    }
                    if (coverage < 32) pixel = mix(0xffff, pixel, coverage);
                }
                *out++ = pixel;
            }
        }
    }
};
}  // namespace

bool LogoTurn::draw(Canvas& canvas, Rect bounds, uint32_t ms, const Snapshot::Paint& paint)
{
    if (ms >= _land) return paint(canvas, bounds);
    const auto* src = _source.freeze(canvas, bounds, 0xffffff, paint);
    const int w = bounds.width, h = bounds.height;
    if (!_pixels && src) {
        _pixels.reset(new (std::nothrow) uint16_t[bounds.Area() + (w / 2) * (h / 2)]);
        if (_pixels) downsample(src, w, h, _pixels.get() + bounds.Area());
    }
    if (!_pixels) return paint(canvas, bounds);

    const Plane plane(ms, w, h);
    const auto* half = _pixels.get() + bounds.Area();
    const int mip    = std::min(32, plane.mipLevel(w));
    const int left   = int(std::floor(plane.left));
    const int width  = int(std::ceil(plane.right)) - left;
    const int top    = int(plane.cy - plane.near * .5f);
    const int height = int(std::ceil(plane.cy + plane.near * .5f)) - top;
    // Keep the whole wordmark in view even when its leading edge starts
    // outside the final bounds. The source already has a white margin.
    for (int x = 0; x < width; ++x) {
        const auto c = plane.column(left + x, w, h);
        for (int y = 0; y < height; ++y) {
            const int v = c.v + (top + y) * c.step;
            auto pixel  = sample<0>(src, c.u, v, w, h);
            if (mip) pixel = mix(pixel, sample<1>(half, c.u, v, w / 2, h / 2), mip);
            _pixels[y * width + x] = pixel;
        }
    }
    const auto view = SurfaceView::FromRgb565(_pixels.get(), width, height, width);
    const Point origin{int16_t(bounds.x + left), int16_t(bounds.y + top)};
    if (!canvas.BlitSurface(100, view, origin, ms)) return false;
    if (ms >= HomeEntrance::logoDuration) return true;
    const Rect box{origin.x, origin.y, view.width, view.height};
    return canvas.FillRect(101, box, Color::FromHex(0xffffff, HomeEntrance::Logo(ms).alpha));
}

struct HomeEntrance::Cache {
    Snapshot home;
    const uint16_t* src = nullptr;
    Projection projection;
    std::unique_ptr<uint16_t[]> levels;
    Frame frames[std::size(_samples)];
    size_t ready = 0, selected = 0;
    int row        = 0;
    bool exhausted = false;
};

HomeEntrance::HomeEntrance(bool bake) : _bake(bake)
{
}

HomeEntrance::~HomeEntrance() = default;

void HomeEntrance::release()
{
    _cache.reset();
}

HomeEntrance::Logo::Logo(uint32_t ms)
{
    const float t = ms / float(logoDuration);
    scale         = 1.f - .22f * t * t;
    alpha         = std::lround(255 * (1.f - t * t * (3.f - 2.f * t)));
}

void HomeEntrance::prepareLogo(Canvas& canvas, Rect bounds, const Snapshot::Paint& paint)
{
    if (!_cache || !_cache->src || _cache->frames[0].logo.pixels) return;
    // Before the window reaches the wordmark it sits entirely on white. Flatten both
    // parts once and bake the retreat, avoiding translucent transforms at playback.
    Snapshot original;
    const auto* src = original.freeze(canvas, bounds, 0xffffff, paint);
    if (!src) return;
    for (size_t i = 0; i < std::size(_samples) && _samples[i].time < logoDuration; ++i) {
        const Logo pose(_samples[i].time);
        auto& image = _cache->frames[i].logo;
        const int w = bounds.width, h = bounds.height;
        image.box = {int16_t(std::lround(640 + (bounds.x - 640) * pose.scale)),
                     int16_t(std::lround(360 + (bounds.y - 360) * pose.scale)), int16_t(std::lround(w * pose.scale)),
                     int16_t(std::lround(h * pose.scale))};
        image.pixels.reset(new (std::nothrow) uint16_t[image.box.Area()]);
        if (!image.pixels) return;
        const int dx      = std::lround(65536.f / pose.scale);
        const int opacity = (pose.alpha * 32 + 127) / 255;
        auto* out         = image.pixels.get();
        for (int y = 0; y < image.box.height; ++y) {
            const int v = y * dx + dx / 2;
            for (int x = 0; x < image.box.width; ++x) {
                const int u = (x * dx + dx / 2) >> 11;
                *out++      = mix(0xffff, sample<0>(src, u, v, w, h), opacity);
            }
        }
    }
}

void HomeEntrance::prepareNext(int rows)
{
    if (!_cache || !_bake || _elapsed) return;
    auto& c = *_cache;
    if (!c.src || c.exhausted || c.ready == std::size(_samples)) return;
    auto& frame = c.frames[c.ready];
    if (!c.row) {
        const auto& sample = _samples[c.ready];
        frame.box          = c.projection.setup(sample.time, sample.scale);
        if (!c.projection.mip) c.levels.reset();
        frame.pixels.reset(new (std::nothrow) uint16_t[frame.box.Area()]);
        if (!frame.pixels) {
            c.exhausted = true;
            return;
        }
    }
    // Work in strips between logo updates, without extending the animation.
    auto strip = frame.box;
    strip.y += c.row;
    strip.height = std::min(rows, frame.box.height - c.row);
    c.projection.paint(c.src, c.levels.get(), strip, frame.pixels.get() + c.row * strip.width);
    c.row += strip.height;
    if (c.row == frame.box.height) {
        c.row = 0;
        ++c.ready;
    }
}

bool HomeEntrance::baked() const
{
    return _cache && _cache->ready == std::size(_samples);
}

bool HomeEntrance::advance(uint32_t ms)
{
    if (!_cache || !_cache->src) return false;
    auto& c       = *_cache;
    uint32_t next = std::min(ms, _land);
    if (_bake && ms >= _land - _landingLead) next = _land;
    if (_bake && next < _land) {
        next = 0;
        for (size_t i = 0; i < c.ready; ++i) {
            const auto& sample = _samples[i];
            if (ms < sample.time - sample.lead) break;
            c.selected = i;
            next       = sample.time;
        }
        // Never display an unfinished strip or hold a partial pose on a slow boot.
        if (next && ms > next + 80) next = _land;
    }
    if (next == _elapsed) return false;
    _elapsed = next;
    return true;
}

bool HomeEntrance::draw(Canvas& canvas, const Snapshot::Paint& paint)
{
    if (!_cache) {
        _cache.reset(new (std::nothrow) Cache);
        if (!_cache) return true;
        auto& c = *_cache;
        c.src   = c.home.freeze(canvas, screen, 0xffffff, paint);
        if (!c.src) return true;
        if (!_bake) {
            c.frames[0].pixels.reset(new (std::nothrow) uint16_t[screen.Area()]);
            if (!c.frames[0].pixels) {
                c.src = nullptr;
                return true;
            }
        }
        c.levels.reset(new (std::nothrow) uint16_t[screen.Area() / 4 + screen.Area() / 16]);
        if (c.levels) {
            downsample(c.src, _width, _height, c.levels.get());
            downsample(c.levels.get(), _width / 2, _height / 2, c.levels.get() + screen.Area() / 4);
        }
    }
    if (!_elapsed) return true;
    auto& c = *_cache;
    if (_elapsed == _land) return canvas.BlitSurface(110, SurfaceView::FromRgb565(c.src, _width, _height, _width), {});
    auto& frame = c.frames[c.selected];
    if (!_bake) {
        frame.box = c.projection.setup(_elapsed);
        c.projection.paint(c.src, c.levels.get(), frame.box, frame.pixels.get());
    }
    const auto box  = frame.box;
    const auto view = SurfaceView::FromRgb565(frame.pixels.get(), box.width, box.height, box.width);
    if (const float scale = _samples[c.selected].scale; _bake && scale > 1.f) {
        return canvas.BlitTransform(110, view, Matrix2D::Scale(scale, scale), SampleMode::kBilinear, _elapsed,
                                    BlendMode::kSrcOver, 255, false, {}, EdgeMode::kClamp);
    }
    if (!canvas.BlitSurface(110, view, {box.x, box.y}, _elapsed)) return false;
    if (!frame.logo.pixels) return true;
    const auto r    = frame.logo.box;
    const auto logo = SurfaceView::FromRgb565(frame.logo.pixels.get(), r.width, r.height, r.width);
    return canvas.BlitSurface(111, logo, {r.x, r.y}, _elapsed);
}

}  // namespace tab5
