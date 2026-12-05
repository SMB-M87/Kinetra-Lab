#pragma once
// Dotio's adapter for kinetra_bench (tools/bench): an experiment's scenarios are difficulties
// with a scripted player, or capture games, its variants enemy tunings. A game run is a seeded
// game played headless for the experiment's simulated seconds by a scripted player: today's,
// which walks the maze and shoots at visible enemies, or one that evades or kites (#248). A
// capture run is the abstract pursuit game on a bounded arena, measured against its exact
// value. kinetra_bench reads the experiment file, runs the matrix on Kinetra's runner and writes
// the tables; this adapter gives what only Dotio knows: the scenarios, the variants' settings,
// one run, its columns, its event log and the statistics per variant and scenario.
//
// It took over the statistics of kinetra_dotio_behavior_benchmark: the same scripted player,
// the same observation and the same fingerprint per seed, so the benchmark's tables follow from
// runs.csv.
#include "dotio/ai/pursuit_search.h"
#include "dotio/difficulty.h"

#include <kinetra/experiment/runner.h>
#include <kinetra/simulation/graph.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dotio::testing {
/// The number of AI states, in the order of AiState's values.
inline constexpr std::size_t ai_state_count = 5;

/// What one run of the scripted game counts: sums over its ticks, from which the statistics
/// form rates. Counters count simulation updates (ticks, 60 per simulated second) or events;
/// distances are in legacy pixels (100 per grid cell).
struct BehaviorRun {
    /// Simulation updates run.
    std::uint64_t ticks{};
    /// Enemy-ticks of active enemies that are not frozen, and of every active enemy (resident).
    std::uint64_t enemy_ticks{}, resident_ticks{};
    /// Enemy-ticks in each AI state, by AiState.
    std::array<std::uint64_t, ai_state_count> state_ticks{};
    /// Enemies that became active, kills by the player, enemies that left touching the player
    /// (and of those, in kamikaze), and enemies that left otherwise.
    std::uint64_t spawns{}, kills{}, contacts{}, kamikaze_contacts{}, retired{};
    /// Health the player lost, outside the ticks it respawned in.
    double damage{};
    /// Player respawns, and arrows fired.
    std::uint64_t deaths{}, arrows{};
    /// Wander to attack transitions, pursuits begun, pursuits that ended in attack or in wander,
    /// and the ticks the ended pursuits took.
    std::uint64_t sightings{}, pursuits{}, pursuit_found{}, pursuit_gave_up{}, pursuit_ticks{};
    /// Recoveries begun, and recoveries that ended in pursuit or in kamikaze; kamikazes begun.
    std::uint64_t recoveries{}, recover_to_pursue{}, recover_to_kamikaze{}, kamikazes{};
    /// Enemy-ticks in a state that follows a route, and of those without a route.
    std::uint64_t following_ticks{}, routeless_ticks{};
    /// Stuck episodes: an enemy outside attack within 25 legacy pixels of one point for two
    /// simulated seconds; and enemy-ticks reaching more than 2 legacy pixels into a wall cell.
    std::uint64_t stuck{}, overlap_ticks{};
    /// Distance from attacking enemies to the player, summed over their attack ticks, in legacy
    /// pixels, and those ticks.
    double attack_distance{};
    std::uint64_t attack_distance_ticks{};
    /// Positions of the player and every simulated enemy once per simulated second, hashed:
    /// equal for equal runs on any machine.
    std::uint64_t fingerprint{1469598103934665603ull};
    /// How the enemies' paths look (#247, step 4), by kinetra_lab::testing::PathMeasure over
    /// every enemy-tick of an enemy that is not frozen and followed a route (its trip went on
    /// after the update before; on routes alone, as Demo's), with its velocity above a tenth of its
    /// top speed before and after the update (the speed at which the strongest state's push
    /// settles): radians of heading change per grid cell travelled; the 95th percentile of an
    /// update's heading change per cell; and the distance travelled in the pursuits that found
    /// the player or gave up over the straight lines from where each began to where it ended,
    /// zero without such a pursuit, with those pursuits.
    double turning_per_cell{}, peak_curvature{}, path_length_ratio{};
    std::uint64_t measured_legs{};
    /// Spans of a smoothed route that failed the obstacle check and fell back to the route's own
    /// segment (#247, Simulation::smoothing_fallbacks()); zero with smoothing off.
    std::uint64_t smoothing_fallbacks{};
    /// A capture run (#248, play_capture()): the rounds the pursuers took beyond the exact value
    /// of the start (the gap), that value in rounds, and 1 when they did not capture within the
    /// cap, else 0. Zero in a game run. `capture_starts` is 1 in a capture run, else 0; it is
    /// the scenario's, so not a column.
    std::uint64_t capture_gap{}, capture_optimal{}, uncaptured{}, capture_starts{};
    /// Wall time of the simulation updates alone, without the scripted player, of the slowest
    /// one, and of the enemies' slowest decision (Application::slowest_decision()), in seconds;
    /// in a capture run the first is the run's. Not compared: kinetra_bench reports the first as
    /// the run's time, the statistics the others.
    double seconds{}, slowest_tick{}, slowest_decision{};
};

