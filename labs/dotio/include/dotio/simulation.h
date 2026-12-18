#pragma once

#include "dotio/ai/passing.h"
#include "dotio/ai/pursuit_search.h"
#include "dotio/ai/tracker.h"
#include "dotio/difficulty.h"
#include "dotio/entities/arrow.h"
#include "dotio/entities/bolt.h"
#include "dotio/entities/crates.h"
#include "dotio/entities/enemy.h"
#include "dotio/entities/neighbors.h"
#include "dotio/entities/player.h"
#include "dotio/entities/projectiles.h"
#include "dotio/navigation/grid.h"
#include "dotio/round.h"

#include <kinetra/simulation/passing_coordinator.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <istream>
#include <optional>
#include <ostream>
#include <random>
#include <span>
#include <vector>

namespace dotio {
/// The seeded random streams of a simulation, one per purpose, so that drawing more from one
/// does not shift the others. Simulation::initialize() seeds each from the simulation's seed
/// and the stream's tag.
struct RandomStreams {
    /// Spawning: positions, pressure and admission.
    std::mt19937 population{0};
    /// Wander headings and their drift.
    std::mt19937 wander{0};
    /// Enemy fear and path-wander targets.
    std::mt19937 behavior{0};
    /// Spawn points of the player and the ghost, and the dormant pool's first positions.
    std::mt19937 placement{0};
    /// The noise of the pursuit group's search (#248, PursuitPlanner).
    std::mt19937 search{0};
    /// Seeds every stream from `seed` and the stream's own tag.
    void seed(std::uint32_t seed);
};

/// Own the streamed-world game population, projectiles and grid.
/// Addresses stay stable because enemies and their state objects reference this world.
class Simulation {
    float tick_rate_{1.0f / 20.0f};
    dotio::Player player_;
    dotio::Player ghost_;
    TrackerData<Enemy, 666> enemies_;
    dotio::Grid grid_;
    float spawn_credit_{};
    double survival_seconds_{};
    std::uint64_t resets_{};
    std::uint64_t smoothing_fallbacks_{};
    /// The balance in use: the preset of its difficulty until settings() changes it.
    Balance balance_;
    std::uint32_t seed_{};
    RandomStreams random_;
    int offset_row_{}, offset_column_{};
    std::array<int, 4> resident_cells_{-1, -1, -1, -1};
    Crates crates_;
    Projectiles projectiles_;
    EnemyPassing passing_;
    PursuitPlanner pursuit_;

    /// The simulated enemies, indexed for neighbor separation at the start of every
    /// update_enemies().
    Neighbors neighbors_;

    AfterDeath after_death_{AfterDeath::restart};
    /// The last round that ended, in either mode; waiting_ while it is over in AfterDeath::wait.
    std::optional<RoundEnd> last_round_;
    bool waiting_{};
    /// The running round: bolt kills, the fastest bolt shot, the ticks finished and the health
    /// samples (a ring of the last RoundEnd::trace_samples - 1, `trace_count_` in all), and what
    /// keeps it from counting.
    int round_kills_{};
    float highest_bolt_speed_{};
    std::uint64_t round_ticks_{};
    std::array<float, RoundEnd::trace_samples - 1> trace_{};
    std::size_t trace_count_{};
    bool invulnerable_used_{};
    bool balance_changed_{};

    /// Starts the running round's counters anew, for initialize() and reset().
    void start_round();

  public:
    /// Throws std::invalid_argument for a difficulty without a preset.
    explicit Simulation(Difficulty difficulty = Difficulty::medium) : balance_(difficulty) {}
    Simulation(const Simulation &) = delete;
    Simulation &operator=(const Simulation &) = delete;
    /// The neighbor index Enemy::update() pushes an enemy apart with. update_enemies()
    /// indexes the simulated enemies before it moves them and reports every move; a case that
    /// calls Enemy::update() itself indexes them first.
    Neighbors &neighbors() { return neighbors_; }

