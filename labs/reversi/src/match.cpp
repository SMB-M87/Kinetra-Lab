#include "reversi/match.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <random>
#include <stdexcept>

namespace reversi {
namespace {
std::uint32_t turn_seed(std::uint32_t seed, std::size_t moves_played) {
    std::seed_seq mixed{seed, static_cast<std::uint32_t>(moves_played)};
    std::array<std::uint32_t, 1> drawn{};
    mixed.generate(drawn.begin(), drawn.end());
    return drawn[0];
}
}

Turn Match::turn() const {
    if (finished(position_))
        return Turn::over;
    return position_.to_move == settings_.human ? Turn::human : Turn::opponent;
}

bool Match::must_pass() const {
    return legal(position_, pass_move);
}

Square Match::newest() const {
    const auto placed =
        std::find_if(moves_.rbegin(), moves_.rend(), [](Move move) { return !move.is_pass(); });
    return placed == moves_.rend() ? Move::no_square : placed->square;
}

Answer Match::opponent_answer() const {
    if (turn() != Turn::opponent)
        throw std::logic_error("reversi::Match: the opponent answers in its own turn only");
    return answer(settings_.opponent, position_, turn_seed(settings_.seed, moves_.size()));
}

void Match::play(Move move) {
    position_ = reversi::play(position_, move);
    moves_.push_back(move);
}
}
