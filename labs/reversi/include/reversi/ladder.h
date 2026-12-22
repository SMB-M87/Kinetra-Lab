#pragma once

#include "reversi/match.h"
#include "reversi/opponents.h"

#include <array>
#include <cstddef>
#include <string>

namespace reversi {
struct Tally {
    int won{}, drawn{}, lost{};

    int games() const { return won + drawn + lost; }
    friend constexpr bool operator==(const Tally &, const Tally &) = default;
};

std::string tally_line(const Tally &tally);

class Ladder {
  public:
    static constexpr int most_games = 100'000'000;

    const Tally &tally(Opponent opponent) const { return tallies_.at(static_cast<std::size_t>(opponent)); }
    bool beaten(Opponent opponent) const { return tally(opponent).won > 0; }
    std::size_t beaten_count() const;

    void set(Opponent opponent, Tally tally);
    void record(Opponent opponent, Result result);

    friend bool operator==(const Ladder &, const Ladder &) = default;

  private:
    std::array<Tally, opponent_count> tallies_{};
};
}
