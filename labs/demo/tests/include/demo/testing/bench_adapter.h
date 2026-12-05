#pragma once
// Demo's adapter for kinetra_bench (tools/bench): an experiment's scenarios are Demo's
// showcases (Maze to Swarm) and Terrain with an agent count, its variants the agents' motion
// models (reciprocal avoidance or legacy steering, passing, wander mode, MotionTuning's avoidance
// values), and a run is a
// seeded Demo played headless for the experiment's simulated seconds, with an idle player and
// the camera of a new session. The seed moves each showcase agent's start by a small offset,
// so a showcase is measured as a family of runs near its authored scene. kinetra_bench reads the experiment
// file, runs the matrix on Kinetra's runner and writes the tables; this adapter gives what only Demo knows:
// the scenarios, the variants' settings, one run with the metrics of Demo's objective, its columns, its event
// log and the statistics per variant and scenario.
//
// Demo's objective
// (https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#demo), tier by tier:
// no deep overlap and no exhausted sweep budget; then less contact between moving bodies; then more legs
// completed per minute; then less waiting by displacement. BenchMetrics gives it to kinetra_bench's
// comparison; the formation error of Fleet and Swarm is reported there and decides nothing.
#include "demo/scenario.h"
#include "demo/simulation.h"
#include "demo/world/tuning.h"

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

namespace demo::testing {

/// Window and net displacement of the waiting measure (kinetra::ProgressWindows): an agent
/// that moves at most 0.01 world units in 0.1 simulated seconds waits. 0.1 units per second is
/// 2.5 % of an agent's top speed, as i4sim's 10 mm/s is of its 400 mm/s.
inline constexpr double waiting_window_seconds = 0.1;
inline constexpr float waiting_distance = 0.01f;
/// Largest distance by which a run moves an agent of a showcase from its authored start, in
/// world units, so that the seed gives every showcase a family of nearby runs: the showcases
/// but Chaos draw nothing from the seed themselves. Seed 0 keeps the authored starts.
inline constexpr float start_offset = 0.1f;
/// Demo's tick rate, at which it runs in real time (real_time_ups), and the range a variant's
/// `ticksPerSecond` may set for the convergence experiment (#244): 60 to 480.
inline constexpr unsigned default_ticks_per_second = 120;
inline constexpr unsigned min_ticks_per_second = 60, max_ticks_per_second = 480;
/// Largest overlap between two moving bodies that is not deep, in world units: contact
/// correction leaves about 0.001, more means the bodies ran into each other (the crowd
/// invariants' tolerance).
inline constexpr float deep_overlap = 0.01f;

/// What one run counts: sums over its ticks, from which the statistics form rates. Ticks are
/// the run's ticks, `ticks_per_second` of them per simulated second (Demo's 120 unless the
/// variant sets another); lengths are world units.
struct CrowdRun {
    /// Ticks run.
    std::uint64_t ticks{};
    /// The run's ticks per simulated second, its variant's.
    double ticks_per_second{default_ticks_per_second};
    /// Agents at the end of the run.
    std::uint64_t agents{};
    /// Agent-ticks of awake agents.
    std::uint64_t awake_ticks{};
    /// Pair-ticks in which two moving bodies (agents, the player, props) overlapped deeper than
    /// deep_overlap, and the deepest overlap of two moving bodies after any tick.
    std::uint64_t deep_overlaps{};
    float deepest_overlap{};
    /// Ticks after which the world's swept-event budget was exhausted.
    std::uint64_t sweep_exhausted{};
    /// Pair-ticks in which two moving bodies touched or overlapped (kinetra::collide()).
    std::uint64_t contact_ticks{};
    /// Contact episodes: the times a pair of moving bodies, by their handles, touched after a
    /// tick where it did not after the tick before. Most last one tick at a depth near the
    /// contact slop, so pair-seconds in contact shrink with the tick where episodes do not
    /// (the convergence check, #244).
    std::uint64_t contact_episodes{};
    /// The contact episodes split by the pair (#245, step 2): between two agents, of the player
    /// with any moving body, and the others, a prop with an agent or another prop. They add up
    /// to contact_episodes.
    std::uint64_t agent_contact_episodes{}, player_contact_episodes{}, prop_contact_episodes{};
    /// Commanded legs that ended by arrival, and those that ran out of time.
    std::uint64_t legs{}, legs_timed_out{};
    /// Distance from each agent of a follow script (Fleet, Swarm) to its slot, summed over the
    /// agent-ticks, and those agent-ticks; zero in the other scenarios.
    double formation_distance{};
    std::uint64_t formation_ticks{};
    /// Distance from each such agent to where its slot is now, without the half second its
    /// leg leads (Showcase::slot_position(), #247 step 12), summed over the same agent-ticks.
    double slot_distance{};
    /// Windows of kinetra::ProgressWindows that counted as waiting, over every agent.
    std::uint64_t waiting_windows{};
    /// Agent-ticks in which an agent's avoidance could not meet every constraint.
    std::uint64_t avoidance_limited{};
    /// How the agents' paths look (#247, step 4), by kinetra_lab::testing::PathMeasure over every
    /// agent-tick of an agent that followed a route (its trip had waypoints left before the
    /// tick; settled with the user on 2026-12-04) with the velocity above a tenth of the top
    /// speed before and after the tick:
    /// radians of heading change per world unit travelled; the 95th percentile of the heading
    /// change per unit of a tick; and the distance travelled on the commanded legs that ended by
    /// arrival over their straight lines from start to end, zero without such a leg, with those
    /// legs.
    double turning_per_unit{}, peak_curvature{}, path_length_ratio{};
    std::uint64_t measured_legs{};
    /// Spans of a smoothed route that failed the obstacle check and fell back to the route's own
    /// segment (#247, Simulation::smoothing_fallbacks()); zero with smoothing off.
    std::uint64_t smoothing_fallbacks{};
    /// Routes planned (Navigation::path()) and flow fields built over the run (#247, step 11,
    /// Simulation::route_plans() and field_builds()).
    std::uint64_t route_plans{}, field_builds{};
    /// Every moving body's position and velocity after every tick, and the number of agents,
    /// hashed (kinetra_lab::testing::Fingerprint): equal for equal runs on any machine.
    std::uint64_t fingerprint{};
    /// Wall time of the ticks alone, without the observation, in seconds. Not compared:
    /// kinetra_bench reports it as the run's time.
    double seconds{};

