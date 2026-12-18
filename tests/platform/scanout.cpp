#include "scanout_panel.h"
#include "pattern.h"
#include "screen.h"
#include <algorithm>
#include <memory>
#include <vector>

using namespace mcui::render;
using scanout_test::Panel;
using scanout_test::Pixels;

// Compare the device's reusable DMA surfaces to a fresh full frame.
// The preview moves inside a rounded border and can cover the artwork,
// partially transparent controls and the border itself.
static bool overlays(const Pixels& image, int width, int height)
{
    TestScreen reference;
    Panel panel;
    const auto strip = [&](int slot) {
        return Surface::FromBytes(panel.staging[slot].data(), width, height, width * 2, PixelFormat::kRgb565);
    };
    auto renderer = std::make_unique<tab5::Renderer>(panel, strip(0), strip(1));
    for (int x : {65, 212, 229, 400, 229, 212, 65, 0}) {
        auto draw = [&](Canvas& canvas) {
            if (!canvas.BlitSurface(1, SurfaceView::FromRgb565(image.data(), 1280, 720, 1280), {})) return false;
            if (!x) return true;
            if (!canvas.RoundRect(2, {208, 190, 145, 90}, 16, Color::FromHex(0x559922))) return false;
            const Rect card{int16_t(x - 40), 116, 508, 318};
            const uint8_t alpha = x == 65 ? 125 : 255;
            auto fill           = Color::FromHex(0x543210);
            fill.a              = alpha;
            if (!canvas.RoundRect(3, card, 24, fill, 1, Color::FromHex(0x444444))) return false;
            if (x != 400) {
                const auto preview = SurfaceView::FromRgb565(image.data(), 500, 304, 1280);
                if (!canvas.PushClip({int16_t(x - 32), 124, 492, 302}) ||
                    !canvas.BlitTransform(4, preview, Matrix2D::Translate(x - 35, 123), SampleMode::kNearest, 1,
                                          BlendMode::kSrcOver, alpha) ||
                    !canvas.PopClip())
                    return false;
            }
            // The second group briefly overlaps the first and then moves clear.
            // Both the clipped preview and the card beneath it cover earlier commands.
            const int16_t left = 920 - x;
            const auto group   = SurfaceView::FromRgb565(image.data(), 312, 452, 1280);
            return canvas.RoundRect(5, {int16_t(x + 72), 145, 23, 23}, 11, Color::FromHex(0xbbee22)) &&
                   canvas.RoundRect(6, {left, 74, 336, 476}, 36, fill, 1, Color::FromHex(0x444444)) &&
                   canvas.BlitSurface(7, group, {int16_t(left + 12), 86}) &&
                   canvas.RoundRect(8, {int16_t(left + 90), 110, 137, 164}, 18, Color::FromHex(0xcc8844));
        };
        reference.renderer->invalidate();
        if (!reference.renderer->frame(draw) || !renderer->frame(draw) || !matches(panel, reference.pixels))
            return false;
    }
    return true;
}

