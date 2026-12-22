#include "reversi/opponents.h"
#include "reversi/search.h"
#include "reversi/testing/positions.h"
#include "reversi/testing/tournament.h"

#include <doctest/doctest.h>

using namespace reversi;
using namespace reversi::testing;

TEST_CASE("the strategist beats alpha-beta in a seeded tournament") {
    const Score score = tournament(Opponent::strategist, Opponent::alpha_beta, 5, 1302);
    CHECK(score.points() > 0.5);
    CHECK(score.most_nodes <= search_plan(Opponent::strategist, Position{})->settings.node_budget);
}

TEST_CASE("the solver beats the strategist in a seeded tournament") {
    const Score score = tournament(Opponent::solver, Opponent::strategist, 6, 1302);
    CHECK(score.points() > 0.5);
}

TEST_CASE("the solver proves a wide position with twelve empty squares within its budget") {
    const Position position = diagram(
        {"B..WWWWW", ".BWWWB.W", ".BBBBWBW", "WWWBBWWW", "B.WWBWWW", ".BBBWWWB", ".BWWBWB.", "BB.W..WB"},
        Side::black);
    REQUIRE(disc_count(position.empty()) == solver_endgame_empty);
    const Answer chosen = answer(Opponent::solver, position, 1);
    CHECK(chosen.proven);
    CHECK(chosen.nodes <= search_plan(Opponent::solver, position)->settings.node_budget);
    Position end = position;
    for (const Move move : chosen.principal_variation)
        end = play(end, move);
    CHECK(finished(end));
    CHECK(disc_difference(end) * final_disc_value == chosen.value);
}
