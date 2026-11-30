#include "i4sim/simulation/detail/motion_step.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/detail/stall_detector.h"

#include <kinetra/simulation/steering.h>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

namespace i4sim::detail {
using namespace kinetra;
namespace {
/// Margin in millimeters beyond the steering reach within which borders are considered.
constexpr float border_search_margin_mm = 10;
/// How much wider, in millimeters on each side, a mover's border query is than the area it
/// needs: the borders it finds serve until the mover's area leaves the wider square, which
/// at the default 2 mm per step is at least 16 steps later.
constexpr float border_slack_mm = 32;
/// SAFETY STOP keeps a mover this far, in millimeters, from every neighbor: more than the
/// rounding of a position on the largest floor, so a stopped pair never counts as touching.
constexpr float safety_gap_mm = 0.05f;
/// The same for a border, which a mover may touch, as at a parking place against a wall, but
/// not cross: twice the rounding of a position on the largest floor.
constexpr float border_gap_mm = 0.001f;
/// Distance in millimeters within which a box counts as flush with an obstacle on one axis
/// although rounding put it slightly inside: it slides along without a stop.
constexpr float flush_mm = 0.001f;

/// The part of `move` that keeps a box at `offset` from an obstacle out of touch with it,
/// for `extent` the half extents of both combined. On each axis the box may come no closer
/// than `gap`, or than it is now when it is closer already. Where the move would
/// bring it that close on both axes at once, the component on the axis it reaches last is cut
/// at that point and the other is kept, so the box slides along the obstacle. A box that
/// already overlaps on both, as after a contact, only stops approaching on the axis it
/// overlaps least.
Vec2 clear_move(Vec2 offset, Vec2 move, Vec2 extent, float gap) {
    Vec2 limit;
    for (int axis = 0; axis < 2; ++axis) {
        const float distance = std::abs(axis == 0 ? offset.x : offset.y);
        const float touch = axis == 0 ? extent.x : extent.y;
        // The gap counts, unless the box is already closer on this axis, flush or nearly so:
        // then it may only come no closer. A box that overlaps on this axis, as one beside the
        // obstacle does, keeps the gap.
        float bound = touch + gap;
        if (distance < bound && distance >= touch - flush_mm)
            bound = distance;
        (axis == 0 ? limit.x : limit.y) = bound;
    }
    const bool inside_x = std::abs(offset.x) < limit.x, inside_y = std::abs(offset.y) < limit.y;
    if (inside_x && inside_y) {
        const bool x_axis = std::abs(offset.x) - extent.x >= std::abs(offset.y) - extent.y;
        float &along = x_axis ? move.x : move.y;
        if ((x_axis ? offset.x : offset.y) * along < 0)
            along = 0;
        return move;
    }
    // Slab test of the move against the region: the share of the move before it enters, and
    // the axis on which it enters last.
    float enter = 0, leave = 1;
    int entering = -1;
    for (int axis = 0; axis < 2; ++axis) {
        const float start = axis == 0 ? offset.x : offset.y, step = axis == 0 ? move.x : move.y;
        const float half = axis == 0 ? limit.x : limit.y;
        if (step == 0) {
            if (std::abs(start) >= half)
                return move;
            continue;
        }
        float first = (-half - start) / step, last = (half - start) / step;
        if (first > last)
            std::swap(first, last);
        if (first >= enter) {
            enter = first;
            entering = axis;
        }
        leave = std::min(leave, last);
    }
    if (enter >= leave || entering < 0)
        return move;
    (entering == 0 ? move.x : move.y) *= enter;
    return move;
}
/// What a mover is to RIGHT OF WAY at the start of a tick, from the coordination of the last
/// tick: on its own route, standing, or under another control (a traffic control, a wait at a
/// junction or corridor, a corridor retreat, a passing plan, a make-way trip). The first tick
/// has no controls yet.
StallMoverState right_of_way_state(const Fleet &fleet, std::size_t id) {
    const auto &m = fleet.movers[id];
    if (!m.moving() || m.held)
        return StallMoverState::standing;
    const auto &coord = m.coordination;
    if (m.goal == GoalKind::making_way || (id < fleet.controls.size() && fleet.controls[id]) ||
        m.route.empty() || coord.junction_waiting || coord.exit_waiting || coord.corridor_waiting ||
        coord.corridor_retreating || coord.passing)
        return StallMoverState::busy;
    return StallMoverState::observed;
}

/// Whether two unrotated boxes lie apart or only touch, so that collide() finds no
/// penetration. For such boxes collide() computes each axis's overlap as below, and its
/// penetration is the smaller one, so it can be positive only when both are; this skips it,
/// with its validation of both bodies, for the near borders and the neighbors that do not
/// overlap, as kinetra::priority_steer() does. Any other pair is left to collide().
bool apart(const Body &a, const Body &b) {
    if (a.shape != Shape::box || b.shape != Shape::box || a.angle != 0 || b.angle != 0)
        return false;
    const float overlap_x = a.half_extents.x + b.half_extents.x - std::abs(b.position.x - a.position.x);
    const float overlap_y = a.half_extents.y + b.half_extents.y - std::abs(b.position.y - a.position.y);
    return overlap_x <= 0 || overlap_y <= 0;
}
} // namespace

void MotionStep::end_right_of_way(Fleet &fleet, std::uint64_t tick, EventLog &log) {
    clearing_.clear();
    if (!right_of_way_stepped_)
        return;
    for (std::size_t i = 0; i < fleet.movers.size(); ++i)
        if (right_of_way_.granted(i)) {
            fleet.movers[i].coordination.right_of_way = false;
            if (log.recording())
                log.add({.tick = tick, .kind = EventKind::right_of_way_ended, .movers = {i, 0}});
        }
    right_of_way_.clear();
    right_of_way_stepped_ = false;
}

void MotionStep::update_right_of_way(Goals &goals) {
    const auto &fleet = goals.fleet;
    auto record = [&](EventKind kind, std::size_t mover, std::size_t pusher) {
        if (goals.log.recording())
            goals.log.add({.tick = goals.tick, .kind = kind, .movers = {mover, pusher}});
    };
    if (!goals.motion.settings.right_of_way || !supports_right_of_way(goals.motion.settings.profile)) {
        end_right_of_way(goals.fleet, goals.tick, goals.log);
        return;
    }
    auto &movers = stall_movers_;
    // Assigned into last tick's entries, so assign_valid() moves each body.
    movers.resize(fleet.movers.size());
    for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
        const auto &m = fleet.movers[i];
        auto &observed = movers[i];
        assign_valid(observed.body, m.body);
        observed.target = m.route.empty() ? m.body.position : m.route.front();
        observed.destination = m.destination;
        observed.no_progress = fleet.progress[i].no_progress;
        observed.state = right_of_way_state(fleet, i);
    }
    right_of_way_stepped_ = true;
    for (const auto &event :
         right_of_way_.step(movers, stall_observation(goals.motion), {goals.motion.right_of_way}, goals.tick))
        record(event.kind == RightOfWayEvent::Kind::granted ? EventKind::right_of_way_granted
                                                            : EventKind::right_of_way_ended,
               event.mover, event.neighbor.value_or(0));
    // The neighbor of a head-on holder steps aside and back until it clears the holder's leg:
    // avoiding a fixed body alone, as the others do, only stops it, nose to nose.
    clearing_.assign(fleet.movers.size(), std::nullopt);
    for (std::size_t i = 0; i < fleet.movers.size(); ++i)
        if (const auto grant = right_of_way_.grant(i); grant && grant->reason == StallReason::opposing_mover)
            clearing_[grant->neighbor] =
                clearing_direction(movers, i, grant->neighbor, stall_observation(goals.motion));
}

