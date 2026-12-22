#pragma once

#include "reversi/match.h"

#include <cstdint>
#include <functional>
#include <optional>

namespace reversi {
enum class Stage : std::uint8_t { choosing, thinking, passing, over };

inline constexpr double thinking_seconds = 0.5;
inline constexpr double passing_seconds = 1.8;
inline constexpr std::uint64_t nodes_per_frame = 8'000;

struct Turned {
    Move move{};
    Side side{Side::black};
    Bitboard flipped{};
};

using Thought = std::function<std::optional<Answer>()>;
using Thinking = std::function<Thought(const Match &)>;
Thought think_at_once(const Match &match);
Thought think_in_slices(const Match &match);

class Table {
  public:
    explicit Table(MatchSettings settings = {}, Thinking thinking = think_in_slices);

    const Match &match() const { return match_; }
    Stage stage() const { return stage_; }
    const Turned &newest_turn() const { return turned_; }

    void advance(double elapsed);
    bool place(Square square);
    void new_game() { new_game(match_.settings().human); }
    void new_game(Side human);
    bool give_up();

  private:
    void play(Move move);
    void enter_stage();
    void think();

    Match match_;
    Thinking thinking_;
    Thought thought_;
    std::optional<Answer> answer_;
    Turned turned_{};
    Stage stage_{Stage::choosing};
    double waited_{};
};
}
