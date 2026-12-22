#include "reversi/testing/positions.h"

#include <doctest/doctest.h>

using namespace reversi;
using namespace reversi::testing;

TEST_CASE("perft from the start at depth 9") {
    CHECK(perft(Game{}, Position{}, 9) == 3005288);
}