void MotionStep::run(Goals &goals, Production &production) {
    auto &fleet = goals.fleet;
    const auto &motion = goals.motion;
    // With coordination on, every route is prepared before coordination reads them.
    const bool prepare_together = (motion.settings.junction_traffic && goals.floor.junction_count() > 0) ||
                                  (motion.settings.corridor_traffic && goals.floor.corridor_count() > 0) ||
                                  (PredictivePassing::enabled(motion.settings) && fleet.movers.size() > 1);
    // Decided from the state the last tick left, before any route preparation of this tick.
    update_right_of_way(goals);
    if (prepare_together)
        for (std::size_t i = 0; i < fleet.movers.size(); ++i)
            follow_route(goals, i);
    avoidance_limited_ = 0;
    if (aided_ != AidedMovers::none)
        aids_.assign(fleet.movers.size(), std::nullopt);
    auto &snapshot = snapshot_;
    auto &boxes = boxes_;
    snapshot.resize(fleet.movers.size());
    boxes.clear();
    for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
        const auto &m = fleet.movers[i];
        auto &body = snapshot[i];
        assign_body(body, m.body);
        if (m.held || !m.moving()) {
            body.motion = Motion::fixed;
            body.velocity = {};
        } else if (right_of_way_.granted(i)) {
            // The others stop counting on it to make room: Reciprocal's agents take the whole
            // avoidance instead of half, and Improved's steering avoids it as a standing body.
            // It still avoids them itself.
            body.motion = Motion::fixed;
        }
        boxes.push_back(box_of(i, m.body));
    }
    // The floor, and so its cell size, belongs to the simulation; the check keeps the index
    // right should a step ever move to another floor.
    const float cell = std::max(goals.floor.cell_size().x, goals.floor.cell_size().y);
    if (!index_ || index_cell_ != cell) {
        index_.emplace(cell);
        index_cell_ = cell;
    }
    auto &index = *index_;
    index.rebuild(boxes);
    // The valid bodies of the last tick stay, each to be assigned when this tick first reads it.
    ++run_;
    valid_snapshot_.resize(snapshot.size());
    valid_agents_.resize(snapshot.size());
    valid_in_.resize(snapshot.size());
    // Corridor recovery and passing claim movers first; admission then skips their zones.
    Traffic::begin_tick(fleet);
    // begin_tick() cleared every mover's flag, which only a grant sets again.
    if (right_of_way_stepped_)
        for (std::size_t i = 0; i < fleet.movers.size(); ++i)
            fleet.movers[i].coordination.right_of_way = right_of_way_.granted(i);
    if (motion.settings.corridor_traffic)
        goals.traffic.recover_corridors(goals.floor, fleet, goals.tick, index);
    goals.passing.coordinate(goals.floor, fleet, motion, goals.tick, goals.log);
    goals.traffic.admit(goals.floor, fleet, motion, index, boxes);
    for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
        auto &m = fleet.movers[i];
        if (!m.product)
            ++m.idle_ticks;
        if (m.held || !m.moving())
            continue;
        if (!prepare_together && !follow_route(goals, i))
            continue;
        surroundings(goals, i, snapshot, index, around_, ids_);
        const auto &around = around_;
        const auto &control = fleet.controls[i];
        // Admission runs after route preparation and can reserve a new exit.
        const bool make_way_stop =
            m.goal == GoalKind::making_way && !MakeWay::traffic_clear(goals, m, m.route);
        const auto clearing =
            i < clearing_.size() && !control && !make_way_stop ? clearing_[i] : std::nullopt;
        const auto target = make_way_stop ? m.body.position
                            : control     ? control->target
                            : clearing    ? m.body.position + *clearing * (motion.speed * motion.horizon)
                                          : m.route.front();
        const bool arrival =
            !clearing && (make_way_stop || (control ? control->arrival : m.route.size() == 1));
        choose_acceleration(goals, m, snapshot[i], around, target, arrival);
        integrate(goals, production, i, around, make_way_stop || control.has_value());
    }
    resolve_contacts(goals);
}

