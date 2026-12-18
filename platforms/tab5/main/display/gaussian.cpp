#include "gaussian.h"
#include <algorithm>

namespace tab5 {

void Gaussian::invalidate(render::Rect area)
{
    if (area.Empty()) return;
    const int x0 = std::max(0, area.x - _radius) / _width;
    const int x1 = std::min<int>(screen.width, area.Right() + _radius);
    const int y0 = std::max(0, area.y - _radius) / _height;
    const int y1 = std::min<int>(screen.height, area.Bottom() + _radius);
    for (int y = y0; y * _height < y1; ++y) {
        for (int x = x0; x * _width < x1; ++x) _dirty.set(y * _columns + x);
    }
}

// Symmetric separable kernel, center tap first. Keep all ten fractional
// bits between passes so thin traces don't disappear into RGB565 rounding.
template <int... Taps>
void Gaussian::filter(int x, int y, uint16_t* target)
{
    constexpr int weights[] = {Taps...};
    constexpr int radius    = sizeof...(Taps) - 1;
    static_assert(radius <= _radius && 2 * (Taps + ...) - weights[0] == 1024);
    const int start = y * screen.width + x;
    for (int row = 0; row < _height + 2 * radius; ++row) {
        const int sy    = std::clamp(y + row - radius, 0, screen.height - 1);
        const auto* src = _planes[0] + sy * screen.width;
        for (int col = 0; col < _width; ++col) {
            const int sx     = x + col;
            const unsigned p = src[sx];
            unsigned r = (p >> 11) * weights[0], g = ((p >> 5) & 63) * weights[0], b = (p & 31) * weights[0];
            for (int i = 1; i <= radius; ++i) {
                const unsigned a = src[std::max(sx - i, 0)];
                const unsigned c = src[std::min(sx + i, screen.width - 1)];
                r += ((a >> 11) + (c >> 11)) * weights[i];
                g += (((a >> 5) & 63) + ((c >> 5) & 63)) * weights[i];
                b += ((a & 31) + (c & 31)) * weights[i];
            }
            _rows[row][col] = {uint16_t(r), uint16_t(g), uint16_t(b)};
        }
    }
    for (int row = 0; row < _height; ++row) {
        auto* dst = target + start + row * screen.width;
        for (int col = 0; col < _width; ++col) {
            const auto p = _rows[row + radius][col];
            unsigned r = p.r * weights[0], g = p.g * weights[0], b = p.b * weights[0];
            for (int i = 1; i <= radius; ++i) {
                const auto a = _rows[row + radius - i][col];
                const auto c = _rows[row + radius + i][col];
                r += (a.r + c.r) * weights[i];
                g += (a.g + c.g) * weights[i];
                b += (a.b + c.b) * weights[i];
            }
            auto round = [](unsigned v) { return (v + (1 << 19)) >> 20; };
            dst[col]   = uint16_t(round(r) << 11 | round(g) << 5 | round(b));
        }
    }
}

void Gaussian::refresh(render::Rect band)
{
    for (int y = band.y / _height; y * _height < band.Bottom(); ++y) {
        for (int x = band.x / _width; x * _width < band.Right(); ++x) {
            const int index = y * _columns + x;
            if (!_dirty[index]) continue;
            _dirty.reset(index);
            const int left = x * _width, top = y * _height;
            // Normalized Gaussians with sigma 0.5, 0.725, 1, 1.35 and 1.8 px.
            filter<806, 109>(left, top, _planes[1]);
            filter<562, 218, 13>(left, top, _planes[2]);
            filter<408, 248, 55, 5>(left, top, _planes[3]);
            filter<302, 230, 101, 26, 4>(left, top, _planes[4]);
            filter<228, 194, 122, 57, 19, 5, 1>(left, top, _planes[5]);
        }
    }
}

}  // namespace tab5
