#include "warp_work.h"
#include "warp_rows.h"
#include <graphics/card_contour.h>
#include <graphics/renderer.h>
#include <graphics/theme.h>
#include <views/home/view.h>
#include <views/panels/styles.h>
#include <cstring>
#include <new>
#include <cstdlib>
#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif

namespace tab5 {
namespace {
using namespace mcui::render;

// Keep both interpolation passes in the panel's native format. The unused
// bits between channels hold the five fractional bits of the weight.
inline uint16_t mix(uint32_t a, uint32_t b, unsigned weight)
{
    constexpr uint32_t mask = 0x07e0f81f;
    a                       = (a | (a << 16)) & mask;
    b                       = (b | (b << 16)) & mask;
    const auto value        = ((a * (32 - weight) + b * weight + 0x02008010u) >> 5) & mask;
    return uint16_t(value | (value >> 16));
}

unsigned coverage(float distance)
{
    return unsigned(std::clamp(distance + .5f, 0.f, 1.f) * 32 + .5f);
}

// For each pair of adjacent rows, keep just the x coordinates where
// either row changes. Only an interval's last pixel needs an x blend.
struct Run {
    uint16_t end, top, bottom;
};
// Even a small permanent index belongs in PSRAM. The camera needs
// contiguous internal memory for its ISP tasks after the UI has started.
struct FreeMap {
    void operator()(void* p) const
    {
        std::free(p);
    }
};

template <class T>
using MapData = std::unique_ptr<T[], FreeMap>;

template <class T>
MapData<T> allocateMap(size_t count)
{
#ifdef ESP_PLATFORM
    auto* data = heap_caps_malloc(count * sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    auto* data = std::malloc(count * sizeof(T));
#endif
    return MapData<T>(static_cast<T*>(data));
}

struct SkeletonMap {
    MapData<Run> runs;
    MapData<int> offsets;

    void pack(const uint16_t* source, int w, int h)
    {
        auto index = allocateMap<int>(h - 1);
        if (!index) return;
        auto encode = [&](Run* data) {
            int count = 0;
            bool same = false;
            for (int y = 0; y < h - 1; ++y) {
                const auto* row   = source + y * w;
                const bool repeat = same;
                same              = !std::memcmp(row, row + w, w * sizeof(*row));
                if (repeat && same) {
                    index[y] = index[y - 1];
                    continue;
                }
                index[y] = count;
                for (int x = 0; x < w;) {
                    const auto a = row[x], b = row[x + w];
                    while (++x < w && row[x] == a && row[x + w] == b) {
                    }
                    if (data) data[count] = {uint16_t(x), a, b};
                    ++count;
                }
            }
            return count;
        };
        auto data = allocateMap<Run>(encode(nullptr));
        if (!data) return;
        encode(data.get());
        offsets = std::move(index);
        runs    = std::move(data);
    }
};

struct Placeholder {
    PopupStyle style;
    bool secondary = false;
    SkeletonMap rows{}, columns{};

    Rect target() const
    {
        return secondary ? style.secondary : style.target;
    }
};

// Horizontal cards switch back to consecutive row fills as soon as
// their edges converge. The camera well needs no stored pixels. The three
// chip launchers all expand vertically and share a single baked layout.
Placeholder placeholders[] = {
    {rtcStyle},       {sdCardStyle},    {HomeView::wifiStyle}, {gpioStyle},      {gpioStyle, true},
    {powerStyles[0]}, {powerStyles[1]}, {powerStyles[2]},      {powerStyles[3]}, {i2cStyle},
    {serialStyle},    {musicStyle},     {dualMicStyle},        {headphoneStyle}, {p4Style},
    {imuStyle},
};

const SkeletonMap* placeholder(const PopupStyle& style, bool secondary, bool horizontal)
{
    const auto target = secondary ? style.secondary : style.target;
    for (const auto& entry : placeholders) {
        if (entry.style.skeleton != style.skeleton || entry.style.fill != style.fill || entry.secondary != secondary ||
            entry.target().width != target.width || entry.target().height != target.height)
            continue;
        const auto& map = horizontal ? entry.columns : entry.rows;
        return map.runs ? &map : nullptr;
    }
    return nullptr;
}

template <bool Horizontal, bool Viewfinder = false>
void paint(const CardWarp& shape, uint16_t* pixels, const SkeletonMap* map, const PopupStyle& style, WarpRows* spans,
           int opacity, int start, int end)
{
    const Rect dst = shape.extent();
    auto* lines    = spans ? spans->lines.get() : nullptr;
    const int w = style.target.width, h = style.target.height;
    const auto fill      = Color::FromHex(style.fill).ToRgb565();
    const auto border    = Color::FromHex(style.border).ToRgb565();
    const int inset      = Viewfinder ? 20 : 4;
    const auto well      = theme::viewfinder.ToRgb565();
    const int origin     = Horizontal ? dst.y : dst.x;
    constexpr int stride = Horizontal ? screen.width : 1;
    const int across = Horizontal ? h : w, along = Horizontal ? w : h;
    const CardContour contour(shape);
    for (int i = start; i < end; ++i) {
        if constexpr (Horizontal) {
            if (spans) spans->columns[i].count = 0;
        } else if (lines) {
            lines[i].count = 0;
        }
        const float pos = i + .5f - shape.axis.start;
        const float t   = std::clamp(pos / shape.axis.size, 0.f, 1.f);
        const auto edge = shape.span(t);
        const auto row  = contour.row(pos, edge);
        const int first = std::max(origin, int(row.left)), last = int(std::ceil(row.right));
        const float a         = std::clamp(t * along - .5f, 0.f, along - 1.f);
        const int base        = std::min(along - 2, int(a));
        const unsigned weight = unsigned((a - base) * 32);
        const Run* runs       = nullptr;
        if constexpr (!Viewfinder) runs = map->runs.get() + map->offsets[base];
        auto* out = pixels + (Horizontal ? i : i * screen.width);

        // Only the perimeter needs distance, border and opacity arithmetic.
        const int margin = inset + 1;
        const bool solid = opacity == 32 && row.depth >= 1.5f && last - first > 2 * margin;
        int lo           = solid ? first + margin : last;
        int hi           = solid ? last - margin : last;
        if (solid && row.depth < row.a.contact) lo = std::min(last, std::max(lo, int(std::ceil(row.a.center))));
        if (solid && row.depth < row.b.contact) hi = std::min(hi, int(row.b.center));
        hi                = std::max(lo, hi);
        const float scale = across / edge.size;
        const int step    = int(scale * 65536.f + .5f);
        int u             = int(((first + .5f - edge.start) * scale - .5f) * 65536.f);
        auto sample       = [&](int coord) {
            if constexpr (Viewfinder) return well;
            const int cross = coord >> 16;
            while (runs->end <= cross) ++runs;
            const auto a = runs->top, b = runs->bottom;
            if (cross + 1 < runs->end) return a == b ? a : mix(a, b, weight);
            const unsigned fraction = (coord >> 11) & 31;
            return mix(mix(a, runs[1].top, fraction), mix(b, runs[1].bottom, fraction), weight);
        };
        auto rim = [&](int begin, int stop) {
            for (int j = begin; j < stop; ++j, u += step) {
                const float depth = row.inside(j + .5f);
                if (depth <= -.5f) continue;
                uint16_t color = fill;
                if (depth > inset - .5f) {
                    color = sample(std::clamp(u, 0, ((across - 1) << 16) - 1));
                    if (depth < inset + .5f) color = mix(fill, color, coverage(depth - inset));
                }
                if (depth < 1.5f) color = mix(border, color, coverage(depth - 1));
                const unsigned alpha = (coverage(depth) * opacity + 16) >> 5;
                auto& pixel          = out[j * stride];
                pixel                = alpha == 32 ? color : mix(pixel, color, alpha);
            }
        };
        auto solidSpan = [&](int j, int n, uint16_t color) {
            if constexpr (Horizontal) {
                if (spans && n >= 8) {
                    auto& column = spans->columns[i];
                    if (column.count < int(std::size(column.spans))) {
                        column.spans[column.count++] = {int16_t(j), int16_t(j + n), color};
                        return;
                    }
                }
                for (int k = 0; k < n; ++k) out[(j + k) * stride] = color;
            } else {
                if (lines && n >= 20 && lines[i].count < int(std::size(lines[i].spans))) {
                    auto& line               = lines[i];
                    line.spans[line.count++] = {int16_t(j), int16_t(j + n), color};
                } else
                    WarpRows::fill(out + j, n, color);
            }
        };
        // On straight sides only the two antialiased edges need sampling.
        if (solid && row.depth >= row.a.contact) {
            rim(first, first + 2);
            solidSpan(first + 2, inset - 3, fill);
            u += (inset - 3) * step;
            rim(first + inset - 1, lo);
        } else {
            rim(first, lo);
        }
        if (row.depth <= inset - .5f) {
            solidSpan(lo, hi - lo, fill);
            u += (hi - lo) * step;
        } else if (row.depth <= inset + .5f) {
            rim(lo, hi);
        } else if constexpr (Viewfinder) {
            solidSpan(lo, hi - lo, well);
        } else {
            for (int j = lo; j < hi;) {
                while (int(runs->end) <= (u >> 16)) ++runs;
                const int boundary = (runs->end - 1) << 16;
                if (u < boundary) {
                    const int n = std::min(hi - j, 1 + (boundary - 1 - u) / step);
                    u += n * step;
                    solidSpan(j, n, runs->top == runs->bottom ? runs->top : mix(runs->top, runs->bottom, weight));
                    j += n;
                } else {
                    out[j * stride] = sample(u);
                    ++j;
                    u += step;
                }
            }
        }
        if (solid && row.depth >= row.b.contact) {
            rim(hi, last - inset + 1);
            solidSpan(last - inset + 1, inset - 3, fill);
            u += (inset - 3) * step;
            rim(last - 2, last);
        } else {
            rim(hi, last);
        }
    }
}
}  // namespace

bool Popup::deferPreview(Canvas& canvas, const Snapshot::Paint& content, bool secondary) const
{
    auto* rows = Renderer::warpRows();
    if (!rows || _previews[secondary].ready()) return false;
    // The launch frame contains no preview. Send it first, then freeze
    // both GPIO groups on the same UI task while the display changes pages.
    rows->previews[secondary] = [this, &canvas, content, secondary] {
        _previews[secondary].freeze(canvas, secondary ? _style.secondary : _style.target, _style.fill, content);
    };
    return true;
}

void Popup::prepareSkeletons()
{
    // Only static panel geometry is needed here. No view, device or UI
    // arena is touched by the boot worker.
    using Commands = StaticDisplayList<skeletonCapacity>;
    auto commands  = std::unique_ptr<Commands>(new (std::nothrow) Commands);
    if (!commands) return;
    auto& list = commands->List();
    for (auto& entry : placeholders) {
        list.Clear();
        const auto target = entry.target();
        const int w = target.width, h = target.height;
        Canvas body(list, target);
        Popup card;
        card._style = entry.style;
        if (!card.drawSkeleton(body, 1, target, entry.secondary, 255)) continue;
        auto pixels = Snapshot::rasterize(list, target, entry.style.fill);
        if (!pixels) continue;
        entry.rows.pack(pixels.get(), w, h);
        if (!CardWarp::travel(entry.style.source, target).horizontal) continue;

        // Transpose in small tiles to keep both row sets in the data cache.
        std::unique_ptr<uint16_t[]> rotated(new (std::nothrow) uint16_t[w * h]);
        if (!rotated) continue;
        for (int i = 0; i < h; i += 32)
            for (int x = 0; x < w; ++x)
                for (int y = i; y < std::min(i + 32, h); ++y) rotated[x * h + y] = pixels[y * w + x];
        entry.columns.pack(rotated.get(), h, w);
    }
}

bool Popup::drawWarped(Canvas& canvas, uint32_t id, const Snapshot::Paint&, CardWarp shape, bool secondary) const
{
    auto& layer = _layers[secondary];
    auto style  = _style;
    if (secondary) style.target = style.secondary;
    const int alpha = (opacity() * 32 + 127) / 255;
    const auto box  = shape.extent();
    if (shape.horizontal && shape.straight()) shape = {false, false, shape.nearEdge, shape.axis, shape.axis};

    // Keep both GPIO groups as spans when their shadows are separate.
    // While overlapping, resolve the right group before painting the left.
    auto* spans = Renderer::warpRows();
    auto render = [&]<bool Viewfinder>(const SkeletonMap* map) {
        if (shape.horizontal) {
            WarpWork::split(box.x, box.Right(), 64, [&](int start, int end) {
                paint<true, Viewfinder>(shape, layer.pixels, map, style, spans, alpha, start, end);
            });
            if (spans) spans->transpose(box);
        } else {
            WarpWork::split(box.y, box.Bottom(), 1, [&](int start, int end) {
                paint<false, Viewfinder>(shape, layer.pixels, map, style, spans, alpha, start, end);
            });
        }
    };
    if (style.skeleton == Skeleton::Preview) {
        render.template operator()<true>(nullptr);
    } else {
        const auto* map = placeholder(style, secondary, shape.horizontal);
        if (!map) return false;
        render.template operator()<false>(map);
    }
    const auto view =
        SurfaceView::FromRgb565(layer.pixels + box.y * screen.width + box.x, box.width, box.height, screen.width);
    if (spans && secondary) {
        if (spans->home && spans->rightLines && spans->shadow.Right() <= spans->rightShadow.x) {
            spans->rightCard = box;
            spans->lines.swap(spans->rightLines);
        } else {
            spans->flush(box);
        }
        spans->rightReady = true;
    } else if (spans) {
        spans->source  = static_cast<const uint16_t*>(view.data);
        spans->card    = box;
        spans->id      = id;
        spans->version = layer.version + 1;
    }
    return canvas.BlitSurface(id, view, {box.x, box.y}, ++layer.version);
}
}  // namespace tab5
