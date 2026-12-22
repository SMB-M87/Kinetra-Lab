#include "reversi/board.h"

#include <stdexcept>
#include <string>

namespace reversi {
namespace {
constexpr Bitboard first_column = 0x0101010101010101ULL;
constexpr Bitboard last_column = first_column << (board_side - 1);
constexpr Bitboard any_column = ~Bitboard{0};

constexpr int longest_flip = board_side - 2;

struct Direction {
    int shift;
    Bitboard may_leave;
};

constexpr Direction right{1, ~last_column};
constexpr Direction left{-1, ~first_column};
constexpr Direction down{board_side, any_column};
constexpr Direction up{-board_side, any_column};
constexpr Direction down_right{board_side + 1, ~last_column};
constexpr Direction down_left{board_side - 1, ~first_column};
constexpr Direction up_right{-board_side + 1, ~last_column};
constexpr Direction up_left{-board_side - 1, ~first_column};

constexpr std::array<Direction, 8> directions{right,      left,      down,     up,
                                              down_right, down_left, up_right, up_left};

struct Axis {
    Direction forward;
    Direction back;
};
constexpr std::array<Axis, 4> axes{{{right, left}, {down, up}, {down_right, up_left}, {down_left, up_right}}};

constexpr Bitboard step(Bitboard discs, const Direction &direction) {
    const Bitboard leaving = discs & direction.may_leave;
    return direction.shift > 0 ? leaving << direction.shift : leaving >> -direction.shift;
}

template <Direction direction> constexpr Bitboard reach(Bitboard own, Bitboard other) {
    Bitboard run = step(own, direction) & other;
    for (int length = 1; length < longest_flip; ++length)
        run |= step(run, direction) & other;
    return step(run, direction);
}

constexpr Bitboard border(const Direction &direction) {
    return ~step(~Bitboard{0}, direction);
}

constexpr Bitboard on_full_line(Bitboard occupied, const Axis &axis) {
    Bitboard full = occupied;
    for (int reach = 1; reach < board_side; ++reach)
        full &=
            (step(full, axis.forward) | border(axis.forward)) & (step(full, axis.back) | border(axis.back));
    return full;
}
}

Bitboard placements(const Position &position, Side side) {
    const Bitboard own = position.of(side);
    const Bitboard other = position.of(opponent(side));
    const Bitboard reached = reach<right>(own, other) | reach<left>(own, other) | reach<down>(own, other) |
                             reach<up>(own, other) | reach<down_right>(own, other) |
                             reach<down_left>(own, other) | reach<up_right>(own, other) |
                             reach<up_left>(own, other);
    return reached & position.empty();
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

Bitboard stable_discs(const Position &position, Side side) {
    const Bitboard own = position.of(side);
    const Bitboard occupied = ~position.empty();
    std::array<Bitboard, axes.size()> safe{};
    Bitboard stable = own;
    for (std::size_t index = 0; index < axes.size(); ++index) {
        const Axis &axis = axes[index];
        safe[index] = on_full_line(occupied, axis) | border(axis.forward) | border(axis.back);
        stable &= safe[index];
    }
    for (Bitboard before = 0; stable != before;) {
        before = stable;
        Bitboard next = own;
        for (std::size_t index = 0; index < axes.size(); ++index)
            next &= safe[index] | step(stable, axes[index].forward) | step(stable, axes[index].back);
        stable = next;
    }
    return stable;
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
