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

std::string_view side_key(Side side) {
    return side == Side::black ? "black" : "white";
}

Side side_named(std::string_view key) {
    for (const Side side : {Side::black, Side::white})
        if (key == side_key(side))
            return side;
    throw std::invalid_argument("Color must be black or white");
}

Turn Match::turn() const {
    if (given_up_ || finished(position_))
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

std::optional<std::size_t> Match::own_newest() const {
    const std::size_t opening = settings_.human == Side::black ? 0 : 1;
    for (std::size_t index = moves_.size(); index-- > 0;)
        if (index % 2 == opening && !moves_[index].is_pass())
            return index;
    return std::nullopt;
}

void Match::take_back() {
    if (!can_take_back())
        throw std::logic_error("reversi::Match: no move of yours to take back");
    moves_.resize(*own_newest());
    position_ = {};
    for (const Move move : moves_)
        position_ = reversi::play(position_, move);
    ++take_backs_;
}

void Match::set_take_backs(int count) {
    if (count < 0)
        throw std::invalid_argument("reversi::Match: the moves taken back are counted from 0");
    take_backs_ = count;
}

bool Match::under_way() const {
    const std::size_t opening = settings_.human == Side::black ? 0 : 1;
    return turn() != Turn::over && moves_.size() > opening;
}

void Match::give_up() {
    if (!under_way())
        throw std::logic_error("reversi::Match: only a game that is under way is given up");
    given_up_ = true;
}

std::optional<Result> Match::result() const {
    if (turn() != Turn::over)
        return std::nullopt;
    if (given_up_)
        return Result::lost;
    const auto end = outcome(position_);
    if (end == Outcome::draw)
        return Result::drawn;
    return end == (settings_.human == Side::black ? Outcome::black_wins : Outcome::white_wins) ? Result::won
                                                                                               : Result::lost;
}

void Match::play(Move move) {
    if (given_up_)
        throw std::logic_error("reversi::Match: a game that was given up takes no move");
    position_ = reversi::play(position_, move);
    moves_.push_back(move);
}
}
