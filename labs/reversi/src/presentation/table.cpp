#include "reversi/presentation/table.h"

#include <cmath>

namespace reversi {
Table::Table(MatchSettings settings) : match_(settings) {
    enter_stage();
}

void Table::advance(double elapsed) {
    if (!std::isfinite(elapsed) || elapsed <= 0)
        return;
    waited_ += elapsed;
    if (stage_ == Stage::passing && waited_ >= passing_seconds)
        play(pass_move);
    else if (stage_ == Stage::thinking && waited_ >= thinking_seconds)
        play(match_.opponent_answer().move);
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
    enter_stage();
}

bool Table::give_up() {
    if (!match_.under_way())
        return false;
    match_.give_up();
    enter_stage();
    return true;
}

void Table::play(Move move) {
    match_.play(move);
    enter_stage();
}

void Table::enter_stage() {
    waited_ = 0;
    const Turn turn = match_.turn();
    if (turn == Turn::over)
        stage_ = Stage::over;
    else if (match_.must_pass())
        stage_ = Stage::passing;
    else
        stage_ = turn == Turn::human ? Stage::choosing : Stage::thinking;
}
}
