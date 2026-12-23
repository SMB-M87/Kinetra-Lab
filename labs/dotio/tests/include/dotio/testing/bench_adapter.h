#pragma once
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
inline constexpr std::size_t ai_state_count = 5;

struct BehaviorRun {
    std::uint64_t ticks{};
    std::uint64_t enemy_ticks{}, resident_ticks{};
    std::array<std::uint64_t, ai_state_count> state_ticks{};
    std::uint64_t spawns{}, kills{}, contacts{}, kamikaze_contacts{}, retired{};
    double damage{};
    std::uint64_t deaths{}, arrows{};
    std::uint64_t sightings{}, pursuits{}, pursuit_found{}, pursuit_gave_up{}, pursuit_ticks{};
    std::uint64_t recoveries{}, recover_to_pursue{}, recover_to_kamikaze{}, kamikazes{};
    std::uint64_t following_ticks{}, routeless_ticks{};
    std::uint64_t stuck{}, overlap_ticks{};
    double attack_distance{};
    std::uint64_t attack_distance_ticks{};
    std::uint64_t fingerprint{1469598103934665603ull};
    double turning_per_cell{}, peak_curvature{}, path_length_ratio{};
    std::uint64_t measured_legs{};
    std::uint64_t smoothing_fallbacks{};
    std::uint64_t capture_gap{}, capture_optimal{}, uncaptured{}, capture_starts{};
    double seconds{}, slowest_tick{}, slowest_decision{};
};

enum class PlayerStrategy { walker, evader, kiter, mixed };

PlayerStrategy mixed_strategy(std::uint32_t seed);

struct BenchScenario {
    Difficulty difficulty{Difficulty::medium};
    PlayerStrategy player{PlayerStrategy::walker};
    std::size_t capture_pursuers{};

    bool operator==(const BenchScenario &) const = default;
};

struct BenchVariant {
    std::string name;
    WanderMode wander{WanderMode::steering};
    PathSettings paths;
    int strength{};
    EnemyTuning forces;
    std::optional<StrengthLevel> level;
    std::array<DifficultySettings, difficulty_count> presets{difficulty_presets};
};

class BenchAdapter {
  public:
    using Result = BehaviorRun;

    static constexpr std::string_view columns =
        "variant,scenario,seed,ticks,enemy_ticks,resident_ticks,wander_ticks,attack_ticks,pursue_ticks,"
        "recover_ticks,kamikaze_ticks,spawns,kills,contacts,kamikaze_contacts,retired,damage,deaths,arrows,"
        "sightings,pursuits,pursuit_found,pursuit_gave_up,pursuit_ticks,recoveries,recover_to_pursue,"
        "recover_to_kamikaze,kamikazes,following_ticks,routeless_ticks,stuck,overlap_ticks,attack_distance,"
        "attack_distance_ticks,fingerprint,turning_per_cell,peak_curvature,path_length_ratio,measured_legs,"
        "smoothing_fallbacks,capture_gap,capture_optimal,uncaptured";

    BenchAdapter(const kinetra::Experiment &experiment, std::span<const std::string> variant_settings,
                 double seconds);

    const std::vector<BenchVariant> &variants() const { return variants_; }
    const std::vector<BenchScenario> &settings() const { return settings_; }
    const std::vector<std::string> &scenarios() const { return scenarios_; }

    std::uint64_t ticks() const { return ticks_; }

    BehaviorRun run(const kinetra::ExperimentRun &run,
                    const std::optional<std::filesystem::path> &event_log) const;

    void write_values(std::ostream &out, const BehaviorRun &result) const;

    std::filesystem::path event_file(const kinetra::ExperimentRun &run) const;

    void report(std::ostream &out, const std::optional<std::filesystem::path> &output,
                std::span<const kinetra::ExperimentRun> runs, std::span<const BehaviorRun> results) const;

  private:
    std::vector<BenchVariant> variants_;
    std::vector<BenchScenario> settings_;
    std::vector<std::string> scenarios_;
    std::uint64_t ticks_{};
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
        Metric{"overlap_ticks", "enemy-ticks reaching into a wall", true, Pooling::difference, Zero::none},
        Metric{"stuck", "stuck episodes", true, Pooling::difference, Zero::none},
        Metric{"routeless_ticks", "route-following enemy-ticks without a route", true, Pooling::difference,
               Zero::none},
        Metric{"pursuit_success", "share of ended pursuits that found the player", false, Pooling::difference,
               Zero::not_measured},
        Metric{"pursuit_s", "seconds per ended pursuit", true, Pooling::difference, Zero::not_measured},
        Metric{"turning_per_cell", "heading change per grid cell travelled, in radians", true,
               Pooling::log_ratio, Zero::not_measured},
        Metric{"peak_curvature", "95th percentile of an update's heading change per cell, in radians", true,
               Pooling::log_ratio, Zero::not_measured},
        Metric{"path_length_ratio", "distance travelled per ended pursuit over its straight line", true,
               Pooling::difference, Zero::not_measured},
        Metric{"smoothing_fallbacks", "smoothed spans that fell back to the route's segment", true,
               Pooling::difference, Zero::none},
        Metric{"ticks_per_second", "updates per wall-clock second", false, Pooling::log_ratio,
               Zero::not_measured},
        Metric{"capture_gap", "rounds to capture beyond the exact value", true, Pooling::difference,
               Zero::none},
        Metric{"uncaptured", "starts not captured within the cap", true, Pooling::difference, Zero::none},
    };
    static constexpr std::array<Tier, 0> objective{};

    std::vector<double> values(std::span<const std::string> fields) const;

    bool has_data(std::string_view metric, std::span<const std::string> fields) const;
};

BehaviorRun play_behavior(std::uint32_t seed, Difficulty difficulty, std::uint64_t ticks, WanderMode wander,
                          const PathSettings &paths = {}, std::ostream *events = nullptr,
                          PlayerStrategy player = PlayerStrategy::walker, const EnemyTuning &forces = {},
                          int strength = 0, const std::optional<StrengthLevel> &level = std::nullopt,
                          const std::optional<DifficultySettings> &preset = std::nullopt);

struct CaptureArena {
    std::vector<std::pair<int, int>> cells;
    std::vector<kinetra::DirectedEdge> links;
    std::vector<std::uint8_t> sight;
};

CaptureArena capture_arena(std::uint32_t seed);

BehaviorRun play_capture(std::uint32_t seed, std::size_t pursuers, int strength = 0,
                         const std::optional<StrengthLevel> &level = std::nullopt);

struct BehaviorTotals {
    std::size_t runs{};
    BehaviorRun sum;
};

std::vector<std::vector<BehaviorTotals>> total_runs(const BenchAdapter &adapter,
                                                    std::span<const kinetra::ExperimentRun> runs,
                                                    std::span<const BehaviorRun> results);
}
