#include "reversi/presentation/pace.h"
#include "reversi/presentation/screen.h"
#include "reversi/presentation/table.h"
#include "reversi/testing/positions.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <bit>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>

using namespace reversi;
using reversi::testing::sq;

namespace {
constexpr double frame = 1.0 / 60;

Square first_choice(const Table &table) {
    return static_cast<Square>(std::countr_zero(table.match().choices()));
}

bool reach_pass_of(Table &table, Turn side) {
    for (int step = 0; step < 200 && table.stage() != Stage::over; ++step) {
        if (table.stage() == Stage::passing && table.match().turn() == side)
            return true;
        if (table.stage() == Stage::choosing)
            table.place(first_choice(table));
        else
            table.advance(passing_seconds);
    }
    return false;
}

Table table_at_pass_of(Turn side) {
    for (std::uint32_t seed = 0; seed < 500; ++seed) {
        Table table({.seed = seed});
        if (reach_pass_of(table, side))
            return table;
    }
    FAIL("no seed gives that pass");
    return Table{};
}
}

TEST_CASE("a placed disc hands the turn to the opponent, which answers after its beat") {
    Table table;
    REQUIRE(table.stage() == Stage::choosing);
    CHECK(status_line(table) == "Your turn: 4 moves");
    REQUIRE(table.place(sq("d3")));
    CHECK(table.stage() == Stage::thinking);
    CHECK(status_line(table) == "RANDOM is thinking");
    CHECK(table.match().moves().size() == 1);
    double waited = 0;
    while (table.stage() == Stage::thinking) {
        table.advance(frame);
        waited += frame;
        REQUIRE(waited < 2 * thinking_seconds);
    }
    CHECK(waited >= thinking_seconds - frame);
    CHECK(table.stage() == Stage::choosing);
    CHECK(table.match().moves().size() == 2);
}

TEST_CASE("a disc is placed on a legal square in your own turn only") {
    Table table;
    CHECK_FALSE(table.place(sq("a1")));
    CHECK_FALSE(table.place(sq("d4")));
    CHECK_FALSE(table.place(Move::no_square));
    CHECK(table.match().moves().empty());
    REQUIRE(table.place(sq("d3")));
    CHECK_FALSE(table.place(static_cast<Square>(std::countr_zero(table.match().choices()))));
    CHECK(table.match().moves().size() == 1);
}

TEST_CASE("a table with White for the human starts with the opponent's turn") {
    Table table({.human = Side::white});
    CHECK(table.stage() == Stage::thinking);
    table.advance(thinking_seconds);
    CHECK(table.stage() == Stage::choosing);
}

TEST_CASE("time that does not pass changes nothing") {
    Table table({.human = Side::white});
    for (const double elapsed :
         {0.0, -1.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()})
        table.advance(elapsed);
    CHECK(table.stage() == Stage::thinking);
    table.advance(thinking_seconds / 2);
    CHECK(table.stage() == Stage::thinking);
}

TEST_CASE("a pass is shown before it is taken, for both sides") {
    for (const Turn side : {Turn::human, Turn::opponent}) {
        CAPTURE(static_cast<int>(side));
        Table table = table_at_pass_of(side);
        const auto moves = table.match().moves().size();
        CHECK(status_line(table) ==
              (side == Turn::human ? "You have no move: you pass" : "RANDOM has no move: it passes"));
        CHECK_FALSE(table.place(0));
        table.advance(passing_seconds / 2);
        CHECK(table.stage() == Stage::passing);
        CHECK(table.match().moves().size() == moves);
        table.advance(passing_seconds / 2);
        REQUIRE(table.match().moves().size() == moves + 1);
        CHECK(table.match().moves().back() == pass_move);
        CHECK(table.stage() == (side == Turn::human ? Stage::thinking : Stage::choosing));
    }
}

TEST_CASE("the end tells who won and with what count") {
    bool won = false, lost = false;
    for (std::uint32_t seed = 0; seed < 60; ++seed) {
        Table table({.seed = seed});
        while (table.stage() != Stage::over)
            if (table.stage() == Stage::choosing)
                table.place(first_choice(table));
            else
                table.advance(passing_seconds);
        const int black = disc_count(table.match().position().of(Side::black));
        const int white = disc_count(table.match().position().of(Side::white));
        const std::string line = status_line(table);
        if (black > white)
            CHECK(line == "You win, " + std::to_string(black) + " to " + std::to_string(white));
        else if (white > black)
            CHECK(line == "RANDOM wins, " + std::to_string(white) + " to " + std::to_string(black));
        else
            CHECK(line == "A draw, 32 to 32");
        won = won || black > white;
        lost = lost || white > black;
        table.advance(10);
        CHECK(table.stage() == Stage::over);
    }
    CHECK(won);
    CHECK(lost);
}

