#include "reversi/ladder.h"
#include "reversi/match.h"
#include "reversi/opponents.h"

#include <doctest/doctest.h>

#include <bit>
#include <cstdint>
#include <stdexcept>
#include <string>

using namespace reversi;

namespace {
void play_out(Match &match) {
    while (match.turn() != Turn::over)
        if (match.turn() == Turn::opponent)
            match.play(match.opponent_answer().move);
        else
            match.play(match.must_pass() ? pass_move
                                         : Move{static_cast<Square>(std::countr_zero(match.choices()))});
}
}

TEST_CASE("the ladder counts won, drawn and lost per opponent, and one win beats an opponent") {
    Ladder ladder;
    CHECK(ladder.beaten_count() == 0);
    ladder.record(Opponent::greedy, Result::lost);
    ladder.record(Opponent::greedy, Result::drawn);
    CHECK_FALSE(ladder.beaten(Opponent::greedy));
    ladder.record(Opponent::greedy, Result::won);
    ladder.record(Opponent::solver, Result::won);
    CHECK(ladder.tally(Opponent::greedy) == Tally{.won = 1, .drawn = 1, .lost = 1});
    CHECK(ladder.tally(Opponent::greedy).games() == 3);
    CHECK(tally_line(ladder.tally(Opponent::greedy)) == "1 won, 1 drawn, 1 lost");
    CHECK(ladder.tally(Opponent::random) == Tally{});
    CHECK(ladder.beaten(Opponent::greedy));
    CHECK(ladder.beaten_count() == 2);
}

TEST_CASE("a tally stops at its most games and refuses numbers that count nothing") {
    Ladder ladder;
    ladder.set(Opponent::random, {.won = Ladder::most_games});
    ladder.record(Opponent::random, Result::won);
    CHECK(ladder.tally(Opponent::random).won == Ladder::most_games);
    CHECK_THROWS_AS(ladder.set(Opponent::random, {.lost = -1}), std::invalid_argument);
    CHECK_THROWS_AS(ladder.set(Opponent::random, {.drawn = Ladder::most_games + 1}), std::invalid_argument);
}

TEST_CASE("a finished game's result is seen from your color") {
    bool won = false, lost = false;
    for (std::uint32_t seed = 0; seed < 40; ++seed)
        for (const Side human : {Side::black, Side::white}) {
            Match match({.seed = seed, .human = human});
            CHECK_FALSE(match.result());
            play_out(match);
            const auto end = outcome(match.position());
            REQUIRE(end);
            const auto own = human == Side::black ? Outcome::black_wins : Outcome::white_wins;
            const Result expected = *end == Outcome::draw ? Result::drawn
                                    : *end == own         ? Result::won
                                                          : Result::lost;
            CHECK(match.result() == expected);
            CHECK_FALSE(match.under_way());
            CHECK_THROWS_AS(match.give_up(), std::logic_error);
            won = won || expected == Result::won;
            lost = lost || expected == Result::lost;
        }
    CHECK(won);
    CHECK(lost);
}

TEST_CASE("a game is under way from your first disc, and giving it up loses it") {
    for (const Side human : {Side::black, Side::white}) {
        Match match({.seed = 4, .human = human});
        CHECK_FALSE(match.under_way());
        if (human == Side::white)
            match.play(match.opponent_answer().move);
        CHECK_FALSE(match.under_way());
        CHECK_THROWS_AS(match.give_up(), std::logic_error);
        match.play(Move{static_cast<Square>(std::countr_zero(match.choices()))});
        REQUIRE(match.under_way());
        const Position before = match.position();
        match.give_up();
        CHECK(match.given_up());
        CHECK(match.turn() == Turn::over);
        CHECK(match.result() == Result::lost);
        CHECK(match.position() == before);
        CHECK_THROWS_AS(match.play(pass_move), std::logic_error);
        CHECK_THROWS_AS(match.opponent_answer(), std::logic_error);
        CHECK_THROWS_AS(match.give_up(), std::logic_error);
    }
}

TEST_CASE("every opponent and both colors are named by their key, and nothing else is") {
    for (std::size_t rung = 0; rung < opponent_count; ++rung)
        CHECK(opponent_named(opponent_cards.at(rung).key) == static_cast<Opponent>(rung));
    for (const Side side : {Side::black, Side::white})
        CHECK(side_named(side_key(side)) == side);
    for (const char *wrong : {"", "RANDOM", "minimax", "white"})
        CHECK_THROWS_AS(opponent_named(wrong), std::invalid_argument);
    for (const char *wrong : {"", "Black", "random"})
        CHECK_THROWS_AS(side_named(wrong), std::invalid_argument);
}
