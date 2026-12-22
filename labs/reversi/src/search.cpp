#include "reversi/search.h"

#include <cstddef>
#include <stdexcept>

namespace reversi {
namespace {
constexpr std::size_t every_move = std::size_t{2} * square_count;
}

std::int64_t EvaluatedGame::move_rank(const State &state, Move move) const {
    if (move.is_pass())
        return 0;
    const Position next = play(state, move);
    return square_weight(move.square) - std::int64_t{10} * disc_count(placements(next, next.to_move));
}

std::optional<SearchPlan> search_plan(Opponent opponent, const Position &position) {
    switch (opponent) {
    case Opponent::random:
    case Opponent::greedy:
        return std::nullopt;
    case Opponent::minimax:
        return SearchPlan{count_discs,
                          {.max_depth = 2, .node_budget = 10'000, .prune = false, .root_values = true}};
    case Opponent::alpha_beta:
        return SearchPlan{weigh_squares,
                          {.max_depth = 4, .node_budget = 50'000, .table_bits = 14, .root_values = true}};
    case Opponent::strategist:
        return SearchPlan{weigh_strategy,
                          {.max_depth = 6, .node_budget = 500'000, .table_bits = 16, .root_values = true}};
    case Opponent::solver: {
        const bool endgame = disc_count(position.empty()) <= solver_endgame_empty;
        return SearchPlan{weigh_strategy,
                          {.max_depth = every_move,
                           .node_budget = endgame ? std::uint64_t{8'000'000} : std::uint64_t{400'000},
                           .table_bits = 18,
                           .root_values = true}};
    }
    }
    throw std::invalid_argument("reversi::search_plan: unknown opponent");
}

Answer answer_from(const kinetra::AlphaBetaResult<Move> &result) {
    if (result.principal_variation.empty())
        throw std::invalid_argument("reversi::answer_from: the game is over, no move to answer with");
    return {.move = result.principal_variation.front(),
            .value = result.value,
            .values = result.root_values,
            .principal_variation = result.principal_variation,
            .depth = result.depth,
            .nodes = result.nodes,
            .cut_branches = result.cut_branches,
            .table_hits = result.table_hits,
            .proven = result.solved};
}
}
