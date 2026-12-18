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

/// The pursuit search of #248
/// (https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-game-theory-tuning): the pursuers
/// near the player form a group that searches one kinetra::PursuitGame on the cells around the player,
/// against a player assumed to evade as well as it can, and each member pursues the player along a route
/// through its cell a few rounds down the line of best play. How well they think is EnemyTuning::strength, a
/// level of strength_levels.
///
/// The starting values here are step 8's measurements, not the design's: the design's
/// evaluation (territory and exits first), its noise drawn anew per search and its reaction
/// time each made the pursuers worse than the original game's in the capture game and in play,
/// and its budget and window cost twenty times a tick. The pull request of step 8 holds the
/// figures; step 11 tunes the weights.
namespace dotio {
class Grid;
class Simulation;

/// How well the enemies think at one strength level (#248, D1, D5 and D6).
struct StrengthLevel {
    /// Pursuers that search one game together, the nearest to the player; 0 at level 0, where
    /// every enemy pursues along its own shortest route, as the original game did.
    std::size_t group_size;
    /// What one search may spend: positions visited by alpha-beta
    /// (kinetra::AlphaBetaSettings::node_budget), or iterations of Monte Carlo tree search
    /// (kinetra::MonteCarloSettings::iterations).
    std::uint64_t budget;
    /// The smallest group that searches by Monte Carlo tree search, where alpha-beta's tree is
    /// too wide (D1); a smaller group searches by alpha-beta. 0: every group by alpha-beta.
    std::size_t monte_carlo_from;
    /// The most a root move's value moves by, in evaluation units: the noise that makes a weaker
    /// group sometimes take the second-best move.
    int noise;
    /// How old the player's cell is that the search sees, in decision ticks (20 per second).
    int reaction_decisions;

    friend bool operator==(const StrengthLevel &, const StrengthLevel &) = default;
};

/// The levels 0 to max_strength, by EnemyTuning::strength. Level 1 searches the nearest pursuer
/// alone with a small budget, a little noise and a tenth of a second's reaction; level 2, the
/// default to be, the two nearest together without noise or delay, since both made every measure
/// worse, with half the design's budget: the capture game gains with every node, while a game
/// on Hard keeps at least half of level 0's updates per second (tests/strength_speed.cpp). The
/// levels 3 and 4 (#248's step 9) search the three and four nearest, a group of three or four by
/// Monte Carlo tree search, a smaller one by alpha-beta with the same budget.
inline constexpr std::array<StrengthLevel, max_strength + 1> strength_levels{{
    {.group_size = 0, .budget = 0, .monte_carlo_from = 0, .noise = 0, .reaction_decisions = 0},
    {.group_size = 1, .budget = 200, .monte_carlo_from = 0, .noise = 2, .reaction_decisions = 2},
    {.group_size = 2, .budget = 1000, .monte_carlo_from = 0, .noise = 0, .reaction_decisions = 0},
    {.group_size = 3, .budget = 2000, .monte_carlo_from = 3, .noise = 0, .reaction_decisions = 0},
    {.group_size = 4, .budget = 3000, .monte_carlo_from = 3, .noise = 0, .reaction_decisions = 0},
}};

/// UCT's exploration constant for the group's Monte Carlo tree search
/// (kinetra::MonteCarloSettings::exploration), against the rewards of NoisyPursuitGame::reward().
/// Measured in step 9 with three pursuers (capture-3): 0.05 to 0.25 capture alike, 0.5 and
/// above later.
inline constexpr double monte_carlo_exploration = 0.1;
/// Rounds a Monte Carlo playout plays greedily from a new position before it evaluates: none,
/// a new position is evaluated where it stands. The design's two greedy rounds (D1) captured
/// later in step 9's measurement, since a greedy playout sends every pursuer down the same
/// shortest route and blurs the moves apart.
inline constexpr std::size_t playout_rounds = 0;

/// The weights of the pursuers' evaluation (kinetra::PursuitWeights): the distances alone. The
/// design's territory and exits (4 and 16, the distance 1) left a pursuer beyond the horizon
/// without a way to tell its moves apart, and lengthened the capture gap; step 11 tunes them.
inline constexpr kinetra::PursuitWeights pursuit_weights{.territory = 0, .exits = 0, .distance = 8};
/// The largest distance in moves a pursuer adds to the evaluation; beyond the window's farthest
/// cells, so it never flattens a pursuer's way to the player.
inline constexpr std::size_t pursuit_distance_cap = 64;

/// The rules of the pursuers' game: `speeds` in quarters of the player's (speed_quarters()),
/// `capture` the sight test, and the evaluation of pursuit_weights and pursuit_distance_cap.
kinetra::PursuitRules pursuit_rules(std::vector<std::uint32_t> speeds, kinetra::PursuitCapture capture);

/// Cells from the player's cell to the edge of the search window: 13 × 13 cells. A position's
/// evaluation and its moves' order are breadth-first searches over the window, so its size sets
/// the cost of every node: the design's 25 × 25 cost four times a 13 × 13's per node, and
/// pursuers farther than six cells pursue as at level 0.
inline constexpr int window_reach = 6;
/// Rounds of the line of best play a member's goal lies ahead, at most (D4).
inline constexpr std::size_t goal_rounds = 3;

/// A pursuer's speed in quarters of the player's, as kinetra::PursuitRules takes it: the ratio of
/// the speeds where their pushes settle under friction, rounded to quarters and kept within
/// 1 and kinetra::pursuit_max_speed. Equal speeds when the player's is not above zero.
std::uint32_t speed_quarters(float pursuer_speed, float player_speed);

/// The most decision ticks a PursuitPlanner's ring of the player's cells keeps: the slowest
/// reaction, and the tick itself.
inline constexpr std::size_t ring_size = [] {
    int most = 0;
    for (const auto &level : strength_levels)
        most = std::max(most, level.reaction_decisions);
    return std::size_t(most) + 1;
}();

/// The free cells of the grid within window_reach of a cell, as the graph the search plays on:
/// linked as plan_route() links them (eight neighbors, a diagonal only where both cells beside
/// it are free), the cells on the window's border the exits to the rest of the maze. A pursuer
/// captures the player when its cell center sees the player's cell center by the grid's own
/// sight test (Grid::is_intersecting_any_cell), the event that ends a pursuit; each pair's
/// answer is computed the first time the search asks and kept while the window lives.
///
/// It borrows the grid, which must outlive it and stay unchanged: matches() tells when the
/// walls or the center moved and a new window is due. Not thread-safe, sight is cached.
class SearchWindow {
  public:
    /// The window around `center`, a cell of `grid`, clipped to the grid.
    SearchWindow(const Grid &grid, math::GridEntry center);

