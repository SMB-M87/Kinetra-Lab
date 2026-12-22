#pragma once

#include "reversi/evaluation.h"
#include "reversi/game.h"
#include "reversi/opponents.h"

#include <kinetra/simulation/game_search.h>

#include <cstddef>
#include <cstdint>
#include <optional>

namespace reversi {
struct SearchPlan {
    Evaluate evaluation{};
    kinetra::AlphaBetaSettings settings{};
    int solve_from_empty{};
};

class EvaluatedGame : public Game {
  public:
    explicit EvaluatedGame(const SearchPlan &plan)
        : evaluation_(plan.evaluation), solve_from_empty_(plan.solve_from_empty) {}

    kinetra::GameValue evaluate(const State &state) const { return evaluation_(state).total(); }
    std::int64_t move_rank(const State &state, Move move) const;
    std::size_t depth_cost(const State &state, Move move) const;

  private:
    Evaluate evaluation_;
    int solve_from_empty_;
};

inline constexpr int solver_endgame_empty = 12;
inline constexpr int solver_endgame_glance = 4;

std::optional<SearchPlan> search_plan(Opponent opponent, const Position &position);
Answer answer_from(const kinetra::AlphaBetaResult<Move> &result);
}
