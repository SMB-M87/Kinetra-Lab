#pragma once

#include "reversi/board.h"
#include "reversi/opponents.h"

#include <cstdint>
#include <vector>

namespace reversi {
struct MatchSettings {
    std::uint32_t seed{42};
    Opponent opponent{Opponent::random};
    Side human{Side::black};

    friend constexpr bool operator==(const MatchSettings &, const MatchSettings &) = default;
};

enum class Turn : std::uint8_t { human, opponent, over };

class Match {
  public:
    explicit Match(MatchSettings settings = {}) : settings_(settings) {}

    const MatchSettings &settings() const { return settings_; }
    const Position &position() const { return position_; }
    const std::vector<Move> &moves() const { return moves_; }

    Turn turn() const;
    bool must_pass() const;
    Bitboard choices() const { return placements(position_, position_.to_move); }
    Square newest() const;

    Answer opponent_answer() const;
    void play(Move move);

  private:
    MatchSettings settings_;
    Position position_;
    std::vector<Move> moves_;
};
}
