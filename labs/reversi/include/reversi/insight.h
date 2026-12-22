#pragma once

#include "reversi/board.h"
#include "reversi/evaluation.h"
#include "reversi/game.h"
#include "reversi/opponents.h"

#include <kinetra/simulation/game_search.h>

#include <cstdint>
#include <optional>
#include <string>

namespace reversi {
struct Seen {
    Opponent by{Opponent::random};
    Position position{};
    Answer answer{};
    std::optional<Evaluation> parts{};
};

Seen seen_by(Opponent by, const Position &position, Answer answer);

std::string square_name(Square square);
std::string move_name(Move move);

constexpr kinetra::GameValue value_for(Side side, kinetra::GameValue value) {
    return side == Side::black ? value : -value;
}
constexpr bool ends_game(kinetra::GameValue value) {
    return value >= final_disc_value || value <= -final_disc_value;
}
std::string value_text(kinetra::GameValue value_for_you);
std::string value_text(const Answer &answer, kinetra::GameValue value, Side you);
std::string grouped_digits(std::uint64_t count);
}
