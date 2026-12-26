#pragma once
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

inline constexpr double waiting_window_seconds = 0.1;
inline constexpr float waiting_distance = 0.01f;
inline constexpr float start_offset = 0.1f;
inline constexpr unsigned default_ticks_per_second = 120;
inline constexpr unsigned min_ticks_per_second = 60, max_ticks_per_second = 480;
inline constexpr float deep_overlap = 0.01f;

struct CrowdRun {
    std::uint64_t ticks{};
    double ticks_per_second{default_ticks_per_second};
    std::uint64_t agents{};
    std::uint64_t awake_ticks{};
    std::uint64_t deep_overlaps{};
    float deepest_overlap{};
    std::uint64_t sweep_exhausted{};
    std::uint64_t contact_ticks{};
    std::uint64_t contact_episodes{};
    std::uint64_t agent_contact_episodes{}, player_contact_episodes{}, prop_contact_episodes{};
    float clearance_shortfall{};
    std::uint64_t legs{}, legs_timed_out{};
    double formation_distance{};
    std::uint64_t formation_ticks{};
    double slot_distance{};
    std::uint64_t waiting_windows{};
    std::uint64_t avoidance_limited{};
    double turning_per_unit{}, peak_curvature{}, path_length_ratio{};
    std::uint64_t measured_legs{};
    std::uint64_t smoothing_fallbacks{};
    std::uint64_t route_plans{}, route_searches{}, field_builds{};
    std::uint64_t fingerprint{};
    double seconds{};

    double simulated(std::uint64_t ticks) const;
    double contact_seconds() const { return simulated(contact_ticks); }
    double legs_per_minute() const;
    double formation_error() const;
    double slot_error() const;
    double waiting_seconds() const;
    double route_plans_per_minute() const;
    double route_searches_per_minute() const;
};

struct BenchVariant {
    std::string name;
    bool reciprocal{true};
    bool passing{};
    WanderMode wander{WanderMode::steering};
    unsigned ticks_per_second{default_ticks_per_second};
    GeometrySettings geometry;
    PathSettings paths;
    MotionTuning motion;
};

struct BenchScenario {
    std::string name;
    Scenario scenario{Scenario::terrain};
    int agents{};
};

class BenchAdapter {
  public:
    using Result = CrowdRun;

    static constexpr std::string_view columns =
        "variant,scenario,seed,ticks,agents,awake_agent_s,deep_overlaps,deepest_overlap,sweep_exhausted,"
        "contact_pair_s,contact_episodes,agent_contact_episodes,player_contact_episodes,"
        "prop_contact_episodes,legs,legs_timed_out,legs_per_min,formation_error,waiting_agent_s,"
        "avoidance_limited_agent_s,fingerprint,turning_per_unit,peak_curvature,path_length_ratio,measured_"
        "legs,"
        "smoothing_fallbacks,route_plans_per_min,field_builds,slot_error,clearance_shortfall,"
        "route_searches_per_min";

    BenchAdapter(const kinetra::Experiment &experiment, std::span<const std::string> variant_settings,
                 double seconds);

    const std::vector<BenchVariant> &variants() const { return variants_; }
    const std::vector<BenchScenario> &scenarios() const { return scenarios_; }

    std::uint64_t ticks(const BenchVariant &variant) const;

    CrowdRun run(const kinetra::ExperimentRun &run,
                 const std::optional<std::filesystem::path> &event_log) const;

    void write_values(std::ostream &out, const CrowdRun &result) const;

    std::filesystem::path event_file(const kinetra::ExperimentRun &run) const;

    void report(std::ostream &out, const std::optional<std::filesystem::path> &output,
                std::span<const kinetra::ExperimentRun> runs, std::span<const CrowdRun> results) const;

  private:
    std::vector<BenchVariant> variants_;
    std::vector<BenchScenario> scenarios_;
    double seconds_{};
};

class BenchMetrics {
  public:
    enum class Pooling { difference, log_ratio, log_ratio_where_defined };
    enum class Zero { not_measured, none, goal };
    struct Metric {
        std::string_view name, label;
        bool lower_is_better;
        Pooling pooling;
        Zero zero;
    };
    struct Tier {
        std::string_view metric;
        double margin;
    };