static bool scaled_frames()
{
    Panel panel;
    Pixels raster(tab5::stripPixels);
    const auto surface = Surface::FromBytes(raster.data(), 1280, tab5::stripRows, 2560, PixelFormat::kRgb565);
    auto renderer      = std::make_unique<tab5::Renderer>(panel, surface);
    auto background    = [](Canvas& canvas) { return canvas.FillRect(1, tab5::screen, Color::FromHex(0xffffff)); };
    if (!renderer->frame(background)) return false;
    const auto strips = panel.submissions;
    Pixels source(1024 * 576, 0x001f);
    auto draw = [&](Canvas& canvas, float factor = 2.f) {
        const int w = int(1280 / factor), h = int(720 / factor);
        return canvas.BlitTransform(2, SurfaceView::FromRgb565(source.data(), w, h, w), Matrix2D::Scale(factor, factor),
                                    SampleMode::kBilinear, 1, BlendMode::kSrcOver, 255, false, {}, EdgeMode::kClamp);
    };
    for (float factor : {2.5f, 2.f, 1.25f}) {
        if (!renderer->frame([&](Canvas& canvas) { return draw(canvas, factor); }) ||
            !matches(panel, Pixels(tab5::framePixels, 0x001f)))
            return false;
    }
    if (panel.scales != 3 || panel.submissions != strips) return false;
    // An unchanged command list from before the direct frames still needs a full repaint.
    if (!renderer->frame(background) || !matches(panel, Pixels(tab5::framePixels, 0xffff))) return false;
    auto cursor = [&](Canvas& canvas) {
        return draw(canvas) && canvas.FillRect(3, {0, 0, 16, 16}, Color::FromHex(0xff0000));
    };
    if (!renderer->frame(cursor) || panel.scales != 3 || panel.frame[1279 * 720] != 0xf800) return false;
    panel.rejectScale = true;
    if (!renderer->frame(draw) || panel.scales != 4 || !matches(panel, Pixels(tab5::framePixels, 0x001f))) return false;
    panel.rejectScale = false;
    panel.scanning    = true;
    if (renderer->frame(draw) || renderer->frame(draw) || panel.scales != 5) return false;
    panel.scanning = false;
    return renderer->frame(background) && matches(panel, Pixels(tab5::framePixels, 0xffff));
}

