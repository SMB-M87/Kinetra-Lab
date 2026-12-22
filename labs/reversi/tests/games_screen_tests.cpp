#include "reversi/presentation/games_screen.h"
#include "reversi/presentation/layout.h"
#include "reversi/testing/positions.h"

#include <kinetra/view/ui/layout.h>

#include <doctest/doctest.h>

#include <array>
#include <chrono>
#include <vector>

using namespace reversi;
using kinetra::Vec2;
namespace ui = kinetra::ui;

namespace {
constexpr std::chrono::sys_days day{std::chrono::year{2026} / 12 / 22};

bool overlap(ui::Rect a, ui::Rect b) {
    return a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom();
}
}

TEST_CASE("the games screen fits phones and desktops, without overlap and with room for a finger") {
    for (const Vec2 viewport :
         {Vec2{320, 568}, Vec2{375, 553}, Vec2{390, 844}, Vec2{844, 390}, Vec2{568, 320}, Vec2{700, 700},
          Vec2{768, 1024}, Vec2{1280, 800}, Vec2{1920, 1080}}) {
        CAPTURE(viewport.x);
        CAPTURE(viewport.y);
        const GamesLayout layout = games_layout(viewport);
        const std::vector<ui::Rect> places{layout.leave,    layout.filter,   layout.list,    layout.limit,
                                           layout.board,    layout.about,    layout.chart,   layout.steps[0],
                                           layout.steps[1], layout.steps[2], layout.steps[3]};
        for (std::size_t one = 0; one < places.size(); ++one) {
            CAPTURE(one);
            CHECK(places[one].left() >= 0);
            CHECK(places[one].top() >= 24);
            CHECK(places[one].right() <= viewport.x + 0.5f);
            CHECK(places[one].bottom() <= viewport.y + 0.5f);
            CHECK(places[one].size.x > 0);
            CHECK(places[one].size.y > 0);
            for (std::size_t other = one + 1; other < places.size(); ++other) {
                CAPTURE(other);
                CHECK_FALSE(overlap(places[one], places[other]));
            }
        }
        for (const ui::Rect button : {layout.leave, layout.filter, layout.steps[0], layout.steps[1],
                                      layout.steps[2], layout.steps[3]}) {
            CHECK(button.size.x >= 44);
            CHECK(button.size.y >= 44);
        }
        CHECK(layout.board.size.x >= 150);
        CHECK(layout.list.size.y >= 50);
        CHECK(layout.chart.size.y >= 50);
    }
}

TEST_CASE("the words of a game say its result from your side") {
    Match match({.seed = 1, .opponent = Opponent::strategist, .human = Side::black});
    match.play(Move{testing::sq("d3")});
    match.give_up();
    CHECK(game_lines(saved_game(match, day)) == "GAVE UP 4 to 1\nagainst STRATEGIST\nas Black, 2026-12-22");
    Replay replay(match);
    CHECK(step_line(replay, match.settings()) == "Move 1 of 1: you, d3");
    replay.back();
    CHECK(step_line(replay, match.settings()) == "The start, before 1 move");
    Ladder ladder;
    ladder.record(Opponent::greedy, Result::won);
    ladder.record(Opponent::strategist, Result::lost);
    CHECK(totals_line(ladder, std::nullopt) == "All: 1 won, 0 drawn, 1 lost");
    CHECK(totals_line(ladder, Opponent::greedy) == "GREEDY: 1 won, 0 drawn, 0 lost");
}
