#include "i4sim/simulation/detail/traffic.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace i4sim::detail {
using namespace kinetra;
namespace {
/// Extra clearance in millimeters between a retreating mover and the corridor mouth.
constexpr float refuge_margin_mm = 4;
/// Extra length in millimeters of the exit pocket kept free at each corridor mouth.
constexpr float pocket_margin_mm = 6;
/// Retreat costs within this many millimeters count as equal.
constexpr float cost_tolerance_mm = 0.01f;
/// True when the body of `mover` overlaps `corridor` (already grown by the clearance).
bool inside(const Mover &mover, const Body &corridor) {
    return swept_box_overlaps(mover.body.position, mover.body.position, mover.body.half_extents, corridor);
}
/// Depth in millimeters by which a mover must reach into an exit pocket to count as in it. A
/// mover that brakes before a pocket comes to rest flush against its stop line, the pocket's
/// edge, where the rounding of a position on the largest floor leaves it a thousandth of a
/// millimeter to either side: it waits outside and is no occupant.
constexpr float pocket_depth_mm = 0.01f;
/// Whether the box `body` reaches into `pocket` by more than `depth` (`pocket_depth_mm` in
/// world units) on both axes.
bool in_pocket(Aabb body, Aabb pocket, float depth) {
    return body.overlaps(pocket.expanded({-depth, -depth}));
}
} // namespace

Traffic::Traffic(const FloorPlan &floor)
    : zones_(floor.zones().size()), junction_count_(floor.junction_count()) {
}

void Traffic::configure(const FloorPlan &floor, const PerTickSettings &motion) {
    stall_steps_ = motion.stall;
    retry_steps_ = motion.corridor_retry;
    stop_speed_ = motion.stop_speed;
    length_scale_ = motion.length_scale;
    for (std::size_t j = 0; j < zones_.size(); ++j)
        if (!(floor.zones()[j].corridor ? motion.settings.corridor_traffic
                                        : motion.settings.junction_traffic)) {
            zones_[j].gate.clear();
            zones_[j].exit.reset();
            zones_[j].recovery.reset();
        }
}

void Traffic::begin_tick(Fleet &fleet) {
    fleet.stops.assign(fleet.movers.size(), {});
    fleet.controls.assign(fleet.movers.size(), std::nullopt);
    // Coordination is an output of this tick; passing coordination sets its part too.
    for (auto &m : fleet.movers)
        m.coordination = {};
}

std::optional<Aabb> Traffic::exit_reservation(std::size_t zone) const {
    const auto &exit = zones_[zone].exit;
    return exit ? std::optional(exit->area) : std::nullopt;
}

std::optional<Aabb> Traffic::junction_exit_reservation(std::size_t index) const {
    if (index >= junction_count_)
        throw std::out_of_range("Junction index");
    return exit_reservation(index);
}

std::optional<Aabb> Traffic::corridor_exit_reservation(std::size_t index) const {
    if (index >= zones_.size() - junction_count_)
        throw std::out_of_range("Corridor index");
    return exit_reservation(junction_count_ + index);
}

std::size_t Traffic::corridor_recoveries() const {
    return std::size_t(std::count_if(zones_.begin(), zones_.end(),
                                     [](const ZoneState &zone) { return zone.recovery.has_value(); }));
}

std::optional<Vec2> Traffic::retreat_target(std::size_t mover) const {
    for (const auto &zone : zones_)
        if (zone.recovery && zone.recovery->yielding == mover)
            return zone.recovery->route.route().front();
    return std::nullopt;
}

void Traffic::cancel_corridor_recovery(Fleet &fleet, std::size_t mover, std::uint64_t tick) {
    for (auto &zone : zones_) {
        if (!zone.recovery)
            continue;
        const auto &recovery = *zone.recovery;
        if (mover != recovery.yielding && mover != recovery.passing)
            continue;
        for (auto id : {recovery.yielding, recovery.passing}) {
            fleet.movers[id].coordination.corridor_retreating = false;
            fleet.movers[id].coordination.corridor_waiting = false;
            if (id < fleet.controls.size())
                fleet.controls[id].reset();
        }
        zone.recovery.reset();
        zone.retry_at = tick + retry_steps_;
    }
}

