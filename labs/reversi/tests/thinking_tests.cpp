#include "reversi/opponents.h"
#include "reversi/testing/thinking.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>

using namespace reversi;
using namespace reversi::testing;

TEST_CASE(
    "the solver's answer over many frames is its answer at once, over a whole game as White and Black") {
    for (const Side human : {Side::black, Side::white}) {
        CAPTURE(static_cast<int>(human));
        Match match({.seed = 1305, .opponent = Opponent::solver, .human = human});
        std::uint64_t most_questions = 0;
        while (match.turn() != Turn::over) {
            CAPTURE(match.moves().size());
            if (match.turn() == Turn::human) {
                match.play(answer(Opponent::strategist, match.position(), 1).move);
                continue;
            }
            const Answer at_once = match.opponent_answer();
            most_questions = std::max(most_questions, check_sliced(match, at_once));
            match.play(at_once.move);
        }
        CHECK(most_questions >=
              search_plan(Opponent::solver, Position{})->settings.node_budget / nodes_per_frame);
    }
}
