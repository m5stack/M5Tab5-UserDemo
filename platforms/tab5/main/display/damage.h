#pragma once

#include <graphics/renderer.h>
#include "warp_work.h"
#include <array>
#include <bit>
#include <cstring>

namespace tab5 {

// One bit per aligned tile. A column in landscape is a run of contiguous
// pixels in each of the corresponding portrait scan lines.
class Damage {
public:
    static constexpr int tile = 16;
    static_assert(screen.width % tile == 0 && screen.height % tile == 0 && screen.height / tile < 64);

    bool mark(mcui::render::Rect target)
    {
        if ((target.x | target.y | target.width | target.height) % tile) {
            return false;
        }
        const auto bits = ((uint64_t{1} << (target.width / tile)) - 1) << (target.x / tile);
        for (int row = target.y / tile; row < target.Bottom() / tile; ++row) {
            _rows[row] |= bits;
        }
        return true;
    }

    // The back buffer is one update behind. Copy only the tiles changed last
    // time that this frame didn't overwrite. A full-screen camera needs no copy.
    void restore(uint16_t* back, const uint16_t* front, const Damage& updated) const
    {
        // The first smaller update after a large transition leaves two
        // wide margins to restore. Split disjoint native scan lines only.
        int first = 0, last = _rows.size();
        while (first < last && !(_rows[first] & ~updated._rows[first])) ++first;
        if (first == last) return;
        while (!(_rows[last - 1] & ~updated._rows[last - 1])) --last;
        WarpWork::split(first * tile, last * tile, tile,
                        [&](int start, int end) { copyRows(back, front, updated, start / tile, end / tile); });
    }

private:
    void copyRows(uint16_t* back, const uint16_t* front, const Damage& updated, int start, int end) const
    {
        for (int row = start; row < end; ++row) {
            auto missing = _rows[row] & ~updated._rows[row];
            while (missing) {
                const int first = std::countr_zero(missing);
                const int count = std::countr_one(missing >> first);
                for (int i = 0; i < tile; ++i) {
                    const size_t offset = (row * tile + i) * screen.height + first * tile;
                    std::memcpy(back + offset, front + offset, count * tile * sizeof(uint16_t));
                }
                missing &= ~((uint64_t{1} << (first + count)) - 1);
            }
        }
    }

    std::array<uint64_t, screen.width / tile> _rows{};
};

}  // namespace tab5
