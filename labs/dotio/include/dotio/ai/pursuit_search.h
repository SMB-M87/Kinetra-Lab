#pragma once

#include "dotio/difficulty.h"
#include "dotio/navigation/cell.h"

#include <kinetra/simulation/game_search.h>
#include <kinetra/simulation/graph.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/pursuit_game.h>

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

/// How well the enemies think at one strength level (#248, D5 and D6).
struct StrengthLevel {
    /// Pursuers that search one game together, the nearest to the player; 0 at level 0, where
    /// every enemy pursues along its own shortest route, as the original game did.
    std::size_t group_size;
    /// Positions one search may visit (kinetra::AlphaBetaSettings::node_budget).
    std::uint64_t node_budget;
    /// The most a root move's value moves by, in evaluation units: the noise that makes a weaker
    /// group sometimes take the second-best move.
    int noise;
    /// How old the player's cell is that the search sees, in decision ticks (20 per second).
    int reaction_decisions;
};

/// The levels 0 to max_strength, by EnemyTuning::strength. Level 1 searches the nearest pursuer
/// alone with a small budget, a little noise and a tenth of a second's reaction; level 2, the
/// default to be, the two nearest together without noise or delay, since both made every measure
/// worse, with half the design's budget: the capture game gains with every node, while a game
/// on Hard keeps at least half of level 0's updates per second (tests/strength_speed.cpp). The
/// levels 3 and 4 are reserved for #248's step 9, which measures them; they do not run yet.
inline constexpr std::array<StrengthLevel, max_strength + 1> strength_levels{{
    {.group_size = 0, .node_budget = 0, .noise = 0, .reaction_decisions = 0},
    {.group_size = 1, .node_budget = 200, .noise = 2, .reaction_decisions = 2},
    {.group_size = 2, .node_budget = 1000, .noise = 0, .reaction_decisions = 0},
    {.group_size = 3, .node_budget = 5000, .noise = 0, .reaction_decisions = 0},
    {.group_size = 4, .node_budget = 20000, .noise = 0, .reaction_decisions = 0},
}};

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

  private:
    const Grid *grid_;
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
class NoisyPursuitGame {
  public:
    using State = NoisyPursuitState;
    using Move = std::size_t;

    /// The largest offset, by size: the noise of level 1.
    static constexpr int most_offset = 8;

    /// `offsets` holds one row per pursuer of `game`, each offset within ±most_offset. Throws
    /// std::invalid_argument for another number of rows or an offset out of that range.
    NoisyPursuitGame(const kinetra::PursuitGame &game, std::span<const std::array<int, cell_moves>> offsets);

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

  private:
    /// The most noise one line draws: four pursuers at the largest offset.
    static constexpr int most_noise = int(kinetra::pursuit_max_pursuers) * most_offset;

    const kinetra::PursuitGame *game_;
    std::vector<std::array<int, cell_moves>> offsets_;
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
    /// The rounds searched completely, the line's value with the noise, and the positions
    /// visited (kinetra::AlphaBetaResult).
    std::size_t depth{};
    kinetra::GameValue value{};
    std::uint64_t nodes{};
};

/// The group search of the strength levels, reusable for many searches: it keeps one
/// kinetra::AlphaBetaSearch, whose transposition table of 2^16 entries is allocated once per
/// node budget.
///
/// A search is minimax with alpha-beta and iterative deepening by whole rounds within the
/// level's node budget, never a clock (D2), on NoisyPursuitGame: before the group chooses, each
/// pursuer's first move gets the level's noise, per pursuer and per move the sum of two uniform
/// integers within half the level's amount (kinetra::uniform_index), drawn from `noise`. So a
/// joint move's value moves by the sum of its members' draws, and a weaker group sometimes takes
/// the second-best way without moving erratically (D6). The draws are a fixed number per search:
/// two per pursuer and move, none at a level without noise. Not thread-safe; one object per
/// thread.
class PursuitSearch {
  public:
    /// Searches `root` of `game` at `level`, drawing the noise from `noise`. A root that has
    /// ended gives a plan of depth 0 with the root's pursuers as the goals. Throws
    /// std::invalid_argument for a level without a group.
    PursuitPlan search(const kinetra::PursuitGame &game, const kinetra::PursuitState &root,
                       const StrengthLevel &level, std::mt19937 &noise);

  private:
    std::optional<kinetra::AlphaBetaSearch<NoisyPursuitGame>> search_;
};

/// The group of one decision tick and what it searched, as the inspector shows it.
struct PursuitGroup {
    /// The members' pool slots, nearest to the player first.
    std::vector<std::size_t> slots;
    /// The player's cell the search saw, a reaction time ago.
    math::GridEntry player_cell;
    /// The members' goals, legacy pixels of the resident window, in the order of `slots`.
    std::vector<kinetra::Vec2> goals;
    /// The search's depth in rounds and the positions it visited.
    std::size_t depth{};
    std::uint64_t nodes{};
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

  private:
    /// What a search depended on beside the window, whose change forgets it: equal keys give
    /// the same search.
    struct Key {
        /// The player's vertex the search saw.
        std::size_t player{};
        /// Per member, by slot: its slot, generation and speed.
        std::vector<std::size_t> members;
        int level{};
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
    bool goals_set_{};
};
} // namespace dotio