void Traffic::recover_corridors(const FloorPlan &floor, Fleet &fleet, std::uint64_t tick,
                                const SpatialGrid &index) {
    for (std::size_t j = floor.junction_count(); j < zones_.size(); ++j) {
        const auto &shape = floor.zones()[j];
        Body corridor;
        corridor.position = shape.center;
        corridor.half_extents = shape.half_extents + floor.clearance();
        if (zones_[j].recovery)
            release_corridor_recovery(j, fleet, tick, corridor);
        if (!zones_[j].recovery && tick >= zones_[j].retry_at)
            start_corridor_recovery(floor, j, fleet, tick, index, corridor);
        if (zones_[j].recovery)
            steer_corridor_recovery(floor, j, fleet);
    }
}

void Traffic::release_corridor_recovery(std::size_t j, Fleet &fleet, std::uint64_t tick,
                                        const Body &corridor) {
    auto &zone = zones_[j];
    const auto &recovery = *zone.recovery;
    if (fleet.movers[recovery.yielding].moving() && fleet.movers[recovery.passing].moving() &&
        !(recovery.yielded && !inside(fleet.movers[recovery.passing], corridor)))
        return;
    // Both movers start a fresh progress measurement on their own routes.
    for (auto id : {recovery.yielding, recovery.passing}) {
        fleet.progress[id].no_progress = fleet.progress[id].replan = 0;
        fleet.progress[id].best_remaining =
            polyline_length(fleet.movers[id].body.position, fleet.movers[id].route.route());
    }
    zone.recovery.reset();
    zone.retry_at = tick + retry_steps_;
}

void Traffic::start_corridor_recovery(const FloorPlan &floor, std::size_t j, const Fleet &fleet,
                                      std::uint64_t tick, const SpatialGrid &index, const Body &corridor) {
    auto &zone = zones_[j];
    const auto &shape = floor.zones()[j];
    std::vector<std::size_t> occupants;
    for (auto id :
         index.query({corridor.position - corridor.half_extents, corridor.position + corridor.half_extents}))
        if (inside(fleet.movers[id], corridor))
            occupants.push_back(id);
    if (occupants.size() != 2)
        return;
    auto axis = [&](Vec2 value) { return shape.vertical ? value.y : value.x; };
    const auto &a = fleet.movers[occupants[0]], &b = fleet.movers[occupants[1]];
    // Only two stalled movers that stand still and want to pass each other.
    if (a.goal_source == GoalKind::making_way || b.goal_source == GoalKind::making_way || a.operator_held ||
        b.operator_held || !a.moving() || !b.moving() ||
        fleet.progress[occupants[0]].no_progress < stall_steps_ ||
        fleet.progress[occupants[1]].no_progress < stall_steps_ || length(a.body.velocity) > stop_speed_ ||
        length(b.body.velocity) > stop_speed_ ||
        axis(a.destination - a.body.position) * axis(b.destination - b.body.position) >= 0)
        return;
    zone.retry_at = tick + retry_steps_;
    float best = std::numeric_limits<float>::infinity();
    for (auto id : occupants) {
        bool claimed = false;
        for (std::size_t k = 0; k < zones_.size(); ++k)
            if (k != j && zones_[k].recovery &&
                (zones_[k].recovery->yielding == id || zones_[k].recovery->passing == id))
                claimed = true;
        if (claimed)
            continue;
        const auto &m = fleet.movers[id];
        const float backwards = axis(m.destination - m.body.position) > 0 ? -1.f : 1.f;
        // The refuge lies just behind the corridor mouth, one cell to either side.
        for (float side : {-1.f, 1.f}) {
            Vec2 refuge = shape.center;
            if (shape.vertical) {
                refuge.y += backwards * (shape.half_extents.y +
                                         std::max(floor.cell_size().y / 2,
                                                  m.body.half_extents.y + refuge_margin_mm * length_scale_));
                refuge.x += side * floor.cell_size().x;
            } else {
                refuge.x += backwards * (shape.half_extents.x +
                                         std::max(floor.cell_size().x / 2,
                                                  m.body.half_extents.x + refuge_margin_mm * length_scale_));
                refuge.y += side * floor.cell_size().y;
            }
            auto route = floor.grid().path(m.body.position, refuge, m.body.half_extents + floor.clearance());
            if (route.empty())
                continue;
            const auto partner = id == occupants[0] ? occupants[1] : occupants[0];
            const bool clear = refuge_clear(j, id, partner, route, fleet, index);
            const float cost = polyline_length(m.body.position, route);
            const float cost_tolerance = cost_tolerance_mm * length_scale_;
            // The shorter retreat yields; on a tie the higher mover index does.
            if (clear && (cost < best - cost_tolerance || (std::abs(cost - best) <= cost_tolerance &&
                                                           zone.recovery && id > zone.recovery->yielding))) {
                const auto passing = id == occupants[0] ? occupants[1] : occupants[0];
                zone.recovery = CorridorRecovery{id,
                                                 passing,
                                                 refuge,
                                                 fleet.movers[passing].body.position,
                                                 kinetra::RouteFollower(route_settings),
                                                 false};
                zone.recovery->route.follow(std::move(route));
                best = cost;
            }
        }
    }
    if (zone.recovery)
        zone.exit.reset();
}

