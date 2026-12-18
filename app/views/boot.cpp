#include "boot.h"
#include <graphics/renderer.h>
#include <graphics/text.h>
#include <graphics/theme.h>
#include <hal/board_variant.h>
#include <views/home/presenter.h>
#include <assets/images.h>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace tab5 {

namespace {
constexpr int _tab_x                = TAB5_BOARD_TAB5X ? 497 : 504;
constexpr int _tab_y                = TAB5_BOARD_TAB5X ? 321 : 309;
constexpr int _suffix_x             = TAB5_BOARD_TAB5X ? 667 : 692;
constexpr int _suffix_y             = TAB5_BOARD_TAB5X ? 321 : 308;
constexpr uint32_t _suffix_duration = 400;

struct BootTiming {
    uint32_t versionStart;
    uint32_t logoStart;
    uint32_t settleAndHold;
    bool sound;
};

#ifdef __EMSCRIPTEN__
// Silent previews need only a short hold. Reduced motion skips the slide.
constexpr BootTiming _timing{0, 0, 300, false};
#else
constexpr BootTiming _timing{200, 400, 450, true};
#endif
constexpr uint32_t _suffix_start   = _timing.logoStart + HomeEntrance::duration;
constexpr uint32_t _earliest_entry = _suffix_start + _suffix_duration + _timing.settleAndHold;
constexpr uint32_t _bake_deadline  = 3010;  // Fall back to complete frames if the cache runs out of memory.

// Original 5 / 5X spring, sampled by elapsed time so skipped frames do not
// shift the sound cue. Both boards travelled from +700 to +82 relative to centre.
float suffix_offset(uint32_t ms)
{
    if (ms >= 700) return 0;  // The remaining oscillation is below half a pixel.
    constexpr float damping   = .8f;
    constexpr float frequency = .6f;  // sqrt(1 - damping²)
    const float t             = 2.f * std::numbers::pi_v<float> * ms / (_suffix_duration * 1.2f);
    return 618.f * std::exp(-damping * t) * (std::cos(frequency * t) + damping / frequency * std::sin(frequency * t));
}

uint8_t opacity(uint32_t ms, uint32_t start, uint32_t duration)
{
    if (ms <= start) return 0;
    if (ms >= start + duration) return 255;
    const float t = float(ms - start) / duration;
    return std::lround(255 * t * t * (3.f - 2.f * t));
}

render::Rect logo_bounds()
{
    return {_tab_x, _suffix_y, int16_t(_suffix_x + assets::logo_suffix.width - _tab_x),
            int16_t(_tab_y + assets::logo_tab.height - _suffix_y)};
}

bool draw_tab(render::Canvas& canvas, render::Rect)
{
    return canvas.BlitSurface(100, assets::logo_tab, {_tab_x, _tab_y});
}

bool draw_logo(render::Canvas& canvas, render::Rect bounds)
{
    return draw_tab(canvas, bounds) && canvas.BlitSurface(102, assets::logo_suffix, {_suffix_x, _suffix_y});
}

bool draw_retreat(render::Canvas& canvas, HomeEntrance::Logo pose)
{
    const auto part = [&](uint32_t id, const render::SurfaceView& image, int x, int y) {
        auto m = render::Matrix2D::Scale(pose.scale, pose.scale);
        m.tx   = 640 + (x - 640) * pose.scale;
        m.ty   = 360 + (y - 360) * pose.scale;
        return canvas.BlitTransform(id, image, m, render::SampleMode::kBilinear, 0, render::BlendMode::kSrcOver,
                                    pose.alpha);
    };
    return part(100, assets::logo_tab, _tab_x, _tab_y) && part(102, assets::logo_suffix, _suffix_x, _suffix_y);
}
}  // namespace

