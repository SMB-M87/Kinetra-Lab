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

std::string target_id(const Simulation &simulation, const Disruption &disruption) {
    switch (disruption.kind) {
    case DisruptionKind::mover_failure:
        return simulation.fleet().movers.at(disruption.target).definition.id;
    case DisruptionKind::producer_stop:
        return simulation.production().producers().at(disruption.target).definition.id;
    case DisruptionKind::aisle_block: {
        const auto width = std::size_t(simulation.floor_plan().grid().width());
        return "AISLE " + std::to_string(disruption.target % width) + "," +
               std::to_string(disruption.target / width);
    }
    case DisruptionKind::rush_order:
        return "ORDER " + std::to_string(disruption.target);
    }
    return {};
}

namespace {
void rush_lead(const Simulation &simulation, const AppliedDisruption &rush, Recovery &recovery) {
    const auto &completed = simulation.production().completed_products();
    const auto at = std::ranges::find(completed, std::uint64_t(rush.disruption.target), &Product::id);
    if (at == completed.end())
        return;
    recovery.ended = at->finished;
    recovery.ended_seconds = simulation.time_at(at->finished);
    recovery.lead_seconds = simulation.time_at(at->finished) - simulation.time_at(at->created);
    double total = 0;
    std::size_t count = 0;
    for (const auto &product : completed)
        if (product.kind == at->kind && product.finished < rush.tick) {
            total += simulation.time_at(product.finished) - simulation.time_at(product.created);
            ++count;
        }
    if (count > 0)
        recovery.usual_lead_seconds = total / double(count);
}

bool ended_by_deletion(const Simulation &simulation, const AppliedDisruption &end) {
    return !end.gone.empty() &&
           std::ranges::any_of(simulation.floor_changes(), [&end](const FloorChange &change) {
               return change.removed > 0 && change.tick + 1 == end.tick;
           });
}
}

std::vector<Recovery> recoveries(const Simulation &simulation) {
    std::vector<double> finished;
    for (const auto &product : simulation.production().completed_products())
        finished.push_back(simulation.time_at(product.finished));
    std::ranges::sort(finished);
    const auto count = [&finished](double from, double to) {
        return double(std::upper_bound(finished.begin(), finished.end(), to) -
                      std::upper_bound(finished.begin(), finished.end(), from));
    };
    const auto boundary = [&simulation](std::uint64_t tick) {
        return simulation.time_at(tick > 0 ? tick - 1 : 0);
    };
    const double now = simulation.time();
    const auto &applied = simulation.disruptions();
    std::vector<Recovery> result;
    for (std::size_t i = 0; i < applied.size(); ++i) {
        if (!applied[i].disruption.active)
            continue;
        Recovery recovery;
        recovery.start = applied[i];
        recovery.target =
            applied[i].gone.empty() ? target_id(simulation, applied[i].disruption) : applied[i].gone;
        recovery.start_seconds = boundary(applied[i].tick);
        if (applied[i].disruption.kind == DisruptionKind::rush_order)
            rush_lead(simulation, applied[i], recovery);
        else
            for (std::size_t j = i + 1; j < applied.size(); ++j)
                if (applied[j].disruption.kind == applied[i].disruption.kind &&
                    applied[j].disruption.target == applied[i].disruption.target &&
                    applied[j].gone == applied[i].gone) {
                    recovery.ended = applied[j].tick;
                    recovery.ended_seconds = boundary(applied[j].tick);
                    recovery.deleted = ended_by_deletion(simulation, applied[j]);
                    break;
                }
        const double start = recovery.start_seconds;
        recovery.window_seconds = std::min(recovery_window_seconds, start);
        const double window = recovery.window_seconds;
        if (window < shortest_recovery_window) {
            result.push_back(recovery);
            continue;
        }
        const double before = count(start - window, start);
        recovery.before_per_minute = before * 60 / window;
        const double since = std::min(window, now - start);
        if (since >= shortest_recovery_window)
            recovery.now_per_minute = count(now - since, now) * 60 / since;
        const double target = recovered_share * before;
        if (before > 0 && start + window <= now) {
            if (count(start, start + window) >= target)
                recovery.back_after = window;
            else
                for (auto at = std::upper_bound(finished.begin(), finished.end(), start + window);
                     at != finished.end() && *at <= now; ++at)
                    if (count(*at - window, *at) >= target) {
                        recovery.back_after = *at - start;
                        break;
                    }
        }
        result.push_back(recovery);
    }
    return result;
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
    report.disruptions = recoveries(simulation);
    for (const auto &change : simulation.floor_changes())
        report.floor_changed_at.push_back(simulation.time_at(change.tick));
    for (std::size_t i = 0; i < movers.size(); ++i) {
        const auto &mover = movers[i];
        report.movers.push_back(
            {mover.definition.id, simulation.waiting(i).total, mover.collision_ticks, mover.distance});
    }
    const auto totals = simulation.fleet_totals();
    report.distance = totals.distance;
    if (totals.seconds > 0)
        report.waiting_share = std::min(1.0, totals.waiting / totals.seconds);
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