bool MotionStep::follow_route(Goals &goals, std::size_t i) {
    auto &m = goals.fleet.movers[i];
    auto &tracking = goals.fleet.progress[i];
    if (m.held || !m.moving())
        return false;
    // Congestion includes this mover's footprint; it is not evidence that
    // its route is obstructed. Replan only after sustained lack of progress.
    const bool temporary = m.goal == GoalKind::making_way;
    if (!temporary && !m.detour && ++tracking.replan >= goals.motion.replan &&
        tracking.no_progress >= goals.motion.obstruction) {
        auto route = plan_route(goals.floor, goals.fleet, goals.motion, i, m.destination);
        if (!route.empty()) {
            m.route = std::move(route);
            tracking.best_remaining = route_remaining(m.body.position, m.route);
        }
        tracking.replan = 0;
    }
    if (m.route.empty()) {
        goals.set(m, m.destination);
        if (m.lifecycle == MoverLifecycle::unreachable)
            return false;
    }
    if (++tracking.no_progress >=
            goals.motion.stall + std::min(recovery_backoff_limit, tracking.recovery_attempts) *
                                     goals.motion.recovery_backoff &&
        goals.motion.settings.recovery && !temporary) {
        recover_route(goals.floor, goals.fleet, i);
        ++tracking.recovery_attempts;
    }
    while (m.route.size() > 1 && distance(m.body.position, m.route.front()) < waypoint_reach_mm &&
           goals.floor.grid().clear(m.body.position, m.route[1], m.body.half_extents) &&
           (!temporary || MakeWay::shortcut_clear(goals, m, std::span(m.route).subspan(1))))
        m.route.erase(m.route.begin());
    return true;
}

void MotionStep::surroundings(const Goals &goals, std::size_t i, const std::vector<Body> &snapshot,
                              const SpatialGrid &index, Surroundings &around, std::vector<std::size_t> &ids) {
    const auto &fleet = goals.fleet;
    const auto &motion = goals.motion;
    const auto &m = fleet.movers[i];
    around.neighbors.clear();
    around.neighbor_ids.clear();
    around.agents.clear();
    around.edges.clear();
    around.border_ids.clear();
    const float reach =
        length(m.body.half_extents) + goals.floor.mover_max_extent() * 2 + 2 * motion.speed * motion.horizon;
    around.reach = reach;
    index.query({m.body.position - Vec2{reach, reach}, m.body.position + Vec2{reach, reach}}, ids);
    for (auto id : ids)
        if (id != i) {
            // Validated once a tick, the neighbors need no validation in steering. From tick to
            // tick a body changes in its motion only, which is then all assign_valid() checks.
            auto &valid = valid_snapshot_[id];
            if (valid_in_[id] != run_) {
                assign_valid(valid, snapshot[id]);
                valid_in_[id] = run_;
            }
            around.neighbors.push_back(valid);
            around.neighbor_ids.push_back(id);
            if (motion.settings.profile == SteeringProfile::reciprocal) {
                // Movers stopped by traffic do not cooperate: the others avoid them alone.
                const auto &other = snapshot[id];
                around.agents.push_back({id, other.position, other.velocity, bounding_radius(other),
                                         other.motion != Motion::fixed &&
                                             !fleet.movers[id].coordination.junction_waiting &&
                                             !fleet.movers[id].coordination.corridor_waiting,
                                         other.half_extents});
            }
        }
    // A border within `limit` of the mover has its bounding box within `limit` too, so the
    // index skips only borders the distance test would reject, and returns the others in
    // ascending order, as the loop over every border did.
    const float limit = length(m.body.half_extents) + motion.speed * motion.horizon + border_search_margin_mm;
    around.border_limit = limit;
    const auto borders = goals.floor.borders();
    if (steering_borders_.size() <= i)
        steering_borders_.resize(i + 1);
    borders_in(goals.floor, steering_borders_[i],
               {m.body.position - Vec2{limit, limit}, m.body.position + Vec2{limit, limit}}, ids);
    for (auto id : ids) {
        const auto &edge = borders[id];
        if (distance_to_segment(m.body.position, edge.start, edge.end) <= limit) {
            around.edges.push_back(edge);
            around.border_ids.push_back(id);
        }
    }
    if (i < fleet.stops.size())
        around.edges.insert(around.edges.end(), fleet.stops[i].begin(), fleet.stops[i].end());
}

