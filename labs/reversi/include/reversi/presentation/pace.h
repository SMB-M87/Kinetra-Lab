#pragma once

#include "reversi/board.h"
#include "reversi/presentation/table.h"

namespace reversi {
inline constexpr double flight_seconds = 0.30;
inline constexpr double flight_step_seconds = 0.06;
inline constexpr double first_flip_seconds = 0.08;
inline constexpr double flip_step_seconds = 0.07;
inline constexpr double flip_seconds = 0.24;
inline constexpr double end_hold_seconds = 1.2;

constexpr int steps_between(Square from, Square to) {
    const auto apart = [](int a, int b) { return a < b ? b - a : a - b; };
    const int columns = apart(from % board_side, to % board_side);
    const int rows = apart(from / board_side, to / board_side);
    return columns < rows ? rows : columns;
}

constexpr double flip_start(int steps) {
    return first_flip_seconds + (steps - 1) * flip_step_seconds;
}

constexpr double turn_seconds(const Turned &turned) {
    int farthest = 0;
    for (Square square = 0; square < square_count; ++square)
        if ((turned.flipped & square_bit(square)) != 0 &&
            steps_between(turned.move.square, square) > farthest)
            farthest = steps_between(turned.move.square, square);
    return farthest == 0 ? 0 : flip_start(farthest) + flip_seconds;
}

inline constexpr double pass_told_seconds = 1.0;
constexpr double pass_seconds(const Turned &turned) {
    return turn_seconds(turned) + pass_told_seconds;
}

inline constexpr double longest_turn_seconds = flip_start(board_side - 2) + flip_seconds;
inline constexpr double longest_pass_seconds = longest_turn_seconds + pass_told_seconds;
inline constexpr double start_seconds = 3 * flight_step_seconds + flight_seconds;
static_assert(start_seconds <= thinking_seconds, "the discs are in place before an opponent opens");
}
