#include "reversi/opponents.h"
#include "reversi/search.h"
#include "reversi/testing/positions.h"
#include "reversi/testing/thinking.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <initializer_list>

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
        CHECK(most_questions >= frames_for(search_plan(Opponent::solver, Position{})->settings.node_budget));
    }
}

TEST_CASE("the solver proves the hardest known endgames within two seconds of sixty frames") {
    constexpr std::uint64_t most_frames = 120;
    struct Known {
        Position position;
        int discs;
    };
    for (const Known &known : {
             Known{{.discs = {0x000000327fbfd79fULL, 0x44aafecd80402840ULL}, .to_move = Side::black}, 62},
             Known{{.discs = {0xfeb8a6d1b8848a05ULL, 0x0007582a467a7440ULL}, .to_move = Side::black}, 44},
             Known{{.discs = {0x3d002c904804101fULL, 0x40ff102f367bef20ULL}, .to_move = Side::black}, 46},
             Known{{.discs = {0x7f21974f2c060110ULL, 0x005c2830d2397e0fULL}, .to_move = Side::black}, 18},
             Known{{.discs = {0x83528e11185e2201ULL, 0x482c70ece7a09cf8ULL}, .to_move = Side::black}, 2},
         }) {
        CAPTURE(known.position.of(Side::black));
        REQUIRE(disc_count(known.position.empty()) == solver_endgame_empty);
        const Answer chosen = answer(Opponent::solver, known.position, 1);
        CHECK(chosen.proven);
        CHECK(chosen.value == known.discs * final_disc_value);
        CHECK(chosen.values.size() == moves_of(known.position).size());
        CHECK(frames_for(chosen.nodes) <= most_frames);
    }
}
