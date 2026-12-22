#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace reversi {
using Bitboard = std::uint64_t;
using Square = std::uint8_t;

inline constexpr int board_side = 8;
inline constexpr int square_count = board_side * board_side;

constexpr Square square_at(int column, int row) {
    return static_cast<Square>(row * board_side + column);
}
constexpr Bitboard square_bit(Square square) {
    return square < square_count ? Bitboard{1} << square : Bitboard{0};
}
constexpr int disc_count(Bitboard discs) {
    return std::popcount(discs);
}

enum class Side : std::uint8_t { black, white };
constexpr Side opponent(Side side) {
    return side == Side::black ? Side::white : Side::black;
}

enum class Outcome : std::uint8_t { black_wins, white_wins, draw };

struct Move {
    static constexpr Square no_square = square_count;

    Square square = no_square;

    constexpr bool is_pass() const { return square == no_square; }
    friend constexpr bool operator==(const Move &, const Move &) = default;
};
inline constexpr Move pass_move{};

struct Position {
    std::array<Bitboard, 2> discs{square_bit(square_at(4, 3)) | square_bit(square_at(3, 4)),
                                  square_bit(square_at(3, 3)) | square_bit(square_at(4, 4))};
    Side to_move = Side::black;

    constexpr Bitboard of(Side side) const { return discs[static_cast<std::size_t>(side)]; }
    constexpr Bitboard &of(Side side) { return discs[static_cast<std::size_t>(side)]; }
    constexpr Bitboard empty() const { return ~(discs[0] | discs[1]); }
    friend constexpr bool operator==(const Position &, const Position &) = default;
};

Bitboard placements(const Position &position, Side side);
Bitboard flips(const Position &position, Side side, Square square);

Bitboard stable_discs(const Position &position, Side side);

bool finished(const Position &position);
bool legal(const Position &position, Move move);
Position play(const Position &position, Move move);

int disc_difference(const Position &position);
std::optional<Outcome> outcome(const Position &position);
}
