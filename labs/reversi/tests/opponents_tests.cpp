#include "reversi/opponents.h"
#include "reversi/search.h"
#include "reversi/testing/positions.h"
#include "reversi/testing/tournament.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <vector>

using namespace reversi;
using namespace reversi::testing;

static_assert(kinetra::RankedGame<EvaluatedGame>);

namespace {
constexpr std::array<Opponent, opponent_count> ladder{Opponent::random,     Opponent::greedy,
                                                      Opponent::minimax,    Opponent::alpha_beta,
                                                      Opponent::strategist, Opponent::solver};
constexpr std::array<Opponent, 4> searchers{Opponent::minimax, Opponent::alpha_beta, Opponent::strategist,
                                            Opponent::solver};

const Position stuck{.discs = {squares({"a1"}), squares({"b1"})}, .to_move = Side::white};

void check_report(const Position &position, const Answer &answer) {
    const std::vector<Move> moves = moves_of(position);
    REQUIRE(answer.values.size() == moves.size());
    kinetra::GameValue best = answer.values.front().value;
    for (std::size_t index = 0; index < moves.size(); ++index) {
        CHECK(answer.values[index].move == moves[index]);
        const kinetra::GameValue value = answer.values[index].value;
        best = position.to_move == Side::black ? std::max(best, value) : std::min(best, value);
        if (moves[index] == answer.move)
            CHECK(value == answer.value);
    }
    CHECK(answer.value == best);
    CHECK(answer.depth >= 1);
    CHECK(answer.nodes >= moves.size());
    REQUIRE_FALSE(answer.principal_variation.empty());
    CHECK(answer.principal_variation.front() == answer.move);
    Position line = position;
    for (const Move move : answer.principal_variation) {
        REQUIRE(legal(line, move));
        line = play(line, move);
    }
}
}

TEST_CASE("every opponent has a card") {
    for (const Opponent opponent : ladder) {
        CHECK_FALSE(card_of(opponent).name.empty());
        CHECK_FALSE(card_of(opponent).idea.empty());
    }
    CHECK(card_of(Opponent::random).name == "RANDOM");
    CHECK(card_of(Opponent::solver).name == "SOLVER");
}

TEST_CASE("every opponent passes when it is stuck and refuses a finished game") {
    const Position over = random_position(0, 3);
    REQUIRE(finished(over));
    for (const Opponent opponent : ladder) {
        CAPTURE(card_of(opponent).name);
        CHECK(answer(opponent, stuck, 1).move == pass_move);
        CHECK_THROWS_AS(answer(opponent, over, 1), std::invalid_argument);
    }
    CHECK_THROWS_AS(answer(static_cast<Opponent>(opponent_count), Position{}, 1), std::invalid_argument);
}

TEST_CASE("the quick opponents play whole games with legal moves, the same for the same seed") {
    const auto game = [](Opponent black, Opponent white, std::uint32_t seed) {
        std::mt19937 random(seed);
        std::vector<Move> moves;
        Position position;
        while (!finished(position)) {
            const auto move_seed = static_cast<std::uint32_t>(random());
            const Move move =
                answer(position.to_move == Side::black ? black : white, position, move_seed).move;
            REQUIRE(legal(position, move));
            moves.push_back(move);
            position = play(position, move);
        }
        return moves;
    };
    for (const Opponent opponent : {Opponent::random, Opponent::greedy, Opponent::minimax}) {
        CAPTURE(card_of(opponent).name);
        const std::vector<Move> first = game(opponent, Opponent::random, 5);
        CHECK(first == game(opponent, Opponent::random, 5));
        CHECK(first != game(opponent, Opponent::random, 6));
        CHECK(game(Opponent::random, opponent, 5) == game(Opponent::random, opponent, 5));
    }
}

