#include "reversi/opponents.h"
#include "reversi/search.h"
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