bool Traffic::refuge_clear(std::size_t j, std::size_t mover, std::size_t partner,
                           const std::vector<Vec2> &route, const Fleet &fleet,
                           const SpatialGrid &index) const {
    const auto &m = fleet.movers[mover];
    const auto extent = m.body.half_extents + Vec2{clearance_mm, clearance_mm} * length_scale_;
    // The exit pockets reserved at the other corridors' mouths.
    for (std::size_t k = 0; k < zones_.size(); ++k)
        if (k != j && zones_[k].exit &&
            swept_path_overlaps(m.body.position, route, extent, box_body(zones_[k].exit->area)))
            return false;
    // The other movers, leg by leg: the index finds those near each leg. The partner is left
    // out: the retreat backs away from it, and a standoff that ends flush keeps it within the
    // clearance of the route's start, which would rule out every refuge (#244).
    Vec2 from = m.body.position;
    for (const auto to : route) {
        for (const auto other : index.query(swept_box_bounds(from, to, extent)))
            if (other != mover && other != partner &&
                swept_box_overlaps(from, to, extent, fleet.movers[other].body))
                return false;
        from = to;
    }
    return true;
}

void Traffic::steer_corridor_recovery(const FloorPlan &floor, std::size_t j, Fleet &fleet) {
    auto &recovery = *zones_[j].recovery;
    auto &yielding = fleet.movers[recovery.yielding];
    // At a position that is not finite no waypoint is within reach, and advance() would throw.
    if (finite(yielding.body.position))
        recovery.route.advance(yielding.body.position, 1,
                               PassWithinReach<>{floor.grid(), yielding.body.half_extents,
                                                 waypoint_reach_mm * floor.length_scale()});
    recovery.yielded = recovery.yielded || (distance(yielding.body.position, recovery.refuge) <
                                                arrival_distance_mm * length_scale_ &&
                                            length(yielding.body.velocity) < stop_speed_);
    fleet.controls[recovery.yielding] =
        TrafficControl{j, recovery.route.route().front(), recovery.route.route().size() == 1};
    yielding.coordination.corridor_retreating = true;
    if (recovery.yielded)
        yielding.coordination.corridor_waiting = true;
    else {
        fleet.controls[recovery.passing] = TrafficControl{j, recovery.hold, true};
        fleet.movers[recovery.passing].coordination.corridor_waiting = true;
    }
}