/// The scripted player of a game scenario (#248, D8). The walker is today's: it walks to random
/// free cells and shoots at the nearest enemy in sight. The evader each decision moves to the
/// linked cell where it keeps the most territory against the enemies it saw in the last two
/// seconds, and walks when it saw none. The kiter keeps the nearest enemy in sight at the edge
/// of its range and shoots, and walks when it sees none. The mixed player plays one of the
/// three, drawn per seed (mixed_strategy()).
enum class PlayerStrategy { walker, evader, kiter, mixed };

/// The strategy the mixed player plays with `seed`: walker, evader or kiter, from a stream of
/// its own, so the walker's walks are those of the walker alone.
PlayerStrategy mixed_strategy(std::uint32_t seed);

/// A scenario of an experiment: a game at a difficulty against a scripted player
/// (`hard`, `hard:mixed`, `hard:evader`, `hard:kiter`), or the capture game with one or two
/// pursuers (`capture-1`, `capture-2`).
struct BenchScenario {
    Difficulty difficulty{Difficulty::medium};
    PlayerStrategy player{PlayerStrategy::walker};
    /// The pursuers of a capture scenario, 1 or 2; 0 for a game.
    std::size_t capture_pursuers{};

    bool operator==(const BenchScenario &) const = default;
};

/// A variant of an experiment: a named enemy tuning.
struct BenchVariant {
    /// Letters, digits, `-` and `_`.
    std::string name;
    /// How enemies wander: `"wander": "steering"` (the default) or `"path"` in the variant's
    /// object.
    WanderMode wander{WanderMode::steering};
    /// `"paths": {...}`, the switches of paths and path smoothing (#247), each off unless the
    /// object sets it, as Demo's: `pathSmoothing`, a method by kinetra::PathSmoothing's name,
    /// and `pathFollowing`, `"visible"` (PassWithin) or `"pursuit"` (step 6).
    PathSettings paths;
    /// `"strength": 0`, how well the enemies think (#248, D5, EnemyTuning::strength): 0 is
    /// today's pursuit, 1 to 4 the group search.
    int strength{};
    /// `"forces": {...}`, the state forces a variant sets, for `kinetra_bench tune` (#248, step 7):
    /// `wander`, `attack`, `pursue`, `recover` and `kamikaze`, each a number in [0,
    /// max_state_force]; a force the object leaves out keeps EnemyTuning's default. Only the five
    /// forces of this tuning are read; its wander mode and paths are the members above.
    EnemyTuning forces;
    /// The strength level played instead of strength_levels[strength], when the variant sets
    /// one of its settings (#248, step 9, Simulation::override_strength_level()):
    /// `"search": "alpha-beta"` searches every group by alpha-beta, `"search": "monte-carlo"`
    /// every group by Monte Carlo tree search, and `"budget": N` (1 to 1,000,000) sets the nodes
    /// or iterations of each search. Both need a strength of 1 or more.
    std::optional<StrengthLevel> level;
};

/// Dotio's side of one experiment, built from its file's matrix. Every member function is safe
/// to call from several threads at once: a run shares nothing with another.
class BenchAdapter {
  public:
    /// What one run gives; kinetra_bench reads its `ticks` and its wall time `seconds`.
    using Result = BehaviorRun;

    /// The compared columns of runs.csv, the key first.
    static constexpr std::string_view columns =
        "variant,scenario,seed,ticks,enemy_ticks,resident_ticks,wander_ticks,attack_ticks,pursue_ticks,"
        "recover_ticks,kamikaze_ticks,spawns,kills,contacts,kamikaze_contacts,retired,damage,deaths,arrows,"
        "sightings,pursuits,pursuit_found,pursuit_gave_up,pursuit_ticks,recoveries,recover_to_pursue,"
        "recover_to_kamikaze,kamikazes,following_ticks,routeless_ticks,stuck,overlap_ticks,attack_distance,"
        "attack_distance_ticks,fingerprint,turning_per_cell,peak_curvature,path_length_ratio,measured_legs,"
        "smoothing_fallbacks,capture_gap,capture_optimal,uncaptured";

