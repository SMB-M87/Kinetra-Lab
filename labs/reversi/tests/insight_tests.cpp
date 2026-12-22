#include "reversi/insight.h"
#include "reversi/search.h"
#include "reversi/testing/positions.h"

#include <doctest/doctest.h>

#include <cstdint>

using namespace reversi;
using namespace reversi::testing;

TEST_CASE("the parts of what an opponent saw add up to the value its search returned") {
    int parted = 0, ended = 0;
    for (const Opponent by :
         {Opponent::minimax, Opponent::alpha_beta, Opponent::strategist, Opponent::solver})
        for (const int empty : {50, 38, 20, 9, 5}) {
            if (by == Opponent::solver && empty > solver_endgame_empty)
                continue;
            const Position position = random_position(empty, 3);
            REQUIRE_FALSE(finished(position));
            const Answer found = answer(by, position, 1);
            const Seen seen = seen_by(by, position, found);
            CAPTURE(empty);
            CAPTURE(card_of(by).name);
            CHECK(seen.by == by);
            CHECK(seen.position == position);
            CHECK(seen.answer.value == found.value);
            CHECK(seen.answer.principal_variation == found.principal_variation);
            if (seen.parts) {
                ++parted;
                CHECK(seen.parts->total() == found.value);
            } else {
                ++ended;
                CHECK((ends_game(found.value) || (found.proven && found.value == 0)));
            }
        }
    CHECK(parted >= 9);
    CHECK(ended >= 2);
}

TEST_CASE("an opponent that does not search has no parts to show") {
    const Position position = random_position(40, 1);
    for (const Opponent by : {Opponent::random, Opponent::greedy})
        CHECK_FALSE(seen_by(by, position, answer(by, position, 1)).parts);
}

TEST_CASE("a value is told from your side, and a finished game in discs") {
    CHECK(value_text(120) == "+120");
    CHECK(value_text(-3400) == "-3400");
    CHECK(value_text(0) == "0");
    CHECK(value_text(12 * final_disc_value) == "win 12");
    CHECK(value_text(-64 * final_disc_value) == "lose 64");
    CHECK(value_for(Side::black, 70) == 70);
    CHECK(value_for(Side::white, 70) == -70);
    const Answer guessed{.value = 0}, proven{.value = 0, .proven = true};
    CHECK(value_text(guessed, 0, Side::black) == "0");
    CHECK(value_text(proven, 0, Side::black) == "draw");
    CHECK(value_text(proven, 2 * final_disc_value, Side::white) == "lose 2");
}

TEST_CASE("squares, moves and large counts have their written form") {
    CHECK(square_name(sq("a1")) == "a1");
    CHECK(square_name(sq("h8")) == "h8");
    CHECK(move_name({sq("c4")}) == "c4");
    CHECK(move_name(pass_move) == "pass");
    CHECK(grouped_digits(0) == "0");
    CHECK(grouped_digits(999) == "999");
    CHECK(grouped_digits(1000) == "1,000");
    CHECK(grouped_digits(8'000'000) == "8,000,000");
}
