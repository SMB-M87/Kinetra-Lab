#pragma once

#include "reversi/board.h"

#include <kinetra/simulation/game_search.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace reversi {
inline constexpr kinetra::GameValue final_disc_value = 1'000'000;

class Game {
  public:
    using State = Position;
    using Move = reversi::Move;

    Game();

    bool maximizing(const State &state) const { return state.to_move == Side::black; }
    void moves(const State &state, std::vector<Move> &out) const;
    State apply(const State &state, Move move) const { return play(state, move); }
    std::optional<kinetra::GameValue> terminal_value(const State &state) const;
    kinetra::GameValue evaluate(const State &state) const { return disc_difference(state); }
    std::uint64_t hash(const State &state) const;

  private:
    kinetra::ZobristKeys keys_;
};
}