TEST_CASE("a new game clears the board and takes the next seed") {
    Table table({.seed = 9, .human = Side::white});
    table.advance(thinking_seconds);
    table.new_game();
    CHECK(table.match().moves().empty());
    CHECK(table.match().settings() == MatchSettings{.seed = 10, .human = Side::white});
    CHECK(table.stage() == Stage::thinking);
}

TEST_CASE("the opponent is asked once a frame, may say not yet, and plays only after its beat") {
    struct Asked {
        int thoughts{}, questions{}, not_yet{};
    };
    for (const int not_yet : {0, 5, 200}) {
        CAPTURE(not_yet);
        Asked asked{.not_yet = not_yet};
        Table table({.seed = 4}, [&asked](const Match &match) -> Thought {
            ++asked.thoughts;
            asked.questions = 0;
            return [&asked, match]() -> std::optional<Answer> {
                if (asked.questions++ < asked.not_yet)
                    return std::nullopt;
                return match.opponent_answer();
            };
        });
        Table at_once({.seed = 4});
        CHECK(asked.thoughts == 0);
        REQUIRE(table.place(sq("d3")));
        REQUIRE(at_once.place(sq("d3")));
        CHECK(asked.thoughts == 1);
        const double beat = turn_seconds(table.newest_turn()) + thinking_seconds;
        int frames = 0;
        while (table.stage() == Stage::thinking) {
            table.advance(frame);
            ++frames;
            REQUIRE(asked.questions == std::min(frames, not_yet + 1));
            REQUIRE(frames < 1000);
        }
        CHECK(frames * frame >= beat - 1e-9);
        CHECK(frames >= not_yet + 1);
        CHECK(frames * frame <= std::max(beat, not_yet * frame) + 2 * frame);
        while (at_once.stage() == Stage::thinking)
            at_once.advance(frame);
        CHECK(table.match().moves() == at_once.match().moves());
        CHECK(asked.thoughts == 1);
    }
}

TEST_CASE("a new game drops the thought of the game before it") {
    int thoughts = 0;
    Table table({.seed = 4, .human = Side::white}, [&thoughts](const Match &match) -> Thought {
        const bool first = ++thoughts == 1;
        return [first, match]() -> std::optional<Answer> {
            return first ? Answer{Move{0}} : match.opponent_answer();
        };
    });
    table.advance(thinking_seconds / 2);
    table.new_game();
    CHECK(thoughts == 2);
    CHECK_NOTHROW(table.advance(thinking_seconds));
    CHECK(table.match().moves().size() == 1);
    CHECK(table.stage() == Stage::choosing);
}

TEST_CASE("a new game out of any stage starts with a whole beat of its own") {
    Table thinking({.human = Side::white});
    thinking.advance(0.9 * thinking_seconds);
    Table passing = table_at_pass_of(Turn::opponent);
    passing.advance(0.9 * passing_seconds);
    Table over;
    while (over.stage() != Stage::over)
        if (over.stage() == Stage::choosing)
            over.place(first_choice(over));
        else
            over.advance(passing_seconds);
    over.advance(passing_seconds);
    thinking.new_game();
    CHECK(thinking.stage() == Stage::thinking);
    thinking.advance(0.9 * thinking_seconds);
    CHECK(thinking.match().moves().empty());
    thinking.advance(0.2 * thinking_seconds);
    CHECK(thinking.match().moves().size() == 1);
    for (Table *table : {&passing, &over}) {
        table->new_game();
        CHECK(table->match().position() == Position{});
        REQUIRE(table->stage() == Stage::choosing);
        REQUIRE(table->place(sq("d3")));
        table->advance(0.9 * thinking_seconds);
        CHECK(table->match().moves().size() == 1);
    }
}

TEST_CASE("after the last seed comes the first, and the game still plays") {
    Table table({.seed = std::numeric_limits<std::uint32_t>::max(), .human = Side::white});
    table.new_game();
    CHECK(table.match().settings().seed == 0);
    table.advance(thinking_seconds);
    CHECK(table.stage() == Stage::choosing);
}

TEST_CASE("one long frame makes one move, so a pass that follows it is still shown") {
    for (std::uint32_t seed = 0; seed < 500; ++seed) {
        Table table({.seed = seed});
        while (table.stage() != Stage::over) {
            const auto moves = table.match().moves().size();
            if (table.stage() == Stage::choosing) {
                table.place(first_choice(table));
                continue;
            }
            const bool answered = table.stage() == Stage::thinking;
            table.advance(3600);
            REQUIRE(table.match().moves().size() == moves + 1);
            if (answered && table.stage() == Stage::passing) {
                CHECK(table.match().turn() == Turn::human);
                table.advance(0.9 * passing_seconds);
                CHECK(table.stage() == Stage::passing);
                return;
            }
        }
    }
    FAIL("no seed leaves the human without a move after an answer");
}
