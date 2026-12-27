#pragma once
#include "bench/comparison.h"
#include "bench/experiment_file.h"
#include "bench/tables.h"
#include "kinetra_lab/arguments.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bench {
template <class LabMetric> Pooling pooling_of(const LabMetric &metric) {
    if constexpr (requires { metric.pooling; }) {
        using Lab = decltype(metric.pooling);
        return metric.pooling == Lab::log_ratio_where_defined ? Pooling::log_ratio_where_defined
               : metric.pooling == Lab::log_ratio             ? Pooling::log_ratio
                                                              : Pooling::difference;
    } else {
        return metric.log_ratio ? Pooling::log_ratio : Pooling::difference;
    }
}

template <class Metrics> std::vector<Metric> metrics_of(double seconds) {
    using Zero = typename Metrics::Zero;
    std::vector<Metric> metrics;
    for (const auto &metric : Metrics::metrics) {
        double continuity = 0;
        if constexpr (requires { Metrics::continuity(metric, seconds); })
            continuity = Metrics::continuity(metric, seconds);
        metrics.push_back(
            {.name = std::string(metric.name),
             .label = std::string(metric.label),
             .direction = metric.lower_is_better ? Direction::lower_is_better : Direction::higher_is_better,
             .pooling = pooling_of(metric),
             .zero_goal = metric.zero == Zero::goal,
             .continuity = continuity,
             .zero_is_none = metric.zero == Zero::none});
    }
    return metrics;
}

template <class Metrics>
Objective objective_of(std::span<const Gate> gates, double seconds, std::vector<std::string> scenarios = {}) {
    Objective objective;
    objective.scenarios = std::move(scenarios);
    objective.metrics = metrics_of<Metrics>(seconds);
    for (const auto &tier : Metrics::objective) {
        const auto match = std::find_if(objective.metrics.begin(), objective.metrics.end(),
                                        [&](const Metric &metric) { return metric.name == tier.metric; });
        objective.tiers.push_back(
            {.metric = std::size_t(match - objective.metrics.begin()), .margin = tier.margin});
    }
    for (const auto &gate : gates)
        objective = gate.scenarios ? with_scenario_gate(std::move(objective), gate.metric, gate.margin,
                                                        gate.rule, gate.floor, *gate.scenarios)
                                   : with_gate(std::move(objective), gate.metric, gate.margin, gate.rule,
                                               gate.floor, gate.limit);
    return objective;
}

template <class Metrics>
std::pair<std::size_t, Metric> tuned_metric(const std::string &name, double seconds) {
    const auto metrics = metrics_of<Metrics>(seconds);
    std::string known;
    for (std::size_t i = 0; i < metrics.size(); ++i) {
        if (metrics[i].name == name)
            return {i, metrics[i]};
        known += (known.empty() ? "" : ", ") + metrics[i].name;
    }
    throw std::runtime_error("The lab has no metric " + name + "; it has " + known);
}

template <class Metrics>
std::vector<RunValues> run_values(const Metrics &metrics, std::string_view columns, std::string_view runs_csv,
                                  const std::string &which) {
    std::vector<RunValues> runs;
    for (const auto &fields : runs_lines(columns, runs_csv, which)) {
        std::vector<std::size_t> without_data;
        if constexpr (requires { metrics.has_data(std::string_view{}, fields); })
            for (std::size_t m = 0; m < Metrics::metrics.size(); ++m)
                if (!metrics.has_data(Metrics::metrics[m].name, fields))
                    without_data.push_back(m);
        runs.push_back({.variant = fields[0],
                        .scenario = fields[1],
                        .seed = kinetra_lab::number_argument<std::uint32_t>(fields[2], which + ": bad seed " +
                                                                                           fields[2]),
                        .values = metrics.values(fields),
                        .replay = fields.back(),
                        .without_data = std::move(without_data)});
    }
    return runs;
}
}
