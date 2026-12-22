#pragma once

#include "reversi/board.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace reversi {
enum class Opponent : std::uint8_t { random };

struct OpponentCard {
    std::string_view name;
    std::string_view idea;
};

inline constexpr std::array<OpponentCard, 1> opponent_cards{{
    {"RANDOM", "Places a disc on any square it may, without looking at what that does."},
}};
inline constexpr std::size_t opponent_count = opponent_cards.size();

constexpr const OpponentCard &card_of(Opponent opponent) {
    return opponent_cards.at(static_cast<std::size_t>(opponent));
}

struct Answer {
    Move move{};
};

Answer answer(Opponent opponent, const Position &position, std::uint32_t seed);
}
