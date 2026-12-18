#include "app.h"
#include <views/home/presenter.h>
#include <assets/images.h>
#include <audio/tones.h>
#include <diagnostics.h>

namespace tab5 {

App::App(hal::HalBase& devices, hal::InputSource& input, Renderer& renderer, BootView::Transition transition)
    : _devices(devices), _input(input), _renderer(renderer), _boot(transition)
{
    audio::prepare_click_tones();
    _renderer.invalidate();
}

App::~App() = default;

bool App::poll_input()
{
    _input.setMultiTouch(_home && _home->playingMagic());
    hal::Input event{};
    while (_input.poll(event)) {
        if (event.kind == hal::Input::Quit) {
            return false;
        }
        if (event.kind == hal::Input::Expose) {
            _renderer.invalidate();
            _needs_redraw = true;
        } else if (event.kind == hal::Input::Cursor || event.kind == hal::Input::HideCursor) {
            _cursor_visible = event.kind == hal::Input::Cursor;
            _cursor         = {event.x, event.y};
            _needs_redraw   = true;
        } else if (_home) {
            _needs_redraw |= _home->input(event);
        }
    }

    return true;
}

void App::update_boot(uint32_t now)
{
    const auto step = _boot.update(now);
    _needs_redraw |= step.redraw;

    if (step.prepare) {
        _preview = std::make_unique<HomePresenter>(_devices);
        _preview->update(now, _devices.wallTime());
    }

    if (step.playSound && _devices.getSpeakerVolume()) {
        _devices.playStartupSfx();
    }
    if (step.finished) {
        if (_preview) {
            _home = std::move(_preview);
        } else {
            _home = std::make_unique<HomePresenter>(_devices, _boot.reducedMotion());
            _home->update(now, _devices.wallTime());
        }
        _renderer.invalidate();
        _needs_redraw = true;
    }
}

bool App::update()
{
    if (!poll_input()) {
        return false;
    }

    const auto now = _devices.millis();
    if (!_home) {
        update_boot(now);
    } else {
        _needs_redraw |= _home->update(now, _devices.wallTime());
    }

    if (_needs_redraw) {
        _needs_redraw = !_renderer.frame(
            [&](mcui::render::Canvas& canvas) {
                const bool drawn = _home ? _home->draw(canvas) : _boot.draw(canvas, _preview.get());
                if (!drawn) {
                    return false;
                }

                return !_cursor_visible || canvas.BlitSurface(0xffff0001u, assets::mouse_cursor, _cursor);
            },
            _home && _home->playingMagic());
        if (_needs_redraw) {
            APP_LOGE("app", "Frame submission failed, scheduling a full redraw");
        }
    }
    return true;
}

}  // namespace tab5