    /// Reads every scenario of `experiment` (BenchScenario: a difficulty, `easy`, `medium` or
    /// `hard`, with an optional player after a colon, `mixed`, `evader` or `kiter`; or
    /// `capture-1` or `capture-2`) and the settings of every variant from `variant_settings`,
    /// the JSON object of each, parallel to `experiment.variants`. Each game run plays `seconds`
    /// at Dotio's 60 updates per second (see ticks()); a capture run plays until it ends.
    /// Throws std::runtime_error naming the problem: an unknown scenario or player, a variant
    /// that is not a JSON object, an unknown property or value in it, or seconds that would give
    /// more than 100,000,000 ticks.
    BenchAdapter(const kinetra::Experiment &experiment, std::span<const std::string> variant_settings,
                 double seconds);

    const std::vector<BenchVariant> &variants() const { return variants_; }
    /// What each scenario plays, in the experiment's order.
    const std::vector<BenchScenario> &settings() const { return settings_; }
    /// The scenarios' names as the experiment file writes them.
    const std::vector<std::string> &scenarios() const { return scenarios_; }

    /// Ticks a run takes to play the experiment's seconds at 60 updates per second, rounded up:
    /// 180 seconds are 10,800 ticks.
    std::uint64_t ticks() const { return ticks_; }

    /// Plays `run` (indices into variants() and scenarios(), and its seed), and writes its event
    /// log to `event_log` when given. Throws std::runtime_error when an update does not run
    /// exactly one simulation tick or the log cannot be written.
    BehaviorRun run(const kinetra::ExperimentRun &run,
                    const std::optional<std::filesystem::path> &event_log) const;

    /// Writes the result columns of `result`, those of `columns` after the key, comma-separated;
    /// the two distances with 17 significant digits, so that the statistics follow from them
    /// exactly.
    void write_values(std::ostream &out, const BehaviorRun &result) const;

    /// The event log file of `run` under an events directory: `variant/difficulty-seed.csv`.
    std::filesystem::path event_file(const kinetra::ExperimentRun &run) const;

    /// Writes the statistics per variant as tables to `out`, one column per difficulty, and with
    /// `output` the file `statistics.csv` (per variant and difficulty) in that directory.
    void report(std::ostream &out, const std::optional<std::filesystem::path> &output,
                std::span<const kinetra::ExperimentRun> runs, std::span<const BehaviorRun> results) const;

  private:
    std::vector<BenchVariant> variants_;
    std::vector<BenchScenario> settings_;
    std::vector<std::string> scenarios_;
    std::uint64_t ticks_{};
};

/// Dotio's metrics for kinetra_bench's paired comparison under an experiment's gates, read
/// from runs.csv, so that two outputs compare without running anything. Thread-safe.
///
/// Dotio has no objective yet (its tiers by D10 hold Easy and Medium in a band, which no rule
/// of the comparison states), so every metric is descriptive and only an experiment's gates
/// decide, as paths.json's and the game experiments do (#247, #248): validity, pursuit success
/// and duration, how the enemies' paths look, and the capture gap.
class BenchMetrics {
  public:
    /// How a metric pools over scenarios, as kinetra_bench's bench::Pooling, whose enumerators
    /// these are.
    enum class Pooling { difference, log_ratio, log_ratio_where_defined };
    /// A metric of runs.csv: its name with its unit, its label for a reader, whether a lower
    /// value is better, how it pools over difficulties, and whether it should be zero in every
    /// run.
    struct Metric {
        std::string_view name, label;
        bool lower_is_better;
        Pooling pooling;
        bool zero_goal;
    };
    /// A tier of the objective: a metric by name and its margin; Dotio has none.
    struct Tier {
        std::string_view metric;
        double margin;
    };

    static constexpr std::array metrics{
        // D10's validity: enemy-ticks reaching into a wall, stuck episodes and route-following
        // enemy-ticks without a route; counts that can be zero, so by difference.
        Metric{"overlap_ticks", "enemy-ticks reaching into a wall", true, Pooling::difference, false},
        Metric{"stuck", "stuck episodes", true, Pooling::difference, false},
        Metric{"routeless_ticks", "route-following enemy-ticks without a route", true, Pooling::difference,
               false},
        // D10's pursuit success and duration, over the pursuits that ended in attack or wander;
        // zero in a run without one.
        Metric{"pursuit_success", "share of ended pursuits that found the player", false, Pooling::difference,
               false},
        Metric{"pursuit_s", "seconds per ended pursuit", true, Pooling::difference, false},
        // How the paths look (#247): rates positive wherever enemies move, so turning and peak
        // curvature pool by log ratio; the path length ratio is zero in a run without an ended
        // pursuit, so it pools by difference.
        Metric{"turning_per_cell", "heading change per grid cell travelled, in radians", true,
               Pooling::log_ratio, false},
        Metric{"peak_curvature", "95th percentile of an update's heading change per cell, in radians", true,
               Pooling::log_ratio, false},
        Metric{"path_length_ratio", "distance travelled per ended pursuit over its straight line", true,
               Pooling::difference, false},
        Metric{"smoothing_fallbacks", "smoothed spans that fell back to the route's segment", true,
               Pooling::difference, false},
        Metric{"ticks_per_second", "updates per wall-clock second", false, Pooling::log_ratio, false},
        // The capture game (#248): rounds beyond the exact value, and starts not captured within
        // the cap; zero in a game run.
        Metric{"capture_gap", "rounds to capture beyond the exact value", true, Pooling::difference, false},
        Metric{"uncaptured", "starts not captured within the cap", true, Pooling::difference, false},
    };
    static constexpr std::array<Tier, 0> objective{};

