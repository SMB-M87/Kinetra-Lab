#include "reversi/insight.h"
#include "reversi/review.h"
#include "reversi/search.h"
#include "reversi/testing/positions.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>

using namespace reversi;
using reversi::testing::sq;

namespace {
constexpr std::uint64_t slice = 8'000;

Match game_of(std::uint32_t seed, Side human) {
    std::mt19937 random(seed);
    Match match({.seed = seed, .opponent = Opponent::greedy, .human = human});
    while (match.turn() != Turn::over) {
        const auto moves = testing::moves_of(match.position());
        match.play(moves[random() % moves.size()]);
    }
    return match;
}

Review reviewed(const Match &match, std::uint64_t nodes) {
    Review review(match);
    while (!review.done())
        review.advance(nodes);
    return review;
}

std::vector<Judgement> judgements(const Review &review) {
    std::vector<Judgement> all;
    for (std::size_t step = 1; step <= review.moves(); ++step)
        all.push_back(review.of_move(step).value());
    return all;
}
}

TEST_CASE("a value of the search is told in discs, rounded to the nearest") {
    CHECK(discs_in(0) == 0);
    CHECK(discs_in(points_per_disc) == 1);
    CHECK(discs_in(points_per_disc / 2 - 1) == 0);
    CHECK(discs_in(-points_per_disc / 2) == -1);
    CHECK(discs_in(-3 * points_per_disc) == -3);
    CHECK(discs_in(12 * final_disc_value) == 12);
    CHECK(discs_in(-64 * final_disc_value) == -64);
}

TEST_CASE("a review is the same in any slices, and after a rest") {
    const Match match = game_of(5, Side::black);
    const auto whole = judgements(reviewed(match, std::numeric_limits<std::uint64_t>::max()));
    CHECK(judgements(reviewed(match, slice)) == whole);
    Review rested(match);
    for (int turn = 0; !rested.done(); ++turn) {
        rested.advance(slice);
        if (turn % 40 == 39)
            rested.rest();
    }
    CHECK(judgements(rested) == whole);
}

TEST_CASE("the last twelve squares are judged exactly, as a search of every game says") {
    const Game rules;
    for (const std::uint32_t seed : {2u, 3u}) {
        const Match match = game_of(seed, seed % 2 == 0 ? Side::black : Side::white);
        const Review review = reviewed(match, slice);
        Position position;
        for (std::size_t step = 1; step <= review.moves(); ++step) {
            CAPTURE(step);
            const Judgement judgement = review.of_move(step).value();
            const Move played = match.moves()[step - 1];
            CHECK(judgement.played == played);
            CHECK(judgement.mover == position.to_move);
            CHECK(legal(position, judgement.best));
            CHECK(judgement.lost >= 0);
            CHECK((judgement.lost > 0) == !(judgement.best == played));
            const int empty = disc_count(position.empty());
            if (empty <= solver_endgame_empty)
                CHECK(judgement.exact);
            if (empty <= 7) {
                const auto value = [&](const Position &from) {
                    return value_for(position.to_move, testing::brute_force(rules, from)) / final_disc_value;
                };
                CHECK(judgement.lost == value(position) - value(play(position, played)));
            }
            position = play(position, played);
        }
    }
}

TEST_CASE("the judgement of a move stays within its budget and says when it is an estimate") {
    const Match match = game_of(8, Side::white);
    const Review review = reviewed(match, slice);
    const auto all = judgements(review);
    CHECK_FALSE(all.at(20).exact);
    for (const Judgement &judgement : all) {
        CHECK(judgement.nodes <= 1'200'000);
        if (judgement.forced) {
            CHECK(judgement.nodes == 0);
            CHECK(judgement.lost == 0);
        }
    }
}

TEST_CASE("the costliest move is yours, the first of those that cost the most, and none in a game without") {
    for (const Side human : {Side::black, Side::white}) {
        const Review review = reviewed(game_of(6, human), slice);
        int most = 0;
        std::size_t first = 0;
        for (std::size_t step = 1; step <= review.moves(); ++step) {
            const Judgement judgement = review.of_move(step).value();
            if (judgement.mover == human && judgement.lost > most) {
                most = judgement.lost;
                first = step;
            }
        }
        REQUIRE(most > 0);
        CHECK(review.costliest() == first);
    }
    Match short_game;
    short_game.play(Move{sq("d3")});
    short_game.give_up();
    const Review review = reviewed(short_game, slice);
    CHECK(review.moves() == 1);
    CHECK_FALSE(review.costliest());
}
