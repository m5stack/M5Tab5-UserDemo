#include <views/panels/panel.h>
#include <views/panels/styles.h>
#include <diagnostics.h>
#include <graphics/corners.h>

namespace tab5 {

namespace {

using namespace mcui::render;

constexpr Rect _preview_rect  = centered(141, 0, 760, 440);
constexpr int _preview_radius = cardRadius - (_preview_rect.x - cameraStyle.target.x);

class CameraWindow final : public Panel {
public:
    CameraWindow(hal::HalBase& devices, Notices& notices, uint32_t now)
        : Panel(devices, notices, cameraStyle, now, nullptr)
    {
    }

    ~CameraWindow() override
    {
        stop();
    }

private:
    hal::CameraFrame _frame;
    bool _is_fullscreen   = false;
    bool _capture_started = false;
    bool _stop_requested  = false;
    bool _capture_failed  = false;
    uint32_t _started_at  = 0;

    void stop()
    {
        _frame = {};
        if (_capture_started && !_stop_requested) {
            _devices.stopCameraCapture();
        }
        _stop_requested = true;
    }

    void onClose(uint32_t) override
    {
        stop();
    }

    bool containsExtraArea(const hal::Input&) const override
    {
        return _is_fullscreen;
    }

    void onClick(const hal::Input& event) override
    {
        if (_frame && (_is_fullscreen || (inside(_preview_rect, _press_start) && inside(_preview_rect, event)))) {
            _is_fullscreen = !_is_fullscreen;
        }
    }

    bool onUpdate(uint32_t now) override
    {
        if (_capture_failed) {
            return false;
        }
        if (!_capture_started) {
            // A previous panel may still be draining its camera session.
            if (_devices.isCameraCapturing()) {
                return false;
            }
            _devices.startCameraCapture();
            _started_at      = now;
            _capture_started = true;
        }
        if (_devices.cameraFailed() || (!_devices.isCameraCapturing() && now - _started_at >= 1000)) {
            APP_LOGE("camera", "Capture unavailable or ended unexpectedly (session %lu)",
                     static_cast<unsigned long>(_frame.session()));
            _capture_failed = true;
            _is_fullscreen  = false;
            stop();
            return true;
        }
        auto next = _devices.takeCameraFrame();
        if (!next) {
            return false;
        }
        _frame = std::move(next);
        return true;
    }

    bool onDraw(Canvas& canvas) const override
    {
        if (!_frame) {
            return canvas.RoundRect(209, _preview_rect, _preview_radius, theme::viewfinder) &&
                   label(canvas, 210, 781, 360, _capture_failed ? "Camera unavailable" : "Opening Camera ...",
                         Montserrat24, 0xfafafa);
        }
        // The compositor reads synchronously into its own surfaces. The current
        // frame remains borrowed for exposes until replacement or stop.
        auto source = SurfaceView::FromRgb565(_frame.pixels(), _frame.width, _frame.height, _frame.strideBytes / 2);
        if (_is_fullscreen) {
            return canvas.BlitSurface(211, source, {}, _frame.sequence());
        }
        constexpr Rect crop{(hal::CameraFrame::width - _preview_rect.width) / 2,
                            (hal::CameraFrame::height - _preview_rect.height) / 2, _preview_rect.width,
                            _preview_rect.height};
        return canvas.BlitSubSurface(211, source, crop, {_preview_rect.x, _preview_rect.y}, _frame.sequence()) &&
               roundCorners<_preview_radius>(canvas, 212, _preview_rect, theme::panel);
    }
};

}  // namespace

PanelPtr cameraPanel(hal::HalBase& devices, Notices& notices, uint32_t now)
{
    return std::make_unique<CameraWindow>(devices, notices, now);
}

}  // namespace tab5
