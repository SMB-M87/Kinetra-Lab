#pragma once

#include "reversi/board.h"

#include <kinetra/simulation/game_search.h>

namespace reversi {
struct Evaluation {
    kinetra::GameValue mobility{};
    kinetra::GameValue corners{};
    kinetra::GameValue stability{};
    kinetra::GameValue parity{};
    kinetra::GameValue discs{};
    kinetra::GameValue squares{};

    constexpr kinetra::GameValue total() const {
        return mobility + corners + stability + parity + discs + squares;
    }
    friend constexpr bool operator==(const Evaluation &, const Evaluation &) = default;
};

using Evaluate = Evaluation (*)(const Position &);

Evaluation count_discs(const Position &position);
Evaluation weigh_squares(const Position &position);
Evaluation weigh_strategy(const Position &position);

int square_weight(Square square);
}
