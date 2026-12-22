#pragma once

#include "reversi/board.h"
#include "reversi/evaluation.h"
#include "reversi/game.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <random>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace reversi::testing {
constexpr Square sq(std::string_view name) {
    if (name.size() != 2 || name[0] < 'a' || name[0] > 'h' || name[1] < '1' || name[1] > '8')
        throw std::invalid_argument("a square is a letter a-h and a digit 1-8");
    return square_at(name[0] - 'a', name[1] - '1');
}

inline Bitboard squares(std::initializer_list<std::string_view> names) {
    Bitboard result = 0;
    for (const std::string_view name : names)
        result |= square_bit(sq(name));
    return result;
}

inline Position diagram(const std::array<std::string_view, board_side> &rows, Side to_move) {
    Position position{.discs = {0, 0}, .to_move = to_move};
    for (int row = 0; row < board_side; ++row) {
        const std::string_view text = rows[static_cast<std::size_t>(row)];
        if (text.size() != board_side)
            throw std::invalid_argument("a row of a diagram has eight squares");
        for (int column = 0; column < board_side; ++column) {
            const char disc = text[static_cast<std::size_t>(column)];
            if (disc == 'B')
                position.of(Side::black) |= square_bit(square_at(column, row));
            else if (disc == 'W')
                position.of(Side::white) |= square_bit(square_at(column, row));
            else if (disc != '.')
                throw std::invalid_argument("a diagram holds B, W and .");
        }
    }
    return position;
}

inline std::vector<Move> moves_of(const Position &position) {
    std::vector<Move> moves;
    Game{}.moves(position, moves);
    return moves;
}

inline Position colours_swapped(const Position &position) {
    return {.discs = {position.of(Side::white), position.of(Side::black)},
            .to_move = opponent(position.to_move)};
}

inline kinetra::GameValue brute_force(const Game &game, const Position &position) {
    if (const auto end = game.terminal_value(position))
        return *end;
    std::vector<Move> moves;
    game.moves(position, moves);
    std::vector<kinetra::GameValue> values;
    for (const Move move : moves)
        values.push_back(brute_force(game, game.apply(position, move)));
    return game.maximizing(position) ? *std::ranges::max_element(values) : *std::ranges::min_element(values);
}

inline Position random_position(int empty, std::uint32_t seed) {
    std::mt19937 random(seed);
    Position position;
    while (disc_count(position.empty()) > empty && !finished(position)) {
        const std::vector<Move> moves = moves_of(position);
        position = play(position, moves[random() % moves.size()]);
    }
    return position;
}

inline kinetra::GameValue plain_minimax(const Game &game, Evaluate evaluation, const Position &position,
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

inline std::uint64_t perft(const Game &game, const Position &position, int depth) {
    if (depth == 0)
        return 1;
    std::vector<Move> moves;
    game.moves(position, moves);
    if (moves.empty())
        return 1;
    std::uint64_t leaves = 0;
    for (const Move move : moves)
        leaves += perft(game, game.apply(position, move), depth - 1);
    return leaves;
}
}