    static constexpr std::array metrics{
        Metric{"deep_overlaps_and_exhausted_sweeps",
               "deep overlaps in pair-ticks and exhausted sweep budgets in ticks", true, Pooling::difference,
               Zero::goal},
        Metric{"contact_pair_s", "pair-seconds in contact between moving bodies", true, Pooling::difference,
               Zero::none},
        Metric{"legs_per_min", "legs completed per simulated minute", false, Pooling::log_ratio_where_defined,
               Zero::none},
        Metric{"waiting_agent_s", "agent-seconds waiting, by displacement", true, Pooling::difference,
               Zero::none},
        Metric{"formation_error", "mean distance of a formation's agent to its slot, in units", true,
               Pooling::difference, Zero::not_measured},
        Metric{"deep_overlaps", "deep overlaps, in pair-ticks", true, Pooling::difference, Zero::goal},
        Metric{"sweep_exhausted", "ticks with the sweep budget exhausted", true, Pooling::difference,
               Zero::goal},
        Metric{"legs_timed_out", "legs that ran out of time", true, Pooling::difference, Zero::goal},
        Metric{"deepest_overlap", "deepest overlap of two moving bodies, in units", true, Pooling::difference,
               Zero::none},
        Metric{"avoidance_limited_agent_s", "agent-seconds with avoidance at its limit", true,
               Pooling::difference, Zero::none},
        Metric{"ticks_per_second", "ticks per wall-clock second", false, Pooling::log_ratio,
               Zero::not_measured},
        Metric{"contact_episodes", "contact episodes between moving bodies", true, Pooling::difference,
               Zero::none},
        Metric{"agent_contact_episodes", "contact episodes between two agents", true, Pooling::difference,
               Zero::none},
        Metric{"player_contact_episodes", "contact episodes of the player", true, Pooling::difference,
               Zero::none},
        Metric{"prop_contact_episodes", "contact episodes of props with agents or props", true,
               Pooling::difference, Zero::none},
        Metric{"turning_per_unit", "heading change per unit travelled on routes, in radians", true,
               Pooling::log_ratio_where_defined, Zero::not_measured},
        Metric{"peak_curvature", "95th percentile of a tick's heading change per unit on routes, in radians",
               true, Pooling::log_ratio_where_defined, Zero::not_measured},
        Metric{"path_length_ratio", "distance travelled per arrived leg over its straight line", true,
               Pooling::difference, Zero::not_measured},
        Metric{"smoothing_fallbacks", "smoothed spans that fell back to the route's segment", true,
               Pooling::difference, Zero::none},
        Metric{"route_plans_per_min", "routes planned per simulated minute", true,
               Pooling::log_ratio_where_defined, Zero::none},
        Metric{"field_builds", "flow fields given to a group of goals", true, Pooling::difference,
               Zero::none},
        Metric{"slot_error", "mean distance of a formation's agent to its slot now, in units", true,
               Pooling::difference, Zero::not_measured},
        Metric{"clearance_shortfall",
               "most that the gap between two agents falls short of the clearance, in units", true,
               Pooling::difference, Zero::none},
        Metric{"route_searches_per_min",
               "routes planned to a goal out of sight, which need a search, per simulated minute", true,
               Pooling::log_ratio_where_defined, Zero::none},
    };
    static constexpr std::array objective{
        Tier{"deep_overlaps_and_exhausted_sweeps", 0},
        Tier{"contact_episodes", 0.05},
        Tier{"legs_per_min", 0.01},
        Tier{"waiting_agent_s", 0.05},
    };

    static constexpr double continuity(const Metric &metric, double seconds) {
        if (metric.name == "legs_per_min" || metric.name == "route_plans_per_min" ||
            metric.name == "route_searches_per_min")
            return 0.5 * 60 / seconds;
        if (metric.name == "turning_per_unit" || metric.name == "peak_curvature")
            return 0.001;
        return 0;
    }

    std::vector<double> values(std::span<const std::string> fields) const;
};

void offset_starts(Simulation &scene, std::uint32_t seed);

CrowdRun play_crowd(const BenchScenario &scenario, const BenchVariant &variant, std::uint32_t seed,
                    std::uint64_t ticks, std::ostream *events = nullptr);

struct CrowdStatistic {
    std::string_view label;
    std::string_view column;
    double (*value)(const CrowdRun &);
};

std::span<const CrowdStatistic> crowd_statistics();
}
