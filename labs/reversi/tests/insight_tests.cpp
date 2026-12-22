#include "reversi/insight.h"
#include "reversi/search.h"
#include "reversi/testing/positions.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>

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

TEST_CASE("a value counts as the end of the game from a lead of one disc on, and not a point below it") {
    CHECK(value_text(final_disc_value) == "win 1");
    CHECK(value_text(-final_disc_value) == "lose 1");
    CHECK(value_text(final_disc_value - 1) == "+999999");
    CHECK(value_text(1 - final_disc_value) == "-999999");
    CHECK(value_text(64 * final_disc_value) == "win 64");
    CHECK(grouped_digits(100'000) == "100,000");
    CHECK(grouped_digits(std::numeric_limits<std::uint64_t>::max()) == "18,446,744,073,709,551,615");
}

TEST_CASE("the same board with the colors changed is told in the same words to the other side") {
    for (const Opponent by :
         {Opponent::greedy, Opponent::minimax, Opponent::alpha_beta, Opponent::strategist})
        for (const int empty : {40, 25, 12, 4})
            for (const std::uint32_t seed : {2u, 3u}) {
                const Position position = random_position(empty, seed), mirrored = colours_swapped(position);
                if (finished(position))
                    continue;
                CAPTURE(card_of(by).name);
                CAPTURE(empty);
                const Seen black = seen_by(by, position, answer(by, position, 1));
                const Seen white = seen_by(by, mirrored, answer(by, mirrored, 1));
                REQUIRE(black.answer.values.size() == moves_of(position).size());
                REQUIRE(white.answer.values.size() == black.answer.values.size());
                CHECK(white.answer.move == black.answer.move);
                for (std::size_t index = 0; index < black.answer.values.size(); ++index) {
                    CHECK(white.answer.values[index].move == black.answer.values[index].move);
                    CHECK(value_text(white.answer, white.answer.values[index].value, Side::white) ==
                          value_text(black.answer, black.answer.values[index].value, Side::black));
                }
                REQUIRE(white.parts.has_value() == black.parts.has_value());
                if (black.parts) {
                    CHECK(white.parts->mobility == -black.parts->mobility);
                    CHECK(white.parts->corners == -black.parts->corners);
                    CHECK(white.parts->stability == -black.parts->stability);
                    CHECK(white.parts->parity == -black.parts->parity);
                    CHECK(white.parts->discs == -black.parts->discs);
                    CHECK(white.parts->squares == -black.parts->squares);
                }
            }
}

TEST_CASE("the end that SOLVER tells is the end of the game when both sides play its line") {
    int won = 0, lost = 0, drawn = 0;
    for (const auto &[empty, seed] : {std::pair{8, 1u}, std::pair{8, 2u}, std::pair{8, 3u}, std::pair{8, 4u},
                                      std::pair{8, 5u}, std::pair{8, 36u}}) {
        CAPTURE(seed);
        const Position position = random_position(empty, seed);
        REQUIRE_FALSE(finished(position));
        const Seen seen = seen_by(Opponent::solver, position, answer(Opponent::solver, position, 0));
        REQUIRE(seen.answer.proven);
        CHECK_FALSE(seen.parts);
        Position end = position;
        while (!finished(end))
            end = play(end, answer(Opponent::solver, end, 0).move);
        for (const Side you : {Side::black, Side::white}) {
            const int lead = disc_count(end.of(you)) - disc_count(end.of(opponent(you)));
            const std::string told = value_text(seen.answer, seen.answer.value, you);
            CHECK(told == (lead == 0  ? "draw"
                           : lead > 0 ? "win " + std::to_string(lead)
                                      : "lose " + std::to_string(-lead)));
            won += lead > 0;
            lost += lead < 0;
            drawn += lead == 0;
        }
    }
    CHECK(won > 0);
    CHECK(lost > 0);
    CHECK(drawn > 0);
}