void Traffic::admit(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion,
                    const SpatialGrid &index, std::span<const Aabb> bodies) {
    if (!motion.settings.junction_traffic && !motion.settings.corridor_traffic)
        return;
    const float reach = 2 * std::max(floor.cell_size().x, floor.cell_size().y) +
                        braking_distance(motion.speed, motion.acceleration_limit);
    const auto requests = find_requests(floor, fleet, motion, reach);
    // Release stale reservations before considering any new grant. Existing grants
    // keep their exit even after a goal change, until request and occupancy clear.
    for (std::size_t j = 0; j < zones_.size(); ++j) {
        auto &exit = zones_[j].exit;
        const auto &waiting = requests.requests[j], &present = requests.occupants[j];
        if (exit && std::find(waiting.begin(), waiting.end(), exit->agent) == waiting.end() &&
            std::find(present.begin(), present.end(), exit->agent) == present.end())
            exit.reset();
    }
    for (std::size_t j = 0; j < zones_.size(); ++j)
        admit_zone(floor, j, requests, fleet, motion, index, bodies);
    protect_exits(requests, fleet, motion, index, bodies, reach, floor);
}

Traffic::Requests Traffic::find_requests(const FloorPlan &floor, const Fleet &fleet,
                                         const PerTickSettings &motion, float reach) const {
    Requests result;
    result.requests.resize(zones_.size());
    result.occupants.resize(zones_.size());
    for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
        const auto &m = fleet.movers[i];
        float nearest = std::numeric_limits<float>::infinity();
        std::optional<std::size_t> next;
        const auto range = Vec2{reach, reach} + m.body.half_extents;
        for (auto j : floor.zone_index().query({m.body.position - range, m.body.position + range})) {
            const auto &shape = floor.zones()[j];
            if (!(shape.corridor ? motion.settings.corridor_traffic : motion.settings.junction_traffic))
                continue;
            const Vec2 half = shape.half_extents + floor.clearance();
            const auto offset = m.body.position - shape.center;
            const auto extent = m.body.half_extents + half;
            if (std::abs(offset.x) < extent.x && std::abs(offset.y) < extent.y)
                result.occupants[j].push_back(i);
            // A temporary parking trip can leave a zone enabled around it, but
            // cannot request entry or reserve the exit it is already avoiding.
            if (m.goal_source == GoalKind::making_way || m.operator_held || !m.moving() ||
                m.route.route().empty())
                continue;
            Body zone;
            zone.position = shape.center;
            zone.half_extents = half;
            // A new goal may cancel a route while the mover is still coasting
            // toward the zone. Retain the request until braking can clear it.
            const float braking_time = length(m.body.velocity) / motion.acceleration_limit + motion.reaction;
            if (swept_box_overlaps(m.body.position, m.body.position + m.body.velocity * braking_time,
                                   m.body.half_extents, zone)) {
                if (nearest > 0) {
                    nearest = 0;
                    next = j;
                }
                continue;
            }
            float travelled = 0;
            Vec2 from = m.body.position;
            for (auto to : m.route.route()) {
                const float segment = distance(from, to);
                to = from + limited(to - from, std::max(0.f, reach - travelled));
                if (swept_box_overlaps(from, to, m.body.half_extents, zone)) {
                    // Junctions have disjoint cells; route distance orders requests.
                    const float along =
                        travelled +
                        std::clamp(dot(zone.position - from, normalized(to - from)), 0.f, distance(from, to));
                    if (along < nearest) {
                        nearest = along;
                        next = j;
                    }
                    break;
                }
                travelled += segment;
                if (travelled >= reach)
                    break;
                from = to;
            }
        }
        if (next)
            result.requests[*next].push_back(i);
    }
    result.occupied.resize(fleet.movers.size());
    for (const auto &present : result.occupants)
        for (auto id : present)
            result.occupied[static_cast<std::size_t>(id)] = true;
    return result;
}

