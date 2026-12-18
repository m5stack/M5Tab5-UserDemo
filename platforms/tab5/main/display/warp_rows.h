#pragma once

#include <graphics/renderer.h>
#include <cstring>
#include <functional>
#include <memory>
#include <new>

namespace tab5 {

// Keep long flat spans as commands until their strip is in internal SRAM.
struct WarpRows {
    struct Span {
        int16_t x, end;
        uint16_t color;
    };
    struct Row {
        int count;
        Span spans[12];
    };
    struct Column {
        int count;
        Span spans[20];
    };
    std::unique_ptr<Column[]> columns;
    std::unique_ptr<Row[]> lines, rightLines;
    const uint16_t* source = nullptr;
    uint32_t id = 0, version = 0;
    const uint16_t* home = nullptr;
    uint16_t* scratch    = nullptr;
    render::Rect shadow{}, rightShadow{}, card{}, rightCard{};
    bool fused = false, rightReady = false;
    std::array<std::function<void()>, 2> previews;

    WarpRows* begin()
    {
        source = home = scratch = nullptr;
        fused = rightReady = false;
        previews           = {};
        rightCard          = {};
        return lines && columns ? this : nullptr;
    }

    // Aligned RGB565 pairs keep the long middle of a span word-addressable.
    static void fill(uint16_t* out, int n, uint16_t color)
    {
        if (n <= 0) return;
        if (uintptr_t(out) & 2) {
            *out++ = color;
            --n;
        }
        const uint32_t pair = color | (uint32_t(color) << 16);
        out                 = static_cast<uint16_t*>(__builtin_assume_aligned(out, 4));
        for (; n >= 16; n -= 16, out += 16) {
            for (int i = 0; i < 8; ++i) std::memcpy(out + 2 * i, &pair, sizeof(pair));
        }
        for (; n >= 2; n -= 2, out += 2) std::memcpy(out, &pair, sizeof(pair));
        if (n) *out = color;
    }

    bool matches(const render::DrawCmd& cmd) const
    {
        return source && cmd.id == id && cmd.content_version == version && cmd.type == render::CmdType::kBlitSurface &&
               cmd.payload.blit_surface.src.data == source;
    }

    void transpose(render::Rect box);
    void flushRow(int y);
    void flush(render::Rect box);
    void resolveRight();
    void drawRegion(const render::Surface& dst, render::Point origin, render::Rect clip, render::Rect region,
                    render::Rect bounds, const Row* rows) const;
    void draw(const render::Surface& dst, render::Point origin, render::Rect clip) const;
};
}  // namespace tab5