void MotionStep::choose_acceleration(const Goals &goals, Mover &m, const Body &start,
                                     const Surroundings &around, Vec2 target, bool arrival) {
    const auto &motion = goals.motion;
    const PrioritySteering settings{
        .max_speed = motion.speed,
        .max_acceleration = motion.force,
        .arrival_radius = length(m.body.half_extents * 2) * 0.45f,
        .border_distance = border_distance_mm,
        .border_strength = motion.border_strength,
        .border_lookahead = motion.border_lookahead,
        .prediction_steps = int(std::ceil(motion.horizon)),
        .prediction_step = 1,
        .safety_multiplier = 1.025f,
        .response_time = motion.response_time,
        .push_acceleration = motion.push_acceleration,
    };
    // Validated once for the three steering calls below, as the neighbors are.
    const auto index = goals.fleet.index(m);
    auto &agent = valid_agents_[index];
    assign_valid(agent, m.body);
    MoverAids *aids = nullptr;
    if (aided_ == AidedMovers::all || (aided_ == AidedMovers::selected && aided_mover_ == index)) {
        aids = &aids_[index].emplace();
        aids->position = m.body.position;
        aids->range = around.reach;
        aids->border_range = around.border_limit;
        aids->movers = around.neighbor_ids;
        aids->borders = around.border_ids;
    }
    // The neighbor of a solver's encounter, by its index in the span the solver took.
    const auto encounter = [&](const kinetra::Encounter &found, std::size_t neighbor) {
        return MoverEncounter{neighbor, found.time, found.agent, found.other};
    };
    // Only Original moves by priority steering's acceleration; the other profiles take its
    // collision force alone, unless a view shows the rest or the aids need its wanted velocity.
    if (diagnose_forces_ || aids || motion.settings.profile == SteeringProfile::original)
        m.forces = priority_steer(agent, target, around.neighbors, around.edges, settings, arrival);
    else {
        m.forces = {};
        m.forces.collision = overlap_recovery(agent, around.neighbors, motion.push_acceleration);
    }
    if (aids) {
        aids->wanted = m.forces.desired;
        if (motion.settings.profile == SteeringProfile::original && m.forces.encounter)
            aids->encounter =
                encounter(*m.forces.encounter, around.neighbor_ids[m.forces.encounter->neighbor]);
    }
    if (motion.settings.profile == SteeringProfile::original)
        return;
    Steering recovery;
    recovery.max_speed = motion.speed;
    recovery.max_acceleration = motion.force;
    recovery.response_time = motion.response_time;
    recovery.slow_radius = arrival ? settings.arrival_radius : 3;
    recovery.stop_radius = 0.01f;
    recovery.lookahead = motion.horizon;
    recovery.clearance = clearance_mm;
    recovery.rectangular_clearance = true;
    recovery.travel_speed = motion.travel_speed;
    bool avoidance_limited = false;
    if (motion.settings.profile == SteeringProfile::reciprocal) {
        AvoidanceSettings avoidance;
        avoidance.max_speed = motion.speed;
        avoidance.max_acceleration = motion.force;
        avoidance.horizon = motion.horizon;
        avoidance.clearance = recovery.clearance;
        avoidance.overlap_horizon = motion.reaction;
        avoidance.passing_bias = motion.passing_bias;
        // steer_forces() returns steer()'s acceleration bit for bit, and with it the wanted
        // velocity of the aids.
        if (aids) {
            const auto seek = kinetra::steer_forces(start, target, {}, recovery);
            m.forces.seek = seek.acceleration;
            aids->wanted = seek.desired;
        } else {
            m.forces.seek = kinetra::steer(start, target, {}, recovery);
        }
        const auto preferred = start.velocity + m.forces.seek;
        // i4sim velocities and accelerations are per step: one control step is dt = 1.
        const kinetra::AvoidanceAgent self{index, start.position,    start.velocity, bounding_radius(start),
                                           true,  start.half_extents};
        const auto result = avoid_collisions(self, preferred, around.agents, 1, avoidance);
        if (aids)
            if (const auto contact = kinetra::first_contact(self, around.agents, avoidance))
                aids->encounter = encounter(*contact, std::size_t(around.agents[contact->neighbor].id));
        m.forces.acceleration = result.acceleration;
        m.forces.predictive = result.acceleration - m.forces.seek;
        avoidance_limited = !result.feasible;
    } else if (motion.settings.profile == SteeringProfile::experimental_rvo) {
        m.forces.acceleration = tangent_steer(m.body, target, plain_neighbors(around), motion.speed,
                                              motion.force, motion.horizon, arrival, motion.response_time);
    } else if (aids) {
        // The same acceleration as steer(), with the encounter and the wanted velocity.
        const auto steered = kinetra::steer_forces(agent, target, around.neighbors, recovery);
        m.forces.acceleration = steered.acceleration;
        aids->wanted = steered.desired;
        if (steered.encounter)
            aids->encounter = encounter(*steered.encounter, around.neighbor_ids[steered.encounter->neighbor]);
    } else {
        m.forces.acceleration = kinetra::steer(agent, target, around.neighbors, recovery);
    }
    if (length(m.forces.collision) > 0)
        m.forces.acceleration = limited(m.forces.collision, motion.force);
    const auto acceleration = m.forces.acceleration;
    m.forces.acceleration = constrain_borders(agent, acceleration, around.edges, settings);
    m.forces.border = m.forces.acceleration - acceleration;
    if (motion.settings.profile == SteeringProfile::reciprocal &&
        (avoidance_limited || length(m.forces.collision) > 0 || length(m.forces.border) > 0.00001f))
        ++avoidance_limited_;
}