    /// The value of every metric, in the order of `metrics`, of one line of runs.csv: `fields`
    /// holds its fields under BenchAdapter::columns and the timing columns `elapsed_ms`,
    /// `ticks_per_second` and `replay`. Throws std::runtime_error for another number of fields
    /// or a field that is not a number.
    std::vector<double> values(std::span<const std::string> fields) const;
};

/// Plays `ticks` updates of a game at `difficulty` with `seed`, enemies wandering by
/// `wander`, their routes smoothed and followed as `paths` asks and thinking at `strength`
/// (EnemyTuning::strength, #248), against the scripted `player`, and counts what happens. With
/// `events`, writes a line per counted event to it: `tick,slot,event,detail` (see the module
/// README). The enemies push with the five state forces of `forces`, by default EnemyTuning's.
/// With `level`, the pursuit group plays it instead of the strength's level
/// (Simulation::override_strength_level()). Throws std::invalid_argument for a strength out of
/// range.
BehaviorRun play_behavior(std::uint32_t seed, Difficulty difficulty, std::uint64_t ticks, WanderMode wander,
                          const PathSettings &paths = {}, std::ostream *events = nullptr,
                          PlayerStrategy player = PlayerStrategy::walker, const EnemyTuning &forces = {},
                          int strength = 0, const std::optional<StrengthLevel> &level = std::nullopt);

/// A bounded arena of the capture game (#248): the largest connected part of the free cells of
/// a 16×16-cell cut from Dotio's terrain, as a graph whose vertices are those cells, linked as
/// plan_route links them (eight neighbors, a diagonal only past two free cells), with the
/// grid's own sight test between every two cell centers.
struct CaptureArena {
    /// Each vertex's cell, row and column in the cut.
    std::vector<std::pair<int, int>> cells;
    /// Every link once, from the lower vertex.
    std::vector<kinetra::DirectedEdge> links;
    /// `sight[a * cells.size() + b]`: 1 when the center of a's cell sees the center of b's.
    std::vector<std::uint8_t> sight;
};

/// The arena of `seed`: the seed's terrain, a district and a cut in it drawn from a stream of its
/// own, the first cut whose largest connected part has at least 64 cells.
CaptureArena capture_arena(std::uint32_t seed);

/// Plays the capture game on the arena of `seed` with `pursuers` (1 or 2) of the evader's speed,
/// captured when a pursuer's cell sees the evader's, at `strength`: at 0 each pursuer steps
/// along a shortest route to the evader, ties by vertex; above, the pursuers play the line of
/// best play of the level's search (dotio::PursuitSearch), together as one group when the
/// level's group holds them all, else each alone, with the noise from a stream of the seed's
/// own and no reaction time; `level`, when set, instead of the strength's. With one or two
/// pursuers, the levels 3 and 4 search by alpha-beta. retrograde_analysis() gives every
/// start's exact value; the start is drawn among those captured in four rounds or more under
/// best play, the evader plays the table's best move (ties by PursuitGame's order), and the
/// game ends at a capture or after the cap, four times the value plus 20 rounds. Counts the
/// gap, the value and whether it ended uncaptured; `ticks` are the moves played.
BehaviorRun play_capture(std::uint32_t seed, std::size_t pursuers, int strength = 0,
                         const std::optional<StrengthLevel> &level = std::nullopt);

/// The runs of one variant and difficulty together: sums over their seeds in run order, and
/// their fingerprints combined in that order, as the behavior benchmark combined them.
struct BehaviorTotals {
    std::size_t runs{};
    BehaviorRun sum;
};

/// The totals of every variant and difficulty, indexed [variant][scenario].
std::vector<std::vector<BehaviorTotals>> total_runs(const BenchAdapter &adapter,
                                                    std::span<const kinetra::ExperimentRun> runs,
                                                    std::span<const BehaviorRun> results);
} // namespace dotio::testing
