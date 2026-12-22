#pragma once

#include "reversi/board.h"
#include "reversi/game.h"

#include <kinetra/simulation/game_search.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace reversi {
enum class Opponent : std::uint8_t { random, greedy, minimax, alpha_beta, strategist, solver };

struct OpponentCard {
    std::string_view name;
    std::string_view idea;
};
inline constexpr std::array<OpponentCard, 6> opponent_cards{{
    {"RANDOM", "Places a disc on any square it may, without looking at what that does."},
    {"GREEDY", "Flips as many discs as it can now, without looking at your answer."},
    {"MINIMAX 2", "Looks at every answer you have to every move, and counts the discs after it."},
    {"ALPHA-BETA 4", "Looks four moves ahead, skips what cannot matter, and knows good squares."},
    {"STRATEGIST", "Looks six moves ahead for corners, stable discs and moves you no longer have."},
    {"SOLVER", "Looks deeper as long as it may, and nearly always plays the last twelve squares perfectly."},
}};
inline constexpr std::size_t opponent_count = opponent_cards.size();
static_assert(opponent_count == static_cast<std::size_t>(Opponent::solver) + 1);

constexpr const OpponentCard &card_of(Opponent opponent) {
    return opponent_cards.at(static_cast<std::size_t>(opponent));
}

struct Answer {
    Move move{};
    kinetra::GameValue value{};
    std::vector<kinetra::RootValue<Move>> values{};
    std::vector<Move> principal_variation{};
    std::size_t depth{};
    std::uint64_t nodes{};
    std::uint64_t cut_branches{};
    std::uint64_t table_hits{};
    bool proven{};
};

Answer answer(Opponent opponent, const Position &position, std::uint32_t seed);
}