void Traffic::admit_zone(const FloorPlan &floor, std::size_t j, const Requests &requests, Fleet &fleet,
                         const PerTickSettings &motion, const SpatialGrid &index,
                         std::span<const Aabb> bodies) {
    auto &zone = zones_[j];
    const auto &shape = floor.zones()[j];
    const auto &waiting = requests.requests[j];
    std::vector<std::uint64_t> blocked;
    std::vector<std::optional<Aabb>> exits(waiting.size());
    for (std::size_t n = 0; n < waiting.size(); ++n) {
        const auto id = waiting[n];
        if (zone.exit && zone.exit->agent == id)
            continue;
        exits[n] = exit_space(floor, fleet.movers[static_cast<std::size_t>(id)], shape, motion);
        if (!exits[n] || !exit_free(j, std::size_t(id), *exits[n], fleet, motion, index, bodies))
            blocked.push_back(id);
    }
    const auto admission = zone.gate.update(waiting, requests.occupants[j], blocked);
    if (zone.exit && admission.agent != zone.exit->agent)
        zone.exit.reset();
    for (std::size_t n = 0; n < waiting.size(); ++n) {
        const auto id = waiting[n];
        // Ids are indices: 64-bit, while std::size_t has 32 bits on WebAssembly.
        const auto slot = static_cast<std::size_t>(id);
        if (admission.agent == id && !zone.exit && exits[n] &&
            std::find(blocked.begin(), blocked.end(), id) == blocked.end())
            zone.exit = ExitReservation{id, *exits[n]};
        if (admission.agent == id || requests.occupied[slot] ||
            (fleet.controls[slot] && fleet.controls[slot]->zone == j))
            continue;
        auto half = shape.half_extents + floor.clearance();
        if (shape.corridor) {
            // Leave a body-length exit pocket free at either mouth, even
            // when a parked occupant has no route indicating its exit yet.
            const float braking =
                braking_distance(motion.speed, motion.acceleration_limit) + motion.scaled(pocket_margin_mm);
            if (!shape.vertical)
                half.x += 2 * fleet.max_half.x + braking;
            else
                half.y += 2 * fleet.max_half.y + braking;
        }
        auto &mover = fleet.movers[slot];
        fleet.stops[slot].push_back(stop_before(mover.body, {shape.center - half, shape.center + half}));
        if (shape.corridor)
            mover.coordination.corridor_waiting = true;
        else
            mover.coordination.junction_waiting = true;
        mover.coordination.exit_waiting = std::find(blocked.begin(), blocked.end(), id) != blocked.end();
    }
}

bool Traffic::exit_free(std::size_t j, std::size_t mover, Aabb exit, const Fleet &fleet,
                        const PerTickSettings &motion, const SpatialGrid &index,
                        std::span<const Aabb> bodies) const {
    const auto pocket = box_body(exit);
    const float stopping = motion.speed * (motion.speed / motion.acceleration_limit + motion.reaction);
    const Vec2 padding{stopping, stopping};
    bool available = true;
    // No other mover may stand in the pocket or coast into it while braking.
    for (auto other : index.query(exit.expanded(padding))) {
        if (other == mover)
            continue;
        const auto &moving = fleet.movers[other];
        const auto velocity = moving.moving() && !moving.operator_held ? moving.body.velocity : Vec2{};
        const auto coast = moving.body.position +
                           velocity * (length(velocity) / motion.acceleration_limit + motion.reaction);
        if (in_pocket(bodies[other], exit, pocket_depth_mm * length_scale_) ||
            swept_box_overlaps(moving.body.position, coast, moving.body.half_extents, pocket))
            available = false;
    }
    for (std::size_t k = 0; k < zones_.size(); ++k)
        if (k != j && zones_[k].exit && zones_[k].exit->area.overlaps(exit))
            available = false;
    return available;
}

