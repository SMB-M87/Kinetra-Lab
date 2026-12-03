#pragma once
// Dotio's adapter for kinetra_bench (tools/bench): an experiment's scenarios are difficulties,
// its variants enemy tunings, and a run is a seeded game played headless for the experiment's
// simulated seconds by a scripted player that walks the maze and shoots at visible enemies.
// kinetra_bench reads the experiment file, runs the matrix on Kinetra's runner and writes the
// tables; this adapter gives what only Dotio knows: the difficulties, the variants' settings,
// one run, its columns, its event log and the statistics per variant and difficulty.
//
// It took over the statistics of kinetra_dotio_behavior_benchmark: the same scripted player,
// the same observation and the same fingerprint per seed, so the benchmark's tables follow from
// runs.csv.
#include "dotio/difficulty.h"

#include <kinetra/experiment/runner.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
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
    /// Wall time of the simulation updates alone, without the scripted player, and of the
    /// slowest one, in seconds. Not compared: kinetra_bench reports the first as the run's time.
    double seconds{}, slowest_tick{};
};

/// A variant of an experiment: a named enemy tuning.
struct BenchVariant {
    /// Letters, digits, `-` and `_`.
    std::string name;
    /// How enemies wander: `"wander": "steering"` (the default) or `"path"` in the variant's
    /// object.
    WanderMode wander{WanderMode::steering};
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
        "attack_distance_ticks,fingerprint";

    /// Reads every scenario of `experiment` as a difficulty (`easy`, `medium` or `hard`) and the
    /// settings of every variant from `variant_settings`, the JSON object of each, parallel to
    /// `experiment.variants`. Each run plays `seconds` at Dotio's 60 updates per second (see
    /// ticks()). Throws std::runtime_error naming the problem: an unknown difficulty, a variant
    /// that is not a JSON object, an unknown property or value in it, or seconds that would give
    /// more than 100,000,000 ticks.
    BenchAdapter(const kinetra::Experiment &experiment, std::span<const std::string> variant_settings,
                 double seconds);

    const std::vector<BenchVariant> &variants() const { return variants_; }
    /// The difficulty of each scenario, in the experiment's order.
    const std::vector<Difficulty> &difficulties() const { return difficulties_; }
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
    std::vector<Difficulty> difficulties_;
    std::vector<std::string> scenarios_;
    std::uint64_t ticks_{};
};

/// Plays `ticks` updates of a game at `difficulty` with `seed`, enemies wandering by
/// `wander`, against the scripted player, and counts what happens. With `events`, writes a line
/// per counted event to it: `tick,slot,event,detail` (see the module README).
BehaviorRun play_behavior(std::uint32_t seed, Difficulty difficulty, std::uint64_t ticks, WanderMode wander,
                          std::ostream *events = nullptr);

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
