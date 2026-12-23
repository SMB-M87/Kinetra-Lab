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
constexpr float refuge_margin_mm = 4;
constexpr float pocket_margin_mm = 6;
constexpr float cost_tolerance_mm = 0.01f;
bool inside(const Mover &mover, const Body &corridor) {
    return swept_box_overlaps(mover.body.position, mover.body.position, mover.body.half_extents, corridor);
}
constexpr float pocket_depth_mm = 0.01f;
bool in_pocket(Aabb body, Aabb pocket, float depth) {
    return body.overlaps(pocket.expanded({-depth, -depth}));
}
}

Traffic::Traffic(const FloorPlan &floor)
    : zones_(floor.zones().size()), junction_count_(floor.junction_count()) {
}

void Traffic::configure(const FloorPlan &floor, const PerTickSettings &motion) {
    stall_steps_ = motion.stall;
    retry_steps_ = motion.corridor_retry;
    stop_speed_ = motion.stop_speed;
    length_scale_ = motion.length_scale;
    route_ties_ = route_ties(motion.settings);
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

std::optional<std::size_t> Traffic::recovery_partner(std::size_t mover) const {
    for (const auto &zone : zones_)
        if (zone.recovery) {
            const auto &recovery = *zone.recovery;
            if (recovery.passing == mover && !recovery.yielded)
                return recovery.yielding;
            if (recovery.yielding == mover && recovery.yielded)
                return recovery.passing;
        }
    return std::nullopt;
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
        if (!zones_[j].recovery && tick >= zones_[j].retry_at) {
            start_corridor_recovery(floor, j, fleet, tick, index, corridor);
            if (zones_[j].recovery)
                ++fleet.timers.corridor_recoveries;
        }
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
        const float right = shape.vertical ? -backwards : backwards;
        const float first = route_ties_ == RouteTies::travel ? right : -1.f;
        for (float side : {first, -first}) {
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
            if (floor.closed_cell(floor.grid().cell(refuge)))
                continue;
            auto route = floor.grid().path(m.body.position, refuge, m.body.half_extents + floor.clearance(),
                                           route_ties_);
            if (route.empty() ||
                floor.crosses_closed(m.body.position, route, floor.closed_aisles_at(m.body.position)))
                continue;
            const auto partner = id == occupants[0] ? occupants[1] : occupants[0];
            const bool clear = refuge_clear(j, id, partner, route, fleet, index);
            const float cost = polyline_length(m.body.position, route);
            const float cost_tolerance = cost_tolerance_mm * length_scale_;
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
    for (std::size_t k = 0; k < zones_.size(); ++k)
        if (k != j && zones_[k].exit &&
            swept_path_overlaps(m.body.position, route, extent, box_body(zones_[k].exit->area)))
            return false;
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
    if (finite(yielding.body.position))
        recovery.route.advance(yielding.body.position, 1,
                               PassWithinReach<>{floor.grid(), yielding.body.half_extents,
                                                 waypoint_reach_mm * floor.length_scale(), route_ties_});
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
    waits_.clear();
    if (!motion.settings.junction_traffic && !motion.settings.corridor_traffic)
        return;
    const float reach = 2 * std::max(floor.cell_size().x, floor.cell_size().y) +
                        braking_distance(motion.speed, motion.acceleration_limit);
    const auto requests = find_requests(floor, fleet, motion, reach);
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
            if (m.goal_source == GoalKind::making_way || fleet.yields_to_cycle(i) || m.operator_held ||
                !m.moving() || m.route.route().empty())
                continue;
            Body zone;
            zone.position = shape.center;
            zone.half_extents = half;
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
        const auto slot = static_cast<std::size_t>(id);
        if (admission.agent == id && !zone.exit && exits[n] &&
            std::find(blocked.begin(), blocked.end(), id) == blocked.end())
            zone.exit = ExitReservation{id, *exits[n]};
        if (admission.agent == id || requests.occupied[slot] ||
            (fleet.controls[slot] && fleet.controls[slot]->zone == j))
            continue;
        auto half = shape.half_extents + floor.clearance();
        if (shape.corridor) {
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
        if (admission.agent)
            waits_.push_back({slot, static_cast<std::size_t>(*admission.agent)});
        for (const auto occupant : requests.occupants[j])
            waits_.push_back({slot, static_cast<std::size_t>(occupant)});
        mover.coordination.exit_waiting = std::find(blocked.begin(), blocked.end(), id) != blocked.end();
    }
}

bool Traffic::exit_free(std::size_t j, std::size_t mover, Aabb exit, const Fleet &fleet,
                        const PerTickSettings &motion, const SpatialGrid &index,
                        std::span<const Aabb> bodies) {
    const auto pocket = box_body(exit);
    const float stopping = motion.speed * (motion.speed / motion.acceleration_limit + motion.reaction);
    const Vec2 padding{stopping, stopping};
    bool available = true;
    const auto held_by = [&](std::size_t holder) {
        available = false;
        waits_.push_back({mover, holder});
    };
    for (auto other : index.query(exit.expanded(padding))) {
        if (other == mover)
            continue;
        const auto &moving = fleet.movers[other];
        const auto velocity = moving.moving() && !moving.operator_held ? moving.body.velocity : Vec2{};
        const auto coast = moving.body.position +
                           velocity * (length(velocity) / motion.acceleration_limit + motion.reaction);
        if (in_pocket(bodies[other], exit, pocket_depth_mm * length_scale_) ||
            swept_box_overlaps(moving.body.position, coast, moving.body.half_extents, pocket))
            held_by(other);
    }
    for (std::size_t k = 0; k < zones_.size(); ++k)
        if (k != j && zones_[k].exit && zones_[k].exit->area.overlaps(exit))
            held_by(static_cast<std::size_t>(zones_[k].exit->agent));
    return available;
}

void Traffic::protect_exits(const Requests &requests, Fleet &fleet, const PerTickSettings &motion,
                            const SpatialGrid &index, std::span<const Aabb> bodies, float reach,
                            const FloorPlan &floor) {
    for (std::size_t j = 0; j < zones_.size(); ++j) {
        if (!zones_[j].exit)
            continue;
        const auto &exit = *zones_[j].exit;
        const auto pocket = box_body(exit.area);
        for (auto id :
             index.query({exit.area.min - Vec2{reach, reach}, exit.area.max + Vec2{reach, reach}})) {
            auto &m = fleet.movers[id];
            const auto route = fleet.yields_to_cycle(id) ? fleet.yields[id]->route.route() : m.route.route();
            if ((fleet.controls[id] && fleet.controls[id]->zone == j) || id == exit.agent ||
                requests.occupied[id] || m.operator_held || !m.moving() || route.empty() ||
                in_pocket(bodies[id], exit.area, pocket_depth_mm * length_scale_))
                continue;
            const auto coast =
                m.body.position +
                m.body.velocity * (length(m.body.velocity) / motion.acceleration_limit + motion.reaction);
            const auto target = m.body.position + limited(route.front() - m.body.position, reach);
            if (!swept_box_overlaps(m.body.position, target, m.body.half_extents, pocket) &&
                !swept_box_overlaps(m.body.position, coast, m.body.half_extents, pocket))
                continue;
            fleet.stops[id].push_back(stop_before(m.body, exit.area));
            waits_.push_back({id, static_cast<std::size_t>(exit.agent)});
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
            if (!floor.grid().clear(cleared, end, footprint, route_ties(motion.settings)))
                return std::nullopt;
            return Aabb{{std::min(cleared.x, end.x) - footprint.x, std::min(cleared.y, end.y) - footprint.y},
                        {std::max(cleared.x, end.x) + footprint.x, std::max(cleared.y, end.y) + footprint.y}};
        }
        from = to;
    }
    return std::nullopt;
}
}
