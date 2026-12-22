#include "reversi/presentation/table.h"
#include "reversi/presentation/pace.h"

#include <cmath>
#include <utility>

namespace reversi {
Thought think_at_once(const Match &match) {
    return [match]() -> std::optional<Answer> { return match.opponent_answer(); };
}

Table::Table(MatchSettings settings, Thinking thinking) : match_(settings), thinking_(std::move(thinking)) {
    enter_stage();
}

void Table::advance(double elapsed) {
    if (!std::isfinite(elapsed) || elapsed <= 0)
        return;
    waited_ += elapsed;
    if (stage_ == Stage::passing && waited_ >= passing_seconds)
        play(pass_move);
    else if (stage_ == Stage::thinking)
        think();
}

void Table::think() {
    if (!answer_)
        answer_ = thought_();
    if (answer_ && waited_ >= turn_seconds(turned_) + thinking_seconds)
        play(answer_->move);
}

bool Table::place(Square square) {
    if (stage_ != Stage::choosing || (match_.choices() & square_bit(square)) == 0)
        return false;
    play(Move{square});
    return true;
}

void Table::new_game() {
    auto settings = match_.settings();
    ++settings.seed;
    match_ = Match(settings);
    turned_ = {};
    enter_stage();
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
