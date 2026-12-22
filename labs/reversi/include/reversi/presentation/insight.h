#pragma once

#include "reversi/insight.h"
#include "reversi/presentation/table.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace reversi {
enum class View : std::uint8_t { closed, its_move, your_moves };

inline constexpr Opponent hint_giver = Opponent::solver;

class Insight {
  public:
    View view() const { return view_; }
    void turn_view();
    bool ask_hint(const Table &table);
    void advance(double played, const Table &table);

    const Seen *shown() const;
    bool on_board(const Table &table) const;
    bool open() const { return view_ != View::closed || hint_asked_; }
    bool looking() const { return thought_ != nullptr; }
    bool looking_for_hint() const { return hint_asked_ && !hint_; }
    const std::optional<Seen> &hint() const { return hint_; }

  private:
    void follow(const Table &table);
    std::optional<Seen> &sought() { return hint_asked_ ? hint_ : yours_; }

    struct Moment {
        std::uint32_t seed{};
        std::size_t moves{};
        bool given_up{};
        int take_backs{};
        friend constexpr bool operator==(const Moment &, const Moment &) = default;
    };
    static Moment moment_of(const Table &table);

    View view_{View::closed};
    std::optional<Moment> moment_;
    std::optional<Seen> its_, yours_, hint_;
    bool hint_asked_{};
    Thought thought_;
};
}
