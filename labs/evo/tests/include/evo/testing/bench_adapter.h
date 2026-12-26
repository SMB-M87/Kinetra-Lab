#pragma once
#include "evo/configuration.h"
#include "evo/rules.h"
#include "evo/world.h"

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
#include <utility>
#include <vector>

namespace evo::testing {

struct PopulationRun {
    std::uint64_t ticks{};
    std::uint64_t grazers{}, hunters{};
    std::uint64_t fewest_grazers{}, most_grazers{};
    std::uint64_t grazer_ticks{}, hunter_ticks{}, empty_ticks{};
    std::uint64_t births{}, starved{}, aged{}, caught{}, rescued{}, eaten{};
    std::uint64_t generations{}, max_generation{};
    std::uint64_t crafts{}, camps{}, food{};
    std::uint64_t fingerprint{};
    double seconds{};

    double mean_grazers() const;
    double mean_generation() const;
};

struct BenchVariant {
    std::string name;
    std::vector<std::pair<LiveRule, float>> rules;
    std::vector<std::pair<float WorldSettings::*, float>> numbers;
    std::optional<Ecology> ecology;
    std::optional<Movement> movement;
    std::optional<BrainKind> brain;
    std::optional<NightSettings> night;
};

struct BenchScenario {
    std::string name;
    Configuration configuration{Configuration::one_line};
};

std::string scenario_name(Configuration configuration);

WorldSettings scenario_settings(Configuration configuration);

World found(const BenchScenario &scenario, const BenchVariant &variant, std::uint32_t seed);

class BenchAdapter {
  public:
    using Result = PopulationRun;

    static constexpr std::string_view columns =
        "variant,scenario,seed,ticks,grazers,hunters,fewest_grazers,most_grazers,mean_grazers,grazer_ticks,"
        "hunter_ticks,empty_ticks,births,starved,aged,caught,rescued,eaten,mean_generation,max_generation,"
        "crafts,camps,food,fingerprint";

    BenchAdapter(const kinetra::Experiment &experiment, std::span<const std::string> variant_settings,
                 double seconds);

    const std::vector<BenchVariant> &variants() const { return variants_; }
    const std::vector<BenchScenario> &scenarios() const { return scenarios_; }

    std::uint64_t ticks() const { return ticks_; }

    PopulationRun run(const kinetra::ExperimentRun &run,
                      const std::optional<std::filesystem::path> &event_log) const;

    void write_values(std::ostream &out, const PopulationRun &result) const;

    std::filesystem::path event_file(const kinetra::ExperimentRun &run) const;

    void report(std::ostream &out, const std::optional<std::filesystem::path> &output,
                std::span<const kinetra::ExperimentRun> runs, std::span<const PopulationRun> results) const;

  private:
    std::vector<BenchVariant> variants_;
    std::vector<BenchScenario> scenarios_;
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
        Metric{"mean_grazers", "grazers living, the mean over the run", false, Pooling::difference,
               Zero::none},
        Metric{"grazers", "grazers living at the end", false, Pooling::difference, Zero::none},
        Metric{"fewest_grazers", "the fewest grazers that lived at any moment", false, Pooling::difference,
               Zero::none},
        Metric{"empty_ticks", "ticks without a living grazer", true, Pooling::difference, Zero::goal},
        Metric{"births", "births", false, Pooling::difference, Zero::none},
        Metric{"starved", "creatures that starved", true, Pooling::difference, Zero::none},
        Metric{"caught", "grazers a hunter caught", true, Pooling::difference, Zero::none},
        Metric{"mean_generation", "mean generation of the creatures living at the end", false,
               Pooling::difference, Zero::not_measured},
        Metric{"max_generation", "the youngest line's generation at the end", false, Pooling::difference,
               Zero::not_measured},
        Metric{"crafts", "crafts a living grazer knows", false, Pooling::difference, Zero::none},
        Metric{"camps", "camps at the end", false, Pooling::difference, Zero::none},
        Metric{"ticks_per_second", "ticks per wall-clock second", false, Pooling::log_ratio,
               Zero::not_measured},
    };
    static constexpr std::array<Tier, 0> objective{};

    std::vector<double> values(std::span<const std::string> fields) const;
};

PopulationRun play_population(const BenchScenario &scenario, const BenchVariant &variant, std::uint32_t seed,
                              std::uint64_t ticks, std::ostream *events = nullptr);

}
