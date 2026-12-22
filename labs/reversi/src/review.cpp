#include "reversi/review.h"

#include "reversi/insight.h"
#include "reversi/replay.h"
#include "reversi/search.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace reversi {
namespace {
SearchPlan review_plan(const Position &position) {
    SearchPlan plan = search_plan(Opponent::solver, position).value();
    if (disc_count(position.empty()) > solver_endgame_empty) {
        plan.settings.node_budget = review_node_budget;
        plan.settings.table_bits = 14;
    }
    return plan;
}

kinetra::GameValue value_of(const Answer &answer, Move move) {
    const auto found = std::ranges::find(answer.values, move, &kinetra::RootValue<Move>::move);
    if (found == answer.values.end())
        throw std::logic_error("reversi::Review: the search has a value for every move");
    return found->value;
}

Judgement judged_by(const Answer &answer, Side mover, Move played) {
    const int best = discs_in(value_for(mover, answer.value));
    const int got = discs_in(value_for(mover, value_of(answer, played)));
    const int lost = std::max(0, best - got);
    return {.mover = mover,
            .played = played,
            .best = lost > 0 ? answer.move : played,
            .lost = lost,
            .exact = answer.proven,
            .nodes = answer.nodes};
}
}

int discs_in(kinetra::GameValue value) {
    if (ends_game(value))
        return static_cast<int>(value / final_disc_value);
    const kinetra::GameValue half = value < 0 ? -points_per_disc / 2 : points_per_disc / 2;
    return static_cast<int>((value + half) / points_per_disc);
}

struct Review::Search {
    Search(const SearchPlan &plan, const Position &position) : game(plan), search(plan.settings) {
        search.start(game, position);
    }
    Search(const Search &) = delete;
    Search &operator=(const Search &) = delete;

    EvaluatedGame game;
    kinetra::AlphaBetaSearch<EvaluatedGame> search;
};

Review::Review(const Match &match)
    : human_(match.settings().human), moves_(match.moves()), positions_(Replay(match).positions()),
      judgements_(moves_.size()), left_(moves_.size()) {
}
Review::~Review() = default;
Review::Review(Review &&) noexcept = default;
Review &Review::operator=(Review &&) noexcept = default;

void Review::rest() {
    search_.reset();
}

void Review::judge() {
    const Position &position = positions_[left_ - 1];
    judgements_[left_ - 1] =
        judged_by(answer_from(search_->search.result()), position.to_move, moves_[left_ - 1]);
    rest();
    --left_;
}

void Review::advance(std::uint64_t max_nodes) {
    while (left_ > 0 && !search_) {
        const Position &position = positions_[left_ - 1];
        if (disc_count(placements(position, position.to_move)) > 1) {
            search_ = std::make_unique<Search>(review_plan(position), position);
            return;
        }
        const Move only = moves_[left_ - 1];
        judgements_[left_ - 1] =
            Judgement{.mover = position.to_move, .played = only, .best = only, .exact = true, .forced = true};
        --left_;
    }
    if (search_ && search_->search.advance(max_nodes))
        judge();
}

std::optional<std::size_t> Review::costliest() const {
    std::optional<std::size_t> step;
    int most = 0;
    for (std::size_t index = 0; index < judgements_.size(); ++index) {
        const auto &judgement = judgements_[index];
        if (judgement && judgement->mover == human_ && judgement->lost > most) {
            most = judgement->lost;
            step = index + 1;
        }
    }
    return step;
}
}