const std::vector<Body> &MotionStep::plain_neighbors(const Surroundings &around) {
    plain_neighbors_.clear();
    for (const auto &neighbor : around.neighbors)
        plain_neighbors_.push_back(neighbor.body());
    return plain_neighbors_;
}

void MotionStep::integrate(Goals &goals, Production &production, std::size_t i, const Surroundings &around,
                           bool controlled) {
    auto &m = goals.fleet.movers[i];
    auto &tracking = goals.fleet.progress[i];
    m.body.acceleration = m.forces.acceleration;
    m.body.velocity = limited(m.body.velocity + m.body.acceleration, goals.motion.speed);
    if (goals.motion.settings.safety_stop) {
        std::optional<std::size_t> blocker;
        // The move as advance() makes it below, with what earlier moves left over.
        const Vec2 wanted = m.body.velocity + tracking.carry;
        const auto move = safe_move(goals, i, wanted, around, blocker);
        if (length(wanted - move) > goals.motion.negligible_cut) {
            if (stopped_until_.size() < goals.fleet.movers.size())
                stopped_until_.resize(goals.fleet.movers.size());
            // A stop that went on in the last tick continues; one after a free tick starts.
            if (stopped_until_[i] != goals.tick) {
                ++safety_stops_;
                if (goals.log.recording()) {
                    SimulationEvent event{.tick = goals.tick, .kind = EventKind::safety_stop};
                    const auto movers = goals.fleet.movers.size();
                    event.border = blocker && *blocker >= movers;
                    event.movers = {i, blocker ? (event.border ? *blocker - movers : *blocker) : i};
                    goals.log.add(event);
                }
            }
            stopped_until_[i] = goals.tick + 1;
            ++safety_stop_ticks_;
        }
        // The mover brakes at once, harder than its force allows, as a safety stop does. The
        // cut move is the whole move: nothing is left over for the next one.
        if (move != wanted) {
            m.body.velocity = move;
            tracking.carry = {};
        }
    }
    const auto before = m.body.position;
    // A slow approach moves less in a step than a float position can hold, at a fine step less
    // than half the spacing of floats above 4096 mm: added on its own, such a move is lost,
    // and the mover stands still short of its goal. advance() keeps what the sum drops.
    advance(m.body.position, m.body.velocity, tracking.carry);
    const float moved = distance(before, m.body.position);
    m.distance += moved;
    if (m.product)
        production.add_distance(*m.product, moved);
    const float remaining = route_remaining(m.body.position, m.route);
    // Arrival slows continuously; a fixed 2 mm threshold would classify
    // the final approach as stalled even while it is still converging.
    const float progress_step = std::clamp(remaining * progress_step_fraction, 0.001f, 2.f);
    if (remaining + progress_step < tracking.best_remaining) {
        tracking.best_remaining = remaining;
        tracking.no_progress = 0;
    }
    if (m.product)
        ++m.transport_ticks;
    // A live reservation can enclose the brake target. Finish braking at the
    // current position without snapping into the invalidated route.
    if (controlled && tracking.make_way_braking && length(m.body.velocity) < goals.motion.stop_speed) {
        m.destination = m.body.position;
        m.body.velocity = {};
        m.body.acceleration = {};
        m.lifecycle = MoverLifecycle::idle;
        m.route.clear();
        return;
    }
    // Snap to the destination once the mover is there, slow, and the snap touches nothing.
    if (!controlled && m.route.size() == 1 &&
        distance(m.body.position, m.destination) < arrival_distance_mm &&
        length(m.body.velocity) < goals.motion.stop_speed &&
        goals.floor.grid().clear(m.body.position, m.destination, m.body.half_extents) && [&] {
            Body parked = m.body;
            parked.position = m.destination;
            auto touches = [&](const Body &other) {
                const auto contact = collide(parked, other);
                return contact && contact->penetration > 0;
            };
            // SAFETY STOP stops short of the gap, so the snap closes it; it only checks that
            // the place touches no neighbor where that one stands now.
            if (goals.motion.settings.safety_stop)
                return std::none_of(around.neighbor_ids.begin(), around.neighbor_ids.end(),
                                    [&](std::size_t id) { return touches(goals.fleet.movers[id].body); });
            return std::none_of(around.neighbors.begin(), around.neighbors.end(), touches);
        }()) {
        m.body.position = m.destination;
        m.body.velocity = {};
        m.body.acceleration = {};
        tracking.carry = {};
        m.lifecycle = MoverLifecycle::idle;
        if (m.goal == GoalKind::manual)
            m.goal = GoalKind::automatic;
        m.route.clear();
    }
}

