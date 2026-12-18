#include "shadow.h"
#include "warp_work.h"
#include "warp_rows.h"
#include <graphics/corners.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#ifdef ESP_PLATFORM
#include <driver/ppa.h>
#include <esp_heap_caps.h>
#endif

namespace tab5 {
namespace {
using namespace mcui::render;

constexpr int _shift       = 9;
constexpr int _stride      = screen.width;
constexpr int _overshoot   = 6;
constexpr int _motionReach = 36;
// Fold the dark shadow into both interpolation weights. At small sigmas
// the sampled Gaussian is almost a delta, so interpolate by center weight.
struct Blend {
    uint16_t plane, a, b;
};

#include "shadow_table.inc"
static_assert(radius == cardRadius);

inline unsigned mask(Rect box, int x, int y)
{
    const int u       = std::min(x - box.x, box.Right() - 1 - x) + reach;
    const int v       = std::min(y - box.y, box.Bottom() - 1 - y) + reach;
    constexpr int end = 2 * reach + radius;
    return u < 0 || v < 0 ? 0 : coverage[std::min(v, end)][std::min(u, end)];
}

inline unsigned mask(const Backdrop::Focus& focus, int x, int y)
{
    if (focus.warp) {
        const auto& second = focus.secondaryWarp;
        const auto a       = mask(focus.warp.slice(focus.warp.horizontal ? x : y), x, y);
        return second ? std::max(a, mask(second.slice(second.horizontal ? x : y), x, y)) : a;
    }
    const auto a = mask(focus.primary, x, y);
    return focus.secondary.Empty() ? a : std::max(a, mask(focus.secondary, x, y));
}

#ifdef ESP_PLATFORM
// A padded A8 shadow atlas fits any popup. Reposition its four quadrants
// around the animated rectangle and let the PPA blend the cropped edges.
constexpr int _pad          = 64;
constexpr int _pitch        = screen.width + 2 * _pad;
constexpr int _height       = screen.height + 2 * _pad;
uint8_t* _atlas             = nullptr;
ppa_client_handle_t _client = nullptr;

ppa_blend_oper_config_t blendConfig(const uint16_t* source, uint16_t* target, int current)
{
    ppa_blend_oper_config_t op{};
    op.in_bg.buffer = source;
    op.in_bg.pic_w = op.out.pic_w = screen.width;
    op.in_bg.pic_h = op.out.pic_h = screen.height;
    op.in_bg.blend_cm = op.out.blend_cm = PPA_BLEND_COLOR_MODE_RGB565;
    op.in_fg.buffer                     = _atlas;
    op.in_fg.pic_w                      = _pitch;
    op.in_fg.pic_h                      = _height;
    op.in_fg.blend_cm                   = PPA_BLEND_COLOR_MODE_A8;
    op.fg_alpha_update_mode             = PPA_ALPHA_SCALE;
    op.fg_alpha_scale_ratio             = current / 510.f;
    op.out.buffer                       = target;
    op.out.buffer_size                  = screen.Area() * 2;
    op.mode                             = PPA_TRANS_MODE_BLOCKING;
    return op;
}

bool stamp(const uint16_t* source, uint16_t* target, Rect box, Rect band, int current)
{
    const int cx = box.x + box.width / 2;
    const int cy = box.y + box.height / 2 + _shift;
    auto op      = blendConfig(source, target, current);
    for (int y = band.y; y < band.Bottom();) {
        const int bottom        = y < cy ? std::min<int>(cy, band.Bottom()) : band.Bottom();
        op.in_fg.block_offset_y = y - _shift - (y < cy ? box.y : box.Bottom() - screen.height) + _pad;
        op.in_bg.block_offset_y = op.out.block_offset_y = y;
        op.in_bg.block_h = op.in_fg.block_h = bottom - y;
        for (int x = band.x; x < band.Right();) {
            const int right         = x < cx ? std::min<int>(cx, band.Right()) : band.Right();
            op.in_fg.block_offset_x = x - (x < cx ? box.x : box.Right() - screen.width) + _pad;
            op.in_bg.block_offset_x = op.out.block_offset_x = x;
            op.in_bg.block_w = op.in_fg.block_w = right - x;
            if (ppa_do_blend(_client, &op) != ESP_OK) return false;
            x = right;
        }
        y = bottom;
    }
    return true;
}

// Transpose at compile time so horizontal launches read consecutive bytes
// from Flash. The original integrated coverage is not perfectly symmetric.
constexpr auto columns = [] {
    constexpr int count = std::size(coverage);
    std::array<std::array<uint8_t, count>, count> result{};
    for (int x = 0; x < count; ++x)
        for (int y = 0; y < count; ++y) result[x][y] = coverage[y][x];
    return result;
}();

// Bend the baked alpha mask, leaving the RGB565 background in place. The PPA
// blends the band in one transfer, including the full-resolution edge pixels.
bool stampWarp(const uint16_t* source, uint16_t* target, uint8_t* bent, const CardWarp& warp, Rect band, int current,
               const CardWarp* other)
{
    if (!current) {
        for (int y = band.y; y < band.Bottom(); ++y) {
            const int index = y * _stride + band.x;
            std::memcpy(target + index, source + index, band.width * 2);
        }
        return true;
    }
    // Once the trailing edge catches up, every slice samples exactly
    // the same rectangle. Feed the original atlas directly to the PPA.
    if (!other && warp.straight()) return stamp(source, target, warp.slice(0), band, current);

    if (warp.horizontal) {
        const auto axis = warp.slice(band.x);
        if (band.x < axis.x - reach || band.Right() > axis.Right() + reach) return false;
        WarpWork::split(band.x, band.Right(), 128, [&](int start, int end) {
            for (int x = start; x < end; ++x) {
                const Rect box = warp.slice(x);
                // The GPIO cards can still share a shadow while separating.
                // Combine the two alpha ramps before blending the background.
                if (other) {
                    const auto second = other->slice(x);
                    if (x >= second.x - reach && x < second.Right() + reach) {
                        for (int y = band.y; y < band.Bottom(); ++y) {
                            bent[y * _stride + x] = std::max(mask(box, x, y - _shift), mask(second, x, y - _shift));
                        }
                        continue;
                    }
                }
                const int u        = std::min(x - box.x, box.Right() - 1 - x) + reach;
                const auto& column = columns[std::min(u, 2 * reach + radius)];
                const int top = box.y + _shift, bottom = box.Bottom() + _shift;
                // Walk the two ramps and their constant padding separately.
                // The mask is clipped to this band, even at the screen edges.
                const int mid  = std::clamp((top + bottom) / 2, int(band.y), int(band.Bottom()));
                const int last = 2 * reach + radius;
                int y          = band.y;
                auto copy      = [&](int until, int v, int step) {
                    for (; y < until; ++y, v += step) bent[y * _stride + x] = column[v];
                };
                auto fill = [&](int until, uint8_t c) {
                    for (; y < until; ++y) bent[y * _stride + x] = c;
                };
                fill(std::min(top - reach, mid), 0);
                copy(std::min(top - reach + last, mid), y - top + reach, 1);
                fill(std::min<int>(bottom + reach - last, band.Bottom()), column[last]);
                copy(std::min<int>(bottom + reach, band.Bottom()), bottom - 1 - y + reach, -1);
                fill(band.Bottom(), 0);
            }
        });
    } else {
        for (int y = band.y; y < band.Bottom(); ++y) {
            const int pos  = y - _shift;
            const Rect box = warp.slice(pos);
            const int sy   = pos - (pos < box.y + box.height / 2 ? box.y : box.Bottom() - screen.height) + _pad;
            if (sy < 0 || sy >= _height) return false;
            const auto* row = _atlas + sy * _pitch;
            auto* out       = bent + y * _stride;
            const int mid   = std::clamp(box.x + box.width / 2, int(band.x), int(band.Right()));
            const int left  = std::min(mid, std::max(int(band.x), box.x - _pad));
            const int right = std::max(mid, std::min<int>(band.Right(), box.Right() + _pad));
            std::memset(out + band.x, 0, left - band.x);
            if (left < mid) std::memcpy(out + left, row + (_pad + left - box.x), mid - left);
            if (mid < right) std::memcpy(out + mid, row + (_pad + screen.width + mid - box.Right()), right - mid);
            std::memset(out + right, 0, band.Right() - right);
        }
    }
    auto op                 = blendConfig(source, target, current);
    op.in_fg.buffer         = bent;
    op.in_fg.pic_w          = screen.width;
    op.in_fg.pic_h          = screen.height;
    op.in_fg.block_offset_x = op.in_bg.block_offset_x = op.out.block_offset_x = band.x;
    op.in_fg.block_offset_y = op.in_bg.block_offset_y = op.out.block_offset_y = band.y;
    op.in_bg.block_w = op.in_fg.block_w = band.width;
    op.in_bg.block_h = op.in_fg.block_h = band.height;
    return ppa_do_blend(_client, &op) == ESP_OK;
}
#endif

// During rapid travel share only the shadow strength across four pixels.
// The RGB565 colors still come from four separate frozen home pixels.
void shade(const Gaussian::Planes& planes, const Blend* table, uint16_t* target, Rect band,
           const Backdrop::Focus& focus, int current, const Backdrop::Focus& outgoing, int prior)
{
    // Adjacent pairs share the same projected edge. Compute a column only
    // once in the horizontal case, and a row once in the vertical case.
    const bool warped   = bool(focus.warp);
    const bool sideways = warped && focus.warp.horizontal;
    Rect columns[screen.width / 2], second[screen.width / 2];
    if (focus.secondaryWarp && focus.secondaryWarp.horizontal) {
        for (int x = band.x; x < band.Right(); x += 2) second[x / 2] = focus.secondaryWarp.slice(x);
    }
    if (sideways) {
        for (int x = band.x; x < band.Right(); x += 2) columns[x / 2] = focus.warp.slice(x);
    }
    for (int y = band.y; y < band.Bottom(); y += 2) {
        const auto row = warped && !sideways ? focus.warp.slice(y - _shift) : focus.primary;
        for (int x = band.x; x < band.Right(); x += 2) {
            unsigned coverage =
                warped ? mask(sideways ? columns[x / 2] : row, x, y - _shift) : mask(focus, x, y - _shift);
            if (focus.secondaryWarp) {
                const auto rect =
                    focus.secondaryWarp.horizontal ? second[x / 2] : focus.secondaryWarp.slice(y - _shift);
                coverage = std::max(coverage, mask(rect, x, y - _shift));
            }
            unsigned amount = current * coverage;
            if (prior) amount += prior * mask(outgoing, x, y - _shift);
            const auto* source = planes[0];
            if (table) {
                const auto mix = table[(amount + 127) / 255];
                source         = planes[mix.plane + (mix.b > mix.a)];
            }
            const unsigned bias = (0xc13fa9a9u * x + 0x91e10da5u * y) >> 24;
            const unsigned gain = 32 - ((amount + bias * 16) >> 12);
            auto darken         = [gain](uint32_t p) {
                constexpr uint32_t channels = 0x07e0f81fu;
                const auto color            = ((((p | (p << 16)) & channels) * gain + 0x02008010u) >> 5) & channels;
                return uint16_t(color | (color >> 16));
            };
            const int i             = y * _stride + x;
            target[i]               = darken(source[i]);
            target[i + 1]           = darken(source[i + 1]);
            target[i + _stride]     = darken(source[i + _stride]);
            target[i + _stride + 1] = darken(source[i + _stride + 1]);
        }
    }
}

inline uint16_t filter(const Blend* table, const Gaussian::Planes& planes, int index, unsigned amount, int x, int y)
{
    if (!amount) return planes[0][index];
    const auto mix   = table[amount];
    const unsigned a = planes[mix.plane][index], b = planes[mix.plane + 1][index];
    // Match the reference's stationary R2 dither, including on flat paper.
    const unsigned bias = (0xc13fa9a9u * x + 0x91e10da5u * y) >> 24;
    auto channel        = [&](unsigned left, unsigned right) { return (left * mix.a + right * mix.b + bias) >> 8; };
    return uint16_t(channel(a >> 11, b >> 11) << 11 | channel(a >> 5 & 63, b >> 5 & 63) << 5 | channel(a & 31, b & 31));
}

bool nearDestination(Rect box, Rect target)
{
    if (box.Empty() || target.Empty()) return box.Empty() && target.Empty();
    return std::abs(box.x - target.x) <= _overshoot && std::abs(box.y - target.y) <= _overshoot &&
           std::abs(box.Right() - target.Right()) <= _overshoot &&
           std::abs(box.Bottom() - target.Bottom()) <= _overshoot;
}

bool same(Rect a, Rect b)
{
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}
}  // namespace

void CardShadow::prepare()
{
#ifdef ESP_PLATFORM
    _atlas = static_cast<uint8_t*>(heap_caps_aligned_alloc(128, _pitch * _height, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA));
    if (!_atlas) return;
    ppa_client_config_t config{};
    config.oper_type             = PPA_OPERATION_BLEND;
    config.max_pending_trans_num = 1;
    config.data_burst_length     = PPA_DATA_BURST_LENGTH_64;
    if (ppa_register_client(&config, &_client) != ESP_OK) {
        heap_caps_free(_atlas);
        _atlas = nullptr;
        return;
    }
    for (int y = 0; y < _height; ++y) {
        for (int x = 0; x < _pitch; ++x) _atlas[y * _pitch + x] = mask(screen, x - _pad, y - _pad);
    }
#endif
}

void CardShadow::switchCard()
{
    _outgoing = _last;
    _strength = -1;
}

void CardShadow::add(Rect box, bool opaque)
{
    if (box.Empty()) return;
    auto band = [&](int x, int y, int w, int h) {
        Rect r = screen.Intersect({int16_t(x), int16_t(y), int16_t(w), int16_t(h)});
        if (!r.Empty()) _bands[_count++] = r;
    };
    const bool full  = _quality == std::size(blends);
    const int extent = full ? reach : _motionReach;
    const int left   = box.x - extent;
    const int top    = box.y - extent + _shift;
    const int width  = box.width + 2 * extent;
    // The outgoing card no longer covers its shadow after a switch.
    if (!opaque) {
        band(left, top, width, box.height + 2 * extent);
        return;
    }
    // Keep enough pixels under the border for the last few pixels of rebound.
    const int inset  = full ? _overshoot + 1 : 1;
    const int corner = radius + inset - 1;
    band(left, top, width, extent + inset - _shift);
    band(left, box.Bottom() - inset, width, extent + inset + _shift);
    band(left, box.y, extent + inset, box.height);
    band(box.Right() - inset, box.y, extent + inset, box.height);
    for (int x : {int(box.x), box.Right() - corner}) {
        band(x, box.y, corner, corner);
        band(x, box.Bottom() - corner, corner, corner);
    }
}

void CardShadow::Rest::bake(Gaussian& blur, const std::atomic<bool>& cancel)
{
    if (focus.primary.Empty()) return;
    CardShadow layout;
    layout._quality = std::size(blends);
    layout.add(focus.primary, true);
    layout.add(focus.secondary, true);
    count = layout._count;
    area  = 0;
    for (size_t i = 0; i < count; ++i) {
        bands[i] = layout._bands[i];
        area += bands[i].Area();
    }
    if (!area) return;
    std::unique_ptr<uint16_t[]> out(new (std::nothrow) uint16_t[2 * area]);
    if (!out) return;
    int pos = 0;
    for (size_t i = 0; i < count; ++i) {
        const auto r = bands[i];
        for (int y = r.y; y < r.Bottom(); ++y) {
            if (cancel.load()) return;
            blur.refresh({r.x, int16_t(y), r.width, 1});
            for (int x = r.x; x < r.Right(); ++x) {
                const unsigned amount = mask(focus, x, y - _shift);
                const int index       = y * _stride + x;
                out[pos]              = filter(blends[3], blur.planes(), index, amount, x, y);
                out[area + pos]       = filter(blends[7], blur.planes(), index, amount, x, y);
                ++pos;
            }
        }
    }
    pixels = std::move(out);
}

bool CardShadow::Rest::draw(Canvas& canvas, bool full) const
{
    const auto* start = pixels.get() + (full ? area : 0);
    for (size_t i = 0; i < count; ++i) {
        const Rect r   = bands[i];
        const auto src = SurfaceView::FromRgb565(start, r.width, r.height, r.width);
        if (!canvas.BlitSurface(firstId + i, src, {r.x, r.y})) return false;
        start += r.Area();
    }
    return true;
}

bool CardShadow::draw(Canvas& canvas, Gaussian& blur, FramePool::Buffer& scratch, float depth, Focus focus,
                      float quality, const Rest* rest)
{
    // Anchor only the shadow. The card and its hit area follow the original spring.
    const bool atTarget = !focus.closing && focus.opaque && focus.progress >= 0.99f && depth >= 0.99f &&
                          nearDestination(focus.primary, focus.destination) &&
                          nearDestination(focus.secondary, focus.secondaryDestination);
    if (rest && rest->pixels && same(focus.destination, rest->focus.primary) &&
        same(focus.secondaryDestination, rest->focus.secondary)) {
        if (quality > 0 && atTarget) {
            _last     = rest->focus;
            _strength = -1;
            // The baked bands are independent. Return the last animation
            // slot before the camera requests its two output buffers.
            if (focus.velocity == 0) scratch.reset();
            return rest->draw(canvas, quality >= 0.875f);
        }
        quality = 0;
    }
    if (!scratch) {
        scratch = FramePool::acquire();
        if (!scratch) return true;
        _strength = -1;
    }
    auto* pixels = scratch.get();
    if (quality == 1 && atTarget) {
        focus.primary   = focus.destination;
        focus.secondary = focus.secondaryDestination;
        depth = focus.progress = 1;
    }
    if (focus.warp) {
        focus.primary             = focus.warp.extent();
        focus.warp.output->pixels = pixels;
        if (focus.secondaryWarp) {
            focus.secondary                    = focus.secondaryWarp.extent();
            focus.secondaryWarp.output->pixels = pixels;
        }
        _strength = -1;  // The foreground reused the previous bands.
    }
    const int strength = std::lround(std::clamp(depth, 0.f, 1.f) * 255);
    const int current  = std::clamp(int(std::lround(focus.progress * 255)), 0, strength);
    const int prior    = _outgoing.primary.Empty() ? 0 : strength - current;
    const int detail   = std::lround(quality * std::size(blends));
    focus.progress     = current;
    if (_quality != detail || _strength != strength || current != _last.progress || _last.opaque != focus.opaque ||
        !same(_last.primary, focus.primary) || !same(_last.secondary, focus.secondary)) {
        _quality  = detail;
        _strength = strength;
        _last     = focus;
        _count    = 0;
        ++_version;
        const bool rectangular = !focus.warp;
        auto addWarp           = [&](const CardWarp& warp, Rect box) {
            // Only the intersection of the narrow and wide ends is guaranteed
            // to hide the background. Keep the corners in the shadow bands.
            const auto common = warp.slice(0).Intersect(warp.slice(screen.width));
            const int pad     = detail == int(std::size(blends)) ? reach : _motionReach;
            const int x0 = box.x - pad, x1 = box.Right() + pad;
            const int y0 = box.y + _shift - pad, y1 = box.Bottom() + _shift + pad;
            // A square inset by a third of the radius clears the arc in
            // both axes, even after rounding a section to whole pixels.
            constexpr int inset = (radius + 2) / 3 + 1;
            const int top = common.y + inset, bottom = common.Bottom() - inset;
            auto band = [&](int x, int y, int w, int h) {
                auto area = screen.Intersect({int16_t(x), int16_t(y), int16_t(w), int16_t(h)});
                if (!area.Empty()) _bands[_count++] = area;
            };
            if (!focus.opaque || common.width <= 2 * inset || bottom <= top) {
                band(x0, y0, x1 - x0, y1 - y0);
            } else {
                band(x0, y0, x1 - x0, top - y0);
                band(x0, bottom, x1 - x0, y1 - bottom);
                band(x0, top, common.x + inset - x0, bottom - top);
                band(common.Right() - inset, top, x1 - common.Right() + inset, bottom - top);
            }
        };
        if (focus.warp) addWarp(focus.warp, focus.primary);
        if (current && rectangular) add(focus.primary, focus.opaque);
        const size_t primaryBands = _count;
#ifdef ESP_PLATFORM
        // Overlapping masks must use the stronger coverage at each pixel.
        const bool separate = focus.secondary.Empty() ||
                              focus.primary.Right() + 2 * _motionReach <= focus.secondary.x ||
                              focus.secondary.Right() + 2 * _motionReach <= focus.primary.x;
#endif
        if (focus.secondaryWarp) addWarp(focus.secondaryWarp, focus.secondary);
        if (current && rectangular) add(focus.secondary, focus.opaque);
        if (prior) {
            add(_outgoing.primary, false);
            add(_outgoing.secondary, false);
        }
#ifdef ESP_PLATFORM
        // PPA runs synchronously. The A8 mask can be returned after the last band.
        const bool pair = !separate && focus.warp.horizontal && focus.secondaryWarp.horizontal;
        auto maskBuffer = !rectangular && !detail && !prior && (separate || pair) && _client
                              ? FramePool::borrow()
                              : FramePool::Buffer{nullptr, std::free};
#endif
        for (size_t i = 0; i < _count; ++i) {
            auto& r = _bands[i];
#ifdef ESP_PLATFORM
            if (maskBuffer) {
                const auto& warp  = i < primaryBands ? focus.warp : focus.secondaryWarp;
                const auto& other = i < primaryBands ? focus.secondaryWarp : focus.warp;
                if (stampWarp(blur.planes()[0], pixels, reinterpret_cast<uint8_t*>(maskBuffer.get()), warp, r, current,
                              pair ? &other : nullptr))
                    continue;
            }
            if (rectangular && !detail && !prior && separate && _client &&
                stamp(blur.planes()[0], pixels, i < primaryBands ? focus.primary : focus.secondary, r, current))
                continue;
#endif
            if (detail < int(std::size(blends))) {
                r = r.AlignTo(2, 2, screen);
                if (detail) blur.refresh(r);
                shade(blur.planes(), detail ? blends[detail - 1] : nullptr, pixels, r, focus, current, _outgoing,
                      prior);
                continue;
            }
            blur.refresh(r);
            for (int y = r.y; y < r.Bottom(); ++y) {
                for (int x = r.x; x < r.Right(); ++x) {
                    unsigned amount = current * mask(focus, x, y - _shift);
                    if (prior) amount += prior * mask(_outgoing, x, y - _shift);
                    const int index = y * _stride + x;
                    pixels[index]   = filter(blends[detail - 1], blur.planes(), index, (amount + 127) / 255, x, y);
                }
            }
        }
        if (auto* rows = Renderer::warpRows(); rows && focus.warp) {
            rows->shadow = rows->rightShadow = {};
            for (size_t i = 0; i < _count; ++i) {
                auto& band = i < primaryBands ? rows->shadow : rows->rightShadow;
                band       = band.Union(_bands[i]);
            }
            if (!prior) rows->home = blur.planes()[0];
            rows->scratch = pixels;
        }
    }
    for (size_t i = 0; i < _count; ++i) {
        const auto r    = _bands[i];
        const auto view = SurfaceView::FromRgb565(pixels + r.y * _stride + r.x, r.width, r.height, _stride);
        if (!canvas.BlitSurface(firstId + i, view, {r.x, r.y}, _version)) return false;
    }
    return true;
}
}  // namespace tab5
