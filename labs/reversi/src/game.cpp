#include "reversi/game.h"

#include <bit>
#include <cstddef>

namespace reversi {
namespace {
constexpr std::size_t white_to_move_key = 2 * std::size_t{square_count};
}

Game::Game() : keys_(white_to_move_key + 1) {
}

void Game::moves(const State &state, std::vector<Move> &out) const {
    Bitboard open = placements(state, state.to_move);
    if (open == 0) {
        if (!finished(state))
            out.push_back(pass_move);
        return;
    }
    for (; open != 0; open &= open - 1)
        out.push_back(Move{static_cast<Square>(std::countr_zero(open))});
}

std::optional<kinetra::GameValue> Game::terminal_value(const State &state) const {
    if (!finished(state))
        return std::nullopt;
    return final_disc_value * disc_difference(state);
}

std::uint64_t Game::hash(const State &state) const {
    std::uint64_t key = state.to_move == Side::white ? keys_[white_to_move_key] : 0;
    std::size_t first_key = 0;
    for (Bitboard discs : state.discs) {
        for (; discs != 0; discs &= discs - 1)
            key ^= keys_[first_key + static_cast<std::size_t>(std::countr_zero(discs))];
        first_key += square_count;
    }
    return key;
}
}