Vec2 MotionStep::safe_move(const Goals &goals, std::size_t i, Vec2 move, const Surroundings &around,
                           std::optional<std::size_t> &blocker) const {
    const auto &movers = goals.fleet.movers;
    // Movers are unrotated boxes, so a box is its position and half extents.
    const Vec2 center = movers[i].body.position, half = movers[i].body.half_extents;
    const auto borders = goals.floor.borders();
    // An obstacle farther than the move and the gap on either axis cannot be reached in this
    // tick; most are, so the test skips them first.
    const float reach = std::max(std::abs(move.x), std::abs(move.y)) + safety_gap_mm;
    // Each obstacle cuts the move or a component of it. A cut can turn the move toward an
    // obstacle tested before, so the tests repeat until nothing changes, and a move still
    // changing after a few rounds becomes no move, which is always safe.
    auto clip = [&](Vec2 wanted, std::optional<std::size_t> &by) {
        for (int round = 0; round < 4; ++round) {
            bool changed = false;
            auto keep_clear = [&](Vec2 position, Vec2 extents, std::size_t id, float gap) {
                const Vec2 offset = center - position, extent = half + extents;
                if (std::abs(offset.x) - extent.x > reach || std::abs(offset.y) - extent.y > reach)
                    return;
                const auto next = clear_move(offset, wanted, extent, gap);
                if (next != wanted) {
                    wanted = next;
                    by = id;
                    changed = true;
                }
            };
            // Every neighbor where it stands now: those that moved this tick at their new place.
            for (const auto id : around.neighbor_ids)
                keep_clear(movers[id].body.position, movers[id].body.half_extents, id, safety_gap_mm);
            for (const auto id : around.border_ids) {
                const auto &edge = borders[id];
                keep_clear((edge.start + edge.end) / 2,
                           {std::abs(edge.end.x - edge.start.x) / 2, std::abs(edge.end.y - edge.start.y) / 2},
                           movers.size() + id, border_gap_mm);
            }
            if (!changed)
                return wanted;
        }
        return Vec2{};
    };
    const auto whole = clip(move, blocker);
    if (whole == move)
        return move;
    // Where a corner meets the move on both axes at once, which axis to cut is a guess that
    // can stop a mover that one axis alone would take past: of the cut move and the move along
    // each axis, the one that goes farthest in the wanted direction wins.
    auto best = whole;
    for (const Vec2 along : {Vec2{move.x, 0}, Vec2{0, move.y}}) {
        std::optional<std::size_t> by;
        const auto candidate = clip(along, by);
        if (dot(candidate, move) > dot(best, move)) {
            best = candidate;
            if (by)
                blocker = by;
        }
    }
    return best;
}

Aabb MotionStep::box_of(std::size_t mover, const Body &body) {
    // The bounds of a box depend on its position, extents and angle alone: a mover that stands
    // still keeps them from tick to tick. Other shapes are not remembered.
    if (body.shape != Shape::box)
        return bounds(body);
    // An unrotated box's axes are exactly (1, 0) and (-0, 1), so kinetra::bounds() projects
    // its half extents unchanged: the box is its position plus and minus them, bit for bit.
    if (body.angle == 0)
        return {body.position - body.half_extents, body.position + body.half_extents};
    if (boxes_of_.size() <= mover)
        boxes_of_.resize(mover + 1);
    auto &known = boxes_of_[mover];
    if (!known.valid || known.position != body.position || known.half_extents != body.half_extents ||
        known.angle != body.angle) {
        known = {true, body.position, body.half_extents, body.angle, bounds(body)};
    }
    return known.box;
}