    /// Whether this window is the one `grid` gives around `center` now: the same grid, the
    /// same corner and size, and no wall written since (Grid::revision()).
    bool matches(const Grid &grid, math::GridEntry center) const;

    std::size_t vertex_count() const { return cells_.size(); }
    /// The vertex of grid cell `cell`, or none when it is a wall or outside the window.
    std::optional<std::size_t> vertex(math::GridEntry cell) const;
    /// The grid cell of `vertex`, which must be below vertex_count().
    math::GridEntry cell(std::size_t vertex) const { return cells_.at(vertex); }
    std::span<const kinetra::DirectedEdge> links() const { return links_; }
    /// The vertices on the window's border.
    std::span<const std::size_t> exits() const { return exits_; }
    /// Whether the center of `a`'s cell sees the center of `b`'s; both below vertex_count().
    bool sees(std::size_t a, std::size_t b) const;
    /// sees() as the capture test of a kinetra::PursuitGame; valid while this window lives
    /// at its address.
    kinetra::PursuitCapture capture() const;

    /// The window of `center` over `grid`, taken as built at the grid's revision `revision`:
    /// for a restored planner, whose window was built before the grid last changed.
    SearchWindow(const Grid &grid, math::GridEntry center, std::uint64_t revision);
    /// The center the window was built around.
    math::GridEntry center() const { return center_; }
    /// The grid's revision when the window was built.
    std::uint64_t revision() const { return revision_; }

  private:
    const Grid *grid_;
    math::GridEntry center_;
    math::GridEntry corner_, last_;
    std::uint64_t revision_;
    int columns_;
    /// The vertex of each cell of the window, row by row; -1 for a wall.
    std::vector<int> vertex_;
    std::vector<math::GridEntry> cells_;
    std::vector<kinetra::DirectedEdge> links_;
    std::vector<std::size_t> exits_;
    /// Per pair of vertices: 0 not asked yet, 1 in sight, 2 hidden.
    mutable std::vector<std::uint8_t> sight_;
};

/// The most moves of one piece in the pursuit game on cells: staying and eight neighbors.
inline constexpr std::size_t cell_moves = 9;

/// A position of NoisyPursuitGame: the game's position, the noise its line drew so far and
/// which pursuers made their first move.
struct NoisyPursuitState {
    kinetra::PursuitState inner;
    kinetra::GameValue noise{};
    /// Bit i: pursuer i made its first move, which drew its noise.
    std::uint8_t moved{};
};

/// A kinetra::PursuitGame whose value carries noise on each pursuer's first move from the root,
/// a kinetra::SearchGame and kinetra::DepthCostGame for kinetra::AlphaBetaSearch. Pursuer i's
/// first move to the k-th of its moves in the fixed order (staying, then its linked vertices
/// ascending) adds `offsets[i][k]` to every value below it, terminal or evaluated, so the
/// pursuers choose among the root's joint moves by their values plus the sum of their members'
/// offsets. The moves, their order, the rounds and the capture are the game's. Borrows the game,
/// which must outlive it.
///
/// It is also a kinetra::PlayoutGame and kinetra::RewardGame for kinetra::MonteCarloSearch: a
/// playout plays the first move in the game's order, a pursuer's step nearest the evader and the
/// evader's farthest from the nearest pursuer, the greedy playout of D1; and reward() ranks a
/// value between the capture and the evaluation's bounds.
class NoisyPursuitGame {
  public:
    using State = NoisyPursuitState;
    using Move = std::size_t;

