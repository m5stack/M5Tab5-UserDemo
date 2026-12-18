// Thanks to Pigeon Games for the moving judgement line, hit feedback and result ranks.
// Phigros
// https://youtu.be/4pP9rKbYANs?t=10

#include "view.h"
#include <assets/fonts/clock_22.h>
#include <assets/fonts/readout_56.h>
#include <assets/fonts/readout_88.h>
#include <graphics/renderer.h>
#include <graphics/text.h>
#include <graphics/theme.h>
#include <algorithm>
#include <cmath>
#include <utility>

namespace tab5 {
namespace {
using namespace mcui::render;
using namespace magic;

constexpr uint32_t ink        = 0x000000;
constexpr uint32_t white      = 0xffffff;
constexpr uint32_t muted      = 0xa4a9b2;
constexpr uint32_t ice        = 0x63d7ff;
constexpr uint32_t gold       = 0xffdb88;
constexpr uint32_t coral      = 0xff6878;
constexpr uint32_t tint[]     = {0x69e1b1, ice, coral};
constexpr const char* names[] = {"Easy", "Normal", "Hard"};
constexpr Rect corner{0, 0, 108, 108};
constexpr uint32_t grades[] = {gold, ice, coral};
constexpr Rect action{880, 499, 292, 94};

constexpr Rect box(int x, int y, int w, int h)
{
    return {int16_t(x - w / 2), int16_t(y - h / 2), int16_t(w), int16_t(h)};
}

constexpr Rect choice(int i)
{
    return box(980 - i * 44, 234 + i * 126, 394, action.height);
}

bool topButton(Canvas& c, bool pause, bool pressed)
{
    const auto color = Color::FromHex(pressed ? muted : white);
    if (pause) {
        return c.FillRect(1002, box(48, 54, 7, 29), color) && c.FillRect(1003, box(61, 54, 7, 29), color);
    }
    return c.Line(1002, {49, 54}, {61, 43}, 7, color) && c.Line(1003, {49, 54}, {61, 65}, 7, color);
}

// A parallel cut on both sides, with one pixel of coverage at each edge.
// Reuse the same mask at either end of the full-width face.
bool key(Canvas& c, uint32_t id, Rect rect, uint32_t accent, const char* name, bool pressed)
{
    constexpr int cut          = 32;
    static constexpr auto edge = [] {
        std::array<uint8_t, cut * 94> mask{};
        for (int y = 0; y < 94; ++y)
            for (int x = 0; x < cut; ++x)
                mask[y * cut + x] = std::clamp((x + 1) * 255 - (187 - 2 * y) * cut * 255 / 188, 0, 255);
        return mask;
    }();
    const int16_t x = rect.x;
    const int16_t y = rect.y;
    const int16_t w = rect.width - cut;
    const int16_t h = rect.height;
    const auto face = Color::FromHex(pressed ? accent : 0x1b1e23);
    const auto src  = SurfaceView::FromAlpha8(edge.data(), cut, 94, cut);
    auto left       = Matrix2D::Translate(x, y);
    auto right      = Matrix2D::Translate(x + rect.width, y + h);
    right.a = right.d = -1;
    bool ok           = c.AlphaMaskTransform(id, src, left, Color::FromHex(accent));
    ok &= c.FillRect(id + 5, {int16_t(x + cut), y, 10, h}, Color::FromHex(accent));
    ok &= c.FillRect(id + 1, {int16_t(x + cut + 10), y, int16_t(w - cut - 10), h}, face);
    ok &= c.AlphaMaskTransform(id + 2, src, right, face);
    left.tx += 10;
    ok &= c.AlphaMaskTransform(id + 3, src, left, face);
    ok &= label(c, id + 4, x + 70, y + h / 2, name, Montserrat36, pressed ? ink : white, Align::Left);
    return ok;
}

// Screen-space coordinates of the judgement plane. Height and roll follow
// four-bar phrases, and settle before the faster responses.
struct Plane {
    float y, slope;
    static Plane at(int time)
    {
        constexpr Plane poses[] = {{542, 0}, {484, -.105f}, {501, .098f}, {417, -.075f}, {493, .125f}, {542, 0}};
        constexpr int phrase    = beat * 16;
        const int i             = time / phrase;
        if (!i) return poses[0];
        const float p = std::min(1.f, float(time % phrase) / (2 * beat));
        const float t = p * p * (3 - 2 * p);
        const auto a = poses[i - 1], b = poses[i];
        return {a.y + (b.y - a.y) * t, a.slope + (b.slope - a.slope) * t};
    }