    /// Simulated seconds of `ticks` ticks of this run.
    double simulated(std::uint64_t ticks) const;
    /// Pair-seconds in contact.
    double contact_seconds() const { return simulated(contact_ticks); }
    /// Legs completed per simulated minute.
    double legs_per_minute() const;
    /// Mean distance from an agent of a follow script to its slot; zero without one.
    double formation_error() const;
    /// Mean distance of a formation's agent to its slot now (#247, step 12).
    double slot_error() const;
    /// Agent-seconds waiting by displacement.
    double waiting_seconds() const;
    /// Routes planned per simulated minute.
    double route_plans_per_minute() const;
};

/// A variant of an experiment: a named motion model of the agents.
struct BenchVariant {
    /// Letters, digits, `-` and `_`.
    std::string name;
    /// `"avoidance": "reciprocal"` (the default) or `"legacy"`.
    bool reciprocal{true};
    /// `"passing": true` turns predictive passing on; off by default.
    bool passing{};
    /// `"wander": "steering"` (the default) or `"route"`.
    WanderMode wander{WanderMode::steering};
    /// `"ticksPerSecond": N`, the simulation's tick rate, a whole number from
    /// min_ticks_per_second to max_ticks_per_second; Demo's 120 by default. Every tick takes
    /// 1/N simulated seconds, and the run plays the experiment's seconds at that rate.
    unsigned ticks_per_second{default_ticks_per_second};
    /// `"geometry": {...}`, the switches of geometry and avoidance with a guarantee (#245), each
    /// off unless the object turns it on: `exactPredicates` (step 3), `rotationalSweep` (step 4),
    /// `guaranteedAvoidance` (step 7).
    GeometrySettings geometry;
    /// `"paths": {...}`, the switches of paths and path smoothing (#247), each off unless the
    /// object sets it: `pathSmoothing`, a method by kinetra::PathSmoothing's name (`"none"`,
    /// `"shortcut"`, `"funnel"`, `"catmull_rom"`, `"funnel_catmull_rom"`, `"chaikin"`,
    /// `"fillet"`), and `pathFollowing`, `"visible"` or `"pursuit"` (step 5); `flowFields`,
    /// `flowFieldAgents` and `flowFieldRadius` (step 11); `slotAssignment` (step 12).
    PathSettings paths;
    /// `"motion": {...}`, MotionTuning's avoidance values that #248's tuning searches, each at
    /// its default unless the object sets it: `responseTime`, `lookahead`, `clearance`,
    /// `separationRadius`, `separationWeight`, `horizon` and `passingBias`, as demo::validate()
    /// accepts them. Its `geometry` is unused: the variant's `geometry` sets it.
    MotionTuning motion;
};

/// A scenario of an experiment: an authored showcase, or Terrain with its initial agents.
struct BenchScenario {
    /// As the experiment file writes it: a showcase's lowercase name (`maze`, `doorway`,
    /// `corridor`, `crossing`, `circle`, `bottleneck`, `chaos`, `fleet`, `swarm`), or
    /// `terrain-N` with N initial agents (0 to 300).
    std::string name;
    Scenario scenario{Scenario::terrain};
    /// Initial agents of Terrain; zero for a showcase, which places its own.
    int agents{};
};

/// Demo's side of one experiment, built from its file's matrix. Every member function is safe
/// to call from several threads at once: a run shares nothing with another.
class BenchAdapter {
  public:
    /// What one run gives; kinetra_bench reads its `ticks` and its wall time `seconds`.
    using Result = CrowdRun;

