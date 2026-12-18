// These charts follow the Tab5 speaker test recording of Johann Pachelbel's Canon in D.
// platforms/tab5/audio/canon_in_d.mp3

#include "game.h"
#include <algorithm>
#include <cstdlib>
#include <string_view>

namespace tab5::magic {
namespace {

// Two voices, one cell per sixteenth. Digits are positions from left to
// right, '-' sustains the preceding attack. Both hands share the downbeat.
struct Bar {
    std::string_view left, right;
};
constexpr Bar rest{".... .... .... ....", ".... .... .... ...."};

constexpr Bar easy[]{
    rest,
    {"2... .... 1... ....", ".... 6... .... 5..."},
    {"1... 2... 3... ....", ".... .... .... 5..."},
    {"1... 2... .... ....", ".... .... 4--- ..5."},

    // D / A, Bm / F#m, G / D, G / A. Follow each change of bass
    // with the upper voice, picking up the last eighth into the repeat.
    {"3... .... 2... ....", ".... 6... .... 4.5."},
    {"2... .... 1... ....", ".... 5... .... 5..."},
    {"1... .... 3... ....", ".... 5... .... 5.6."},
    {"1... .... .... ....", ".... 4... 5--- --.."},
    {"3... .... 2... ....", ".... 6... .... 4.5."},
    {"2... .... 1... ....", ".... 5... .... 5..."},
    {"1... .... 3... ....", ".... 5... .... 5.6."},
    {"1... .... 2... ....", ".... 4... .... 5.6."},

    {"3... .... .... ....", ".... 5... 4... 5..."},
    {"2... .... .... ....", ".... 4... 5... 4..."},
    {"1... .... 3... ....", ".... 4... .... 4..."},
    {"1... .... .... ....", ".... 4... 5--- --.."},
    {"3... .... .... ....", ".... 5... 4... 5..."},
    {"2... .... .... ....", ".... 4... 5... 4..."},
    {"1... .... 3... ....", ".... 4... .... 4..."},
    {"1... .... 2... ....", ".... 4... .... 5.6."},

    {"3... .... 2... ....", ".... 5... .... 6..."},
    {"2... .... 1... ....", ".... 5... .... 5..."},
    {"3... 2... .... ....", ".... .... 4--- --.."},
    {"3... 2... .... 3...", ".... .... 4... ...."},
};

constexpr Bar normal[]{
    rest,
    {"2... .... 1... ....", "5... 6.5. 6... 5.4."},
    {"1... 2... 3... ....", "4... .... 4.5. 4.5."},
    {"1... 2.3. 2--- --..", "6.4. .... 4... 5.4."},

    {"3--- --.. 2... ....", "6.5. 6... ..4. 4.5."},
    {"2... .... 1--- --..", "5.4. 5... ..6. 5.6."},
    {"1--- --.. 3... ....", "..4. 5... 5.4. 5.6."},
    {"1... .... 2... 3...", "6.4. 4... 5--- ..6."},
    {"3... .... 2--- --..", "6.5. 6... ..4. 4.5."},
    {"2--- --.. 1... ....", "5.4. 5... ..6. 5.6."},
    {"1... .... 3--- --..", "..4. 5... 5.4. 5.6."},
    {"1... .... 2... 3...", "6.4. 4... 5.4. 5.6."},

    {"3--- --.. 2... ....", "5.4. 5... 4... 5.4."},
    {"2... .... 1--- --..", "4... 4.5. ..6. 5.4."},
    {"1--- --.. 3... ....", "..5. 4... 6.5. 4..."},
    {"1... .... 2... 3...", "4.5. 4... 5--- ..6."},
    {"3... .... 2--- --..", "5.4. 5... 4... 5.4."},
    {"2--- --.. 1... ....", "4... 4.5. ..6. 5.4."},
    {"1... .... 3--- --..", "..5. 4... 6.5. 4..."},
    {"1... .... 2... 3...", "4.5. 4... 4.4. 5.6."},

    {"3--- --.. 2... ....", "6.4. 5.6. 6... 6.5."},
    {"2... .... 1--- --..", "5... 4.5. 5.6. 5.4."},
    {"1... 2... 3... ....", "4.4. 4... 4--- --.."},
    {"1... 2... 3... 2...", "4.4. 4... 4... 4..."},
};

// The first two beats in each fast bar are eighths followed by sixteenths (0, 300,
// 450 ms). Trade the 150 ms pickups between hands. The second half
// answers with runs, then a held bass under the next statement.
constexpr Bar hard[]{
    rest,
    {"2.1. 2... 1... 2...", "5... 6.5. 6.5. 5.4."},
    {"1.2. 1.2. 3.2. 3...", "4... 4... 4..5 ..5."},
    {"1..2 ..3. 2--- --..", "6.4. 4... 4... 5.4."},

    {"3..2 ..2. 2--- --..", "6.5. 6..5 ..4. 4.5."},
    {"2..1 ...2 .2.3 .2..", "5.4. 5.4. 6.5. 5.6."},
    {"1..2 ..2. 3--- --..", "6.4. 5..4 ..4. 5.6."},
    {"1..2 ...1 .1.2 .3..", "6.4. 4.5. 4.4. 5.6."},

    {"3--- --.. 1.2. 3.3.", "6.5. 6.5. .4.4 .5.."},
    {"2..1 ..2. 1--- --..", "5.4. 5..4 ..5. 5.6."},
    {"1..2 ...1 .3.2 .3..", "6.4. 5.4. 5.4. 5.6."},
    {"1--- --.. 1.2. 3.3.", "6.4. 4.5. .4.4 .5.."},

    {"3..2 ..2. 2--- --..", "5.4. 5..4 ..4. 5.4."},
    {"2..1 ...2 .3.2 .1..", "4.4. 4.5. 5.6. 5.4."},
    {"1..2 ..2. 3--- --..", "4.5. 4..5 ..5. 4.4."},
    {"1..2 ...1 .1.2 .3..", "4.5. 4.4. 4.4. 5.6."},

    {"3..2 ...2 .2.3 .2..", "5.4. 5.4. 4.4. 5.4."},
    {"2..1 ...2 .3.2 .1..", "4.4. 4.5. 5.6. 5.4."},
    {"1..2 ...1 .3.2 .1..", "4.5. 4.5. 6.5. 4.5."},
    {"1..2 ...1 .1.2 .3..", "4.5. 4.4. 4.4. 5.6."},

    {"3--- --.. 2--- --..", "6.4. 5.6. 6.4. 6.5."},
    {"2--- --.. 1--- --..", "5.4. 4.5. 5.6. 5.4."},
    {"1.2. 1.2. 3--- --..", "4.4. 4.4. 4... 5.6."},
    {"1.2. 1.2. 2.3. 2...", "4.4. 4.4. 4... 4..."},
};

template <const auto& bars>
consteval auto compile()
{
    static_assert(std::size(bars) * 4 * beat == duration);
    constexpr auto count = [] {
        size_t n = 0;
        for (auto bar : bars)
            for (auto part : {bar.left, bar.right})
                for (char c : part) n += c >= '1' && c <= '6';
        return n;
    }();
    std::array<Note, count> notes{};
    size_t i      = 0, last[2]{};
    uint16_t time = attackOffset;
    for (const auto& bar : bars) {
        for (size_t cell = 0; cell < 19; ++cell) {
            if (cell % 5 == 4) continue;
            const char pair[] = {bar.left[cell], bar.right[cell]};
            const bool chord  = pair[0] >= '1' && pair[1] >= '1';
            for (int hand = 0; hand < 2; ++hand) {
                const char c = pair[hand];
                if (c == '-') notes[last[hand]].end = time + beat / 4;
                if (c < '1' || c > '6') continue;
                last[hand] = i;
                notes[i++] = {int16_t(firstLane + (c - '1') * laneSpacing), time, time, chord};
            }
            time += beat / 4;
        }
    }
    return notes;
}

constexpr auto low  = compile<easy>();
constexpr auto mid  = compile<normal>();
constexpr auto high = compile<hard>();
}  // namespace

std::span<const Note> chart(int level)
{
    constexpr std::span<const Note> levels[]{low, mid, high};
    return levels[level];
}

Game::Game(int level)
{
    auto notes = chart(level);
    _notes.reserve(notes.size());
    for (auto note : notes) _notes.emplace_back(note);
}

int Game::score() const
{
    return (counts[Perfect] * 900000 + counts[Good] * 600000 + best * 100000) / _notes.size();
}

Rank Game::rank() const
{
    const int total = _notes.size();
    if (counts[Perfect] == total) return Rank::AllPerfect;
    if (best == total) return Rank::FullCombo;
    const int points = score();
    if (points >= 960000) return Rank::V;
    if (points >= 920000) return Rank::S;
    if (points >= 880000) return Rank::A;
    if (points >= 820000) return Rank::B;
    if (points >= 700000) return Rank::C;
    return Rank::F;
}

void Game::flash(int x, int time, std::optional<Grade> grade)
{
    auto& hit = flashes[_flash++ % flashes.size()];
    hit       = {x, time, grade};
    if (grade && grade != Miss) hit.variation = std::rand();
}

void Game::finish(LiveNote& note, int time, Grade grade)
{
    note.state = LiveNote::Done;
    note.grade = grade;
    flash(note.x, time, grade);
    ++counts[grade];
    combo = grade == Miss ? 0 : combo + 1;
    best  = std::max(best, combo);
}

void Game::advance(int time)
{
    for (auto i = _next; i < _notes.size() && _notes[i].start <= time; ++i) {
        auto& note = _notes[i];
        if (note.state == LiveNote::Held && time >= note.end) finish(note, note.end, note.grade);
        if (note.state == LiveNote::Waiting && time > note.start + goodWindow)
            finish(note, note.start + goodWindow, Miss);
    }
    while (_next < _notes.size() && _notes[_next].state == LiveNote::Done) ++_next;
}

void Game::down(int time, int x, uint8_t finger)
{
    advance(time);
    int delta         = goodWindow + 1;
    LiveNote* closest = nullptr;
    for (auto i = _next; i < _notes.size() && _notes[i].start <= time + goodWindow; ++i) {
        auto& note = _notes[i];
        if (note.state == LiveNote::Held && note.finger == finger) return;
        if (note.state != LiveNote::Waiting || std::abs(note.x - x) > 112) continue;
        const int error = std::abs(note.start - time);
        if (error < delta || (closest && error == delta && std::abs(note.x - x) < std::abs(closest->x - x))) {
            closest = &note;
            delta   = error;
        }
    }
    if (!closest) {
        flash(x, time, std::nullopt);
        return;
    }
    const auto grade = delta <= perfectWindow ? Perfect : Good;
    if (closest->end == closest->start)
        finish(*closest, time, grade);
    else {
        closest->grade  = grade;
        closest->state  = LiveNote::Held;
        closest->finger = finger;
        flash(closest->x, time, grade);
    }
}

void Game::up(int time, uint8_t finger)
{
    advance(time);
    for (auto i = _next; i < _notes.size() && _notes[i].start <= time + goodWindow; ++i) {
        auto& note = _notes[i];
        if (note.state == LiveNote::Held && note.finger == finger)
            finish(note, time, time >= note.end - perfectWindow ? note.grade : Miss);
    }
}

void Game::cancel(int time)
{
    for (auto& note : _notes)
        if (note.state == LiveNote::Held) finish(note, time, Miss);
}

}  // namespace tab5::magic