    struct CrossSection {
        float x, y, scale;
    };
    CrossSection project(float x, int until) const
    {
        // A pinhole projection down the playing plane. At impact scale is
        // exactly one, so a tilted line never changes the input coordinate.
        const float scale    = 1800.f / (1800.f + until);
        const float distance = until * .555f * scale * (y - 118) / 424;
        return {640 + (x - 640) * scale + slope * distance, y - distance, scale};
    }
};

constexpr int strikeTime  = beat / 2;
constexpr float noteWidth = 154, noteHeight = 20;

float spread(float p)
{
    return 1 - (1 - p) * (1 - p);
}

void innerFrame(Stage& stage, float x, float y, float t, float scale, uint32_t rgb, int alpha)
{
    const float p = 1 - (1 - t) * (1 - t) * (1 - t);
    stage.rect(x, y, 86 + 100 * p * scale, noteHeight + 76 * p * scale, 3.5f + 5 * (1 - p) * (1 - p) - 1.5f * t, rgb,
               int(alpha * (1 - t * t)));
}

// The pieces leave different parts of the key, independently of the frames.
void fragments(Stage& stage, const Flash& f, float y, int age, float scale, uint32_t rgb)
{
    struct Piece {
        float startX, endX, endY, w, h, stroke, turn;
        int delay, life;
    };
    static constexpr Piece pieces[] = {
        {-36, -96, -89, 16, 13, 0, .46f, 0, 272}, {57, 153, -51, 15, 12, 2.5f, -.36f, 8, 243},
        {-61, -157, 64, 19, 15, 3, .32f, 4, 286}, {34, 103, 84, 12, 8, 0, -.55f, 22, 207},
        {-9, -33, 94, 9, 7, 0, .68f, 14, 258},
    };
    // Keep the scatter stable across repeated draws of the same audio sample.
    const float side     = (f.variation & 1) ? 1.f : -1.f;
    const float vertical = (f.variation & 2) ? 1.f : -1.f;
    unsigned seed        = f.variation >> 2;
    for (const auto& piece : pieces) {
        const float jitter = (int(seed & 31) - 15.5f) / 15.5f;
        seed >>= 5;
        const float t = float(age - piece.delay) / piece.life;
        if (t <= 0 || t >= 1) continue;
        const float p      = spread(spread(t));
        const float travel = p + (.15f + .36f * jitter) * p * (1 - p);
        const float endX   = side * (piece.endX + jitter * 8);
        const float endY   = vertical * (piece.endY + jitter * 9);
        const float dx     = std::lerp(side * piece.startX, endX, travel);
        const float dy     = std::lerp(std::copysign(noteHeight / 2, endY), endY, travel);
        const float size   = scale * spread(std::min(1.f, t * 7)) * (1 - .25f * t);
        const float turn   = side * (piece.turn * spread(t) + jitter * .24f);
        stage.rect(f.x + dx * scale, y + dy * scale - 20 * t * (1 - t), piece.w * size, piece.h * size,
                   piece.stroke * size, rgb, int(255 * (1 - t * t)), turn);
    }
}

void drawStrike(Stage& stage, const Flash& f, float y, int time, bool reduced)
{
    const int age = time - f.time;
    if (age < 0) return;
    const uint32_t rgb = f.grade ? grades[*f.grade] : muted;
    if (reduced || !f.grade || f.grade == Miss) {
        const int life = f.grade ? 225 : 145;
        if (age >= life) return;
        const float p    = float(age) / life;
        const float r    = reduced ? 0.f : spread(p);
        const float size = f.grade ? 1.f : .6f;
        stage.bar(f.x, y, size * (noteWidth + 86 * r), size * (3 + 18 * (1 - r)), rgb, int(255 * (1 - p)));
        if (!reduced && !f.grade) stage.rect(f.x, y, 45 + 34 * r, 10 + 32 * r, 2, rgb, int(160 * (1 - p)));
        return;
    }

    if (age >= strikeTime) return;
    // The face bursts out equally far on both axes. The brighter core
    // trails it and remains visible as the outer frame fades.
    const float t      = float(age) / strikeTime;
    const float scale  = f.grade == Perfect ? 1.f : .84f;
    const float growth = 124 * spread(spread(t)) * scale;
    const float stroke = std::lerp(noteHeight / 2, 3.f - 1.5f * t, spread(std::min(1.f, t * 10)));
    stage.rect(f.x, y, noteWidth + growth, noteHeight + growth, stroke, rgb, int(255 * (1 - t) * (1 - t)));
    innerFrame(stage, f.x, y, t, scale, rgb, 255);
    fragments(stage, f, y, age, scale, rgb);
}

std::string scoreText(int score)
{
    auto text = std::to_string(score);
    return std::string(7 - text.size(), '0') + text;
}

constexpr int statX(int i)
{
    return 110 + 180 * i;
}

constexpr int statY = 529;
int comboTagX(int best)
{
    const auto digits = std::to_string(best);
    return statX(3) + Readout56.MeasureText(digits.data(), digits.size()).width + 47;
}

// Bake each mark into the note history once, so Replay presses only redraw the button.
void drawRank(Stage& stage, const Game& game)
{
    constexpr float slant = .3f;
    const auto rank       = game.rank();
    const auto color      = rank == Rank::AllPerfect ? gold : rank == Rank::FullCombo ? ice : white;
    if (rank == Rank::AllPerfect || rank == Rank::FullCombo) {
        const int center = comboTagX(game.best);
        for (int row = -19; row < 19; ++row) {
            const float x = center - (row + .5f) * slant;
            stage.span(statY + row, x - 31, x + 31, color);
        }
    }

    // Lettering on an 84 × 84 grid. Each band joins two horizontal edges
    // before applying the same shear as the combo tag.
    constexpr int cx = 1116, cy = 183;
    auto band = [&](int top, int bottom, float left, float right, float endLeft, float endRight) {
        for (int y = top; y < bottom; ++y) {
            const float t = (y + .5f - top) / (bottom - top);
            const float x = cx - 42 + (42 - y - .5f) * slant;
            stage.span(cy - 42 + y, x + std::lerp(left, endLeft, t), x + std::lerp(right, endRight, t), color);
        }
    };
    switch (rank) {
        case Rank::AllPerfect:
            for (int y = -34; y < 34; ++y) {
                const float dy    = y + .5f;
                const float x     = cx - dy * slant;
                const float outer = 1.3f * std::sqrt(34 * 34 - dy * dy);
                const float inner = 1.4f * std::sqrt(std::max(0.f, 18 * 18 - dy * dy));
                stage.span(cy + y, x - outer, x - inner, gold);
                stage.span(cy + y, x + inner, x + outer, gold);
            }
            band(-10, 94, 34, 50, 34, 50);
            break;
        case Rank::FullCombo:
        case Rank::V:
            band(0, 84, -4, 19, 31, 54);
            band(0, 84, 65, 88, 30, 53);
            break;
        case Rank::S:
            band(0, 17, 20, 81, 3, 77);
            band(17, 34, 3, 24, 3, 24);
            band(34, 50, 3, 65, 19, 81);
            band(50, 67, 60, 81, 60, 81);
            band(67, 84, 7, 81, 3, 64);
            break;
        case Rank::A:
            band(0, 84, 30, 54, -5, 17);
            band(0, 84, 30, 54, 67, 89);
            band(51, 67, 23, 61, 18, 66);
            break;
        case Rank::B:
            band(0, 84, 6, 26, 6, 26);
            band(0, 16, 22, 64, 22, 80);
            band(16, 32, 59, 80, 59, 80);
            band(32, 42, 59, 80, 59, 70);
            band(34, 50, 22, 67, 22, 67);
            band(42, 52, 59, 70, 59, 80);
            band(52, 68, 59, 80, 59, 80);
            band(68, 84, 22, 80, 22, 64);
            break;
        case Rank::C:
            band(0, 18, 22, 82, 4, 78);
            band(18, 66, 4, 25, 4, 25);
            band(66, 84, 4, 78, 22, 82);
            break;
        case Rank::F:
            band(0, 84, 8, 29, 8, 29);
            band(0, 18, 25, 83, 25, 79);
            band(34, 51, 25, 69, 25, 65);
            break;
    }
}
}  // namespace

MagicView::MagicView(hal::HalBase& devices, bool reducedMotion) : _devices(devices), _reduced(reducedMotion)
{
    _devices.prepareMagicMusic();
}

MagicView::~MagicView()
{
    stop();
}

void MagicView::stop()
{
    if (_music) _devices.stopMagicMusic();
    _music   = false;
    _pressed = None;
}

void MagicView::play(int level, uint32_t now)
{
    _level = level;
    _game  = Game(level);
    _time  = 0;
    _start = now;
    _state = Playing;
    _music = _devices.startMagicMusic();
}

MagicView::Button MagicView::hit(const hal::Input& event) const
{
    const Rect point{event.x, event.y, 1, 1};
    if (corner.Contains(point)) return _state == Playing ? Pause : Back;
    if (_state == Select) {
        for (int i = 0; i < 3; ++i)
            if (choice(i).Contains(point)) return Button(Easy + i);
    }
    if (action.Contains(point)) {
        if (_state == Paused) return Resume;
        if (_state == Results) return Replay;
    }
    return None;
}

bool MagicView::input(const hal::Input& event)
{
    if (event.contact && !playing()) return true;
    const auto button = event.contact ? None : hit(event);
    if (!event.contact && event.kind == hal::Input::Down) _pressed = button;
    if (!event.contact && event.kind == hal::Input::Move && _pressed != button) _pressed = None;
    if (event.kind == hal::Input::Cancel) _pressed = None;

    if (_state == Playing && event.kind != hal::Input::Move) {
        // A touch may have waited in the queue while the display was flushing.
        const int age  = std::max<int32_t>(0, int32_t(_devices.millis() - event.timeMs));
        const int time = _music ? _devices.magicMusicMs() - age : 0;
        if (event.kind == hal::Input::Down && button == None) _game.down(time, event.x, event.contact);
        if (event.kind == hal::Input::Up) _game.up(time, event.contact);
        if (event.kind == hal::Input::Cancel) {
            _game.cancel(_time);
            if (_music) _devices.pauseMagicMusic(true);
            summarize(Paused);
        }
    }
    if (event.contact || event.kind != hal::Input::Up || std::exchange(_pressed, None) != button) return true;
    switch (button) {
        case Back:
            if (_state == Select) return false;
            stop();
            _state = Select;
            break;
        case Easy:
        case Normal:
        case Hard:
            play(button - Easy, event.timeMs);
            break;
        case Pause:
            _game.cancel(_time);
            if (_music) _devices.pauseMagicMusic(true);
            summarize(Paused);
            break;
        case Resume:
            if (_music) _devices.pauseMagicMusic(false);
            _start = event.timeMs;
            _state = Playing;
            break;
        case Replay:
            play(_level, event.timeMs);
            break;
        case None:
            break;
    }
    return true;
}

bool MagicView::update(uint32_t now)
{
    if (_state == Select && !_reduced && now - _splashTime >= 32) {
        _splashTime = now;
        return true;
    }
    if (_state != Playing) return false;
    if (!_music) _music = _devices.startMagicMusic();
    const int position = _music ? _devices.magicMusicMs() : 0;
    if (position < 0 || (!position && now - _start > 10000)) {
        stop();
        _state = Select;
        return true;
    }
    if (position <= _time) return false;
    _time = position;
    _game.advance(_time);
    if (_time >= duration) {
        stop();
        summarize(Results);
    }
    return true;
}

bool MagicView::draw(Canvas& c) const
{
    if (!c.FillRect(1000, screen, Color::FromHex(ink)) ||
        !topButton(c, _state == Playing, _pressed == Back || _pressed == Pause))
        return false;
    if (_state == Select) return drawSelect(c);
    if (_state == Playing) return drawPlay(c);
    return drawSummary(c);
}

bool MagicView::drawSelect(Canvas& c) const
{
    bool ok = label(c, 1200, 146, 360, "Canon in D", Readout56, white, Align::Left);
    // Float the splash over two beats, with a small pulse on each beat.
    static constexpr char tribute[] = "A tiny Phigros tribute. Go play it!";
    static const auto size          = Montserrat28.MeasureText(tribute, sizeof(tribute) - 1);
    const Rect bounds{0, 0, size.width, size.height};
    const auto* pixels = _splash.freeze(c, bounds, ink, [](Canvas& text, Rect) {
        return text.Text(1, {}, tribute, Montserrat28, Color::FromHex(gold));
    });
    if (pixels) {
        const float phase = (_splashTime % (beat * 2)) * (3.14159265f / beat);
        const float scale = .84f + .038f * std::sin(2 * phase);
        auto m            = Matrix2D::Multiply(Matrix2D::Rotate(-.23f), Matrix2D::Scale(scale, scale));
        m.tx              = 435 - (m.a * size.width + m.c * size.height) * .5f;
        m.ty              = 423 - 6 * std::sin(phase) - (m.b * size.width + m.d * size.height) * .5f;
        ok &= c.BlitTransform(1201, SurfaceView::FromRgb565(pixels, size.width, size.height, size.width), m);
    } else {
        ok &= label(c, 1201, 400, 420, tribute, Montserrat22, gold);
    }
    for (int i = 0; i < 3; ++i) ok &= key(c, 1210 + i * 10, choice(i), tint[i], names[i], _pressed == Easy + i);
    return ok;
}

void MagicView::summarize(State state)
{
    _state = state;
    // Reuse the playfield for a frozen, six-lane record of this take.
    // Only repaint the button when pressed, even on the densest chart.
    _stage.begin(0, 0, 0, 0);
    if (state == Results) drawRank(_stage, _game);
    const auto notes  = _game.notes();
    const float scale = 1060.f / (duration - notes.front().start);
    for (const auto& note : notes) {
        const int lane    = (note.x - firstLane) / laneSpacing;
        const float x     = 110 + (note.start - notes.front().start) * scale;
        const float y     = 418 - lane * 22 - (lane >= 3 ? 14 : 0);
        const float width = std::max(4.f, (note.end - note.start) * scale);
        const auto color  = note.state == Game::LiveNote::Done ? grades[note.grade] : 0x494951;
        _stage.bar(x + width / 2, y, width, 16, color);
    }
}

bool MagicView::drawSummary(Canvas& c) const
{
    const bool pause = _state == Paused;
    bool ok          = _stage.submit(c);
    ok &= label(c, 1200, 106, 159, "Canon in D", Readout56, white, Align::Left);
    ok &= label(c, 1201, 110, 215, names[_level], Montserrat24, tint[_level], Align::Left);
    ok &= label(c, 1202, pause ? 1176 : 991, 183, scoreText(_game.score()), Readout88, white, Align::Right);
    if (!pause) {
        const auto rank = _game.rank();
        ok &= c.Line(1203, {1046, 136}, {1014, 230}, 3, Color::FromHex(0x494951));
        if (rank == Rank::FullCombo || rank == Rank::AllPerfect)
            ok &=
                label(c, 1204, comboTagX(_game.best), statY, rank == Rank::AllPerfect ? "AP" : "FC", Montserrat24, ink);
    }
    constexpr const char* stats[] = {"Perfect", "Good", "Miss", "Max combo"};
    for (int i = 0; i < 4; ++i) {
        const int x     = statX(i);
        const int count = i == 3 ? _game.best : _game.counts[i];
        ok &= label(c, 1210 + i * 2, x, 578, stats[i], Montserrat22, i == 3 ? muted : grades[i], Align::Left);
        ok &= label(c, 1211 + i * 2, x - 2, statY, std::to_string(count), Readout56, white, Align::Left);
    }
    return ok && key(c, 1230, action, white, pause ? "Resume" : "Replay", _pressed == Resume || _pressed == Replay);
}

bool MagicView::drawPlay(Canvas& c) const
{
    // Compensate one scanout interval only in the projection. Input and
    // scoring always use the original audio timestamp.
    const int visible = _time + 16;
    const auto plane  = Plane::at(_reduced ? 0 : std::min(duration - 1, visible));
    const int countIn = std::clamp(visible - attackOffset, 0, beat * 4);
    const int pulse   = countIn < beat * 4 ? std::max(0, 155 - countIn % beat) : 0;
    const int span    = _reduced ? 1280 : std::min(1280, 32 + countIn * 3);
    _stage.begin(plane.slope, plane.y, span, pulse);
    for (const auto& note : _game.remaining()) {
        if (note.state == Game::LiveNote::Done) continue;
        const bool held = note.state == Game::LiveNote::Held;
        const int lead  = held ? 0 : note.start - visible;
        if (lead >= 1330) break;
        const auto head = plane.project(note.x, lead);
        const int fade  = std::clamp(std::min((1330 - lead) * 2, int(head.y - 95) * 5), 0, 255);
        if (!fade) continue;
        const bool hold       = note.start != note.end;
        const uint32_t accent = note.chord ? gold : 0x46cafa;
        if (hold) {
            const auto tail = plane.project(note.x, std::min(1330, note.end - visible));
            _stage.hold(tail.x, tail.y, 130 * tail.scale, head.x, head.y, 130 * head.scale, held, fade);
            _stage.bar(tail.x, tail.y, 130 * tail.scale, 4 * tail.scale, held ? gold : accent, fade);
            // Echo the inner frame on sustained beats without replaying the strike.
            const int elapsed = _time - note.start;
            if (held && !_reduced && elapsed >= strikeTime) {
                const float t = float(elapsed % strikeTime) / strikeTime;
                innerFrame(_stage, note.x, plane.y, t, 1.f, grades[note.grade], 200);
            }
        }
        _stage.bar(head.x, head.y, noteWidth * head.scale, noteHeight * head.scale, held ? gold : accent, fade);
    }
    for (const auto& f : _game.flashes) drawStrike(_stage, f, plane.y, _time, _reduced);
    if (!_stage.submit(c)) return false;
    // The LCD flushes aligned strips. Keep the completed part of the bar
    // stable so a one-pixel advance only invalidates the leading segment.
    const int progress   = std::max(1, screen.width * _time / duration);
    const int16_t prefix = (progress - 1) / 64 * 64;
    bool ok              = !prefix || c.FillRect(1200, {0, 0, prefix, 3}, Color::FromHex(white));
    ok &= c.FillRect(1204, {prefix, 0, int16_t(progress - prefix), 3}, Color::FromHex(white));
    ok &= label(c, 1201, 1236, 54, scoreText(_game.score()), Clock22, white, Align::Right);
    if (_game.combo >= 2) {
        ok &= label(c, 1202, 640, 60, std::to_string(_game.combo), Readout56, white);
        ok &= label(c, 1203, 640, 107, "COMBO", Montserrat16, muted);
    }

    return ok;
}

}  // namespace tab5