    /// The compared columns of runs.csv, the key first.
    static constexpr std::string_view columns =
        "variant,scenario,seed,ticks,agents,awake_agent_s,deep_overlaps,deepest_overlap,sweep_exhausted,"
        "contact_pair_s,contact_episodes,agent_contact_episodes,player_contact_episodes,"
        "prop_contact_episodes,legs,legs_timed_out,legs_per_min,formation_error,waiting_agent_s,"
        "avoidance_limited_agent_s,fingerprint,turning_per_unit,peak_curvature,path_length_ratio,measured_"
        "legs,"
        "smoothing_fallbacks,route_plans_per_min,field_builds,slot_error";

    /// Reads every scenario of `experiment` (see BenchScenario) and the settings of every
    /// variant from `variant_settings`, the JSON object of each, parallel to
    /// `experiment.variants`. Each run plays `seconds` at its variant's ticks per second (see
    /// ticks()). Throws std::runtime_error naming the problem: an unknown scenario, Gravity,
    /// whose falling shapes are no agents, a Terrain agent count outside 0 to 300, a variant
    /// that is not a JSON object, an unknown property or value in it, or seconds that would
    /// give a variant more than 100,000,000 ticks.
    BenchAdapter(const kinetra::Experiment &experiment, std::span<const std::string> variant_settings,
                 double seconds);

    const std::vector<BenchVariant> &variants() const { return variants_; }
    const std::vector<BenchScenario> &scenarios() const { return scenarios_; }

    /// Ticks a run of `variant` takes to play the experiment's seconds at its ticks per second,
    /// rounded up: 60 seconds are 7,200 ticks at 120 ticks per second.
    std::uint64_t ticks(const BenchVariant &variant) const;

    /// Plays `run` (indices into variants() and scenarios(), and its seed), and writes its event
    /// log to `event_log` when given. Throws std::runtime_error when a moving body's motion
    /// becomes nonfinite or the log cannot be written.
    CrowdRun run(const kinetra::ExperimentRun &run,
                 const std::optional<std::filesystem::path> &event_log) const;

    /// Writes the result columns of `result`, those of `columns` after the key, comma-separated;
    /// fractional values with 17 significant digits, so that the statistics follow from them
    /// exactly.
    void write_values(std::ostream &out, const CrowdRun &result) const;

    /// The event log file of `run` under an events directory: `variant/scenario-seed.csv`.
    std::filesystem::path event_file(const kinetra::ExperimentRun &run) const;

    /// Writes the statistics per variant as tables to `out`, one column per scenario, and with
    /// `output` the file `statistics.csv` (per variant and scenario) in that directory.
    void report(std::ostream &out, const std::optional<std::filesystem::path> &output,
                std::span<const kinetra::ExperimentRun> runs, std::span<const CrowdRun> results) const;

