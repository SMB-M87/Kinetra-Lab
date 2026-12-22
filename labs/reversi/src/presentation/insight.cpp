#include "reversi/presentation/insight.h"

#include <cmath>
#include <utility>

namespace reversi {
void Insight::turn_view() {
    switch (view_) {
    case View::closed:
        view_ = View::its_move;
        break;
    case View::its_move:
        view_ = View::your_moves;
        break;
    case View::your_moves:
        view_ = View::closed;
        break;
    }
}

Insight::Moment Insight::moment_of(const Table &table) {
    return {table.match().settings().seed, table.match().moves().size(), table.match().given_up()};
}

bool Insight::ask_hint(const Table &table) {
    follow(table);
    if (table.stage() != Stage::choosing || hint_asked_)
        return false;
    hint_asked_ = true;
    thought_ = nullptr;
    return true;
}

void Insight::follow(const Table &table) {
    const Moment now = moment_of(table);
    if (moment_ == now)
        return;
    moment_ = now;
    yours_.reset();
    hint_.reset();
    hint_asked_ = false;
    thought_ = nullptr;
    const auto &answered = table.newest_answer();
    if (!answered)
        its_.reset();
    else if (answered->moves + 1 == now.moves)
        its_ = seen_by(table.match().settings().opponent, answered->position, answered->answer);
}

void Insight::advance(double played, const Table &table) {
    const bool changed = moment_ != moment_of(table);
    follow(table);
    if (changed || !std::isfinite(played) || played <= 0 || table.stage() != Stage::choosing)
        return;
    const Opponent by = hint_asked_ ? hint_giver : table.match().settings().opponent;
    if (sought() || !(hint_asked_ || view_ == View::your_moves) || by == Opponent::random)
        return;
    const Position &position = table.match().position();
    if (!thought_)
        thought_ = look_in_slices(by, position);
    if (std::optional<Answer> answer = thought_()) {
        sought() = seen_by(by, position, *std::move(answer));
        thought_ = nullptr;
    }
}

const Seen *Insight::shown() const {
    const std::optional<Seen> *seen = nullptr;
    if (view_ == View::its_move)
        seen = &its_;
    else if (hint_asked_)
        seen = &hint_;
    else if (view_ == View::your_moves)
        seen = &yours_;
    return seen && *seen ? &**seen : nullptr;
}

bool Insight::on_board(const Table &table) const {
    const auto &answered = table.newest_answer();
    return view_ == View::your_moves ||
           (view_ == View::its_move && answered && answered->moves + 1 == table.match().moves().size());
}
}
