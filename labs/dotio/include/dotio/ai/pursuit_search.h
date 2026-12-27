#pragma once

#include "dotio/difficulty.h"
#include "dotio/navigation/cell.h"

#include <kinetra/simulation/game_search.h>
#include <kinetra/simulation/graph.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/monte_carlo_search.h>
#include <kinetra/simulation/pursuit_game.h>
#include <kinetra/simulation/state_text.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <vector>

namespace dotio {
class Enemy;
class Grid;
class Simulation;

inline constexpr kinetra::PursuitWeights pursuit_weights{.territory = 0, .exits = 0, .distance = 8};
inline constexpr kinetra::GameValue most_pursuit_weight = 1000;

bool valid_weights(const kinetra::PursuitWeights &weights);

struct StrengthLevel {
    std::size_t group_size;
    std::uint64_t budget;
    std::size_t monte_carlo_from;
    int noise;
    int reaction_decisions;
    kinetra::GameValue territory_weight = pursuit_weights.territory;
    kinetra::GameValue exits_weight = pursuit_weights.exits;
    kinetra::GameValue distance_weight = pursuit_weights.distance;

    kinetra::PursuitWeights weights() const {
        return {.territory = territory_weight, .exits = exits_weight, .distance = distance_weight};
    }
    void set_weights(const kinetra::PursuitWeights &weights) {
        territory_weight = weights.territory;
        exits_weight = weights.exits;
        distance_weight = weights.distance;
    }

    friend bool operator==(const StrengthLevel &, const StrengthLevel &) = default;
};

inline constexpr std::array<StrengthLevel, max_strength + 1> strength_levels{{
    {.group_size = 0, .budget = 0, .monte_carlo_from = 0, .noise = 0, .reaction_decisions = 0},
    {.group_size = 1, .budget = 200, .monte_carlo_from = 0, .noise = 2, .reaction_decisions = 2},
    {.group_size = 2, .budget = 1000, .monte_carlo_from = 0, .noise = 0, .reaction_decisions = 0},
    {.group_size = 3, .budget = 2000, .monte_carlo_from = 3, .noise = 0, .reaction_decisions = 0},
    {.group_size = 4, .budget = 3000, .monte_carlo_from = 3, .noise = 0, .reaction_decisions = 0},
}};

inline constexpr double monte_carlo_exploration = 0.1;
inline constexpr std::size_t playout_rounds = 0;

inline constexpr std::size_t pursuit_distance_cap = 64;

kinetra::PursuitRules pursuit_rules(std::vector<std::uint32_t> speeds, kinetra::PursuitCapture capture,
                                    const kinetra::PursuitWeights &weights = pursuit_weights);

inline constexpr int window_reach = 6;
inline constexpr std::size_t goal_rounds = 3;
std::size_t rounds_to_goal(std::size_t depth);

std::uint32_t speed_quarters(float pursuer_speed, float player_speed);

inline constexpr std::size_t ring_size = [] {
    int most = 0;
    for (const auto &level : strength_levels)
        most = std::max(most, level.reaction_decisions);
    return std::size_t(most) + 1;
}();

class SearchWindow {
  public:
    SearchWindow(const Grid &grid, math::GridEntry center);

    bool matches(const Grid &grid, math::GridEntry center) const;

    std::size_t vertex_count() const { return cells_.size(); }
    std::optional<std::size_t> vertex(math::GridEntry cell) const;
    math::GridEntry cell(std::size_t vertex) const { return cells_.at(vertex); }
    std::span<const kinetra::DirectedEdge> links() const { return links_; }
    std::span<const std::size_t> exits() const { return exits_; }
    bool sees(std::size_t a, std::size_t b) const;
    kinetra::PursuitCapture capture() const;

    SearchWindow(const Grid &grid, math::GridEntry center, std::uint64_t revision);
    math::GridEntry center() const { return center_; }
    std::uint64_t revision() const { return revision_; }

  private:
    const Grid *grid_;
    math::GridEntry center_;
    math::GridEntry corner_, last_;
    std::uint64_t revision_;
    int columns_;
    std::vector<int> vertex_;
    std::vector<math::GridEntry> cells_;
    std::vector<kinetra::DirectedEdge> links_;
    std::vector<std::size_t> exits_;
    mutable std::vector<std::uint8_t> sight_;
};

inline constexpr std::size_t cell_moves = 9;

enum class CaptureCheck : std::uint8_t { unknown, open, caught };

struct NoisyPursuitState {
    kinetra::PursuitState inner;
    kinetra::GameValue noise{};
    std::uint8_t moved{};
    CaptureCheck capture{};
};

class NoisyPursuitGame {
  public:
    using State = NoisyPursuitState;
    using Move = std::size_t;

    static constexpr int most_offset = 8;
    static constexpr std::size_t capture_horizon = 64;
    static constexpr double capture_reward = 0.1;
    static constexpr double evaluation_reward = 0.2;

    NoisyPursuitGame(const kinetra::PursuitGame &game, std::span<const std::array<int, cell_moves>> offsets,
                     kinetra::GameValue reward_scale = 1);