    /// The largest offset, by size: the noise of level 1.
    static constexpr int most_offset = 8;
    /// The moves after which a capture's reward stops growing: a capture this late ranks as
    /// the best capture for the evader, still below every position that goes on.
    static constexpr std::size_t capture_horizon = 64;
    /// The reward of the latest capture; positions that go on rank above it.
    static constexpr double capture_reward = 0.1;
    /// The reward of an evaluation of zero; the highest, 1, is reached at `reward_scale`.
    static constexpr double evaluation_reward = 0.2;

    /// `offsets` holds one row per pursuer of `game`, each offset within ±most_offset;
    /// `reward_scale` is the evaluation that reward() maps to 1, such as twice the root's, at
    /// least 1. Throws std::invalid_argument for another number of rows, an offset out of that
    /// range or a scale below 1.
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
    /// The game it adds the noise to.
    const kinetra::PursuitGame &inner() const { return *game_; }
    /// The playout's move: the first in the game's order (kinetra::PursuitGame::moves()).
    std::size_t playout_move(const State &, const std::vector<Move> &) const { return 0; }
    /// A value's reward in [0, 1], non-decreasing, 1 best for the evader: a capture after p
    /// moves ranks p / capture_horizon of the way up to capture_reward, an evaluation v at
    /// evaluation_reward + (1 − evaluation_reward) × v / reward_scale, both clamped.
    double reward(kinetra::GameValue value) const;

  private:
    /// The most noise one line draws: four pursuers at the largest offset.
    static constexpr int most_noise = int(kinetra::pursuit_max_pursuers) * most_offset;

