#include "i4sim/simulation/detail/right_of_way_adapter.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/stall_detector.h"

namespace i4sim::detail {
using namespace kinetra;
namespace {
StallMoverState right_of_way_state(const Fleet &fleet, std::size_t id) {
    const auto &m = fleet.movers[id];
    if (!m.moving() || m.operator_held)
        return StallMoverState::standing;
    const auto &coord = m.coordination;
    if (m.goal_source == GoalKind::making_way || (id < fleet.controls.size() && fleet.controls[id]) ||
        m.route.route().empty() || coord.junction_waiting || coord.exit_waiting || coord.corridor_waiting ||
        coord.corridor_retreating || coord.passing)
        return StallMoverState::busy;
    return StallMoverState::observed;
}
}

void RightOfWayAdapter::end(Fleet &fleet, std::uint64_t tick, EventLog &log) {
    clearing_.clear();
    if (!stepped_)
        return;
    for (std::size_t i = 0; i < fleet.movers.size(); ++i)
        if (right_of_way_.granted(i)) {
            fleet.movers[i].coordination.right_of_way = false;
            if (log.recording())
                log.add({.tick = tick, .kind = EventKind::right_of_way_ended, .movers = {i, 0}});
        }
    right_of_way_.clear();
    stepped_ = false;
}

void RightOfWayAdapter::run(MotionTick &tick) {
    auto &goals = tick.goals;
    const auto &fleet = goals.fleet;
    auto record = [&](EventKind kind, std::size_t mover, std::size_t pusher) {
        if (goals.log.recording())
            goals.log.add({.tick = goals.tick, .kind = kind, .movers = {mover, pusher}});
    };
    if (!goals.motion.settings.right_of_way || !supports_right_of_way(goals.motion.settings.profile)) {
        end(goals.fleet, goals.tick, goals.log);
        tick.clearing = clearing_;
        return;
    }
    auto &movers = movers_;
    movers.resize(fleet.movers.size());
    for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
        const auto &m = fleet.movers[i];
        auto &observed = movers[i];
        assign_valid(observed.body, m.body);
        observed.target = m.route.route().empty() ? m.body.position : m.route.route().front();
        observed.destination = m.destination;
        observed.no_progress = fleet.progress[i].no_progress;
        observed.state = right_of_way_state(fleet, i);
    }
    stepped_ = true;
    for (const auto &event :
         right_of_way_.step(movers, stall_observation(goals.motion), {goals.motion.right_of_way}, goals.tick))
        record(event.kind == RightOfWayEvent::Kind::granted ? EventKind::right_of_way_granted
                                                            : EventKind::right_of_way_ended,
               event.mover, event.neighbor.value_or(0));
    clearing_.assign(fleet.movers.size(), std::nullopt);
    for (std::size_t i = 0; i < fleet.movers.size(); ++i)
        if (const auto grant = right_of_way_.grant(i); grant && grant->reason == StallReason::opposing_mover)
            clearing_[grant->neighbor] =
                clearing_direction(movers, i, grant->neighbor, stall_observation(goals.motion));
    tick.right_of_way = &right_of_way_;
    tick.clearing = clearing_;
}
}
