#include "reversi/opponents.h"
#include "reversi/search.h"
#include "reversi/testing/positions.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <random>
#include <vector>

using namespace reversi;
using namespace reversi::testing;

namespace {
constexpr std::array<Opponent, 3> fixed_depth{Opponent::minimax, Opponent::alpha_beta, Opponent::strategist};

Position random_position(int empty, std::uint32_t seed) {
    std::mt19937 random(seed);
    Position position;
    while (disc_count(position.empty()) > empty && !finished(position)) {
        const std::vector<Move> moves = moves_of(position);
        position = play(position, moves[random() % moves.size()]);
    }
    return position;
}

Answer limited(Opponent opponent, const Position &position, std::uint64_t budget) {
    SearchPlan plan = search_plan(opponent, position).value();
    plan.settings.node_budget = budget;
    return answer_from(kinetra::alpha_beta_search(EvaluatedGame{plan.evaluation}, position, plan.settings));
}

kinetra::GameValue value_at_the_end_of_the_line(const Position &position, const Answer &answer,
                                                Evaluate evaluation) {
    Position end = position;
    for (const Move move : answer.principal_variation)
        end = play(end, move);
    const std::optional<kinetra::GameValue> result = Game{}.terminal_value(end);
    if (!result)
        CHECK(answer.principal_variation.size() == answer.depth);
    return result ? *result : evaluation(end).total();
}

kinetra::GameValue plain_minimax(const Game &game, Evaluate evaluation, const Position &position,
                                 std::size_t depth) {
    if (const std::optional<kinetra::GameValue> end = game.terminal_value(position))
        return *end;
    if (depth == 0)
        return evaluation(position).total();
    std::vector<kinetra::GameValue> values;
    for (const Move move : moves_of(position))
        values.push_back(plain_minimax(game, evaluation, play(position, move), depth - 1));
    return game.maximizing(position) ? *std::ranges::max_element(values) : *std::ranges::min_element(values);
}

Move transposed(Move move) {
    return move.is_pass() ? move : Move{square_at(move.square / board_side, move.square % board_side)};
}

Position transposed(const Position &position) {
    Position result{.discs = {0, 0}, .to_move = position.to_move};
    for (Square square = 0; square < square_count; ++square)
        for (const Side side : {Side::black, Side::white})
            if ((position.of(side) & square_bit(square)) != 0)
                result.of(side) |= square_bit(transposed(Move{square}).square);
    return result;
}

std::optional<kinetra::GameValue> value_of(const Answer &answer, Move move) {
    for (const kinetra::RootValue<Move> &root : answer.values)
        if (root.move == move)
            return root.value;
    return std::nullopt;
}
}

TEST_CASE("the value of an answer is the value of the position its line leads to") {
    for (const int empty : {54, 41, 27, 15, 8}) {
        CAPTURE(empty);
        for (std::uint32_t seed = 100; seed < 103; ++seed) {
            CAPTURE(seed);
            const Position position = random_position(empty, seed);
            REQUIRE_FALSE(finished(position));
            for (const Opponent opponent : fixed_depth) {
                CAPTURE(card_of(opponent).name);
                const Answer chosen = answer(opponent, position, 1);
                CHECK(value_at_the_end_of_the_line(
                          position, chosen, search_plan(opponent, position)->evaluation) == chosen.value);
            }
            const Answer solver = limited(Opponent::solver, position, 5000);
            CHECK(value_at_the_end_of_the_line(position, solver, weigh_strategy) == solver.value);
        }
    }
}

TEST_CASE("an answer turns with the board and with the colours") {
    for (const int empty : {50, 33, 14}) {
        CAPTURE(empty);
        const Position position = random_position(empty, 77);
        REQUIRE_FALSE(finished(position));
        for (const Opponent opponent : fixed_depth) {
            CAPTURE(card_of(opponent).name);
            const Answer plain = answer(opponent, position, 1);
            const Answer turned = answer(opponent, transposed(position), 1);
            const Answer swapped = answer(opponent, colours_swapped(position), 1);
            CHECK(turned.value == plain.value);
            CHECK(swapped.value == -plain.value);
            REQUIRE(turned.values.size() == plain.values.size());
            REQUIRE(swapped.values.size() == plain.values.size());
            for (const kinetra::RootValue<Move> &root : plain.values) {
                CHECK(value_of(turned, transposed(root.move)) == root.value);
                CHECK(value_of(swapped, root.move) == -root.value);
            }
        }
    }
}

TEST_CASE("the deep opponents value every move as a plain minimax of the depth they report") {
    const Game game;
    int passes = 0;
    for (std::uint32_t seed = 0; seed < 24; ++seed) {
        CAPTURE(seed);
        const Position position = random_position(8, seed);
        if (finished(position))
            continue;
        for (const Answer &chosen :
             {answer(Opponent::strategist, position, 1), limited(Opponent::solver, position, 400)}) {
            CAPTURE(chosen.depth);
            CHECK(chosen.values.size() == moves_of(position).size());
            for (const kinetra::RootValue<Move> &root : chosen.values)
                CHECK(root.value ==
                      plain_minimax(game, weigh_strategy, play(position, root.move), chosen.depth - 1));
            passes += static_cast<int>(std::ranges::count(chosen.principal_variation, pass_move));
        }
    }
    CHECK(passes > 0);
}

TEST_CASE("alpha-beta and the strategist play a whole game to their full depth within their budget") {
    Position position;
    while (!finished(position)) {
        const Opponent opponent =
            position.to_move == Side::black ? Opponent::strategist : Opponent::alpha_beta;
        const kinetra::AlphaBetaSettings settings = search_plan(opponent, position)->settings;
        const Answer chosen = answer(opponent, position, 1);
        CAPTURE(card_of(opponent).name);
        CAPTURE(disc_count(position.empty()));
        REQUIRE(legal(position, chosen.move));
        CHECK(chosen.nodes <= settings.node_budget);
        const std::size_t full_depth = opponent == Opponent::strategist ? 6 : 4;
        CHECK((chosen.proven || chosen.depth == full_depth));
        position = play(position, chosen.move);
    }
}

TEST_CASE("the solver looks deeper than the strategist and keeps to its budget in the middle of a game") {
    const Position position = random_position(38, 38);
    const Answer solver = answer(Opponent::solver, position, 1);
    CHECK_FALSE(solver.proven);
    CHECK(solver.depth > answer(Opponent::strategist, position, 1).depth);
    CHECK(solver.nodes <= search_plan(Opponent::solver, position)->settings.node_budget);
}

TEST_CASE("one search kept for a whole game answers as a new one does") {
    const Opponent opponent = Opponent::alpha_beta;
    const SearchPlan plan = search_plan(opponent, Position{}).value();
    const EvaluatedGame game{plan.evaluation};
    kinetra::AlphaBetaSearch<EvaluatedGame> kept(plan.settings);
    Position position;
    while (!finished(position)) {
        CAPTURE(disc_count(position.empty()));
        const Answer expected = answer(opponent, position, 1);
        const Answer again = answer_from(kept.search(game, position));
        REQUIRE(again.move == expected.move);
        CHECK(again.value == expected.value);
        CHECK(again.nodes == expected.nodes);
        CHECK(again.principal_variation == expected.principal_variation);
        position = play(position, expected.move);
    }
}
