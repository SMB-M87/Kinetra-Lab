#include "reversi/evaluation.h"
#include "reversi/game.h"
#include "reversi/testing/positions.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <random>
#include <string_view>
#include <vector>

using namespace reversi;
using namespace reversi::testing;

namespace {
constexpr std::array<Evaluate, 3> evaluations{count_discs, weigh_squares, weigh_strategy};

std::vector<Position> positions_of_seeded_games(int games, unsigned seed) {
    std::mt19937 random(seed);
    std::vector<Position> positions;
    for (int game = 0; game < games; ++game) {
        Position position;
        while (!finished(position)) {
            positions.push_back(position);
            const std::vector<Move> moves = moves_of(position);
            position = play(position, moves[random() % moves.size()]);
        }
        positions.push_back(position);
    }
    return positions;
}

Bitboard mirrored(Bitboard discs) {
    Bitboard result = 0;
    for (int row = 0; row < board_side; ++row)
        for (int column = 0; column < board_side; ++column)
            if ((discs & square_bit(square_at(column, row))) != 0)
                result |= square_bit(square_at(board_side - 1 - column, row));
    return result;
}

Evaluation negated(const Evaluation &parts) {
    return {.mobility = -parts.mobility,
            .corners = -parts.corners,
            .stability = -parts.stability,
            .parity = -parts.parity,
            .discs = -parts.discs,
            .squares = -parts.squares};
}
}

TEST_CASE("an evaluation is the sum of its parts") {
    constexpr Evaluation parts{
        .mobility = 1, .corners = 20, .stability = 300, .parity = 4000, .discs = 50000, .squares = 600000};
    static_assert(parts.total() == 654321);
    CHECK(Evaluation{}.total() == 0);
}

TEST_CASE("every evaluation is fair to both colours, blind to a mirror and below a final value") {
    for (const Position &position : positions_of_seeded_games(20, 1302)) {
        const Position mirror{.discs = {mirrored(position.discs[0]), mirrored(position.discs[1])},
                              .to_move = position.to_move};
        for (const Evaluate evaluation : evaluations) {
            const Evaluation parts = evaluation(position);
            REQUIRE(evaluation(colours_swapped(position)) == negated(parts));
            REQUIRE(evaluation(mirror) == parts);
            REQUIRE(std::abs(parts.total()) < final_disc_value);
        }
    }
}

TEST_CASE("mobility compares the moves of both sides") {
    const Position black_moves{.discs = {squares({"a1"}), squares({"b1"})}, .to_move = Side::white};
    CHECK(disc_count(placements(black_moves, Side::black)) == 1);
    CHECK(disc_count(placements(black_moves, Side::white)) == 0);
    CHECK(weigh_squares(black_moves).mobility == 80);
    CHECK(weigh_strategy(black_moves).mobility > 0);
    CHECK(weigh_strategy(colours_swapped(black_moves)).mobility < 0);
}

TEST_CASE("the squares carry Othello's table, mirrored over the board") {
    const std::array<std::array<int, 4>, 4> quadrant{
        {{100, -20, 10, 5}, {-20, -50, -2, -2}, {10, -2, 5, 1}, {5, -2, 1, 0}}};
    for (int row = 0; row < board_side; ++row) {
        for (int column = 0; column < board_side; ++column) {
            const auto near_row = static_cast<std::size_t>(std::min(row, board_side - 1 - row));
            const auto near_column = static_cast<std::size_t>(std::min(column, board_side - 1 - column));
            CHECK(square_weight(square_at(column, row)) == quadrant[near_row][near_column]);
        }
    }
    CHECK(square_weight(Move::no_square) == 0);
}

TEST_CASE("the strategist fears the squares beside a corner only while the corner is empty") {
    const auto corners_with = [](std::string_view corner, std::string_view beside) {
        Position position{.discs = {squares({beside}), squares({"e5"})}, .to_move = Side::black};
        if (!corner.empty())
            position.of(Side::black) |= squares({corner});
        return weigh_strategy(position).corners;
    };
    const kinetra::GameValue corner_alone = corners_with("a1", "d4");
    CHECK(corner_alone > 0);
    for (const std::string_view beside : {"a2", "b1", "b2"}) {
        CAPTURE(beside);
        CHECK(corners_with("", beside) < 0);
        CHECK(corners_with("a1", beside) == corner_alone);
    }
    CHECK(corners_with("", "b2") < corners_with("", "a2"));
}

TEST_CASE("the strategist counts discs and the last move only late in the game") {
    int early = 0;
    int late = 0;
    for (const Position &position : positions_of_seeded_games(5, 42)) {
        const int empty = disc_count(position.empty());
        const Evaluation parts = weigh_strategy(position);
        if (empty >= 16) {
            CHECK(parts.discs == 0);
            CHECK(parts.parity == 0);
            ++early;
        } else {
            CHECK((parts.discs > 0) == (disc_difference(position) > 0));
            const bool black_is_last = (empty % 2 == 1) == (position.to_move == Side::black);
            CHECK((parts.parity > 0) == black_is_last);
            ++late;
        }
    }
    CHECK(early > 0);
    CHECK(late > 0);
}
