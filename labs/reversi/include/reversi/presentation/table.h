#pragma once

#include "reversi/match.h"

#include <cstdint>

namespace reversi {
enum class Stage : std::uint8_t { choosing, thinking, passing, over };

inline constexpr double thinking_seconds = 0.5;
inline constexpr double passing_seconds = 1.8;

class Table {
  public:
    explicit Table(MatchSettings settings = {});

    const Match &match() const { return match_; }
    Stage stage() const { return stage_; }

    void advance(double elapsed);
    bool place(Square square);
    void new_game() { new_game(match_.settings().human); }
    void new_game(Side human);
    bool give_up();

  private:
    void play(Move move);
    void enter_stage();

    Match match_;
    Stage stage_{Stage::choosing};
    double waited_{};
};
}