  private:
    std::vector<BenchVariant> variants_;
    std::vector<BenchScenario> scenarios_;
    double seconds_{};
};

/// Demo's metrics and objective for kinetra_bench's paired comparison, read from runs.csv, so
/// that two outputs compare without running anything. runs.csv holds every rate in seconds at
/// the run's own ticks per second, so a line alone gives its values; tier 1 counts pair-ticks
/// and ticks, whose goal of zero is the same at every tick rate. Thread-safe.
///
/// The objective, with its margins settled with the user on 2026-12-03 (#377): tier 1, deep
/// overlaps and exhausted sweep budgets, with no margin; tier 2, contact, 5 %; tier 3, legs per
/// minute, 1 %; tier 4, waiting by displacement, 5 %. The formation error, a measure of Fleet
/// and Swarm alone, is descriptive: reported, never part of the verdict.
class BenchMetrics {
  public:
    /// How a metric pools over scenarios, as kinetra_bench's bench::Pooling, whose enumerators
    /// these are: by log ratio for a rate positive in every run, by log ratio over the scenarios
    /// where a rate occurs, or by difference for a count that can be zero.
    enum class Pooling { difference, log_ratio, log_ratio_where_defined };
    /// A metric of runs.csv: its name with its unit, its label for a reader, whether a lower
    /// value is better, how it pools over scenarios, and whether it should be zero in every run.
    struct Metric {
        std::string_view name, label;
        bool lower_is_better;
        Pooling pooling;
        bool zero_goal;
    };
    /// A tier of the objective: a metric by name and its margin, a fraction of the baseline.
    struct Tier {
        std::string_view metric;
        double margin;
    };

    static constexpr std::array metrics{
        // A deep overlap is two moving bodies run into each other, an exhausted sweep budget a
        // tick whose motion the world could not finish sweeping: neither should happen, so
        // tier 1 adds them, in pair-ticks and ticks, as i4sim's tier 1 adds cuts and contacts.
        Metric{"deep_overlaps_and_exhausted_sweeps",
               "deep overlaps in pair-ticks and exhausted sweep budgets in ticks", true, Pooling::difference,
               true},
        Metric{"contact_pair_s", "pair-seconds in contact between moving bodies", true, Pooling::difference,
               false},
        // A rate, positive in every scenario that commands legs; in one that commands none, as
        // Terrain, it is zero. So it pools by log ratio over the scenarios that have legs, each
        // weighing the same, and those without leave it out (settled with the user on
        // 2026-12-03): by difference, Fleet's and Swarm's thousands of legs per minute would
        // hide a loss in Maze's tens.
        Metric{"legs_per_min", "legs completed per simulated minute", false, Pooling::log_ratio_where_defined,
               false},
        Metric{"waiting_agent_s", "agent-seconds waiting, by displacement", true, Pooling::difference, false},
        // Fleet and Swarm only, zero in the other scenarios (settled with the user on
        // 2026-12-03: descriptive, so that it needs no tier that some scenarios leave out).
        Metric{"formation_error", "mean distance of a formation's agent to its slot, in units", true,
               Pooling::difference, false},
        Metric{"deep_overlaps", "deep overlaps, in pair-ticks", true, Pooling::difference, true},
        Metric{"sweep_exhausted", "ticks with the sweep budget exhausted", true, Pooling::difference, true},
        Metric{"legs_timed_out", "legs that ran out of time", true, Pooling::difference, true},
        Metric{"deepest_overlap", "deepest overlap of two moving bodies, in units", true, Pooling::difference,
               false},
        Metric{"avoidance_limited_agent_s", "agent-seconds with avoidance at its limit", true,
               Pooling::difference, false},
        Metric{"ticks_per_second", "ticks per wall-clock second", false, Pooling::log_ratio, false},
        // Tier 2 and the convergence check's contact gate: an episode counts the same at every
        // tick rate, where pair-seconds in contact shrink with the tick (#244, step 10; tier 2
        // in episodes settled with the user on 2026-12-04).
        Metric{"contact_episodes", "contact episodes between moving bodies", true, Pooling::difference,
               false},
        // Descriptive: contact episodes by pair, the baseline of #245's guarantee, which covers
        // agent pairs.
        Metric{"agent_contact_episodes", "contact episodes between two agents", true, Pooling::difference,
               false},
        Metric{"player_contact_episodes", "contact episodes of the player", true, Pooling::difference, false},
        Metric{"prop_contact_episodes", "contact episodes of props with agents or props", true,
               Pooling::difference, false},
        // How the paths look (#247, step 4), descriptive until an experiment gates them, as
        // paths.json does. Turning and peak curvature are measured on routes alone, so they are
        // zero where no agent follows one, as in Terrain, whose agents wander by steering: they
        // pool by log ratio over the scenarios with routes, each weighing the same. The path
        // length ratio is zero in a scenario without arrivals, so it pools by difference.
        Metric{"turning_per_unit", "heading change per unit travelled on routes, in radians", true,
               Pooling::log_ratio_where_defined, false},
        Metric{"peak_curvature", "95th percentile of a tick's heading change per unit on routes, in radians",
               true, Pooling::log_ratio_where_defined, false},
        Metric{"path_length_ratio", "distance travelled per arrived leg over its straight line", true,
               Pooling::difference, false},
        Metric{"smoothing_fallbacks", "smoothed spans that fell back to the route's segment", true,
               Pooling::difference, false},
        // The planning work (#247, step 11): routes planned per minute, the gate of flow fields,
        // and the fields they build; counts, so the comparison stays deterministic, where the
        // wall time of planning is not.
        // Zero where no agent plans, as in Terrain, whose agents wander by steering: by log
        // ratio where defined, half a plan per run as its continuity.
        Metric{"route_plans_per_min", "routes planned per simulated minute", true,
               Pooling::log_ratio_where_defined, false},
        Metric{"field_builds", "flow fields built", true, Pooling::difference, false},
        // Fleet and Swarm only, zero in the other scenarios (#247, step 12): formation_error
        // measures to the point the leg leads by half a second, which an agent that tracks its
        // slot by velocity does not head for; this measures to the slot itself.
        Metric{"slot_error", "mean distance of a formation's agent to its slot now, in units", true,
               Pooling::difference, false},
    };
    /// Lexicographic, with the margins settled with the user on 2026-12-03 (#377); tier 2
    /// counts contact episodes since 2026-12-04 (#244), pair-seconds stay descriptive.
    static constexpr std::array objective{
        Tier{"deep_overlaps_and_exhausted_sweeps", 0},
        Tier{"contact_episodes", 0.05},
        Tier{"legs_per_min", 0.01},
        Tier{"waiting_agent_s", 0.05},
    };

