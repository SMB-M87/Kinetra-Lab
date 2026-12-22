#pragma once

#include "reversi/evaluation.h"
#include "reversi/game.h"
#include "reversi/opponents.h"

#include <kinetra/simulation/game_search.h>

#include <cstdint>
#include <optional>

namespace reversi {
class EvaluatedGame : public Game {
  public:
    explicit EvaluatedGame(Evaluate evaluation) : evaluation_(evaluation) {}

    kinetra::GameValue evaluate(const State &state) const { return evaluation_(state).total(); }
    std::int64_t move_rank(const State &state, Move move) const;

  private:
    Evaluate evaluation_;
};

struct SearchPlan {
    Evaluate evaluation{};
    kinetra::AlphaBetaSettings settings{};
};

inline constexpr int solver_endgame_empty = 12;

std::optional<SearchPlan> search_plan(Opponent opponent, const Position &position);
Answer answer_from(const kinetra::AlphaBetaResult<Move> &result);
}
