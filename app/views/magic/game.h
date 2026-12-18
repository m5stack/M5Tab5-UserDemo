#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace tab5::magic {

constexpr int beat          = 600;  // Canon in D, 100 BPM
constexpr int duration      = 24 * 4 * beat;
constexpr int perfectWindow = 80;
constexpr int goodWindow    = 150;
constexpr int attackOffset  = 29;  // Measured attack after each subdivision in the gapless recording.

constexpr int firstLane   = 190;
constexpr int laneSpacing = 180;
enum Grade { Perfect, Good, Miss };
enum class Rank { F, C, B, A, S, V, FullCombo, AllPerfect };

struct Note {
    int16_t x;
    uint16_t start;
    uint16_t end;
    bool chord = false;
};

std::span<const Note> chart(int level);

struct Flash {
    int x    = 0;
    int time = -1000;
    std::optional<Grade> grade;  // Empty taps give feedback without a judgement.
    uint32_t variation = 0;
};

class Game {
public:
    struct LiveNote : Note {
        explicit LiveNote(Note note) : Note(note)
        {
        }
        enum State { Waiting, Held, Done } state = Waiting;
        uint8_t finger                           = 0;
        Grade grade                              = Perfect;
    };

    explicit Game(int level);
    void advance(int time);
    void down(int time, int x, uint8_t finger);
    void up(int time, uint8_t finger);
    void cancel(int time);
    std::span<const LiveNote> notes() const
    {
        return _notes;
    }
    std::span<const LiveNote> remaining() const
    {
        return std::span(_notes).subspan(_next);
    }
    int score() const;
    Rank rank() const;
    int combo = 0;
    int best  = 0;
    std::array<int, 3> counts{};
    std::array<Flash, 6> flashes{};

private:
    void flash(int x, int time, std::optional<Grade> grade);
    void finish(LiveNote& note, int time, Grade grade);
    std::vector<LiveNote> _notes;
    unsigned _next  = 0;
    unsigned _flash = 0;
};

}  // namespace tab5::magic
