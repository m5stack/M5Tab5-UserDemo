#pragma once

#include <widgets/overlay.h>
#include <graphics/text.h>
#include <graphics/theme.h>
#include <hal/devices.h>
#include <cstdlib>
#include <functional>
#include <memory>

namespace tab5 {

inline bool inside(mcui::render::Rect box, const hal::Input& event)
{
    return box.Contains({event.x, event.y, 1, 1});
}

// A closing panel can still draw, but no longer owns the pointer.
class Panel {
public:
    Panel(hal::HalBase& devices, Notices& notices, PopupStyle style, uint32_t now, const char* title);
    virtual ~Panel() = default;
    void input(const hal::Input& event, bool repeat = false);
    virtual bool update(uint32_t now, std::time_t wallTime);
    virtual bool draw(mcui::render::Canvas& canvas) const;

    const Popup& popup() const
    {
        return _popup;
    }

    void resume(mcui::core::SpringState motion, uint32_t now)
    {
        _popup.resume(motion, now);
    }

protected:
    bool pressed(mcui::render::Rect box) const
    {
        return _is_pressed && !_has_moved && inside(box, _press_start);
    }

    bool dragging(mcui::render::Rect box) const
    {
        return _is_pressed && _has_moved && inside(box, _press_start);
    }

    // Canvas clips are specified in screen coordinates, even under a translation.
    static bool pushClip(mcui::render::Canvas& canvas, mcui::render::Rect box)
    {
        const auto translation = canvas.Transform();
        box.x += int16_t(translation.tx);
        box.y += int16_t(translation.ty);
        return canvas.PushClip(box);
    }

    virtual void onOpen(uint32_t now, std::time_t wallTime)
    {
    }

    virtual void onClose(uint32_t now)
    {
    }

    virtual bool onUpdate(uint32_t now)
    {
        return false;
    }

    virtual mcui::render::Point contentOffset(const hal::Input& event) const
    {
        return _popup.pressOffset(event);
    }

    virtual bool containsExtraArea(const hal::Input&) const
    {
        return false;
    }

    virtual void onPress(const hal::Input& event)
    {
    }

    virtual void onDrag(const hal::Input& event)
    {
    }

    virtual void onRelease(const hal::Input& event)
    {
    }

    virtual void onClick(const hal::Input& event)
    {
    }

    virtual bool onDraw(mcui::render::Canvas& canvas) const = 0;
    void ensureStarted(uint32_t now);
    void close(uint32_t now);

    hal::HalBase& _devices;
    Notices& _notices;
    Popup _popup;
    hal::Input _press_start{};

private:
    void dismiss(uint32_t now);

    const char* _title;
    mcui::render::Point _press_offset{};
    std::time_t _wall_time = 0;
    bool _started          = false;
    bool _is_pressed       = false;
    bool _has_moved        = false;
};

enum class PowerAction { Off, Touch, Shake, Alarm };
using PanelPtr = std::unique_ptr<Panel>;

PanelPtr rtcPanel(hal::HalBase& devices, Notices& notices, uint32_t now);
PanelPtr powerPanel(hal::HalBase& devices, Notices& notices, uint32_t now, PowerAction action);
PanelPtr sdPanel(hal::HalBase& devices, Notices& notices, uint32_t now);
PanelPtr i2cPanel(hal::HalBase& devices, Notices& notices, uint32_t now);
PanelPtr gpioPanel(hal::HalBase& devices, Notices& notices, uint32_t now);
PanelPtr serialPanel(hal::HalBase& devices, Notices& notices, uint32_t now);
PanelPtr micPanel(hal::HalBase& devices, Notices& notices, uint32_t now, bool headphone);
PanelPtr musicPanel(hal::HalBase& devices, Notices& notices, uint32_t now);
PanelPtr cameraPanel(hal::HalBase& devices, Notices& notices, uint32_t now);
using OpenMagic = std::function<void()>;
PanelPtr chipPanel(hal::HalBase& devices, Notices& notices, uint32_t now, PopupStyle style, OpenMagic openMagic);
PanelPtr imuPanel(hal::HalBase& devices, Notices& notices, uint32_t now);

}  // namespace tab5