    const kinetra::PursuitGame *game_;
    std::vector<std::array<int, cell_moves>> offsets_;
    kinetra::GameValue reward_scale_;
    /// One key per noise from -most_noise to most_noise, then one per mask of moved pursuers.
    kinetra::ZobristKeys keys_;
};

/// What one group search found.
struct PursuitPlan {
    /// Each pursuer's vertex after min(depth, goal_rounds) rounds of the line of best play, or
    /// where the line ends sooner, in the order of the game's pursuers.
    std::vector<std::size_t> goals;
    /// Each pursuer's vertices along the line up to its goal, its root vertex first.
    std::vector<std::vector<std::size_t>> paths;
    /// The line of best play from the root: the vertices the movers go to.
    std::vector<std::size_t> line;
    /// The rounds searched completely by alpha-beta, or the whole rounds of the most visited
    /// line of Monte Carlo tree search; the line's value with the noise (alpha-beta only); and
    /// the positions visited (alpha-beta) or kept in the tree (Monte Carlo).
    std::size_t depth{};
    kinetra::GameValue value{};
    std::uint64_t nodes{};
    /// Whether Monte Carlo tree search found the line.
    bool monte_carlo{};
};

/// The group search of the strength levels, reusable for many searches: it keeps one
/// kinetra::AlphaBetaSearch, whose transposition table of 2^16 entries is allocated once per
/// budget, and one kinetra::MonteCarloSearch.
///
/// A group smaller than the level's StrengthLevel::monte_carlo_from searches by minimax with
/// alpha-beta and iterative deepening by whole rounds within the level's budget of nodes; a
/// larger one by Monte Carlo tree search (UCT) within its budget of iterations, each pursuer's
/// move a level of the tree, a playout of playout_rounds greedy rounds, the most visited line
/// its line (D1). Never a clock (D2), and on NoisyPursuitGame: before the group chooses, each
/// pursuer's first move gets the level's noise, per pursuer and per move the sum of two uniform
/// integers within half the level's amount (kinetra::uniform_index), drawn from `noise`. So a
/// joint move's value moves by the sum of its members' draws, and a weaker group sometimes takes
/// the second-best way without moving erratically (D6). The draws are a fixed number per search:
/// two per pursuer and move, none at a level without noise; the tree search draws nothing, its
/// playouts being greedy. Not thread-safe; one object per thread.
class PursuitSearch {
  public:
    /// Searches `root` of `game` at `level`, drawing the noise from `noise`. A root that has
    /// ended gives a plan of depth 0 with the root's pursuers as the goals. Throws
    /// std::invalid_argument for a level without a group.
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

/// The group of one decision tick and what it searched, as the inspector shows it.
struct PursuitGroup {
    /// The members' pool slots, nearest to the player first.
    std::vector<std::size_t> slots;
    /// The player's cell the search saw, a reaction time ago.
    math::GridEntry player_cell;
    /// The members' goals, legacy pixels of the resident window, in the order of `slots`.
    std::vector<kinetra::Vec2> goals;
    /// The search's depth in rounds, the positions it visited or kept, and whether it searched
    /// by Monte Carlo tree search (PursuitPlan).
    std::size_t depth{};
    std::uint64_t nodes{};
    bool monte_carlo{};
};

/// Forms the group of each decision tick and gives its members their pursuit goals (D4).
///
/// At level 0 it does nothing. Above, each decision tick before the enemies decide: the
/// player's cell goes into a ring, and the search sees the one the level's reaction time ago.
/// The group is the enemies in Pursue, and in Kamikaze without sight, on a cell of the window
/// around that cell, the nearest `group_size` by route distance to it in the window, ties by
/// pool slot. The group keeps its last search while the window, the player's cell it sees and
/// its members (slots, lifetimes and speeds) are the same and each member still stands on its
/// way along that search's line; otherwise it searches again. Each member's Enemy::pursuit_goal
/// becomes the center of its goal cell; every other enemy's is cleared, and pursues as today.
/// Everything counts in cells and integers, in pool order, and the noise draws from the
/// world's own stream for it (Simulation::search_random()), so a run depends only on its seed
/// and commands.
class PursuitPlanner {
  public:
    /// The step of one decision tick on `world`; see the class.
    void plan(Simulation &world);
    /// Forgets the ring, the window and the last search, and clears every enemy's goal: for a
    /// new world and after a respawn.
    void forget(Simulation &world);
    /// Forgets the window and the last search, and clears every enemy's goal, whose cells move
    /// when the window streams; the ring, in the unbounded world's cells, stays.
    void shift(Simulation &world);
    /// The group of the last decision tick, none when there was none.
    const std::optional<PursuitGroup> &group() const { return group_; }
    /// The level the planner plays instead of strength_levels[EnemyTuning::strength], or none
    /// for that one again (Simulation::override_strength_level()). Takes effect at the next
    /// decision tick; forget() keeps it.
    void override_level(std::optional<StrengthLevel> level) { override_ = level; }

    /// Writes what changes while it runs to `out` as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store(): the ring, the last search's
    /// key, plan and members, and the window's center and the grid revision it was built at.
    /// The ranking and the searches' tables follow from the window and are not written.
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote, rebuilding the window over `grid` as of the stored
    /// revision, so that the next plan() builds a new one exactly when the stored planner
    /// would have. Throws std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in, const Grid &grid);

  private:
    /// What a search depended on beside the window, whose change forgets it: equal keys give
    /// the same search.
    struct Key {
        /// The player's vertex the search saw.
        std::size_t player{};
        /// Per member, by slot: its slot, generation and speed.
        std::vector<std::size_t> members;
        StrengthLevel level{};
        bool operator==(const Key &) const = default;
    };
    void clear_goals(Simulation &world);
    /// The player's cell the search sees, from the ring.
    std::optional<math::GridEntry> seen_cell(const Simulation &world, int reaction) const;

    /// The player's cells of the last decision ticks in the unbounded world (the window's cell
    /// plus its offset), the newest last; none for a tick it stood outside the grid.
    std::vector<std::optional<math::GridEntry>> ring_;
    std::optional<SearchWindow> window_;
    /// One pursuer with the distance uncapped: its evaluation's distance is the route distance
    /// in the window (kinetra::PursuitEvaluation::distance).
    std::optional<kinetra::PursuitGame> ranking_;
    PursuitSearch search_;
    /// The last search, what it depended on, and its members' slots in its order.
    std::optional<Key> key_;
    PursuitPlan plan_;
    std::vector<std::size_t> planned_slots_;
    std::optional<PursuitGroup> group_;
    std::optional<StrengthLevel> override_;
    bool goals_set_{};
};
} // namespace dotio