TEST_CASE("every searching opponent reports a consistent answer, the same every time") {
    for (const int empty : {52, 30, 9}) {
        const Position position = random_position(empty, 11);
        for (const Opponent opponent : searchers) {
            if (opponent == Opponent::solver && empty > solver_endgame_empty)
                continue;
            CAPTURE(card_of(opponent).name);
            CAPTURE(empty);
            const Answer first = answer(opponent, position, 1);
            check_report(position, first);
            const Answer again = answer(opponent, position, 2);
            CHECK(again.move == first.move);
            CHECK(again.nodes == first.nodes);
            CHECK(again.principal_variation == first.principal_variation);
        }
    }
}

TEST_CASE("random looks at nothing and in time plays every move it may") {
    std::set<Square> seen;
    for (std::uint32_t seed = 0; seed < 60; ++seed) {
        const Answer chosen = answer(Opponent::random, Position{}, seed);
        CHECK(chosen.values.empty());
        CHECK(chosen.nodes == 0);
        CHECK(chosen.depth == 0);
        CHECK_FALSE(chosen.proven);
        seen.insert(chosen.move.square);
    }
    CHECK(seen.size() == moves_of(Position{}).size());
}

TEST_CASE("greedy flips the most discs, and the seed settles a tie") {
    std::set<Square> openings;
    for (std::uint32_t seed = 0; seed < 60; ++seed)
        openings.insert(answer(Opponent::greedy, Position{}, seed).move.square);
    CHECK(openings.size() == 4);
    for (std::uint32_t seed = 0; seed < 40; ++seed) {
        const Position position = random_position(static_cast<int>(10 + seed), seed);
        if (finished(position))
            continue;
        const Answer chosen = answer(Opponent::greedy, position, seed);
        check_report(position, chosen);
        const auto flipped = [&position](Move move) {
            return disc_count(flips(position, position.to_move, move.square));
        };
        for (const Move move : moves_of(position))
            CHECK(flipped(chosen.move) >= flipped(move));
    }
}

TEST_CASE("the fixed-depth opponents value every move as a search without shortcuts does") {
    struct Rung {
        Opponent opponent;
        Evaluate evaluation;
        std::size_t depth;
    };
    const Game game;
    for (const Rung &rung :
         {Rung{Opponent::minimax, count_discs, 2}, Rung{Opponent::alpha_beta, weigh_squares, 4}}) {
        CAPTURE(card_of(rung.opponent).name);
        for (const int empty : {55, 20, 6}) {
            CAPTURE(empty);
            const Position position = random_position(empty, 21);
            const Answer chosen = answer(rung.opponent, position, 1);
            CHECK(chosen.depth == rung.depth);
            for (const kinetra::RootValue<Move> &root : chosen.values)
                CHECK(root.value ==
                      plain_minimax(game, rung.evaluation, play(position, root.move), rung.depth - 1));
        }
    }
}

TEST_CASE("only the opponents above minimax skip branches") {
    const Position position = random_position(40, 8);
    CHECK(answer(Opponent::minimax, position, 1).cut_branches == 0);
    CHECK(answer(Opponent::alpha_beta, position, 1).cut_branches > 0);
    CHECK(answer(Opponent::strategist, position, 1).cut_branches > 0);
}

TEST_CASE("the strategist completes its six moves") {
    const Answer chosen = answer(Opponent::strategist, random_position(35, 4), 1);
    CHECK(chosen.depth == 6);
    CHECK_FALSE(chosen.proven);
}

TEST_CASE("the solver proves small endgames as a brute force does, for every move") {
    const Game game;
    int passes = 0;
    for (std::uint32_t seed = 0; seed < 14; ++seed) {
        CAPTURE(seed);
        const Position position = random_position(7, seed);
        if (finished(position))
            continue;
        const Answer chosen = answer(Opponent::solver, position, 1);
        check_report(position, chosen);
        CHECK(chosen.proven);
        CHECK(chosen.value == brute_force(game, position));
        for (const kinetra::RootValue<Move> &root : chosen.values)
            CHECK(root.value == brute_force(game, play(position, root.move)));
        Position end = position;
        for (const Move move : chosen.principal_variation) {
            passes += move.is_pass() ? 1 : 0;
            end = play(end, move);
        }
        CHECK(finished(end));
        CHECK(disc_difference(end) == chosen.value / final_disc_value);
    }
    CHECK(passes > 0);
}

