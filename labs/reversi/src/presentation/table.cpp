#include "reversi/presentation/table.h"
#include "reversi/presentation/pace.h"
#include "reversi/search.h"

#include <kinetra/simulation/game_search.h>

#include <cmath>
#include <memory>
#include <utility>

namespace reversi {
namespace {
class SlicedSearch {
  public:
    SlicedSearch(const SearchPlan &plan, const Position &position) : game_(plan), search_(plan.settings) {
        search_.start(game_, position);
    }
    SlicedSearch(const SlicedSearch &) = delete;
    SlicedSearch &operator=(const SlicedSearch &) = delete;

    std::optional<Answer> advance() {
        if (!search_.done() && !search_.advance(nodes_per_frame))
            return std::nullopt;
        return answer_from(search_.result());
    }

  private:
    EvaluatedGame game_;
    kinetra::AlphaBetaSearch<EvaluatedGame> search_;
};
}

Thought think_at_once(const Match &match) {
    return [match]() -> std::optional<Answer> { return match.opponent_answer(); };
}

Thought think_in_slices(const Match &match) {
    const Opponent opponent = match.settings().opponent;
    return search_plan(opponent, match.position()) ? look_in_slices(opponent, match.position())
                                                   : think_at_once(match);
}

Thought look_in_slices(Opponent opponent, const Position &position) {
    const std::optional<SearchPlan> plan = search_plan(opponent, position);
    if (!plan)
        return [opponent, position]() -> std::optional<Answer> { return answer(opponent, position, 0); };
    return [search = std::make_shared<SlicedSearch>(*plan, position)] { return search->advance(); };
}

Table::Table(MatchSettings settings, Thinking thinking) : match_(settings), thinking_(std::move(thinking)) {
    enter_stage();
}

void Table::advance(double elapsed) {
    if (!std::isfinite(elapsed) || elapsed <= 0)
        return;
    waited_ += elapsed;
    if (stage_ == Stage::passing && waited_ >= pass_seconds(turned_))
        play(pass_move);
    else if (stage_ == Stage::thinking)
        think();
}

void Table::think() {
    if (!answer_)
        answer_ = thought_();
    if (answer_ && waited_ >= turn_seconds(turned_) + thinking_seconds) {
        answers_.push_back({match_.position(), match_.moves().size(), *std::move(answer_)});
        play(answers_.back().answer.move);
    }
}

bool Table::place(Square square) {
    if (stage_ != Stage::choosing || (match_.choices() & square_bit(square)) == 0)
        return false;
    play(Move{square});
    return true;
}

void Table::new_game(Side human) {
    auto settings = match_.settings();
    ++settings.seed;
    settings.human = human;
    match_ = Match(settings);
    turned_ = {};
    answers_.clear();
    enter_stage();
}

bool Table::give_up() {
    if (!match_.under_way())
        return false;
    match_.give_up();
    enter_stage();
    return true;
}

bool Table::take_back() {
    if (!match_.can_take_back())
        return false;
    match_.take_back();
    std::erase_if(answers_,
                  [this](const Answered &answered) { return answered.moves >= match_.moves().size(); });
    turned_ = {};
    enter_stage();
    return true;
}

void Table::play(Move move) {
    const Position &before = match_.position();
    turned_ = {move, before.to_move, move.is_pass() ? 0 : flips(before, before.to_move, move.square)};
    match_.play(move);
    enter_stage();
}

void Table::enter_stage() {
    waited_ = 0;
    answer_.reset();
    thought_ = nullptr;
    const Turn turn = match_.turn();
    if (turn == Turn::over)
        stage_ = Stage::over;
    else if (match_.must_pass())
        stage_ = Stage::passing;
    else
        stage_ = turn == Turn::human ? Stage::choosing : Stage::thinking;
    if (stage_ == Stage::thinking)
        thought_ = thinking_(match_);
}
}
