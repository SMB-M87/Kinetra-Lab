#include "reversi/replay.h"
#include "reversi/testing/positions.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <random>
#include <stdexcept>
#include <vector>

using namespace reversi;

namespace {
Match random_game(std::uint32_t seed, Side human) {
    std::mt19937 random(seed);
    Match match({.seed = seed, .human = human});
    while (match.turn() != Turn::over) {
        const auto moves = testing::moves_of(match.position());
        match.play(moves[random() % moves.size()]);
    }
    return match;
}
}

TEST_CASE("a move list survives its text, and a replayed game ends on the same board") {
    bool passed = false;
    for (std::uint32_t seed = 1; seed <= 40; ++seed) {
        CAPTURE(seed);
        const Match match = random_game(seed, seed % 2 == 0 ? Side::black : Side::white);
        const auto text = moves_text(match.moves());
        CHECK(moves_from(text) == match.moves());
        passed = passed || text.find("--") != std::string::npos;
        const Match again = replayed(match.settings(), moves_from(text), false);
        CHECK(again.position() == match.position());
        CHECK(again.result() == match.result());
        CHECK(again.settings() == match.settings());
    }
    CHECK(passed);
}

TEST_CASE("a game that was given up is replayed as one that is lost") {
    Match match({.seed = 3});
    match.play(Move{testing::sq("d3")});
    match.give_up();
    const Match again = replayed(match.settings(), match.moves(), true);
    CHECK(again.given_up());
    CHECK(again.result() == Result::lost);
    CHECK(again.position() == match.position());
}

TEST_CASE("a move list that is no game is refused") {
    for (const char *text : {"d", "d9", "i1", "D3", "d3x", "- "})
        CHECK_THROWS_AS((void)moves_from(text), std::invalid_argument);
    CHECK(moves_from("").empty());
    CHECK_THROWS((void)replayed({}, moves_from("a1"), false));
    CHECK_THROWS((void)replayed({}, moves_from("--"), false));
    CHECK_THROWS((void)replayed({}, moves_from("d3"), false));
    CHECK_THROWS((void)replayed({}, moves_from(""), true));
    const Match over = random_game(1, Side::black);
    auto longer = over.moves();
    longer.push_back(pass_move);
    CHECK_THROWS((void)replayed({}, longer, false));
    CHECK_THROWS((void)replayed({}, over.moves(), true));
}

TEST_CASE("a replay opens at the end and steps through every board of the game") {
    const Match match = random_game(7, Side::black);
    Replay replay(match);
    REQUIRE(replay.last() == match.moves().size());
    CHECK(replay.step() == replay.last());
    CHECK(replay.position() == match.position());
    CHECK(replay.move() == match.moves().back());
    replay.forward();
    CHECK(replay.step() == replay.last());
    while (replay.step() > 0) {
        const Position after = replay.position();
        const Move move = replay.move();
        const Side mover = replay.mover();
        replay.back();
        CHECK(replay.position().to_move == mover);
        CHECK(play(replay.position(), move) == after);
    }
    CHECK(replay.position() == Position{});
    replay.back();
    CHECK(replay.step() == 0);
    replay.go_to(1000);
    CHECK(replay.position() == match.position());
    CHECK(replay.positions().size() == replay.last() + 1);
}
