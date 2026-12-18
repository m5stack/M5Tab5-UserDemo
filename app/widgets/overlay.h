#pragma once

#include <graphics/card_warp.h>
#include <graphics/corners.h>
#include <graphics/snapshot.h>
#include <hal/input.h>
#include <mooncake_ui/core/animator.h>
#include <mooncake_ui/render/canvas.h>
#include <array>
#include <string>

namespace tab5 {

constexpr mcui::render::Rect centered(int x, int y, int width, int height)
{
    return {int16_t(640 + x - width / 2), int16_t(360 + y - height / 2), int16_t(width), int16_t(height)};
}

enum class Skeleton { Dialog, Fields, Calendar, List, Grid, Pins, Console, Audio, Music, Stereo, Preview, Chip, Imu };

struct PopupStyle {
    mcui::render::Rect source;
    mcui::render::Rect target;
    Skeleton skeleton = Skeleton::Dialog;
    uint32_t fill     = 0x232323;
    uint32_t border   = 0;
    bool closeDot     = false;
    // Reuse the opening image until a control changes the displayed data.
    bool retainPreview = false;
    mcui::render::Rect secondary{};
    uint32_t accent = 0;
};

class Popup {
public:
    enum State { Closed, Opening, Open, Closing };
    enum class Hit { Bounds, ExtraContent, Trigger };

    State state() const
    {
        return _state;
    }

    bool open(PopupStyle style, uint32_t now);
    bool close(uint32_t now);
    bool update(uint32_t now);
    bool active() const
    {
        return _state == Opening || _state == Open;
    }
    uint8_t opacity() const;
    mcui::render::Rect destination() const
    {
        return _style.target;
    }

    mcui::render::Rect secondaryDestination() const
    {
        return _style.secondary;
    }

    mcui::core::SpringState motion() const
    {
        return _motion;
    }

    void resume(mcui::core::SpringState motion, uint32_t now);
    void follow(mcui::core::SpringState& spring, uint32_t now) const;
    mcui::render::Rect bounds(mcui::render::Rect target = {}) const;
    mcui::render::Point offset(mcui::render::Rect target = {}) const;
    mcui::render::Point pressOffset(const hal::Input& event) const;
    CardWarp warp(bool secondary = false) const;
#ifdef TAB5_DEVICE_DISPLAY
    static void prepareSkeletons();
#endif
    bool draw(mcui::render::Canvas& canvas, uint32_t id, const Snapshot::Paint& content = {},
              bool secondary = false) const;

    // A drag started in flight can keep scrolling after the spring stops.
    void beginInteraction()
    {
        _style.retainPreview = false;
        if (_state == Open) invalidatePreview();
    }

    void invalidatePreview()
    {
        _previews = {};
    }

    bool intercept(const hal::Input& event, Hit hit = Hit::Bounds);

private:
    // A rectangle inset by one third of the radius clears the arc and its antialiased border.
    static constexpr int contentInset     = (cardRadius + 2) / 3;
    static constexpr int skeletonCapacity = 80;
    enum Target { None, Consume, Dot, Background };

    bool openingSkeleton() const
    {
        if (_state != Opening) return false;
#ifdef TAB5_DEVICE_DISPLAY
        // Reveal controls when the native warp hands off to the ordinary card.
        return _motion.value / 1000.f < CardWarp::settle;
#else
        return (_style.skeleton == Skeleton::Calendar || _style.skeleton == Skeleton::Pins) && opacity() < 255;
#endif
    }

#ifdef TAB5_DEVICE_DISPLAY
    bool deferPreview(mcui::render::Canvas& canvas, const Snapshot::Paint& content, bool secondary) const;
#endif
    bool drawSkeleton(mcui::render::Canvas& canvas, uint32_t id, mcui::render::Rect box, bool secondary,
                      int alpha) const;
    bool drawWarped(mcui::render::Canvas& canvas, uint32_t id, const Snapshot::Paint& content, CardWarp shape,
                    bool secondary) const;
    mutable std::array<CardWarp::Layer, 2> _layers;
    Target target(const hal::Input& event, Hit hit) const;
    Target _capture = None;
    mcui::render::Point _down{};
    PopupStyle _style{};
    // GPIO shows two independent contents on the same timeline.
    mutable std::array<Snapshot, 2> _previews;
    State _state = Closed;
    mcui::core::SpringState _motion;
    uint32_t _last = 0;
};

class Notices {
public:
    void show(std::string message, uint32_t now, uint32_t duration = 1600);
    bool update(uint32_t now);
    bool intercept(const hal::Input& event);
    bool draw(mcui::render::Canvas& canvas) const;

    size_t size() const
    {
        return _count;
    }

private:
    struct Item {
        std::string message;
        uint32_t key      = 0;
        uint32_t last     = 0;
        uint32_t opened   = 0;
        uint32_t duration = 0;
        int width         = 0;
        int offset        = 0;
        bool closing      = false;
        bool settled      = false;
        mcui::core::SpringState y;
        mcui::core::SpringState w;
        mcui::render::Rect bounds() const;
        void close();
    };

    void stack();
    uint32_t hit(const hal::Input& event) const;

    std::array<Item, 3> _items;
    size_t _count     = 0;
    uint32_t _key     = 0;
    uint32_t _capture = 0;
    bool _dragged     = false;
};

}  // namespace tab5