const std::vector<std::size_t> &MotionStep::candidates(const FloorPlan &floor, BorderCandidates &known,
                                                       Aabb area, std::vector<std::size_t> &exact) {
    if (known.covers(area))
        return known.ids;
    const Vec2 slack{border_slack_mm, border_slack_mm};
    const Aabb wide{area.min - slack, area.max + slack};
    try {
        floor.border_index().query(wide, known.ids);
    } catch (const std::invalid_argument &) {
        // A square the index rejects only for its size: the exact query then decides, and
        // throws as it did for an area it rejects too.
        known.valid = false;
        floor.border_index().query(area, exact);
        return exact;
    }
    known.valid = true;
    known.wide = wide;
    return known.ids;
}

void MotionStep::borders_in(const FloorPlan &floor, BorderCandidates &known, Aabb area,
                            std::vector<std::size_t> &result) {
    const auto &from = candidates(floor, known, area, result);
    if (&from == &result)
        return;
    // The index returns exactly the boxes that overlap a query, so the wider square's borders
    // whose boxes overlap `area` are the ones a query of `area` returns, in the same order.
    const auto boxes = floor.border_boxes();
    result.clear();
    for (const std::size_t id : from)
        if (boxes[id].overlaps(area))
            result.push_back(id);
}

void MotionStep::list_borders(const FloorPlan &floor, std::size_t mover, NearBorders &near) {
    near.borders.clear();
    const auto borders = floor.borders();
    // The index returns the borders in ascending order, as a loop over every border would.
    borders_in(floor, contact_borders_[mover], near.area(), ids_);
    for (const std::size_t j : ids_)
        if (distance_to_segment(near.position, borders[j].start, borders[j].end) <= near.reach)
            near.borders.push_back(j);
    near.listed = true;
}

const std::vector<std::pair<std::size_t, std::size_t>> &
MotionStep::overlapping_pairs(const std::vector<Aabb> &boxes, bool finite_boxes) {
    auto &pairs = pairs_;
    pairs.clear();
    const std::size_t count = boxes.size();
    // A nonfinite box breaks the order the sweep relies on; every pair is tested then.
    if (!finite_boxes) {
        for (std::size_t i = 0; i < count; ++i)
            for (std::size_t j = i + 1; j < count; ++j)
                if (boxes[i].overlaps(boxes[j]))
                    pairs.emplace_back(i, j);
        return pairs;
    }
    // Movers sorted by the left edge of their box. Last tick's order is nearly right, as
    // movers move little in one tick, so an insertion sort costs about one comparison each.
    auto &order = sweep_order_;
    if (order.size() != count) {
        order.resize(count);
        std::iota(order.begin(), order.end(), std::size_t{0});
    }
    for (std::size_t a = 1; a < count; ++a) {
        const std::size_t id = order[a];
        const float left = boxes[id].min.x;
        std::size_t b = a;
        for (; b > 0 && boxes[order[b - 1]].min.x > left; --b)
            order[b] = order[b - 1];
        order[b] = id;
    }
    // A box overlaps on x exactly the boxes that start after its left edge and no later than
    // its right edge, since every box ends at or after it starts; overlaps() decides the rest.
    for (std::size_t a = 0; a < count; ++a) {
        const auto &box = boxes[order[a]];
        for (std::size_t b = a + 1; b < count && boxes[order[b]].min.x <= box.max.x; ++b)
            if (box.overlaps(boxes[order[b]]))
                pairs.push_back(std::minmax(order[a], order[b]));
    }
    std::sort(pairs.begin(), pairs.end());
    return pairs;
}