int main()
{
    Pixels image(tab5::framePixels);
    for (int y = 0; y < 720; ++y) {
        for (int x = 0; x < 1280; ++x) image[y * 1280 + x] = (y << 6) | (x & 63);
    }
    if (!overlays(image, tab5::fastWidth, tab5::fastRows) || !overlays(image, tab5::screen.width, tab5::stripRows))
        return 23;
    if (!scaled_frames()) return 24;
    image.front()     = 0xf800;
    image[1279]       = 0x07e0;
    image[719 * 1280] = 0x001f;
    image.back()      = 0xffff;
    Pixels raster(tab5::stripPixels);
    const auto surface = Surface::FromBytes(raster.data(), 1280, tab5::stripRows, 2560, PixelFormat::kRgb565);
    auto draw          = [&](Canvas& canvas) {
        return canvas.BlitSurface(1, SurfaceView::FromRgb565(image.data(), 1280, 720, 1280), {});
    };

    Panel ppa;
    auto renderer = std::make_unique<tab5::Renderer>(ppa, surface);
    ppa.stalled   = 0;
    if (renderer->frame(draw) || ppa.submissions != 2 || ppa.presented()) return 1;
    const auto held = ppa.staging[0];
    if (renderer->frame(draw) || ppa.submissions != 2 || ppa.staging[0] != held || ppa.bad) return 2;
    ppa.stalled = -1;
    if (!renderer->frame(draw) || !renderer->stats().full_frame || !matches(ppa, image)) return 3;
    if (ppa.submissions != 25 || ppa.flips != 1 || ppa.waits <= ppa.submissions) return 4;

    // Continuous playback may prepare commands while a flip is pending.
    // The next frame, even a paused one, must wait before touching either page.
    ppa.scanning = true;
    renderer->invalidate();
    if (!renderer->frame(draw, true) || !matches(ppa, image) || ppa.submitted != ppa.back.data()) return 25;
    const auto transfers = ppa.submissions;
    renderer->invalidate();
    if (renderer->frame(draw) || ppa.submissions != transfers || ppa.bad) return 26;
    ppa.scanning = false;
    if (!renderer->frame(draw) || !matches(ppa, image) || ppa.submitted != ppa.frame.data()) return 27;

    // The 5X draws straight into the alternating DMA buffers. A missing
    // completion must leave both strips intact across retries.
    Panel direct;
    auto transfer = [&](int slot) {
        return Surface::FromBytes(direct.staging[slot].data(), tab5::fastWidth, tab5::fastRows, tab5::fastWidth * 2,
                                  PixelFormat::kRgb565);
    };
    renderer       = std::make_unique<tab5::Renderer>(direct, transfer(0), transfer(1));
    direct.stalled = 0;
    if (renderer->frame(draw) || direct.submissions != 2 || direct.flips) return 19;
    const auto first  = direct.staging[0];
    const auto second = direct.staging[1];
    image[60] ^= 0xffff;
    if (renderer->frame(draw) || direct.staging[0] != first || direct.staging[1] != second || direct.bad) return 20;
    direct.stalled = -1;
    constexpr int tiles =
        (tab5::screen.width / tab5::fastWidth) * ((tab5::screen.height + tab5::fastRows - 1) / tab5::fastRows);
    if (!renderer->frame(draw) || !matches(direct, image) || direct.submissions != 2 + tiles) return 21;
    direct.reject = direct.submissions + 2;
    image[100] ^= 0xff;
    renderer->invalidate();
    if (!renderer->frame(draw) || !matches(direct, image)) return 22;

    Panel fallback;
    fallback.reject = 2;
    renderer        = std::make_unique<tab5::Renderer>(fallback, surface);
    if (!renderer->frame(draw) || !matches(fallback, image)) return 5;
    if (fallback.waits != 1 || fallback.flips != 1) return 6;

    Panel blocked;
    blocked.reject  = 2;
    blocked.stalled = 0;
    renderer        = std::make_unique<tab5::Renderer>(blocked, surface);
    if (renderer->frame(draw) || blocked.flips || blocked.presented()) return 11;
    blocked.stalled = -1;
    if (!renderer->frame(draw) || !matches(blocked, image) || blocked.submissions != 2) return 12;

    Panel cpu(false);
    renderer       = std::make_unique<tab5::Renderer>(cpu, surface);
    cpu.failSubmit = true;
    if (renderer->frame(draw) || cpu.flips != 1 || cpu.presented()) return 7;
    cpu.failSubmit = false;
    if (!renderer->frame(draw) || !matches(cpu, image) || !renderer->stats().full_frame) return 8;

    // Alternate disjoint and overlapping tiles, including separated runs in a scan line.
    for (auto* panel : {&cpu, &ppa}) {
        auto expected = panel->frame;
        uint16_t data[16 * 17]{};
        auto patch = Surface::FromBytes(data, 16, 16, 34, PixelFormat::kRgb565);
        for (int n = 0; n < 6; ++n) {
            panel->BeginFrame(tab5::screen);
            for (int y : {0, 32, 704}) {
                if (n % 2 && y != 32) continue;
                const int x = n % 3 ? 1264 : 0;
                for (int j = 0; j < 16; ++j) {
                    for (int i = 0; i < 16; ++i) {
                        data[j * 17 + i]                       = n * 1024 + y + i + j;
                        expected[(1279 - x - i) * 720 + y + j] = data[j * 17 + i];
                    }
                }
                const auto before = panel->frame;
                panel->Present({int16_t(x), int16_t(y), 16, 16}, patch);
                if (panel->frame != before) return 15;
            }
            panel->EndFrame();
            if (!panel->presented() || panel->bad || panel->frame != expected) return 9;
        }
        panel->BeginFrame(tab5::screen);
        panel->Present({1279, 718, 16, 16}, patch);
        panel->EndFrame();
        if (panel->presented() || panel->frame != expected) return 10;

        // A late completion leaves both pages owned by the controller.
        renderer        = std::make_unique<tab5::Renderer>(*panel, surface);
        panel->scanning = true;
        if (renderer->frame(draw) || panel->presented() || panel->frame != expected) return 16;
        const auto pending = panel->back;
        const auto count   = panel->flips;
        image[100] ^= 0xffff;
        if (renderer->frame(draw) || panel->flips != count || panel->frame != expected || panel->back != pending)
            return 17;
        panel->scanning = false;
        if (!renderer->frame(draw) || !matches(*panel, image)) return 18;
    }

    Panel diagnostic;
    renderer = std::make_unique<tab5::Renderer>(diagnostic, surface);
    if (!drawPattern(*renderer) || diagnostic.bad || diagnostic.submissions != 24) return 13;
    const auto& pixels = diagnostic.frame;
    if (pixels[1279 * 720] != 0xf800 || pixels[0] != 0x07e0 || pixels.back() != 0x001f || pixels[719] != 0 ||
        pixels[716] != 0xffff)
        return 14;
}