TEST_CASE("the solver values an endgame as a search that goes one move deeper each time does") {
    for (std::uint32_t seed = 0; seed < 8; ++seed) {
        CAPTURE(seed);
        const Position position = random_position(10, seed);
        if (finished(position))
            continue;
        SearchPlan step_by_step = search_plan(Opponent::solver, position).value();
        REQUIRE(step_by_step.solve_from_empty > 0);
        const Answer chosen = answer_from(
            kinetra::alpha_beta_search(EvaluatedGame{step_by_step}, position, step_by_step.settings));
        step_by_step.solve_from_empty = 0;
        const Answer slow = answer_from(
            kinetra::alpha_beta_search(EvaluatedGame{step_by_step}, position, step_by_step.settings));
        CHECK(chosen.proven);
        CHECK(slow.proven);
        CHECK(chosen.move == slow.move);
        CHECK(chosen.depth >= chosen.principal_variation.size());
        CHECK(std::ranges::equal(chosen.values, slow.values, [](const auto &a, const auto &b) {
            return a.move == b.move && a.value == b.value;
        }));
    }
}

TEST_CASE("the solver still looks four moves ahead when it cannot reach the end") {
    const Position position = random_position(solver_endgame_empty, 2);
    SearchPlan plan = search_plan(Opponent::solver, position).value();
    plan.settings.node_budget = 10'000;
    const Answer chosen =
        answer_from(kinetra::alpha_beta_search(EvaluatedGame{plan}, position, plan.settings));
    CHECK_FALSE(chosen.proven);
    CHECK(chosen.depth == solver_endgame_glance);
    check_report(position, chosen);
}

TEST_CASE("the solver proves the result from twelve empty squares on") {
    const Position position = random_position(solver_endgame_empty, 2);
    CHECK(answer(Opponent::solver, position, 1).proven);
}

TEST_CASE("no search passes its node budget, except to finish its first move ahead") {
    for (const Opponent opponent : searchers) {
        CAPTURE(card_of(opponent).name);
        for (const int empty : {50, 28, 12}) {
            const Position position = random_position(empty, 17);
            const SearchPlan plan = search_plan(opponent, position).value();
            const std::uint64_t first_depth = 1 + moves_of(position).size();
            CHECK(plan.settings.node_budget > first_depth);
            for (const std::uint64_t budget : {std::uint64_t{1}, std::uint64_t{100}, std::uint64_t{3000}}) {
                CAPTURE(budget);
                kinetra::AlphaBetaSettings settings = plan.settings;
                settings.node_budget = budget;
                const Answer chosen =
                    answer_from(kinetra::alpha_beta_search(EvaluatedGame{plan}, position, settings));
                CHECK(chosen.nodes <= std::max(budget, first_depth));
                check_report(position, chosen);
            }
        }
    }
    CHECK_FALSE(search_plan(Opponent::random, Position{}).has_value());
    CHECK_FALSE(search_plan(Opponent::greedy, Position{}).has_value());
}

TEST_CASE("the first rungs each beat the rung below in a seeded tournament" * doctest::test_suite("long")) {
    const Score greedy = tournament(Opponent::greedy, Opponent::random, 60, 1302);
    CHECK(greedy.points() > 0.5);
    const Score minimax = tournament(Opponent::minimax, Opponent::greedy, 60, 1302);
    CHECK(minimax.points() > 0.5);
    const Score alpha_beta = tournament(Opponent::alpha_beta, Opponent::minimax, 4, 1302);
    CHECK(alpha_beta.points() > 0.5);
}
