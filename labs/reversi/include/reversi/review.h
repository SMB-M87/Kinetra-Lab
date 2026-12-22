#pragma once

#include "reversi/board.h"
#include "reversi/match.h"

#include <kinetra/simulation/game_search.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace reversi {
inline constexpr std::uint64_t review_node_budget = 20'000;
inline constexpr kinetra::GameValue points_per_disc = 100;

int discs_between(kinetra::GameValue best, kinetra::GameValue played);

struct Judgement {
    Side mover{Side::black};
    Move played{};
    Move best{};
    int lost{};
    bool exact{};
    bool forced{};
    std::uint64_t nodes{};

    friend constexpr bool operator==(const Judgement &, const Judgement &) = default;
};

class Review {
  public:
    explicit Review(const Match &match);
    ~Review();
    Review(Review &&) noexcept;
    Review &operator=(Review &&) noexcept;

    void advance(std::uint64_t max_nodes);
    void rest();
    bool done() const { return left_ == 0; }
    std::size_t moves() const { return moves_.size(); }
    std::size_t judged() const { return moves_.size() - left_; }
    const std::optional<Judgement> &of_move(std::size_t step) const { return judgements_.at(step - 1); }
    std::optional<std::size_t> costliest() const;

  private:
    struct Search;

    void judge();

    Side human_{Side::black};
    std::vector<Move> moves_;
    std::vector<Position> positions_;
    std::vector<std::optional<Judgement>> judgements_;
    std::size_t left_{};
    std::unique_ptr<Search> search_;
};
}
