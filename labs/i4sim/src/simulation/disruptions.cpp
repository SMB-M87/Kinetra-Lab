#include "i4sim/simulation/simulation.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace i4sim {
namespace {
std::size_t target_count(const detail::Fleet &fleet, const detail::Production &production,
                         const detail::FloorPlan &floor, DisruptionKind kind) {
    switch (kind) {
    case DisruptionKind::mover_failure:
        return fleet.movers.size();
    case DisruptionKind::producer_stop:
        return production.producers().size();
    case DisruptionKind::aisle_block:
        return std::size_t(floor.grid().width()) * std::size_t(floor.grid().height());
    case DisruptionKind::rush_order:
        break;
    }
    return std::numeric_limits<std::size_t>::max();
}
}

bool Simulation::disrupted(DisruptionKind kind, std::size_t target) const {
    if (target >= target_count(fleet_, production_, floor_, kind))
        throw std::out_of_range("No such disruption target");
    switch (kind) {
    case DisruptionKind::mover_failure:
        return fleet_.movers[target].operator_held;
    case DisruptionKind::producer_stop:
        return production_.producers()[target].blocked;
    case DisruptionKind::aisle_block:
        if (!floor_.aisle_origin(int(target)))
            throw std::out_of_range("No such disruption target");
        return floor_.aisle_closed(int(target));
    case DisruptionKind::rush_order:
        return production_.rushed(target);
    }
    return false;
}

std::size_t Simulation::reroute_for_aisles(bool opened) {
    std::size_t rerouted = 0;
    auto goals_now = goals();
    for (auto &m : fleet_.movers) {
        const auto crosses = [&](const kinetra::RouteFollower &route) {
            return m.moving() && route.following() && kinetra::finite(m.body.position) &&
                   floor_.crosses_closed(m.body.position, route.route(), {});
        };
        const auto index = fleet_.index(m);
        const bool crossing =
            !m.operator_held &&
            (crosses(m.route) || (fleet_.yields_to_cycle(index) && crosses(fleet_.yields[index]->route)));
        const bool stranded = opened && m.lifecycle == MoverLifecycle::unreachable;
        if (!crossing && !stranded)
            continue;
        const auto kind = m.goal_source;
        if (stranded)
            goals_now.resume(m, m.destination);
        else
            goals_now.set(m, m.destination);
        m.goal_source = kind;
        ++rerouted;
    }
    return rerouted;
}

bool Simulation::disrupt(Disruption disruption) {
    if (disruption.kind == DisruptionKind::rush_order) {
        if (!disruption.active)
            return false;
        const auto overtaken = production_.rush(disruption.target);
        if (!overtaken)
            return false;
        disruptions_.push_back({disruption, ticks_ + 1, *overtaken});
        return true;
    }
    if (disruption.kind == DisruptionKind::aisle_block && !disruption.active &&
        !disrupted(disruption.kind, disruption.target)) {
        const auto covering = floor_.closed_aisles_at(floor_.grid().center(int(disruption.target)));
        if (covering.empty())
            return false;
        disruption.target = std::size_t(covering.back());
    }
    if (disrupted(disruption.kind, disruption.target) == disruption.active)
        return false;
    std::size_t delayed = 0;
    switch (disruption.kind) {
    case DisruptionKind::mover_failure: {
        auto &m = fleet_.movers[disruption.target];
        m.operator_held = disruption.active;
        if (disruption.active) {
            m.body.velocity = {};
            delayed = m.product ? 1 : 0;
        }
        break;
    }
    case DisruptionKind::producer_stop:
        production_.stop_producer(disruption.target, disruption.active);
        if (disruption.active)
            delayed = production_.producers()[disruption.target].queue.size();
        break;
    case DisruptionKind::aisle_block: {
        floor_.close_aisle(int(disruption.target), disruption.active);
        const auto rerouted = reroute_for_aisles(!disruption.active);
        delayed = disruption.active ? rerouted : 0;
        break;
    }
    case DisruptionKind::rush_order:
        break;
    }
    disruptions_.push_back({disruption, ticks_ + 1, delayed});
    return true;
}

void Simulation::toggle_mover(std::size_t index) {
    disrupt({DisruptionKind::mover_failure, index, !disrupted(DisruptionKind::mover_failure, index)});
}

void Simulation::toggle_producer(std::size_t index) {
    disrupt({DisruptionKind::producer_stop, index, !disrupted(DisruptionKind::producer_stop, index)});
}

void Simulation::schedule(std::vector<ScheduledDisruption> schedule) {
    for (const auto &entry : schedule) {
        if (entry.disruption.target >= target_count(fleet_, production_, floor_, entry.disruption.kind) ||
            (entry.disruption.kind == DisruptionKind::aisle_block &&
             !floor_.aisle_origin(int(entry.disruption.target))))
            throw std::out_of_range("No such disruption target");
        if (!(entry.seconds >= 0))
            throw std::invalid_argument("A scheduled disruption needs a time of zero or more seconds");
    }
    std::stable_sort(
        schedule.begin(), schedule.end(),
        [](const ScheduledDisruption &a, const ScheduledDisruption &b) { return a.seconds < b.seconds; });
    scheduled_ = std::move(schedule);
    next_scheduled_ = 0;
}

void Simulation::apply_scheduled() {
    const double now = time();
    while (next_scheduled_ < scheduled_.size() && scheduled_[next_scheduled_].seconds <= now)
        disrupt(scheduled_[next_scheduled_++].disruption);
}
}
