#pragma once

#include <graphics/renderer.h>
#include <array>
#include <bitset>

namespace tab5 {

// Every plane has the original pixel grid. Only tiles touched by changed
// controls need filtering again after the static artwork is prepared.
class Gaussian {
public:
    static constexpr int levels = 5;
    using Planes                = std::array<uint16_t*, levels + 1>;

    explicit Gaussian(Planes planes) : _planes(planes)
    {
    }
    void invalidate(render::Rect area);
    void refresh(render::Rect band);
    const Planes& planes() const
    {
        return _planes;
    }

private:
    static constexpr int _width = 32, _height = 16, _radius = 6;
    static constexpr int _columns = screen.width / _width;
    static_assert(screen.width % _width == 0 && screen.height % _height == 0);

    struct Color {
        uint16_t r, g, b;
    };
    Planes _planes;
    std::bitset<_columns*(screen.height / _height)> _dirty;
    Color _rows[_height + 2 * _radius][_width];

    template <int... Taps>
    void filter(int x, int y, uint16_t* target);
};

}  // namespace tab5
