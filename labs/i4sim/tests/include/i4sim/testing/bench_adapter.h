#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/motion_run.h"
#include "i4sim/testing/transform.h"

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

namespace i4sim::test {
struct BenchVariant {
    std::string name;
    MotionSettings settings;
    VariantTransform transform;
};

NumericsSettings parse_numerics_settings(const std::string &json, const std::string &context);

GeometrySettings parse_geometry_settings(const std::string &json, const std::string &context);

struct BenchFloor {
    std::string name;
    std::filesystem::path path;
    Blueprint blueprint;
    std::vector<ScenarioDisruption> disruptions;
};

class BenchAdapter {
  public:
    using Result = MotionRun;

    static constexpr std::string_view columns =
        "mode,blueprint,seed,completed,contacts,contact_ticks,acceleration_change,stuck_movers,"
        "stuck_at_end,passing_plans,passing_cancelled,passing_contacts,contact_episodes,safety_stops,"
        "safety_stop_ticks,ticks,safety_cuts,negligible_cuts,products_per_hour,waiting_mover_s,"
        "active_goal_mover_s,overlap_violations,motion_violations,conservation_violations,"
        "first_violation_tick,border_stop_ticks,infeasible_stop_ticks,border_contact_ticks,"
        "infeasible_solves,unguarded_solves,turning_per_meter,peak_curvature,path_length_ratio,"
        "measured_legs,smoothing_fallbacks";

    BenchAdapter(const kinetra::Experiment &experiment, std::span<const std::string> variant_settings,
                 double seconds, const std::filesystem::path &base, double warmup_seconds = 0);

    const std::vector<BenchVariant> &variants() const { return variants_; }
    const std::vector<BenchFloor> &floors() const { return floors_; }
    double seconds() const { return seconds_; }
    double warmup_seconds() const { return warmup_seconds_; }

    std::uint64_t ticks(const BenchVariant &variant) const;
    std::uint64_t warmup_ticks(const BenchVariant &variant) const;

    MotionRun run(const kinetra::ExperimentRun &run, const std::optional<std::filesystem::path> &event_log,
                  kinetra::Log *log = nullptr) const;

    void write_values(std::ostream &out, const MotionRun &result) const;

    std::optional<std::string> violation(const MotionRun &result) const;

    std::filesystem::path event_file(const kinetra::ExperimentRun &run) const;

    void report(std::ostream &out, const std::optional<std::filesystem::path> &output,
                std::span<const kinetra::ExperimentRun> runs, std::span<const MotionRun> results) const;

  private:
    std::vector<BenchVariant> variants_;
    std::vector<BenchFloor> floors_;
    double seconds_{}, warmup_seconds_{};
};

class BenchMetrics {
  public:
    enum class Zero { not_measured, none, goal };
    struct Metric {
        std::string_view name, label;
        bool lower_is_better, log_ratio;
        Zero zero;
    };
    struct Tier {
        std::string_view metric;
        double margin;
    };

    static constexpr std::array metrics{
        Metric{"steering_contact_s",
               "SAFETY STOP cuts that are not negligible, and contacts, in mover- and pair-seconds", true,
               false, Zero::goal},
        Metric{"products_per_hour", "products per simulated hour", false, true, Zero::none},
        Metric{"waiting_s_per_goal_h", "mover-seconds waiting per mover-hour with a goal", true, false,
               Zero::none},
        Metric{"waiting_mover_s", "mover-seconds waiting, by displacement", true, false, Zero::none},
        Metric{"invariant_violations", "invariant violations", true, false, Zero::goal},
        Metric{"contacts", "contacts", true, false, Zero::goal},
        Metric{"safety_cuts", "SAFETY STOP cuts, in mover-ticks", true, false, Zero::goal},
        Metric{"negligible_cuts", "SAFETY STOP cuts of a negligible length, in mover-ticks", true, false,
               Zero::goal},
        Metric{"safety_stops", "SAFETY STOP stops", true, false, Zero::goal},
        Metric{"safety_stop_mover_s", "mover-seconds in SAFETY STOP", true, false, Zero::none},
        Metric{"contact_pair_s", "pair-seconds in contact", true, false, Zero::goal},
        Metric{"contact_episodes", "contact episodes", true, false, Zero::goal},
        Metric{"stuck_at_end", "movers stuck at the end", true, false, Zero::goal},
        Metric{"acceleration_change", "summed change in acceleration, mm per step squared", true, false,
               Zero::not_measured},
        Metric{"ticks_per_second", "ticks per wall-clock second", false, true, Zero::not_measured},
        Metric{"pair_stop_mover_s", "mover-seconds in SAFETY STOP that a neighbor cut", true, false,
               Zero::none},
        Metric{"border_stop_mover_s", "mover-seconds in SAFETY STOP that a border cut", true, false,
               Zero::none},
        Metric{"infeasible_stop_mover_s",
               "mover-seconds in SAFETY STOP after an infeasible solve of reciprocal avoidance", true, false,
               Zero::none},
        Metric{"pair_contact_s", "pair-seconds in contact between two movers", true, false, Zero::goal},
        Metric{"border_contact_s", "pair-seconds in contact between a mover and a border", true, false,
               Zero::goal},
        Metric{"infeasible_solve_mover_s", "mover-seconds with an infeasible solve of reciprocal avoidance",
               true, false, Zero::none},
        Metric{"unguarded_solve_mover_s", "mover-seconds with a pair outside the guarantee", true, false,
               Zero::none},
        Metric{"turning_per_meter", "heading change per meter travelled on routes, in radians", true, true,
               Zero::not_measured},
        Metric{"peak_curvature",
               "95th percentile of a tick's heading change per meter travelled on routes, in radians", true,
               true, Zero::not_measured},
        Metric{"path_length_ratio", "distance travelled per arrived leg over its straight line", true, false,
               Zero::not_measured},
        Metric{"smoothing_fallbacks", "smoothed spans that fell back to the route's segment", true, false,
               Zero::none},
    };
    static constexpr std::array objective{
        Tier{"steering_contact_s", 0},
        Tier{"products_per_hour", 0.01},
        Tier{"waiting_s_per_goal_h", 0.05},
    };

    BenchMetrics(std::span<const std::string> variants, std::span<const std::string> variant_settings);

    std::vector<double> values(std::span<const std::string> fields) const;

    bool has_data(std::string_view metric, std::span<const std::string> fields) const;

  private:
    std::vector<std::string> variants_;
    std::vector<double> steps_per_second_;
};

struct ModeSummary {
    std::string mode;
    std::string blueprint;
    std::size_t runs{};
    double completed_mean{};
    std::uint64_t completed_min{}, completed_max{};
    std::uint64_t contacts{}, contact_episodes{}, safety_stops{};
    std::size_t runs_with_contacts{};
    std::size_t stuck_at_end{};
    std::uint64_t safety_cuts{}, violations{};
    double products_per_hour_mean{}, waiting_displacement_seconds{};
    double safety_stop_seconds{}, contact_seconds{};
    std::uint64_t ticks{};
    double run_seconds{};
};

std::vector<ModeSummary> summarize_runs(const BenchAdapter &adapter,
                                        std::span<const kinetra::ExperimentRun> runs,
                                        std::span<const MotionRun> results, bool per_floor = false);

void write_summary_csv(std::ostream &out, std::span<const ModeSummary> summaries, bool per_floor = false);

void write_summary_table(std::ostream &out, std::span<const ModeSummary> summaries);
}
