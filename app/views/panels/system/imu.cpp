#include <views/panels/panel.h>
#include <views/panels/styles.h>
#include <widgets/ball_box.h>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace tab5 {
namespace {
using namespace mcui::render;
constexpr int inset       = 20;
constexpr uint32_t fadeMs = 120, popMs = 460, staggerMs = 36;
constexpr uint32_t revealMs = popMs + staggerMs * (BallBox::initial.size() - 1);
constexpr Rect field{imuStyle.target.x + inset, imuStyle.target.y + inset, BallBox::width, BallBox::height};
static_assert(field.Right() + inset == imuStyle.target.Right() && field.Bottom() + inset == imuStyle.target.Bottom());

// Normalize one spring cycle so the radius reaches its exact resting size
// with zero velocity. The first peak is about 6% above that size.
float revealScale(uint32_t age)
{
    constexpr float cycle = 2.f * std::numbers::pi_v<float>;
    constexpr float decay = .66f;
    const float phase     = cycle * age / popMs;
    const float response  = 1.f - std::exp(-decay * phase) * (std::cos(phase) + decay * std::sin(phase));
    return .58f + .42f * response / (1.f - std::exp(-decay * cycle));
}

class ImuPanel final : public Panel {
public:
    ImuPanel(hal::HalBase& devices, Notices& notices, uint32_t now) : Panel(devices, notices, imuStyle, now, nullptr)
    {
    }

private:
    BallBox _box;
    uint32_t _last = 0, _sampled = 0;
    uint32_t _revealElapsed = 0;

    bool update(uint32_t now, std::time_t wallTime) override
    {
        bool changed = Panel::update(now, wallTime);
        // Run the same simulation from the first reveal frame. Panel::update
        // takes over at Open without restarting the clock or integrating twice.
        if (_popup.state() == Popup::Opening && _popup.motion().value >= 990.f) {
            ensureStarted(now);
            changed |= onUpdate(now);
        }
        return changed;
    }

    void onOpen(uint32_t now, std::time_t) override
    {
        _devices.updateImuData();
        _last = _sampled = now;
    }

    bool onUpdate(uint32_t now) override
    {
        if (now - _sampled >= 32) {
            _devices.updateImuData();
            _sampled = now;
        }
        const auto elapsed = now - _last;
        _last              = now;
        const auto& imu    = _devices.imuData;
        const bool moved   = _box.advance(elapsed, imu.accelX, imu.accelY);
        if (_revealElapsed == revealMs || !elapsed) return moved;
        _revealElapsed += std::min(elapsed, revealMs - _revealElapsed);
        return true;
    }

    void onPress(const hal::Input& event) override
    {
        if (_popup.state() == Popup::Open) _box.grab(event.x - field.x, event.y - field.y);
    }

    void onDrag(const hal::Input& event) override
    {
        _box.drag(event.x - field.x, event.y - field.y);
    }

    void onRelease(const hal::Input& event) override
    {
        _box.release(event.kind == hal::Input::Cancel);
    }

    bool onDraw(Canvas& canvas) const override
    {
        return canvas.RoundRect(209, field, cardRadius - inset, Color::FromHex(BallBox::paper));
    }

    bool draw(Canvas& canvas) const override
    {
        // Keep the snapshot empty. The live circles follow the card's last few pixels of travel.
        bool ok = Panel::draw(canvas);
        if (!_popup.active() || !_revealElapsed) return ok;
        const auto offset = _popup.offset();
        for (uint32_t i = 0; i < _box.balls().size(); ++i) {
            const auto delay = i * staggerMs;
            if (_revealElapsed <= delay) break;
            const auto& ball = _box.balls()[i];
            const auto age   = _revealElapsed - delay;
            const int cx = std::lround(ball.x), cy = std::lround(ball.y);
            float radius  = ball.radius;
            uint8_t alpha = 255;
            if (age < popMs) {
                // A tilted board can bring the ball to a wall during the overshoot.
                const int clearance = std::min({cx, cy, BallBox::width - cx, BallBox::height - cy});
                radius              = std::min(ball.radius * revealScale(age), float(clearance));
                const float a       = std::min(1.f, float(age) / fadeMs);
                alpha               = std::lround(255 * a * a * (3.f - 2.f * a));
            }
            // Preserve fractional radii with a one-pixel rim during the reveal.
            const int r     = std::ceil(radius);
            const auto edge = Color::FromHex(ball.color, std::lround(alpha * (radius - (r - 1))));
            const auto x    = int16_t(field.x + offset.x + cx - r);
            const auto y    = int16_t(field.y + offset.y + cy - r);
            ok &= canvas.RoundRect(210 + i, {x, y, int16_t(2 * r), int16_t(2 * r)}, r,
                                   Color::FromHex(ball.color, alpha), radius < r ? 1 : 0, edge);
        }
        return ok;
    }
};
}  // namespace

PanelPtr imuPanel(hal::HalBase& devices, Notices& notices, uint32_t now)
{
    return std::make_unique<ImuPanel>(devices, notices, now);
}
}  // namespace tab5
