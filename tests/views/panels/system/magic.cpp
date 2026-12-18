#include "panel_test.h"
#include <views/magic/game.h>

using namespace tab5::magic;
using hal::Input;

struct Board final : PanelBoard {
    int position = 0, starts = 0, stops = 0;
    bool paused = false;
    bool startMagicMusic() override
    {
        position = 0;
        paused   = false;
        ++starts;
        return true;
    }
    int magicMusicMs() override
    {
        return position;
    }
    void pauseMagicMusic(bool pause) override
    {
        paused = pause;
    }
    void stopMagicMusic() override
    {
        ++stops;
    }
};

bool ranks()
{
    // All Good earns FC even at the cutoff for C.
    const auto notes = chart(0);
    Game full(0);
    for (auto note : notes) full.down(note.start + perfectWindow + 1, note.x, 0);
    full.advance(duration);
    if (full.score() != 700000 || full.rank() != Rank::FullCombo) return false;

    // Hit a prefix perfectly, then miss the rest. Check the two attainable
    // scores on either side of each threshold.
    constexpr int thresholds[] = {700000, 820000, 880000, 920000, 960000};
    constexpr Rank expected[]  = {Rank::F, Rank::C, Rank::B, Rank::A, Rank::S, Rank::V};
    for (size_t i = 0; i < std::size(thresholds); ++i) {
        const auto first = (notes.size() * thresholds[i] + 999999) / 1000000;
        for (auto hits : {first - 1, first}) {
            Game game(0);
            for (auto note : notes.first(hits)) game.down(note.start, note.x, 0);
            game.advance(duration);
            if (game.rank() != (hits == first ? expected[i + 1] : expected[i])) return false;
        }
    }
    return true;
}

int main(int, char** argv)
{
    if (!ranks()) return 1;
    Board b;
    Replay r(b, argv);
    r.open(640, 523);
    const auto panel = r.pixels;
    for (int i = 0; i < 9; ++i) r.tap(520, 368);
    if (r.pixels != panel) return 2;
    r.tap(520, 368);
    if (r.pixels == panel || b.starts) return 3;

    for (int level = 0; level < 3; ++level) {
        r.tap(980 - 44 * level, 234 + 126 * level);
        if (b.starts != level + 1) return 4;
        b.position = 1300;
        r.advance(1);
        r.tap(58, 58);
        if (!b.paused) return 5;
        r.tap(1026, 546);
        if (b.paused) return 6;
        if (level < 2) {
            r.event(Input::Cancel, 0, 0);
            if (!b.paused) return 7;
            r.tap(58, 58);
            if (b.starts != b.stops) return 8;
        }
    }

    // Play the two-hand chart three times. The first note determines
    // whether the result is FC, AP or a white V without a combo tag.
    const auto notes = chart(2);
    struct Run {
        int early;
        const char* name;
        uint32_t color;
        bool tag;
    };
    constexpr Run runs[] = {
        {perfectWindow + 1, "fc", 0x63d7ff, true}, {0, "ap", 0xffdb88, true}, {goodWindow + 1, "v", 0xffffff, false}};
    for (size_t take = 0; take < std::size(runs); ++take) {
        const auto run = runs[take];
        if (take) r.tap(1026, 546);
        for (size_t i = 0; i < notes.size(); ++i) {
            const auto note   = notes[i];
            const auto finger = uint8_t(note.x > 640);
            b.position        = note.start - (i == 0 ? run.early : 0);
            r.home.input({Input::Down, r.now, note.x, 500, finger});
            if (note.end == note.start) r.home.input({Input::Up, r.now, note.x, 500, finger});
            if ((i + 1) % 32 == 0) r.advance(1);
        }
        b.position = duration;
        r.advance(1);
        r.save(run.name);
        const auto color = mcui::render::Color::FromHex(run.color).ToRgb565();
        int mark = 0, tag = 0;
        for (int y = 130; y < 236; ++y)
            for (int x = 1060; x < 1180; ++x) mark += r.pixels[y * 1280 + x] == color;
        for (int y = 504; y < 558; ++y)
            for (int x = 770; x < 850; ++x) tag += r.pixels[y * 1280 + x] != 0;
        if (mark < 1500 || (tag > 0) != run.tag || b.starts != b.stops) return 9;

        const auto result = r.pixels;
        r.event(Input::Down, 1026, 546);
        r.advance(1);
        r.event(Input::Cancel, 1026, 546);
        r.advance(1);
        if (r.pixels != result || b.starts != b.stops) return 10;
    }

    r.tap(58, 58);
    r.tap(58, 58);
    return r.pixels == panel ? 0 : 11;
}
