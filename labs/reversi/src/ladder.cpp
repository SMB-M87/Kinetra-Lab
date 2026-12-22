#include "reversi/ladder.h"

#include <algorithm>
#include <stdexcept>

namespace reversi {
std::string tally_line(const Tally &tally) {
    return std::to_string(tally.won) + " won, " + std::to_string(tally.drawn) + " drawn, " +
           std::to_string(tally.lost) + " lost";
}

std::size_t Ladder::beaten_count() const {
    return static_cast<std::size_t>(
        std::ranges::count_if(tallies_, [](const Tally &tally) { return tally.won > 0; }));
}

void Ladder::set(Opponent opponent, Tally tally) {
    for (const int games : {tally.won, tally.drawn, tally.lost})
        if (games < 0 || games > most_games)
            throw std::invalid_argument("A Reversi tally counts from 0 to 100000000 games");
    tallies_.at(static_cast<std::size_t>(opponent)) = tally;
}

void Ladder::record(Opponent opponent, Result result) {
    Tally &tally = tallies_.at(static_cast<std::size_t>(opponent));
    int &games = result == Result::won ? tally.won : result == Result::drawn ? tally.drawn : tally.lost;
    games = std::min(games + 1, most_games);
}
}
