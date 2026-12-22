#include "reversi/board.h"

#include <stdexcept>
#include <string>

namespace reversi {
namespace {
constexpr Bitboard first_column = 0x0101010101010101ULL;
constexpr Bitboard last_column = first_column << (board_side - 1);
constexpr Bitboard any_column = ~Bitboard{0};

struct Direction {
    int shift;
    Bitboard may_leave;
};

constexpr std::array<Direction, 8> directions{{
    {1, ~last_column},
    {-1, ~first_column},
    {board_side, any_column},
    {-board_side, any_column},
    {board_side + 1, ~last_column},
    {board_side - 1, ~first_column},
    {-board_side + 1, ~last_column},
    {-board_side - 1, ~first_column},
}};

constexpr Bitboard step(Bitboard discs, const Direction &direction) {
    const Bitboard leaving = discs & direction.may_leave;
    return direction.shift > 0 ? leaving << direction.shift : leaving >> -direction.shift;
}
}

Bitboard placements(const Position &position, Side side) {
    const Bitboard own = position.of(side);
    const Bitboard other = position.of(opponent(side));
    const Bitboard empty = position.empty();
    Bitboard found = 0;
    for (const Direction &direction : directions) {
        Bitboard run = step(own, direction) & other;
        while (run != 0) {
            const Bitboard next = step(run, direction);
            found |= next & empty;
            run = next & other;
        }
    }
    return found;
}

Bitboard flips(const Position &position, Side side, Square square) {
    const Bitboard placed = square_bit(square);
    if ((placed & position.empty()) == 0)
        return 0;
    const Bitboard own = position.of(side);
    const Bitboard other = position.of(opponent(side));
    Bitboard flipped = 0;
    for (const Direction &direction : directions) {
        Bitboard line = 0;
        Bitboard next = step(placed, direction);
        while ((next & other) != 0) {
            line |= next;
            next = step(next, direction);
        }
        if ((next & own) != 0)
            flipped |= line;
    }
    return flipped;
}

bool finished(const Position &position) {
    return placements(position, position.to_move) == 0 &&
           placements(position, opponent(position.to_move)) == 0;
}

bool legal(const Position &position, Move move) {
    if (move.is_pass())
        return placements(position, position.to_move) == 0 && !finished(position);
    return flips(position, position.to_move, move.square) != 0;
}

Position play(const Position &position, Move move) {
    const Side side = position.to_move;
    const Side other = opponent(side);
    Position next = position;
    next.to_move = other;
    if (move.is_pass()) {
        if (!legal(position, move))
            throw std::invalid_argument(
                "reversi::play: a pass while a disc can be placed or the game is over");
        return next;
    }
    const Bitboard flipped = flips(position, side, move.square);
    if (flipped == 0)
        throw std::invalid_argument("reversi::play: square " + std::to_string(move.square) +
                                    " flips no disc");
    next.of(side) |= flipped | square_bit(move.square);
    next.of(other) &= ~flipped;
    return next;
}

int disc_difference(const Position &position) {
    return disc_count(position.of(Side::black)) - disc_count(position.of(Side::white));
}

std::optional<Outcome> outcome(const Position &position) {
    if (!finished(position))
        return std::nullopt;
    const int difference = disc_difference(position);
    if (difference == 0)
        return Outcome::draw;
    return difference > 0 ? Outcome::black_wins : Outcome::white_wins;
}
}
