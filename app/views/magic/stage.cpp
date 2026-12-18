#include "stage.h"
#ifdef TAB5_DEVICE_DISPLAY
#include <display/warp_work.h>
#endif
#include <algorithm>
#include <cmath>
#include <cstring>

namespace tab5::magic {
namespace {
using namespace render;
constexpr int stride = screen.width;

uint16_t color(uint32_t rgb, int alpha)
{
    const auto r = ((rgb >> 16) * alpha) >> 11;
    const auto g = (((rgb >> 8) & 255) * alpha) >> 10;
    const auto b = ((rgb & 255) * alpha) >> 11;
    return (r << 11) | (g << 5) | b;
}

void edge(uint16_t& pixel, uint16_t fill, int coverage)
{
    constexpr uint32_t mask = 0x07e0f81f;
    const uint32_t a        = (pixel | (uint32_t(pixel) << 16)) & mask;
    const uint32_t b        = (fill | (uint32_t(fill) << 16)) & mask;
    const uint32_t mixed    = (a + (((b - a) * coverage) >> 5)) & mask;
    pixel                   = mixed | (mixed >> 16);
}

// Projected bars and the judgement line share the same subpixel edges.
void column(uint16_t* p, float top, int height, uint16_t fill, int opacity)
{
    const int row = int(top);
    if (top < 0 || row + height >= screen.height) return;
    const int sub = int((top - row) * 32);
    p += row * stride;
    edge(*p, fill, ((32 - sub) * opacity) >> 5);
    for (int j = 1; j < height; ++j) {
        if (opacity == 32)
            p[j * stride] = fill;
        else
            edge(p[j * stride], fill, opacity);
    }
    edge(p[height * stride], fill, (sub * opacity) >> 5);
}
}  // namespace

void Stage::begin(float slope, float y, int span, int pulse)
{
    _pixels.resize(screen.Area());
    ++_revision;
    // A settled line survives between frames. Retain only tiles that
    // were untouched by notes or feedback since the last draw.
    const bool steady = span == stride && !pulse;
    if (!steady || slope != _slope || y != _lineY) {
        _lineOnly.fill(0);
        _lineRevision = _revision;
    }
    _slope            = slope;
    _lineY            = steady ? y : -1;
    _tiles            = _lineOnly;
    const auto fill   = color(0xffffff, 255);
    const int opacity = (255 - pulse / 2 + 4) / 8;
    const int h       = 3 + pulse / 48;
    const int end     = (stride + span) / 2;
    for (int x = (stride - span) / 2; x < end;) {
        const int right = std::min(end, (x / tileWidth + 1) * tileWidth);
        float top       = y - h * .5f + (x + .5f - 640) * slope;
        const float far = top + (right - x) * slope;
        const int y0 = int(std::min(top, far)), y1 = int(std::max(top, far)) + h + 1;
        const int bit = 1 << (x / tileWidth);
        bool cached   = true;
        for (int row = y0 / tileHeight; row * tileHeight < y1; ++row) cached &= bool(_lineOnly[row] & bit);
        if (cached) {
            x = right;
            continue;
        }
        // Rebuild the entire short segment if it straddles a dirty tile.
        for (int row = y0 / tileHeight; row * tileHeight < y1; ++row) _tiles[row] &= ~bit;
        cover(x, y0, right, y1);
        for (; x < right; ++x, top += slope) {
            column(_pixels.data() + x, top, h, fill, opacity);
        }
    }
    _lineOnly = _tiles;
}

void Stage::cover(int x0, int y0, int x1, int y1)
{
    const int first     = x0 / tileWidth;
    const int last      = (x1 - 1) / tileWidth;
    const uint16_t bits = ((2u << last) - 1) ^ ((1u << first) - 1);
    for (int row = y0 / tileHeight; row * tileHeight < y1; ++row) {
        const int fresh = bits & ~_tiles[row];
        _tiles[row] |= bits;
        _lineOnly[row] &= ~bits;
        for (int col = first; col <= last; ++col) {
            auto& used          = _used[row][col];
            const uint8_t left  = std::max(x0, col * tileWidth) / alignment;
            const uint8_t right = (std::min(x1, (col + 1) * tileWidth) + alignment - 1) / alignment;
            if (fresh & (1 << col)) {
                // The buffer starts black. On reuse only clear columns painted
                // the last time this tile was visible, even after a gap.
                if (used.right > used.left) {
                    auto p          = _pixels.data() + row * tileHeight * stride + used.left * alignment;
                    const int bytes = (used.right - used.left) * alignment * sizeof(*p);
                    for (int i = 0; i < tileHeight; ++i) std::memset(p + i * stride, 0, bytes);
                }
                used = {left, right};
            } else {
                used.left  = std::min(used.left, left);
                used.right = std::max(used.right, right);
            }
        }
    }
}

void Stage::span(int row, float left, float right, uint32_t rgb)
{
    left  = std::max(0.f, left);
    right = std::min(float(stride), right);
    if (row < 0 || row >= screen.height || right <= left) return;
    const int first = int(left), last = int(std::ceil(right)) - 1;
    cover(first, row, last + 1, row + 1);
    auto* p         = _pixels.data() + stride * row;
    const auto fill = Color::FromHex(rgb).ToRgb565();
    if (first == last) {
        edge(p[first], fill, int((right - left) * 32));
        return;
    }
    edge(p[first], fill, int((first + 1 - left) * 32));
    std::fill(p + first + 1, p + last, fill);
    edge(p[last], fill, int((right - last) * 32));
}

void Stage::bar(float x, float y, float w, float h, uint32_t rgb, int alpha)
{
    const int start   = std::max(0, int(x - w * .5f + .5f));
    const int end     = std::min(stride, int(x + w * .5f + .5f));
    const auto fill   = color(rgb, 255);
    const int opacity = (alpha + 4) / 8;
    const int height  = std::max(1, int(h + .5f));
    // Split a tilted line at tile boundaries to keep its damage local.
    for (int left = start; left < end;) {
        const int right = std::min(end, (left / tileWidth + 1) * tileWidth);
        float top       = y - height * .5f + (left + .5f - 640) * _slope;
        const float far = top + (right - left) * _slope;
        const int y0    = std::max(0, int(std::min(top, far)) - 1);
        const int y1    = std::min<int>(screen.height, int(std::max(top, far)) + height + 2);
        if (y1 > y0) cover(left, y0, right, y1);
        for (; left < right; ++left, top += _slope) {
            column(_pixels.data() + left, top, height, fill, opacity);
        }
    }
}

// Use the same centre and dimensions as the note bar. A zero stroke fills
// the rectangle, and the angle is relative to the judgement line.
void Stage::rect(float x, float y, float w, float h, float stroke, uint32_t rgb, int alpha, float angle)
{
    if (alpha < 4 || w <= 0 || h <= 0) return;
    const float cy = y + (x - 640) * _slope;
    angle += std::atan(_slope);
    const float c = std::cos(angle), s = std::sin(angle);
    const float rx = .5f * (w + 1), ry = .5f * (h + 1);
    const float extentX = rx * std::abs(c) + ry * std::abs(s);
    const float extentY = rx * std::abs(s) + ry * std::abs(c);
    const int left = std::max(0, int(x - extentX)), right = std::min<int>(stride, x + extentX + 1);
    const int top = std::max(0, int(cy - extentY)), bottom = std::min<int>(screen.height, cy + extentY + 1);
    if (left >= right || top >= bottom) return;

    const auto fill   = color(rgb, 255);
    const int opacity = (alpha + 4) / 8;
    const bool solid  = stroke <= 0 || 2 * stroke >= std::min(w, h);
    // Exclude a conservative axis-aligned hole from the tiles we have to
    // clear and upload. The tilted edges still get their full AA fringe.
    const float gapX = rx - stroke - 1 - ry * std::abs(s);
    const float gapY = ry - stroke - 1 - rx * std::abs(s);
    if (!solid && gapX >= tileWidth && gapY >= tileHeight && left < x - gapX && right > x + gapX && top < cy - gapY &&
        bottom > cy + gapY) {
        const int y0 = int(cy - gapY) + 1, y1 = int(cy + gapY);
        cover(left, top, right, y0);
        cover(left, y0, int(x - gapX) + 1, y1);
        cover(int(x + gapX), y0, right, y1);
        cover(left, y1, right, bottom);
    } else {
        cover(left, top, right, bottom);
    }
    // Distance to each pair of edges changes by |cos| or |sin| per
    // horizontal pixel. Cap the reciprocals to keep nearly level lines safe.
    const float stepX = 1.f / std::max(std::abs(c), .001f);
    const float stepY = 1.f / std::max(std::abs(s), .001f);
    auto paint        = [=, this](int start, int end) {
        for (int row = start; row < end; ++row) {
            auto* dst      = _pixels.data() + row * stride;
            const float dy = row + .5f - cy;
            for (int col = left; col < right;) {
                const float dx    = col + .5f - x;
                const float edgeX = rx - std::abs(dx * c + dy * s);
                const float edgeY = ry - std::abs(dy * c - dx * s);
                const float outer = std::min(edgeX, edgeY);
                if (outer <= 0) {
                    col += 1 + int(std::max(-edgeX * stepX, -edgeY * stepY));
                    continue;
                }
                if (!solid && outer >= stroke + 1) {
                    col += 1 + int(std::min((edgeX - stroke - 1) * stepX, (edgeY - stroke - 1) * stepY));
                    continue;
                }
                // Along the long edges, blend a run at constant opacity.
                // Stop before either antialiased boundary or the next corner.
                if (edgeX > 5 && edgeY >= 1 && edgeY <= stroke) {
                    const float flat = std::min(edgeY - 1, stroke - edgeY) * stepY;
                    const int stop   = std::min(right, col + 1 + int(std::min(edgeX - 1, flat)));
                    while (col < stop) edge(dst[col++], fill, opacity);
                    continue;
                }
                const float coverage = solid ? outer : std::min(outer, stroke + 1 - outer);
                edge(dst[col++], fill, int(opacity * std::min(1.f, coverage) + .5f));
            }
        }
    };
#ifdef TAB5_DEVICE_DISPLAY
    // Both halves write disjoint rows. Join before blending the next outline.
    WarpWork::split(top, bottom, 1, paint, 64);
#else
    paint(top, bottom);
#endif
}

void Stage::hold(float x0, float y0, float w0, float x1, float y1, float w1, bool held, int fade)
{
    if (y1 - y0 < 1) return;
    // Upper and lower cross sections lie in the same tilted plane.
    float x[] = {x0 - w0 / 2, x0 + w0 / 2, x1 + w1 / 2, x1 - w1 / 2};
    float y[] = {y0, y0, y1, y1};
    for (int i = 0; i < 4; ++i) y[i] += (x[i] - 640) * _slope;
    const int top    = std::max(0, int(*std::min_element(y, y + 4)));
    const int bottom = std::min<int>(screen.height, 1 + int(*std::max_element(y, y + 4)));
    const int first  = std::max(0, int(std::min(x[0], x[3])) - 1);
    const int last   = std::min(stride, int(std::max(x[1], x[2])) + 2);
    if (top >= bottom || first >= last) return;
    float step[4]{};
    for (int i = 0, j = 3; i < 4; j = i++) {
        if (y[j] != y[i]) step[i] = (x[j] - x[i]) / (y[j] - y[i]);
    }
    constexpr uint32_t blue = 0x63d7ff;
    const auto border       = color(blue, fade);
    for (int row = top; row < bottom; ++row) {
        float a = last, b = first;
        for (int i = 0, j = 3; i < 4; j = i++) {
            if ((y[i] <= row + .5f) == (y[j] <= row + .5f)) continue;
            const float u = x[i] + step[i] * (row + .5f - y[i]);
            a             = std::min(a, u);
            b             = std::max(b, u);
        }
        a = std::max(0.f, a);
        b = std::min(float(stride - 1), b);
        if (b - a < 2) continue;
        const int left = int(a), right = int(b);
        cover(left, row, right + 1, row + 1);
        auto p          = _pixels.data() + stride * row;
        const int level = (held ? 90 : 44) + (held ? 106 : 62) * (row - top) / (bottom - top);
        std::fill(p + left + 1, p + right, color(blue, level * fade / 255));
        edge(p[left], border, int((left + 1 - a) * 32));
        edge(p[right], border, int((b - right) * 32));
        p[left + 1] = p[right - 1] = border;
    }
}

bool Stage::submit(Canvas& canvas) const
{
    // Match the LCD's 16-pixel damage alignment, then coalesce spans
    // vertically so tall ribbons don't cost a command per tile row.
    auto pending = _tiles;
    for (int row = 0; row < rows; ++row) {
        while (pending[row]) {
            const int first  = __builtin_ctz(pending[row]);
            const bool fixed = _lineOnly[row] & (1 << first);
            auto group       = [&](int r) { return pending[r] & (fixed ? _lineOnly[r] : ~_lineOnly[r]); };
            int end          = first + 1;
            while (end < columns && (group(row) & (1 << end))) ++end;
            const int bits = (1 << end) - (1 << first);
            int bottom     = row;
            int left = stride / alignment, right = 0;
            do {
                left  = std::min<int>(left, _used[bottom][first].left);
                right = std::max<int>(right, _used[bottom][end - 1].right);
                pending[bottom++] &= ~bits;
            } while (bottom < rows && (group(bottom) & bits) == bits);
            const Point pos{int16_t(left * alignment), int16_t(row * tileHeight)};
            const auto src = SurfaceView::FromRgb565(_pixels.data() + pos.y * stride + pos.x,
                                                     (right - left) * alignment, (bottom - row) * tileHeight, stride);
            if (!canvas.BlitSurface(2000 + row * columns + first, src, pos, fixed ? _lineRevision : _revision))
                return false;
        }
    }
    return true;
}
}  // namespace tab5::magic