BootView::Step BootView::update(uint32_t now)
{
    if (!_running) {
        _running  = true;
        _started  = now;
        _enter_at = _transition == BakedWindow ? _bake_deadline : _earliest_entry;
        if (_transition == ReducedMotion) _enter_at -= _suffix_duration;
        _suffix_left = screen.width;
        return {.redraw = true};
    }
    const auto elapsed = now - _started;
    Step step;
    if (elapsed >= _suffix_start && _transition != ReducedMotion) {
        const auto offset = suffix_offset(elapsed - _suffix_start);
        const int16_t x   = _suffix_x + std::lround(offset);
        step.redraw       = x != _suffix_left;
        _suffix_left      = x;
        if (_timing.sound && !_sound_played && offset < 8.f) {
            _sound_played = step.playSound = true;
        }
    }
    if (elapsed >= _suffix_start && _logo_elapsed < HomeEntrance::duration) _turn = {};
    if (elapsed >= _enter_at + (_transition == ReducedMotion ? 0 : HomeEntrance::duration)) {
        _entrance.release();
        step.finished = true;
        return step;
    }

    const auto logo = elapsed > _timing.logoStart ? std::min(elapsed - _timing.logoStart, HomeEntrance::duration) : 0;
    const auto version = opacity(elapsed, _timing.versionStart, _suffix_start - _timing.versionStart);
    step.redraw |= logo != _logo_elapsed || version != _version_opacity;
    _logo_elapsed    = logo;
    _version_opacity = version;
    // The first frame enabled the backlight. On device, use the entire logo
    // sequence to bake the entrance, including ticks without a redraw.
    if (!_prepared && (_transition == BakedWindow || (_transition == Window && elapsed >= _enter_at - 80))) {
        _prepared = step.prepare = step.redraw = true;
    }
    if (_transition == BakedWindow && elapsed < _enter_at) {
        // Start on a fresh tick so the last strip cannot consume the first animation frame.
        if (_entrance.baked()) {
            _enter_at = std::max(elapsed, _earliest_entry);
        } else {
            // The TAB projection costs more than a suffix blit. Use idle ticks for larger strips.
            const int rows = elapsed < _suffix_start || step.playSound ? 24 : 40;
            _entrance.prepareNext(step.redraw ? rows : 96);
        }
    }
    if (elapsed > _enter_at) step.redraw |= _entrance.advance(elapsed - _enter_at);
    return step;
}

bool BootView::draw(render::Canvas& canvas, const HomePresenter* preview)
{
    if (preview) {
        if (!_entrance.draw(canvas, [&](auto& body, auto) { return preview->draw(body); })) return false;
        if (_transition == BakedWindow && !_entrance.elapsed()) {
            _entrance.prepareLogo(canvas, logo_bounds(), draw_logo);
        }
    }

    const auto elapsed = _entrance.elapsed();
    if (elapsed >= HomeEntrance::logoDuration) return true;
    auto alpha = _version_opacity;
    if (elapsed) {
        const HomeEntrance::Logo pose(elapsed);
        if (_transition == Window && !draw_retreat(canvas, pose)) return false;
        alpha = pose.alpha;
    } else if (_logo_elapsed) {
        if (_transition == ReducedMotion) {
            const auto bounds = logo_bounds();
            const auto fade   = opacity(_logo_elapsed, 0, HomeEntrance::duration);
            if (!draw_logo(canvas, bounds) ||
                (fade < 255 && !canvas.FillRect(103, bounds, render::Color::FromHex(0xffffff, 255 - fade))))
                return false;
        } else {
            const render::Rect tab{_tab_x, _tab_y, assets::logo_tab.width, assets::logo_tab.height};
            if (!_turn.draw(canvas, tab, _logo_elapsed, draw_tab)) return false;
            if (_suffix_left < screen.width && !canvas.BlitSurface(102, assets::logo_suffix, {_suffix_left, _suffix_y}))
                return false;
        }
    }
    const auto gray = 255 - (255 - 0xcc) * alpha / 255;
    return label(canvas, 104, 1220, 680, TAB5_FIRMWARE_VERSION, Montserrat24, gray * 0x010101);
}

}  // namespace tab5
