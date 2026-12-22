#pragma once

#include "reversi/board.h"
#include "reversi/match.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace reversi {
std::string moves_text(std::span<const Move> moves);
std::vector<Move> moves_from(std::string_view text);

Match replayed(const MatchSettings &settings, std::span<const Move> moves, bool given_up, int take_backs = 0);

class Replay {
  public:
    explicit Replay(const Match &match);

    std::size_t step() const { return step_; }
    std::size_t last() const { return moves_.size(); }
    void go_to(std::size_t step);
    void forward() { go_to(step_ + 1); }
    void back() { go_to(step_ > 0 ? step_ - 1 : 0); }

    const Position &position() const { return positions_.at(step_); }
    const std::vector<Position> &positions() const { return positions_; }
    Move move() const { return step_ > 0 ? moves_.at(step_ - 1) : pass_move; }
    Side mover() const { return positions_.at(step_ > 0 ? step_ - 1 : 0).to_move; }

  private:
    std::vector<Move> moves_;
    std::vector<Position> positions_;
    std::size_t step_{};
};
}
