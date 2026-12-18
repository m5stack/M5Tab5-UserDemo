#include <views/panels/panel.h>
#include <views/panels/styles.h>

namespace tab5 {

namespace {

using namespace mcui::render;

struct Dialog {
    PopupStyle style;
    const char* message;
    void (hal::HalBase::*command)();
};

constexpr Dialog _dialogs[] = {
    {powerStyles[0], "", &hal::HalBase::powerOff},
    {powerStyles[1], "Touch the screen to wake it up.", &hal::HalBase::sleepAndTouchWakeup},
    {powerStyles[2], "Please place it still before confirming.", &hal::HalBase::sleepAndShakeWakeup},
    {powerStyles[3], "It will automatically wake up in 10 seconds.", &hal::HalBase::sleepAndRtcWakeup}};

class PowerWindow final : public Panel {
public:
    PowerWindow(hal::HalBase& devices, Notices& notices, uint32_t now, PowerAction action, const Dialog& dialog)
        : Panel(devices, notices, dialog.style, now, nullptr), _action(action), _dialog(dialog), _start_time(now)
    {
    }

private:
    PowerAction _action;
    const Dialog& _dialog;
    uint32_t _start_time;
    int _remaining = 15;

    Rect button(bool confirm) const
    {
        constexpr int inset = 50, gap = 19, height = 68;
        const auto box      = _dialog.style.target;
        const int16_t width = (box.width - 2 * inset - gap) / 2;
        const int16_t x     = confirm ? box.Right() - inset - width : box.x + inset;
        return {x, int16_t(box.Bottom() - 38 - height), width, height};
    }

    bool drawButton(Canvas& canvas, uint32_t id, bool primary, const char* text) const
    {
        const auto box = button(primary);
        auto fill      = primary ? theme::text : Color::FromHex(_dialog.style.accent);
        if (pressed(box)) fill.a = 192;
        return canvas.RoundRect(id, box, 16, fill) &&
               label(canvas, id + 1, box.x + box.width / 2, box.y + box.height / 2, text, Montserrat24,
                     primary ? _dialog.style.accent : 0xffffff);
    }

    void confirm(uint32_t now)
    {
        (_devices.*_dialog.command)();
        // Desktop commands and touch sleep return. Stop consuming the countdown immediately.
        close(now);
    }

    void onClick(const hal::Input& event) override
    {
        if (inside(button(false), _press_start) && inside(button(false), event)) {
            close(event.timeMs);
        } else if (inside(button(true), _press_start) && inside(button(true), event)) {
            confirm(event.timeMs);
        }
    }

    bool onUpdate(uint32_t now) override
    {
        if (_action != PowerAction::Off) {
            return false;
        }
        const int seconds = 15 - int((now - _start_time) / 1000);
        if (_remaining == seconds) {
            return false;
        }
        _remaining = seconds;
        if (seconds < 0) {
            confirm(now);
        }
        return true;
    }

    void onOpen(uint32_t now, std::time_t) override
    {
        onUpdate(now);
    }

    bool onDraw(Canvas& canvas) const override
    {
        const bool off   = _action == PowerAction::Off;
        const bool shake = _action == PowerAction::Shake;
        const int left   = button(false).x;
        const int top    = _dialog.style.target.y;
        bool ok =
            label(canvas, 210, left, top + 59,
                  _action == PowerAction::Touch ? "Your device will enter sleepmode." : "Your device will shut down.",
                  Montserrat36, 0xffffff, Align::Left);
        ok &= label(canvas, 211, left, top + (shake ? 106 : 116),
                    off ? "Shut down automatically in " + std::to_string(_remaining) + " seconds." : _dialog.message,
                    Montserrat24, 0xffffff, Align::Left);
        if (shake) {
            ok &= label(canvas, 212, left, top + 138, "Shake the device to wake it up.", Montserrat24, 0xffffff,
                        Align::Left);
        }
        ok &= drawButton(canvas, 213, false, "Cancel");
        ok &= drawButton(canvas, 215, true, off ? "Shut Down" : "Sleep");
        return ok;
    }
};

}  // namespace

PanelPtr powerPanel(hal::HalBase& devices, Notices& notices, uint32_t now, PowerAction action)
{
    return std::make_unique<PowerWindow>(devices, notices, now, action, _dialogs[static_cast<unsigned>(action)]);
}

}  // namespace tab5
