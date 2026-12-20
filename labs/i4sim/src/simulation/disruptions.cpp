#include "i4sim/simulation/simulation.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <utility>
#include <vector>

namespace i4sim {
namespace {
std::size_t target_count(const detail::Fleet &fleet, const detail::Production &production,
                         DisruptionKind kind) {
    return kind == DisruptionKind::mover_failure ? fleet.movers.size() : production.producers().size();
}
}

bool Simulation::disrupted(DisruptionKind kind, std::size_t target) const {
    if (target >= target_count(fleet_, production_, kind))
        throw std::out_of_range("No such disruption target");
    return kind == DisruptionKind::mover_failure ? fleet_.movers[target].operator_held
                                                 : production_.producers()[target].blocked;
}

bool Simulation::disrupt(Disruption disruption) {
    if (disrupted(disruption.kind, disruption.target) == disruption.active)
        return false;
    std::size_t delayed = 0;
    if (disruption.kind == DisruptionKind::mover_failure) {
        auto &m = fleet_.movers[disruption.target];
        m.operator_held = disruption.active;
        if (disruption.active) {
            m.body.velocity = {};
            delayed = m.product ? 1 : 0;
        }
    } else {
        production_.stop_producer(disruption.target, disruption.active);
        if (disruption.active)
            delayed = production_.producers()[disruption.target].queue.size();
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
        if (entry.disruption.target >= target_count(fleet_, production_, entry.disruption.kind))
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
