#include "reversi/replay.h"

#include <algorithm>
#include <stdexcept>

namespace reversi {
namespace {
constexpr std::string_view pass_text = "--";

Move move_from(std::string_view text) {
    if (text == pass_text)
        return pass_move;
    const int column = text[0] - 'a', row = text[1] - '1';
    if (column < 0 || column >= board_side || row < 0 || row >= board_side)
        throw std::invalid_argument("A Reversi move is a square from a1 to h8, or -- for a pass");
    return Move{square_at(column, row)};
}
}

std::string moves_text(std::span<const Move> moves) {
    std::string text;
    for (const Move move : moves)
        if (move.is_pass()) {
            text += pass_text;
        } else {
            text += static_cast<char>('a' + move.square % board_side);
            text += static_cast<char>('1' + move.square / board_side);
        }
    return text;
}

std::vector<Move> moves_from(std::string_view text) {
    if (text.size() % 2 != 0)
        throw std::invalid_argument("A Reversi move list has two characters per move");
    std::vector<Move> moves;
    for (std::size_t at = 0; at < text.size(); at += 2)
        moves.push_back(move_from(text.substr(at, 2)));
    return moves;
}

Match replayed(const MatchSettings &settings, std::span<const Move> moves, bool given_up) {
    Match match(settings);
    for (const Move move : moves)
        match.play(move);
    if (given_up)
        match.give_up();
    if (match.turn() != Turn::over)
        throw std::invalid_argument("A saved Reversi game is finished or given up");
    return match;
}

Replay::Replay(const Match &match) : moves_(match.moves()), positions_{Position{}} {
    for (const Move move : moves_)
        positions_.push_back(play(positions_.back(), move));
    step_ = last();
}

void Replay::go_to(std::size_t step) {
    step_ = std::min(step, last());
}
}