    /// Starts a new world for `seed` at `difficulty`: terrain, player, a dormant enemy pool,
    /// the preset of the difficulty as settings() and a default enemy_tuning(). The seed also
    /// seeds every random stream of the world, so the same seed and the same commands give the
    /// same run. Throws std::invalid_argument for a difficulty without a preset, before
    /// anything changes.
    void initialize(std::uint32_t seed, Difficulty difficulty = Difficulty::medium);
    /// Writes the whole world to `out` as state text (kinetra/simulation/state_text.h): a
    /// version line, its seed, balance and settings and every part's state, so that restore()
    /// gives a world that goes on tick for tick as this one would. Not written: what only the
    /// debug views read (the enemies' last steering and contacts, the passing events, the
    /// pursuit group shown), and the caches that follow from the rest (the neighbor index,
    /// the terrain districts, the pursuit ranking and search tables).
    void store(std::ostream &out) const;
    /// Replaces this world by the one store() wrote, in place, so that every enemy and player
    /// keeps pointing at it. Throws std::runtime_error for anything that is not such a state;
    /// the world is then left part way and must be initialized or restored again.
    void restore(std::istream &in);
    /// One number for the state that decides how the world goes on (kinetra::Fingerprinted):
    /// the player, every active enemy, arrow, bolt and crate, the grid's revision and the round.
    std::uint64_t fingerprint() const;
    /// The seed the world was initialized with.
    std::uint32_t seed() const { return seed_; }
    /// The balance this world runs with. It starts as the preset of the difficulty and
    /// follows every change made through settings().
    const DifficultySettings &difficulty_settings() const { return balance_.settings; }
    /// The balance of this world, for changing it while the world runs.
    ///
    /// The world reads the values where it uses them: movement, firing, pursuit and spawning
    /// follow at once, `enemy_hits` when an enemy next spawns. Values are not checked here;
    /// keep them within what validate(const DifficultySettings &) accepts. reset() keeps
    /// them, reset_tuning() and initialize() restore the preset.
    DifficultySettings &settings() { return balance_.settings; }
    /// The wander mode and state forces of this world's enemies, read on every update.
    /// Values are not checked here; keep them within what validate(const EnemyTuning &)
    /// accepts. reset() keeps them, reset_tuning() and initialize() restore the defaults.
    EnemyTuning &enemy_tuning() { return balance_.tuning; }
    const EnemyTuning &enemy_tuning() const { return balance_.tuning; }
    /// Restores settings() to the preset of the difficulty and enemy_tuning() to its defaults.
    void reset_tuning();
    /// Generator behind steering wander: the headings enemies start with and their drift.
    /// Seeded from the world's seed in initialize(), so the same seed and the same calls
    /// give the same wander. Only the wander code draws from it.
    std::mt19937 &wander_random() { return random_.wander; }
    /// Generator behind enemy fear (on spawn, reset and reload) and the targets and jitter of
    /// path-mode wander. Seeded from the world's seed in initialize().
    std::mt19937 &behavior_random() { return random_.behavior; }
    /// Generator behind the noise of the pursuit group's search (#248). Seeded from the world's
    /// seed in initialize(); only the search draws from it.
    std::mt19937 &search_random() { return random_.search; }

    /// Starts a new life after the player's death: respawns the player and retires every
    /// enemy and projectile. Difficulty, settings() and enemy_tuning() stay as they are.
    void reset();
    /// Number of reset() calls so far: the rounds that ended and were followed by a new one. A
    /// reset moves the player to a new spawn point, so drawing must not blend across one.
    std::uint64_t reset_count() const { return resets_; }

