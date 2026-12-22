#include "reversi/opponents.h"

#include <kinetra/simulation/random.h>

#include <bit>
#include <random>
#include <stdexcept>

namespace reversi {
namespace {
Move any_placement(Bitboard open, std::uint32_t seed) {
    std::mt19937 random(seed);
    for (int skipped = kinetra::uniform_index(random, disc_count(open)); skipped > 0; --skipped)
        open &= open - 1;
    return Move{static_cast<Square>(std::countr_zero(open))};
}
}

Answer answer(Opponent opponent, const Position &position, std::uint32_t seed) {
    const Bitboard open = placements(position, position.to_move);
    if (open == 0) {
        if (finished(position))
            throw std::invalid_argument("reversi::answer: the game is over");
        return {pass_move};
    }
    switch (opponent) {
    case Opponent::random:
        return {any_placement(open, seed)};
    }
    throw std::invalid_argument("reversi::answer: no opponent has that number");
}
}
