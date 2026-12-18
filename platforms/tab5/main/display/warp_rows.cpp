#include "warp_rows.h"
#include "warp_work.h"
#include <algorithm>

namespace tab5 {

using render::Rect;

// Sweep the boundaries of equal-colored intervals in adjacent columns.
// Only rows changing color need to end a span or start a new one.
void WarpRows::transpose(Rect box)
{
    for (int y = box.y; y < box.Bottom(); ++y) lines[y].count = 0;
    auto difference = [](const Column& a, const Column& b, auto visit) {
        int k = 0;
        for (int i = 0; i < a.count; ++i) {
            const auto s = a.spans[i];
            int y        = s.x;
            while (k < b.count && b.spans[k].end <= y) ++k;
            for (int j = k; j < b.count && b.spans[j].x < s.end; ++j) {
                const auto other = b.spans[j];
                if (other.color != s.color) continue;
                for (; y < other.x; ++y) visit(y, s.color);
                y = other.end;
            }
            for (; y < s.end; ++y) visit(y, s.color);
        }
    };
    const Column empty{};
    for (int x = box.x; x <= box.Right(); ++x) {
        const auto& previous = x > box.x ? columns[x - 1] : empty;
        const auto& next     = x < box.Right() ? columns[x] : empty;
        difference(previous, next, [&](int y, uint16_t) {
            auto& line                     = lines[y];
            line.spans[line.count - 1].end = x;
        });
        difference(next, previous, [&](int y, uint16_t color) {
            auto& line = lines[y];
            if (line.count == int(std::size(line.spans))) {
                flushRow(y);
                line.count = 0;
            }
            line.spans[line.count++] = {int16_t(x), int16_t(x), color};
        });
    }
}

void WarpRows::flushRow(int y)
{
    const auto& row = lines[y];
    for (int i = 0; i < row.count; ++i) {
        const auto& span = row.spans[i];
        fill(scratch + y * screen.width + span.x, span.end - span.x, span.color);
    }
}

void WarpRows::flush(Rect box)
{
    WarpWork::split(box.y, box.Bottom(), 1, [&](int start, int end) {
        for (int y = start; y < end; ++y) flushRow(y);
    });
}

void WarpRows::resolveRight()
{
    lines.swap(rightLines);
    flush(rightCard);
    lines.swap(rightLines);
}

void WarpRows::draw(const render::Surface& dst, render::Point origin, render::Rect clip) const
{
    if (fused && !rightShadow.Empty() && shadow.Right() > rightShadow.x) {
        // Before the cards have separated the right group has already
        // been composited into scratch. Split at the top and bottom of
        // each shadow so we never read the unpainted corners of the union.
        while (clip.height > 0) {
            Rect region{};
            int end = clip.Bottom();
            for (const auto box : {shadow, rightShadow}) {
                if (clip.y < box.y) {
                    end = std::min<int>(end, box.y);
                } else if (clip.y < box.Bottom()) {
                    end    = std::min<int>(end, box.Bottom());
                    region = region.Union(box);
                }
            }
            auto part   = clip;
            part.height = end - clip.y;
            drawRegion(dst, origin, part, region, card, lines.get());
            clip.height -= part.height;
            clip.y = end;
        }
        return;
    }
    if (fused && !rightShadow.Empty() && clip.Right() > rightShadow.x) {
        auto right  = clip;
        right.x     = std::max(clip.x, rightShadow.x);
        right.width = clip.Right() - right.x;
        drawRegion(dst, origin, right, rightShadow, rightCard, rightLines.get());
        clip.width -= right.width;
        if (!clip.width) return;
    }
    drawRegion(dst, origin, clip, shadow, card, lines.get());
}

void WarpRows::drawRegion(const render::Surface& dst, render::Point origin, render::Rect clip, Rect region, Rect bounds,
                          const Row* rows) const
{
    const int right = clip.Right();
    for (int y = clip.y; y < clip.Bottom(); ++y) {
        const int offset = y * screen.width;
        auto* out        = dst.RowPtr(y - origin.y) + (clip.x - origin.x);
        int x            = clip.x;
        auto copy        = [&](const uint16_t* from, int end) {
            if (end > x) {
                std::memcpy(out + (x - clip.x), from + offset + x, (end - x) * 2);
                x = end;
            }
        };
        if (fused && (y < region.y || y >= region.Bottom() || clip.x >= region.Right() || right <= region.x)) {
            copy(home, right);
            continue;
        }
        if (fused) copy(home, region.x);
        if (y >= bounds.y && y < bounds.Bottom()) {
            const auto& row = rows[y];
            for (int i = 0; i < row.count; ++i) {
                const auto& span = row.spans[i];
                if (span.end <= x) continue;
                if (span.x >= right) break;
                copy(scratch, span.x);
                const int end = std::min<int>(span.end, right);
                fill(out + (x - clip.x), end - x, span.color);
                x = end;
            }
        }
        copy(scratch, fused ? std::min<int>(right, region.Right()) : right);
        if (fused) copy(home, right);
    }
}

}  // namespace tab5
