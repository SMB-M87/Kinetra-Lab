#pragma once

#include "reversi/board.h"
#include "reversi/opponents.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace reversi {
struct MatchSettings {
    std::uint32_t seed{42};
    Opponent opponent{Opponent::random};
    Side human{Side::black};

    friend constexpr bool operator==(const MatchSettings &, const MatchSettings &) = default;
};

enum class Turn : std::uint8_t { human, opponent, over };
enum class Result : std::uint8_t { won, drawn, lost };

std::string_view side_key(Side side);
Side side_named(std::string_view key);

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

    bool can_take_back() const { return turn() != Turn::over && own_newest().has_value(); }
    void take_back();
    int take_backs() const { return take_backs_; }
    void set_take_backs(int count);

    bool under_way() const;
    bool given_up() const { return given_up_; }
    void give_up();
    std::optional<Result> result() const;

  private:
    std::optional<std::size_t> own_newest() const;

    MatchSettings settings_;
    Position position_;
    std::vector<Move> moves_;
    bool given_up_{};
    int take_backs_{};
};
}