void MotionStep::resolve_contacts(Goals &goals) {
    auto &movers = goals.fleet.movers;
    const auto walls = goals.floor.border_walls();
    const auto borders = goals.floor.borders();
    const auto border_boxes = goals.floor.border_boxes();
    // Count contacts before correction and resolve each unordered pair once.
    // Pairs are found in ascending order, every mover pair (i, j > i) before i's borders
    // (i, movers + j), so `current` is sorted without sorting and `contacts_` can be searched.
    auto &current = current_;
    current.clear();
    // Pairs are found on the bodies as integrated, so resolving one pair never changes which
    // pairs follow. Until a contact is resolved every mover's body is exactly that, and most
    // ticks resolve none, so the bodies are copied only before the first contact moves one.
    const std::size_t count = movers.size();
    auto &integrated = integrated_;
    auto &boxes = contact_boxes_;
    integrated.clear();
    boxes.clear();
    auto body = [&](std::size_t k) -> const Body & {
        return integrated.empty() ? movers[k].body : integrated[k];
    };
    auto keep_integrated = [&] {
        if (integrated.empty())
            for (const auto &m : movers)
                integrated.push_back(m.body);
    };
    bool finite_boxes = true;
    for (std::size_t i = 0; i < count; ++i) {
        boxes.push_back(box_of(i, movers[i].body));
        finite_boxes = finite_boxes && finite(boxes.back().min) && finite(boxes.back().max);
    }
    const auto &pairs = overlapping_pairs(boxes, finite_boxes);
    for (auto &m : movers)
        m.contacting = false;
    auto contact = [&](std::size_t a, std::size_t b) {
        movers[a].contacting = true;
        if (b < movers.size())
            movers[b].contacting = true;
        current.emplace_back(a, b);
        ++contact_ticks_;
        if (!std::binary_search(contacts_.begin(), contacts_.end(), std::pair{a, b})) {
            ++collisions_;
            if (goals.log.recording()) {
                SimulationEvent event{.tick = goals.tick, .kind = EventKind::contact};
                event.border = b >= movers.size();
                event.movers = {a, event.border ? b - movers.size() : b};
                event.passing =
                    movers[a].coordination.passing || (!event.border && movers[b].coordination.passing);
                goals.log.add(event);
            }
        }
        ++movers[a].collision_ticks;
    };
    auto border_contact = [&](std::size_t i, std::size_t j) {
        if (auto c = collide(body(i), walls[j]); c && c->penetration > 0.0011f) {
            // The thin collision proxy extends 0.001 mm into free space;
            // touching that artificial skin is not a physical wall contact.
            c->penetration -= 0.001f;
            keep_integrated();
            contact(i, movers.size() + j);
            if (!movers[i].held) {
                // resolve_contact() takes both bodies to change; the floor's wall stays as it is.
                Body wall = walls[j];
                resolve_contact(movers[i].body, wall, *c);
                // The contact set the position: what its moves left over belongs to the old one.
                goals.fleet.progress[i].carry = {};
            }
        }
    };
    if (near_.size() < count)
        near_.resize(count);
    if (contact_borders_.size() < count)
        contact_borders_.resize(count);
    std::size_t next = 0;
    for (std::size_t i = 0; i < count; ++i) {
        for (; next < pairs.size() && pairs[next].first == i; ++next) {
            const std::size_t j = pairs[next].second;
            if (!apart(body(i), body(j)))
                if (auto c = collide(body(i), body(j)); c && c->penetration > 0) {
                    keep_integrated();
                    contact(i, j);
                    ++movers[j].collision_ticks;
                    auto &a = movers[i].body;
                    auto &b = movers[j].body;
                    // Held and parked movers are immovable: only the moving one is pushed out.
                    if (movers[i].held || !movers[i].moving())
                        a.motion = Motion::fixed;
                    if (movers[j].held || !movers[j].moving())
                        b.motion = Motion::fixed;
                    resolve_contact(a, b, *c);
                    goals.fleet.progress[i].carry = goals.fleet.progress[j].carry = {};
                    a.motion = b.motion = Motion::controlled;
                }
        }
        // A border reaches collide() when it is not apart() from the mover, its box overlaps
        // the mover's area and its segment lies within reach. The borders are the floor's and
        // never change, so a mover that stands still, as parked and processing ones do, has
        // those that pass the last two tests listed in its second tick at a place and skips
        // the search from then on. For a mover that moved, listing them costs more than the
        // contact tests: apart() first rejects nearly every candidate of its wider square,
        // and the other two tests then decide as the list would, so the same borders follow,
        // in the same ascending order.
        // By value: body(i) is movers[i].body until a contact of this tick moves it.
        const Vec2 position = body(i).position, half_extents = body(i).half_extents;
        auto &near = near_[i];
        const bool same_extents = near.valid && near.half_extents == half_extents;
        if (same_extents && near.position == position) {
            if (!near.listed)
                list_borders(goals.floor, i, near);
            for (const std::size_t j : near.borders)
                if (!apart(body(i), walls[j]))
                    border_contact(i, j);
            continue;
        }
        if (!same_extents) {
            // The margin covers the rounding of the distance to a segment.
            near.half_extents = half_extents;
            near.reach = length(half_extents) + .01f;
            near.limit = near.reach + border_search_margin_mm;
        }
        near.valid = true;
        near.listed = false;
        near.position = position;
        const Aabb area = near.area();
        // covers() is asked here first, inline: for a mover that moved it nearly always holds,
        // and the call of candidates() costs more than the walk over the few borders it finds.
        auto &known = contact_borders_[i];
        const auto &near_candidates =
            known.covers(area) ? known.ids : candidates(goals.floor, known, area, ids_);
        for (const std::size_t j : near_candidates)
            if (!apart(body(i), walls[j]) && border_boxes[j].overlaps(area) &&
                distance_to_segment(position, borders[j].start, borders[j].end) <= near.reach)
                border_contact(i, j);
    }
    // The swap keeps both buffers' storage for the next tick.
    std::swap(contacts_, current);
}
} // namespace i4sim::detail
