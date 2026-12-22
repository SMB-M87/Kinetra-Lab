#include "reversi/match.h"
#include "reversi/testing/positions.h"

#include <doctest/doctest.h>

#include <bit>
#include <cstdint>
#include <stdexcept>
#include <vector>

using namespace reversi;
using reversi::testing::sq;

namespace {
Move first_choice(const Match &match) {
    const Bitboard open = match.choices();
    return open == 0 ? pass_move : Move{static_cast<Square>(std::countr_zero(open))};
}

Match played_out(MatchSettings settings) {
    Match match(settings);
    while (match.turn() != Turn::over)
        match.play(match.turn() == Turn::human ? first_choice(match) : match.opponent_answer().move);
    return match;
}

int passes(const Match &match) {
    int count = 0;
    for (const Move move : match.moves())
        count += move.is_pass() ? 1 : 0;
    return count;
}
}

TEST_CASE("a new match waits for Black, whoever the human is") {
    const Match black({.seed = 1, .human = Side::black});
    CHECK(black.turn() == Turn::human);
    CHECK(disc_count(black.choices()) == 4);
    CHECK(black.newest() == Move::no_square);
    CHECK_FALSE(black.must_pass());
    CHECK(Match({.seed = 1, .human = Side::white}).turn() == Turn::opponent);
}

TEST_CASE("a match keeps its moves and its newest disc") {
    Match match;
    match.play({sq("d3")});
    CHECK(match.turn() == Turn::opponent);
    CHECK(match.newest() == sq("d3"));
    match.play({sq("c3")});
    CHECK(match.moves() == std::vector<Move>{{sq("d3")}, {sq("c3")}});
    CHECK_THROWS_AS(match.play({sq("a1")}), std::invalid_argument);
    CHECK_THROWS_AS(match.play(pass_move), std::invalid_argument);
    CHECK(match.moves().size() == 2);
}

TEST_CASE("every seed plays to the end, and its settings and moves give the same game again") {
    int with_passes = 0;
    for (std::uint32_t seed = 0; seed < 60; ++seed) {
        CAPTURE(seed);
        const MatchSettings settings{.seed = seed, .human = seed % 2 == 0 ? Side::black : Side::white};
        const Match match = played_out(settings);
        CHECK(match.turn() == Turn::over);
        CHECK(outcome(match.position()));
        CHECK(match.choices() == 0);
        CHECK_FALSE(match.must_pass());
        CHECK_THROWS_AS(match.opponent_answer(), std::logic_error);
        with_passes += passes(match) > 0 ? 1 : 0;

        Match again(match.settings());
        for (const Move move : match.moves()) {
            if (again.turn() == Turn::opponent)
                CHECK(again.opponent_answer().move == move);
            again.play(move);
        }
        CHECK(again.position() == match.position());
    }
    CHECK_MESSAGE(with_passes > 0, "no game held a pass, so the replay of a pass is not tested");
}

TEST_CASE("another seed gives another game") {
    CHECK(played_out({.seed = 1}).moves() != played_out({.seed = 2}).moves());
}

TEST_CASE("the opponent answers in its own turn only") {
    const Match match;
    CHECK_THROWS_AS(match.opponent_answer(), std::logic_error);
}

TEST_CASE("Random reaches every square it may take, and only those") {
    Position position;
    position = play(position, {sq("d3")});
    const Bitboard open = placements(position, position.to_move);
    Bitboard chosen = 0;
    for (std::uint32_t seed = 0; seed < 200; ++seed)
        chosen |= square_bit(answer(Opponent::random, position, seed).move.square);
    CHECK(chosen == open);
}

TEST_CASE("Random passes when it has no move, and does not answer a finished game") {
    const Position blocked = testing::diagram(
        {"BW......", "........", "........", "........", "........", "........", "........", "........"},
        Side::white);
    REQUIRE(legal(blocked, pass_move));
    CHECK(answer(Opponent::random, blocked, 7).move == pass_move);
    const Position over = testing::diagram(
        {"BB......", "........", "........", "........", "........", "........", "........", "........"},
        Side::white);
    REQUIRE(finished(over));
    CHECK_THROWS_AS(answer(Opponent::random, over, 7), std::invalid_argument);
}
