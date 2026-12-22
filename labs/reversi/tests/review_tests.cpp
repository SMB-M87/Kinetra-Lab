#include "reversi/insight.h"
#include "reversi/replay.h"
#include "reversi/review.h"
#include "reversi/search.h"
#include "reversi/testing/positions.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <utility>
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

TEST_CASE("a cost is the gap between two values in discs, rounded once") {
    constexpr kinetra::GameValue half = points_per_disc / 2;
    CHECK(discs_between(half, half - 1) == 0);
    CHECK(discs_between(half - 1, -half) == 1);
    CHECK(discs_between(half - 1, 0) == 0);
    CHECK(discs_between(half, 0) == 1);
    CHECK(discs_between(points_per_disc, -2 * points_per_disc) == 3);
    CHECK(discs_between(0, points_per_disc) == 0);
    CHECK(discs_between(12 * final_disc_value, -3 * final_disc_value) == 15);
    CHECK(discs_between(12 * final_disc_value, 0) == 12);
}

TEST_CASE("two estimates beyond a full board still differ") {
    CHECK(discs_between(7270, 6790) == 5);
    CHECK(discs_between(-6790, -7270) == 5);
}

TEST_CASE("a sure end and an estimate are compared on one scale, and a better move always costs") {
    CHECK(discs_between(47 * final_disc_value, 40 * points_per_disc) == 7);
    CHECK(discs_between(47 * final_disc_value, 66 * points_per_disc) == 1);
    CHECK(discs_between(-66 * points_per_disc, -58 * final_disc_value) == 1);
    CHECK(discs_between(-20 * points_per_disc, -58 * final_disc_value) == 38);
    CHECK(discs_between(80 * points_per_disc, -80 * points_per_disc) == 2 * square_count);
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

TEST_CASE("a move that loses more discs than another is never called the best, however sure the loss is") {
    const auto moves =
        moves_from("d3c3c4e3d2c2c1b5c5c6d6b1a1b3b2e6f3e2d1f1f4g3e1b4a6a4g1f2a2a3a5f5b6b7h3h2h1g2a8b8"
                   "h4d7e8c8d8e7");
    Match match({.opponent = Opponent::strategist, .human = Side::white});
    Position before;
    for (const Move move : moves) {
        before = match.position();
        match.play(move);
    }
    const auto end_after = [&before](Move move) {
        SearchPlan to_the_end = search_plan(Opponent::solver, before).value();
        to_the_end.settings.node_budget = 10'000'000;
        const Position after = play(before, move);
        to_the_end.solve_from_empty = disc_count(after.empty()) - solver_endgame_glance;
        const Answer end =
            answer_from(kinetra::alpha_beta_search(EvaluatedGame{to_the_end}, after, to_the_end.settings));
        REQUIRE(end.proven);
        return value_for(Side::white, end.value) / final_disc_value;
    };
    REQUIRE(end_after(Move{sq("c7")}) == -56);
    REQUIRE(end_after(Move{sq("e7")}) == -63);
    match.give_up();
    Review review(match);
    while (review.judged() == 0)
        review.advance(slice);
    const Judgement judgement = review.of_move(moves.size()).value();
    CHECK(judgement.lost > 0);
    CHECK_FALSE(judgement.best == Move{sq("e7")});
}

TEST_CASE("a win on the spot that was missed is the costliest move, with the square that wins") {
    Match match;
    for (const char *square : {"e6", "f4", "e3", "f6", "g5", "d6", "e7", "f5", "g4"})
        match.play(Move{sq(square)});
    match.give_up();
    const Review review = reviewed(match, slice);
    CHECK(review.costliest() == 9u);
    CHECK(review.of_move(9)->best == Move{sq("c5")});
}

TEST_CASE("both players get the same judgements of one game, and each its own costliest move") {
    const Match black = game_of(9, Side::black);
    Match white({.seed = 9, .opponent = Opponent::random, .human = Side::white});
    for (const Move move : black.moves())
        white.play(move);
    const Review of_black = reviewed(black, slice), of_white = reviewed(white, slice);
    CHECK(judgements(of_black) == judgements(of_white));
    REQUIRE(of_black.costliest());
    REQUIRE(of_white.costliest());
    CHECK(of_black.of_move(*of_black.costliest())->mover == Side::black);
    CHECK(of_white.of_move(*of_white.costliest())->mover == Side::white);
}

TEST_CASE("a review looks at no more positions in a step than it may, and goes on after it is moved") {
    constexpr std::uint64_t small = 1'000;
    const Match match = game_of(5, Side::white);
    const auto expected = judgements(reviewed(match, slice));
    Review review(match);
    std::uint64_t steps = 0;
    while (!review.done()) {
        const std::size_t judged = review.judged();
        review.advance(small);
        ++steps;
        Review elsewhere(std::move(review));
        review = std::move(elsewhere);
        if (review.judged() > judged) {
            const auto &found = review.of_move(review.moves() - judged);
            REQUIRE(found);
            CHECK(found->nodes <= steps * small);
            steps = 0;
        }
    }
    CHECK(judgements(review) == expected);
}