    bool maximizing(const State &state) const { return game_->maximizing(state.inner); }
    void moves(const State &state, std::vector<Move> &out) const { game_->moves(state.inner, out); }
    State apply(const State &state, Move move) const;
    std::optional<kinetra::GameValue> terminal_value(const State &state) const;
    kinetra::GameValue evaluate(const State &state) const {
        return game_->evaluate(state.inner) + state.noise;
    }
    std::uint64_t hash(const State &state) const;
    std::size_t depth_cost(const State &state, Move move) const {
        return game_->depth_cost(state.inner, move);
    }
    const kinetra::PursuitGame &inner() const { return *game_; }
    std::size_t playout_move(const State &, const std::vector<Move> &) const { return 0; }
    double reward(kinetra::GameValue value) const;

  private:
    static constexpr int most_noise = int(kinetra::pursuit_max_pursuers) * most_offset;

    bool caught_by_move(const State &before, const kinetra::PursuitState &after, std::size_t who) const;

    const kinetra::PursuitGame *game_;
    std::vector<std::array<int, cell_moves>> offsets_;
    kinetra::GameValue reward_scale_;
    kinetra::ZobristKeys keys_;
    bool quiet_ = true;
};

struct PursuitMove {
    std::size_t mover{}, round{}, vertex{};

    friend bool operator==(const PursuitMove &, const PursuitMove &) = default;
};

struct PursuitPlan {
    std::vector<std::size_t> goals;
    std::vector<std::vector<std::size_t>> paths;
    std::vector<PursuitMove> line;
    std::size_t depth{};
    kinetra::GameValue value{};
    std::uint64_t nodes{};
    bool monte_carlo{};
};

class PursuitSearch {
  public:
    PursuitPlan search(const kinetra::PursuitGame &game, const kinetra::PursuitState &root,
                       const StrengthLevel &level, std::mt19937 &noise);

  private:
    PursuitPlan alpha_beta(const NoisyPursuitGame &game, const kinetra::PursuitState &root,
                           std::uint64_t budget);
    PursuitPlan monte_carlo(const NoisyPursuitGame &game, const kinetra::PursuitState &root,
                            std::uint64_t budget, std::mt19937 &random);

    std::optional<kinetra::AlphaBetaSearch<NoisyPursuitGame>> search_;
    std::optional<kinetra::MonteCarloSearch<NoisyPursuitGame>> tree_;
};

struct PursuitGroup {
    std::vector<std::size_t> slots;
    math::GridEntry player_cell;
    std::vector<kinetra::Vec2> goals;
    std::size_t depth{};
    std::uint64_t nodes{};
    bool monte_carlo{};
};

struct PursuitStep {
    kinetra::Vec2 at;
    std::size_t round{};

    friend bool operator==(const PursuitStep &, const PursuitStep &) = default;
};

struct PursuitTrack {
    std::size_t slot{};
    std::uint64_t generation{};
    std::vector<PursuitStep> steps;

    friend bool operator==(const PursuitTrack &, const PursuitTrack &) = default;
};

struct ExpectedPursuit {
    std::vector<PursuitStep> player;
    std::vector<PursuitTrack> pursuers;
    std::size_t goal_round{};

    friend bool operator==(const ExpectedPursuit &, const ExpectedPursuit &) = default;
};

enum class PursuitParty { horde, hunter };

inline constexpr int hunter_strength = 2;

class PursuitPlanner {
  public:
    explicit PursuitPlanner(PursuitParty party = PursuitParty::horde) : party_(party) {}
    void plan(Simulation &world);
    void forget(Simulation &world);
    void shift(Simulation &world);
    const std::optional<PursuitGroup> &group() const { return group_; }
    std::optional<ExpectedPursuit> expected() const;
    void override_level(std::optional<StrengthLevel> level) { override_ = level; }
    void join(const Grid &grid);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, const Grid &grid, std::size_t enemy_slots);

  private:
    static constexpr std::size_t identity_size = 3;
    struct Key {
        std::size_t player{};
        std::vector<std::size_t> members;
        StrengthLevel level{};
        bool operator==(const Key &) const = default;
    };
    StrengthLevel level_in(const Simulation &world) const;
    bool searches_for(const Enemy &enemy) const;
    void clear_goals(Simulation &world);
    void drop_plan();
    std::size_t planned(std::size_t slot) const;
    PursuitGroup group_of(std::vector<std::size_t> slots, math::GridEntry player_cell) const;
    std::optional<math::GridEntry> seen_cell(const Simulation &world, int reaction) const;

    PursuitParty party_;
    std::vector<std::optional<math::GridEntry>> ring_;
    std::optional<SearchWindow> window_;
    std::optional<kinetra::PursuitGame> ranking_;
    PursuitSearch search_;
    std::optional<Key> key_;
    PursuitPlan plan_;
    std::vector<std::size_t> planned_slots_;
    std::optional<PursuitGroup> group_;
    std::optional<StrengthLevel> override_;
    bool goals_set_{};
};
}
