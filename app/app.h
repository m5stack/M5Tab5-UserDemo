#pragma once

#include <graphics/renderer.h>
#include <hal/devices.h>
#include <hal/input.h>
#include <views/boot.h>
#include <memory>

namespace tab5 {

class HomePresenter;

// The platform owns the devices, input source and renderer for the entire session.
class App {
public:
    App(hal::HalBase& devices, hal::InputSource& input, Renderer& renderer,
        BootView::Transition transition = BootView::Cut);
    ~App();
    App(const App&)            = delete;
    App& operator=(const App&) = delete;

    // Run one iteration. A quit event ends the platform loop.
    bool update();

    bool runningHome() const
    {
        return _home != nullptr;
    }

private:
    bool poll_input();
    void update_boot(uint32_t now);

    hal::HalBase& _devices;
    hal::InputSource& _input;
    Renderer& _renderer;
    BootView _boot;
    std::unique_ptr<HomePresenter> _preview;
    std::unique_ptr<HomePresenter> _home;
    mcui::render::Point _cursor{};
    bool _cursor_visible = false;
    bool _needs_redraw   = true;
};

}  // namespace tab5