    /// What a pair with `metric` zero on one side only adds to both sides before its log ratio,
    /// in the metric's units, for runs of `seconds` simulated seconds: for legs per minute half
    /// a leg per run (Haldane's correction, settled on 2026-12-03), so that a seed in which the
    /// candidate completes no leg shows as a loss; for turning and peak curvature on routes a
    /// thousandth of a radian per unit. Zero for every other metric.
    static constexpr double continuity(const Metric &metric, double seconds) {
        if (metric.name == "legs_per_min" || metric.name == "route_plans_per_min")
            return 0.5 * 60 / seconds;
        // A run in which no agent turned on a route takes a thousandth of a radian per unit,
        // far below any run's that has routes (Doorway's 0.05 the least of today's).
        if (metric.name == "turning_per_unit" || metric.name == "peak_curvature")
            return 0.001;
        return 0;
    }

    /// The value of every metric, in the order of `metrics`, of one line of runs.csv: `fields`
    /// holds its fields under BenchAdapter::columns and the timing columns `elapsed_ms`,
    /// `ticks_per_second` and `replay`. Throws std::runtime_error for another number of fields
    /// or a field that is not a number.
    std::vector<double> values(std::span<const std::string> fields) const;
};

/// Moves every agent of the showcase `scene` from where it stands, its authored start in a new
/// simulation, by at most start_offset world units in a direction drawn from `seed`, unless the
/// moved body would touch another body that it does not touch at its start, or overlap one
/// deeper: then it keeps its start. Seed 0, and Terrain, whose
/// world and crowd the seed makes already, move nothing. Deterministic for a scene and seed.
void offset_starts(Simulation &scene, std::uint32_t seed);

/// Plays `ticks` ticks of `scenario` with `seed` under `variant`, each of 1/N simulated seconds
/// at the variant's N ticks per second, with an idle player and the camera of a new 1280 by 800
/// session, one tick per frame as Application::advance() runs it, and counts what happens.
/// Before the first tick, every agent of a showcase moves from its authored start by at most
/// start_offset in a direction drawn from `seed` (offset_starts()); seed 0 and Terrain keep the
/// starts. With `events`, writes a line per counted event to it: `tick,agent,event,detail` (see
/// the module README).
CrowdRun play_crowd(const BenchScenario &scenario, const BenchVariant &variant, std::uint32_t seed,
                    std::uint64_t ticks, std::ostream *events = nullptr);

/// The value of one statistic of a run, by its column in statistics.csv.
struct CrowdStatistic {
    /// The table's label, with its unit.
    std::string_view label;
    /// Its column in statistics.csv and runs.csv.
    std::string_view column;
    double (*value)(const CrowdRun &);
};

/// The statistics of report(), in the order of Demo's objective, then the descriptive ones.
std::span<const CrowdStatistic> crowd_statistics();
} // namespace demo::testing
