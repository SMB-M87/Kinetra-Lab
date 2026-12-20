#include "i4sim/simulation/run_report.h"
#include "i4sim/simulation/simulation.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <kinetra/simulation/math.h>
#include <limits>
#include <numeric>
#include <string>
#include <vector>

namespace i4sim {
namespace {

constexpr std::array<unsigned, 8> bin_choices{10, 30, 60, 300, 900, 1800, 3600, 7200};

std::size_t bin_of(double seconds, double bin_seconds) {
    const double bins = seconds / bin_seconds - 1e-9;
    return bins > 0 ? std::size_t(bins) : 0;
}

std::string nearest_producer(const Simulation &simulation, Vec2 position) {
    std::string near;
    float best = std::numeric_limits<float>::max();
    for (const auto &producer : simulation.blueprint().producers) {
        const float gap = kinetra::distance(position, producer.processing_position);
        if (gap < best) {
            best = gap;
            near = producer.id;
        }
    }
    return near;
}

Throughput throughput_of(const Simulation &simulation) {
    Throughput result;
    result.bin_seconds = throughput_bin_seconds(simulation.time());
    result.finished.assign(bin_of(simulation.time(), result.bin_seconds) + 1, 0);
    for (const auto &product : simulation.production().completed_products()) {
        const auto bin = std::min(bin_of(simulation.time_at(product.finished), result.bin_seconds),
                                  result.finished.size() - 1);
        ++result.finished[bin];
    }
    return result;
}

Presence presence_of(const Simulation &simulation) {
    const auto &floor = simulation.floor_plan();
    const auto ticks = floor.presence();
    return {
        floor.grid().width(), floor.grid().height(), floor.grid().cell_size(), {ticks.begin(), ticks.end()}};
}

}

unsigned throughput_bin_seconds(double seconds) {
    for (const unsigned choice : bin_choices)
        if (seconds <= double(choice) * double(most_throughput_bins))
            return choice;
    const double longest = double(bin_choices.back());
    const double blocks = double(bin_of(seconds, longest * double(most_throughput_bins)) + 1);
    return unsigned(std::min(blocks * longest, double(std::numeric_limits<unsigned>::max())));
}

RunReport run_report(const Simulation &simulation) {
    RunReport report;
    const auto &motion = simulation.motion();
    const auto &movers = simulation.fleet().movers;
    report.blueprint = simulation.blueprint().name;
    report.finished = simulation.state() == RunState::finished;
    report.ticks = simulation.ticks();
    report.seconds = simulation.time();
    report.time_cap = simulation.blueprint().time_cap;
    report.steps_per_second = simulation.motion_settings().steps_per_second;
    report.completed = simulation.production().completed();
    report.contact_ticks = motion.contact_ticks();
    report.collisions = motion.collisions();
    report.safety_stops = motion.safety_stops();
    report.safety_stop_ticks = motion.safety_stop_ticks();
    report.stall_count = simulation.stalls().stall_count();
    report.throughput = throughput_of(simulation);
    report.presence = presence_of(simulation);
    double waiting = 0;
    for (std::size_t i = 0; i < movers.size(); ++i) {
        const auto &mover = movers[i];
        report.movers.push_back(
            {mover.definition.id, simulation.waiting(i).total, mover.collision_ticks, mover.distance});
        report.distance += mover.distance;
        waiting += report.movers.back().waiting_seconds;
    }
    if (!movers.empty() && report.seconds > 0)
        report.waiting_share = std::min(1.0, waiting / (double(movers.size()) * report.seconds));
    for (const auto &record : simulation.stalls().records()) {
        const double started = simulation.time_at(record.started);
        report.stalls.push_back({.mover = record.mover,
                                 .started = record.started,
                                 .ticks = record.length(report.ticks),
                                 .started_seconds = started,
                                 .seconds = simulation.time_at(record.ended.value_or(report.ticks)) - started,
                                 .ongoing = !record.ended,
                                 .reason = record.reason,
                                 .blocker = record.blocker,
                                 .position = record.position,
                                 .near = nearest_producer(simulation, record.position)});
    }
    std::ranges::stable_sort(report.stalls,
                             [](const ReportStall &a, const ReportStall &b) { return a.ticks > b.ticks; });
    return report;
}

std::vector<std::size_t> most_waiting(const RunReport &report, std::size_t count) {
    std::vector<std::size_t> order(report.movers.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) {
        return report.movers[a].waiting_seconds > report.movers[b].waiting_seconds;
    });
    order.resize(std::min(count, order.size()));
    return order;
}

}