void Traffic::protect_exits(const Requests &requests, Fleet &fleet, const PerTickSettings &motion,
                            const SpatialGrid &index, std::span<const Aabb> bodies, float reach,
                            const FloorPlan &floor) const {
    // Keep approaching traffic out of an admitted mover's exit pocket. Agents
    // already inside a pocket or junction may always leave; never trap an occupant.
    for (std::size_t j = 0; j < zones_.size(); ++j) {
        if (!zones_[j].exit)
            continue;
        const auto &exit = *zones_[j].exit;
        const auto pocket = box_body(exit.area);
        for (auto id :
             index.query({exit.area.min - Vec2{reach, reach}, exit.area.max + Vec2{reach, reach}})) {
            auto &m = fleet.movers[id];
            if ((fleet.controls[id] && fleet.controls[id]->zone == j) || id == exit.agent ||
                requests.occupied[id] || m.operator_held || !m.moving() || m.route.route().empty() ||
                in_pocket(bodies[id], exit.area, pocket_depth_mm * length_scale_))
                continue;
            const auto coast =
                m.body.position +
                m.body.velocity * (length(m.body.velocity) / motion.acceleration_limit + motion.reaction);
            const auto target = m.body.position + limited(m.route.route().front() - m.body.position, reach);
            if (!swept_box_overlaps(m.body.position, target, m.body.half_extents, pocket) &&
                !swept_box_overlaps(m.body.position, coast, m.body.half_extents, pocket))
                continue;
            fleet.stops[id].push_back(stop_before(m.body, exit.area));
            if (floor.zones()[j].corridor)
                m.coordination.corridor_waiting = true;
            else
                m.coordination.junction_waiting = true;
            m.coordination.exit_waiting = true;
        }
    }
}

std::optional<Aabb> Traffic::exit_space(const FloorPlan &floor, const Mover &m, const ZoneGeometry &shape,
                                        const PerTickSettings &motion) const {
    Body zone;
    zone.position = shape.center;
    zone.half_extents = shape.half_extents + floor.clearance();
    const Vec2 extent = zone.half_extents + m.body.half_extents;
    const Vec2 low = zone.position - extent, high = zone.position + extent;
    bool entered = false;
    Vec2 from = m.body.position;
    for (auto to : m.route.route()) {
        entered = entered || swept_box_overlaps(from, to, m.body.half_extents, zone);
        const bool outside = to.x < low.x || to.x > high.x || to.y < low.y || to.y > high.y;
        if (entered && outside) {
            // Find where the whole body first clears the Minkowski-expanded zone,
            // then reserve enough space to brake outside, capped by the route goal.
            const auto travel = to - from;
            float leave = 1;
            if (travel.x > 0)
                leave = std::min(leave, (high.x - from.x) / travel.x);
            if (travel.x < 0)
                leave = std::min(leave, (low.x - from.x) / travel.x);
            if (travel.y > 0)
                leave = std::min(leave, (high.y - from.y) / travel.y);
            if (travel.y < 0)
                leave = std::min(leave, (low.y - from.y) / travel.y);
            const auto cleared = from + travel * std::clamp(leave, 0.f, 1.f);
            const float braking_space =
                braking_distance(motion.speed, motion.acceleration_limit) + motion.scaled(clearance_mm);
            const auto end = cleared + limited(to - cleared, braking_space);
            const auto footprint = m.body.half_extents + floor.clearance();
            if (!floor.grid().clear(cleared, end, footprint))
                return std::nullopt;
            return Aabb{{std::min(cleared.x, end.x) - footprint.x, std::min(cleared.y, end.y) - footprint.y},
                        {std::max(cleared.x, end.x) + footprint.x, std::max(cleared.y, end.y) + footprint.y}};
        }
        from = to;
    }
    return std::nullopt;
}
} // namespace i4sim::detail
