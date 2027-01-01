#include "i4sim/simulation/detail/wait_graph.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/detail/stall_detector.h"

#include <kinetra/simulation/physics.h>

#include <algorithm>
#include <limits>

namespace i4sim::detail {
using namespace kinetra;

namespace {
bool stands_with_a_goal(const Mover &mover, const PerTickSettings &motion) {
    return mover.moving() && !mover.operator_held && length(mover.body.velocity) < motion.stop_speed;
}
}

bool stands_on_its_way(const Mover &mover, const PerTickSettings &motion) {
    return stands_with_a_goal(mover, motion) &&
           distance(mover.body.position, mover.destination) > motion.scaled(final_approach_mm);
}

std::optional<std::size_t> nearest_on_route(const Fleet &fleet, const PerTickSettings &motion,
                                            std::size_t mover) {
    const auto &m = fleet.movers[mover];
    const Vec2 extent = m.body.half_extents + motion.clearance();
    const float reach = stall_observation(motion).lookahead;
    const float around = length(extent + fleet.max_half) + reach;
    std::optional<std::size_t> nearest;
    float nearest_along = std::numeric_limits<float>::infinity();
    for (std::size_t other = 0; other < fleet.movers.size(); ++other) {
        const auto &body = fleet.movers[other].body;
        if (other == mover || distance(m.body.position, body.position) > around)
            continue;
        float travelled = 0;
        Vec2 from = m.body.position;
        for (const auto corner : m.route.route()) {
            const float left = reach - travelled;
            const bool clipped = distance(from, corner) >= left;
            const Vec2 to = from + limited(corner - from, left);
            const bool leaving = travelled == 0 && dot(to - from, body.position - from) <= 0;
            if (!leaving && swept_box_overlaps(from, to, extent, body)) {
                const float along =
                    travelled + std::max(0.f, dot(body.position - from, normalized(to - from)));
                if (along < nearest_along) {
                    nearest_along = along;
                    nearest = other;
                }
                break;
            }
            if (clipped)
                break;
            travelled += distance(from, to);
            from = corner;
        }
    }
    return nearest;
}

WaitForGraph wait_graph(const Fleet &fleet, const Traffic &traffic, const PredictivePassing &passing,
                        const MotionStep &motion_step, const PerTickSettings &motion,
                        const Planning *planning) {
    WaitForGraph graph(fleet.movers.size());
    for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
        if (planning && planning->waits_until_departure(i))
            continue;
        if (!stands_on_its_way(fleet.movers[i], motion)) {
            if (planning && stands_with_a_goal(fleet.movers[i], motion))
                if (const auto holder = nearest_on_route(fleet, motion, i);
                    holder && fleet.movers[*holder].goal_source == GoalKind::manual)
                    graph.add_wait(i, *holder);
            continue;
        }
        const auto wait_for = [&](std::optional<std::size_t> holder) {
            if (holder && *holder != i)
                graph.add_wait(i, *holder);
        };
        if (planning)
            for (const std::size_t owner : planning->waits_for(fleet, i))
                wait_for(owner);
        wait_for(nearest_on_route(fleet, motion, i));
        wait_for(traffic.recovery_partner(i));
        if (const auto plan = passing.details(i); plan && plan->waiting)
            wait_for(plan->partner);
    }
    for (const auto &wait : motion_step.bound_by())
        if (stands_with_a_goal(fleet.movers[wait.from], motion))
            graph.add_wait(wait.from, wait.to);
    for (const auto &wait : traffic.waits()) {
        const auto &mover = fleet.movers[wait.from];
        const bool held = mover.coordination.junction_waiting || mover.coordination.corridor_waiting;
        if (held && wait.from != wait.to && stands_on_its_way(mover, motion))
            graph.add_wait(wait.from, wait.to);
    }
    return graph;
}
}
