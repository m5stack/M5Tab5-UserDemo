#pragma once

#include <graphics/renderer.h>
#include <memory>
#include <vector>

struct TestScreen final : tab5::Display {
    using Pixels  = std::vector<uint16_t>;
    using Rect    = mcui::render::Rect;
    using Surface = mcui::render::Surface;

    Pixels pixels                            = Pixels(tab5::screen.Area());
    std::unique_ptr<tab5::Renderer> renderer = std::make_unique<tab5::Renderer>(
        *this, Surface::FromBytes(pixels.data(), tab5::screen.width, tab5::screen.height, tab5::screen.width * 2,
                                  mcui::render::PixelFormat::kRgb565));

    void Present(const Rect&, const Surface&) override
    {
    }
    bool presented() const override
    {
        return true;
    }
};
