#include "reversi/match.h"
#include "reversi/replay.h"
#include "reversi/testing/positions.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <random>
#include <stdexcept>
#include <vector>

using namespace reversi;
using reversi::testing::sq;

namespace {
struct Before {
    Position position;
    std::vector<Move> moves;
};
}

TEST_CASE("a take-back returns to the board before your last placed disc, over passes of either side") {
    int over_a_pass = 0, over_your_pass = 0;
    for (std::uint32_t seed = 1; seed <= 60; ++seed) {
        const Side human = seed % 2 == 0 ? Side::black : Side::white;
        CAPTURE(seed);
        std::mt19937 random(seed);
        Match match({.seed = seed, .opponent = Opponent::greedy, .human = human});
        std::vector<Before> own;
        while (match.turn() != Turn::over) {
            CHECK(match.can_take_back() == !own.empty());
            if (!own.empty()) {
                Match back = match;
                back.take_back();
                REQUIRE(back.position() == own.back().position);
                REQUIRE(back.moves() == own.back().moves);
                REQUIRE(back.turn() == Turn::human);
                REQUIRE_FALSE(back.must_pass());
                REQUIRE(back.take_backs() == 1);
                bool passed = false, you_passed = false;
                for (std::size_t index = back.moves().size(); index < match.moves().size(); ++index)
                    if (match.moves()[index].is_pass()) {
                        passed = true;
                        you_passed = you_passed || (index % 2 == 0) == (human == Side::black);
                    }
                over_a_pass += passed;
                over_your_pass += you_passed;
            }
            if (match.turn() == Turn::opponent) {
                match.play(match.opponent_answer().move);
                continue;
            }
            const auto moves = testing::moves_of(match.position());
            const Move move = moves[random() % moves.size()];
            if (!move.is_pass())
                own.push_back({match.position(), match.moves()});
            match.play(move);
        }
        CHECK_FALSE(match.can_take_back());
        CHECK_THROWS_AS(match.take_back(), std::logic_error);
    }
    CHECK(over_a_pass > 0);
    CHECK(over_your_pass > 0);
}

TEST_CASE("after a take-back the same move gets the same answer, for a drawing opponent too") {
    for (const Opponent opponent : {Opponent::random, Opponent::greedy, Opponent::alpha_beta}) {
        Match match({.seed = 11, .opponent = opponent});
        match.play(Move{sq("d3")});
        match.play(match.opponent_answer().move);
        const auto moves = match.moves();
        match.take_back();
        CHECK(match.position() == Position{});
        CHECK_FALSE(match.can_take_back());
        CHECK_FALSE(match.under_way());
        match.play(Move{sq("d3")});
        match.play(match.opponent_answer().move);
        CHECK(match.moves() == moves);
        CHECK(match.take_backs() == 1);
    }
}

TEST_CASE("White cannot take back the opening of Black, and a game given up takes nothing back") {
    Match white({.seed = 3, .human = Side::white});
    CHECK_FALSE(white.can_take_back());
    white.play(white.opponent_answer().move);
    CHECK_FALSE(white.can_take_back());
    Match over;
    over.play(Move{sq("d3")});
    over.give_up();
    CHECK_FALSE(over.can_take_back());
    CHECK_THROWS_AS(over.take_back(), std::logic_error);
}

TEST_CASE("a replayed game keeps its count of moves taken back") {
    const std::vector<Move> moves{Move{sq("d3")}};
    CHECK(replayed({}, moves, true, 3).take_backs() == 3);
    CHECK_THROWS_AS((void)replayed({}, moves, true, -1), std::invalid_argument);
}