    /// What the world does at the player's death. A new world restarts at once
    /// (AfterDeath::restart); Dotio's interactive session sets AfterDeath::wait. Kept across
    /// initialize() and reset().
    AfterDeath after_death() const { return after_death_; }
    void set_after_death(AfterDeath after_death) { after_death_ = after_death; }
    /// Ends the round at the player's death by `cause`, the hit coming from direction `from`
    /// (see RoundEnd::from; it is normalized here): records last_round(), then in
    /// AfterDeath::restart calls reset() at once, and in AfterDeath::wait makes round_over() the
    /// round's end until continue_round(). Draws no random number before reset(). Does nothing
    /// while round_over(). The arrows and kamikazes call it when health reaches zero.
    void end_round(DeathCause cause, kinetra::Vec2 from);
    /// The round's end while it is over in AfterDeath::wait, or null while a round runs. While
    /// it is set, the player is inert (the dying ticks): it does not move, shoot, regenerate,
    /// take damage or bump into enemies, its bolts still in flight earn nothing, and
    /// survival_seconds() stands; enemies, arrows, bolts and crates run on.
    const RoundEnd *round_over() const { return waiting_ ? &*last_round_ : nullptr; }
    /// The last round that ended, in either mode, or nothing before the first death.
    const std::optional<RoundEnd> &last_round() const { return last_round_; }
    /// Starts the next round after round_over(): calls reset(), so reset_count() counts it. Does
    /// nothing while a round runs.
    void continue_round();
    /// The end of one game tick, which dotio::ClampPlayer calls: counts the tick, takes a health
    /// sample every sixth one (10 a second at 60 Hz) and notes whether `invulnerable` was on and
    /// the balance left its preset. Does nothing while round_over().
    void finish_tick(bool invulnerable);
    /// Spans of the enemies' routes that path smoothing sent back to the unsmoothed route since
    /// the simulation was made (#247, kinetra::SmoothedPath::fallbacks); zero with smoothing off.
    std::uint64_t smoothing_fallbacks() const { return smoothing_fallbacks_; }
    /// Adds `fallbacks`, zero or more, to smoothing_fallbacks(); Enemy::smoothed() calls it.
    void count_smoothing_fallbacks(int fallbacks) { smoothing_fallbacks_ += std::uint64_t(fallbacks); }
    /// Simulated seconds since the start or the last reset; pauses and the dying ticks of
    /// round_over() do not count.
    double survival_seconds() const { return survival_seconds_; }
    /// Half extents of the spawn rectangle around the player, in legacy pixels: 1.75 times
    /// `normal_half` at the start, growing to `active_half` after five simulated minutes.
    kinetra::Vec2 spawn_half(kinetra::Vec2 normal_half, kinetra::Vec2 active_half) const {
        const float progress = float(std::clamp(survival_seconds_ / 300.0, 0.0, 1.0));
        const auto initial = normal_half * 1.75f;
        return {std::min(active_half.x, initial.x + (active_half.x - initial.x) * progress),
                std::min(active_half.y, initial.y + (active_half.y - initial.y) * progress)};
    }
    /// Shifts the resident window by whole 16-cell steps when the player leaves cells 48 to
    /// 106 of it on an axis, regenerates the grid, and moves every object by the shift. Returns
    /// the shift in legacy pixels (zero when none), which the caller subtracts from its own
    /// positions. Routes are dropped.
    kinetra::Vec2 stream_around_player();
    /// The cell of the unbounded world at the window's cell (0, 0): adding it turns a window
    /// cell into one that streaming does not change.
    math::GridEntry window_corner() const { return {offset_row_, offset_column_}; }
    /// Legacy position of the window's corner in the unbounded world: adding it turns a
    /// window position into one that streaming does not change.
    kinetra::Vec2 world_offset() const {
        return {float(offset_column_) * Grid::cell_size, float(offset_row_) * Grid::cell_size};
    }
    /// Terrain of window cell (row, column), resident or not: 1 for a wall.
    int terrain_cell(int row, int column) const {
        return grid_.terrain_cell(seed_, row + offset_row_, column + offset_column_);
    }
    /// What a teleport to window cell (row, column) meets: the grid inside the resident
    /// area, the terrain outside it (any row and column).
    int teleport_cell(int row, int column) const {
        if (row >= resident_cells_[0] && column >= resident_cells_[1] && row <= resident_cells_[2] &&
            column <= resident_cells_[3] && row >= 0 && column >= 0 && row < Grid::rows &&
            column < Grid::columns)
            return grid_.cell(row, column);
        return terrain_cell(row, column);
    }
    /// Keeps the population around `center` (the player): updates the resident cells to the
    /// `retained_half` rectangle, retires enemies outside it, freezes those outside
    /// `active_half`, and spawns at most one enemy per call outside the view (`normal_half`)
    /// when the fuzzy spawn rate has earned a credit. Half extents in legacy pixels;
    /// `elapsed` is simulated seconds, zero while paused. Throws std::invalid_argument for a
    /// negative or nonfinite `elapsed`.
    void stream_enemies(kinetra::Vec2 center, kinetra::Vec2 normal_half, kinetra::Vec2 active_half,
                        kinetra::Vec2 retained_half, float elapsed = 0);
    /// Moves the crates over `delta` updates and resolves their contacts with the player,
    /// the enemies, each other and the walls.
    void update_objects(float delta);
    /// The crates: dynamic bodies without AI, one per loaded room.
    const auto &get_objects() const { return crates_.all(); }

