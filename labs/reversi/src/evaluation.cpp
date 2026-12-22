#include "reversi/evaluation.h"

#include <array>
#include <bit>
#include <cstddef>

namespace reversi {
namespace {
constexpr int quadrant_side = board_side / 2;
constexpr std::array<std::array<int, quadrant_side>, quadrant_side> quadrant_weights{
    {{100, -20, 10, 5}, {-20, -50, -2, -2}, {10, -2, 5, 1}, {5, -2, 1, 0}}};

constexpr std::array<int, square_count> square_weights = [] {
    std::array<int, square_count> weights{};
    for (int row = 0; row < board_side; ++row) {
        for (int column = 0; column < board_side; ++column) {
            const int near_row = row < quadrant_side ? row : board_side - 1 - row;
            const int near_column = column < quadrant_side ? column : board_side - 1 - column;
            weights[square_at(column, row)] =
                quadrant_weights[static_cast<std::size_t>(near_row)][static_cast<std::size_t>(near_column)];
        }
    }
    return weights;
}();

constexpr int last_line = board_side - 1;

struct Corner {
    Bitboard corner;
    Bitboard diagonal;
    Bitboard beside;
};
constexpr std::array<Corner, 4> corners = [] {
    std::array<Corner, 4> result{};
    std::size_t index = 0;
    for (const int row : {0, last_line}) {
        for (const int column : {0, last_line}) {
            const int inner_row = row == 0 ? 1 : last_line - 1;
            const int inner_column = column == 0 ? 1 : last_line - 1;
            result[index++] = {
                square_bit(square_at(column, row)), square_bit(square_at(inner_column, inner_row)),
                square_bit(square_at(inner_column, row)) | square_bit(square_at(column, inner_row))};
        }
    }
    return result;
}();
constexpr Bitboard all_corners =
    corners[0].corner | corners[1].corner | corners[2].corner | corners[3].corner;

struct Balance {
    const Position &position;

    kinetra::GameValue discs(Bitboard squares = ~Bitboard{0}) const {
        return disc_count(position.of(Side::black) & squares) -
               disc_count(position.of(Side::white) & squares);
    }
    kinetra::GameValue mobility() const {
        return disc_count(placements(position, Side::black)) - disc_count(placements(position, Side::white));
    }
    kinetra::GameValue stability() const {
        return disc_count(stable_discs(position, Side::black)) -
               disc_count(stable_discs(position, Side::white));
    }
    kinetra::GameValue last_disc() const {
        const bool mover_is_last = disc_count(position.empty()) % 2 == 1;
        return mover_is_last == (position.to_move == Side::black) ? 1 : -1;
    }
};

struct StrategyWeights {
    int fewest_empty;
    int mobility;
    int corner;
    int diagonal_to_corner;
    int beside_corner;
    int stability;
    int parity;
    int discs;
};
constexpr std::array<StrategyWeights, 3> strategy_phases{{
    {.fewest_empty = 40,
     .mobility = 80,
     .corner = 800,
     .diagonal_to_corner = -300,
     .beside_corner = -100,
     .stability = 60,
     .parity = 0,
     .discs = 0},
    {.fewest_empty = 16,
     .mobility = 80,
     .corner = 600,
     .diagonal_to_corner = -250,
     .beside_corner = -80,
     .stability = 80,
     .parity = 0,
     .discs = 0},
    {.fewest_empty = 0,
     .mobility = 50,
     .corner = 300,
     .diagonal_to_corner = -100,
     .beside_corner = -50,
     .stability = 100,
     .parity = 100,
     .discs = 20},
}};
static_assert(strategy_phases.back().fewest_empty == 0);

const StrategyWeights &phase_of(const Position &position) {
    const int empty = disc_count(position.empty());
    std::size_t phase = 0;
    while (empty < strategy_phases[phase].fewest_empty)
        ++phase;
    return strategy_phases[phase];
}
}

int square_weight(Square square) {
    return square < square_count ? square_weights[square] : 0;
}

Evaluation count_discs(const Position &position) {
    return {.discs = disc_difference(position)};
}

Evaluation weigh_squares(const Position &position) {
    const Balance balance{position};
    kinetra::GameValue squares = 0;
    for (Bitboard discs = position.of(Side::black); discs != 0; discs &= discs - 1)
        squares += square_weights[static_cast<std::size_t>(std::countr_zero(discs))];
    for (Bitboard discs = position.of(Side::white); discs != 0; discs &= discs - 1)
        squares -= square_weights[static_cast<std::size_t>(std::countr_zero(discs))];
    return {.mobility = 80 * balance.mobility(),
            .corners = 1000 * balance.discs(all_corners),
            .stability = 100 * balance.stability(),
            .discs = 100 * balance.discs(),
            .squares = 10 * squares};
}

Evaluation weigh_strategy(const Position &position) {
    const Balance balance{position};
    const StrategyWeights &weights = phase_of(position);
    kinetra::GameValue corner_value = weights.corner * balance.discs(all_corners);
    for (const Corner &corner : corners) {
        if ((position.empty() & corner.corner) == 0)
            continue;
        corner_value += weights.diagonal_to_corner * balance.discs(corner.diagonal) +
                        weights.beside_corner * balance.discs(corner.beside);
    }
    return {.mobility = weights.mobility * balance.mobility(),
            .corners = corner_value,
            .stability = weights.stability * balance.stability(),
            .parity = weights.parity * balance.last_disc(),
            .discs = weights.discs * balance.discs()};
}
}