    /// Seconds per decision tick: 1/20.
    float get_tick_rate() const;

    void set_player(dotio::Player player);

    dotio::Player &get_player();

    void set_ghost(dotio::Player ghost);

    /// The ghost: the free camera of Debug Mode, moved like a player but not simulated.
    dotio::Player &get_ghost();

    /// Fills the next pool slot (see Tracker::add_instance).
    void add_enemy(kinetra::Vec2 position, kinetra::Vec2 target, const float fear);

    void add_arrow(kinetra::Vec2 position, kinetra::Vec2 velocity);

    /// Fills the next bolt slot. Every bolt counts as shot by the player: the fastest one of the
    /// round is RoundNumbers::highest_bolt_speed.
    void add_bolt(const kinetra::Vec2 position, const kinetra::Vec2 velocity);

    /// The passing step of one update, which runs before update_enemies(): forgets the passing
    /// events of the last update and, while passing() is on, hands every pool slot and the
    /// player to the coordinator, sets every enemy's passing target and plans again the route
    /// of every enemy whose plan ended. It moves no enemy. While passing() is off it does
    /// nothing else, so the setting is the switch of this step.
    void pass_enemies();
    /// One update of every simulated enemy: target, movement, wall collision. The simulated
    /// enemies are indexed in neighbors() first, so each separates from every other it
    /// overlaps, in pool order. `invulnerable` is the invulnerable debug mode. A game update
    /// runs pass_enemies() first (dotio::GameTick).
    void update_enemies(const float delta, const bool invulnerable);

    /// The pursuit group's step of a decision tick, before the enemies decide (#248): at a
    /// strength above 0 it forms the group and gives its members their pursuit goals
    /// (PursuitPlanner); at 0 it does nothing. dotio::Decide runs it.
    void plan_pursuits() { pursuit_.plan(*this); }
    /// The pursuit group of the last decision tick, none at strength 0 or without one.
    const std::optional<PursuitGroup> &pursuit_group() const { return pursuit_.group(); }
    /// For experiments that compare a level's settings (#248, step 9): the strength level the
    /// pursuit group plays instead of strength_levels[enemy_tuning().strength], or none for that
    /// one again. Kept until changed, across initialize() and reset().
    void override_strength_level(std::optional<StrengthLevel> level) { pursuit_.override_level(level); }

    /// Whether enemies that follow a route (pursue, recover, path wander) pass each other
    /// head-on in agreed side lanes (kinetra::PassingCoordinator). Off in a new world;
    /// the player's death keeps it.
    bool passing() const { return passing_.on(); }
    /// Turns passing on or off from the next pass_enemies(). Turning it off ends every plan,
    /// and its participants plan their routes again.
    void set_passing(bool passing);
    /// The active passing plans. Mover indices are pool slots; the player is the index
    /// after the last slot.
    std::vector<kinetra::PassingPlanState> passing_plans() const { return passing_.plans(); }
    /// What happened to passing plans in the last pass_enemies(), or in a set_passing(false)
    /// since, in order, with the indices of passing_plans().
    std::span<const kinetra::PassingEvent> passing_events() const { return passing_.events(); }

    /// Moves the arrows and stops each at the first wall, crate or player hit; a player hit
    /// costs 10 health (none when `invulnerable` or round_over()), and ends the round at zero
    /// (end_round()).
    void update_arrows(const float delta, const bool invulnerable);

    /// Moves the bolts and stops each at the first wall, crate or enemy hit, sweeping the
    /// enemies' own movement since the last update; a lethal hit rewards the player and counts
    /// as a kill of the round, except while round_over().
    void update_bolts(const float delta);

    [[nodiscard]] Tracker<Enemy> &get_enemies();

    [[nodiscard]] Tracker<Arrow> &get_arrows();

    [[nodiscard]] Tracker<Bolt> &get_bolts();

    /// The occupancy raster of this world's resident window. initialize() generates it and
    /// streaming keeps it current; tests may write it to build an arena.
    dotio::Grid &grid() { return grid_; }
    const dotio::Grid &grid() const { return grid_; }
};
} // namespace dotio
