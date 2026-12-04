#include "i4sim/simulation/detail/mover_steering.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <kinetra/simulation/avoidance.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/steering.h>

#include <algorithm>
#include <cmath>
#include <ranges>
#include <span>

namespace i4sim::detail {
using namespace kinetra;
namespace {
/// The border correction counts as acting, so that Reciprocal's avoidance counts as limited,
/// above this many float epsilons of the larger of the two accelerations it compares: a
/// rounding guard on their difference, which rounding alone leaves nonzero. The largest power of
/// two whose guard at the default acceleration limit, 0.6 mm per step squared, stays within the
/// former absolute guard of 0.00001 mm per step squared: 9.2e-6.
constexpr float border_correction_epsilons = 128;
} // namespace

void ChooseTarget::run(MoverStep &step) const {
    const auto &tick = step.tick;
    const auto &goals = tick.goals;
    const auto &motion = goals.motion;
    const std::size_t i = step.mover;
    const auto &m = goals.fleet.movers[i];
    const auto &control = goals.fleet.controls[i];
    // Admission runs after route preparation and can reserve a new exit.
    const bool make_way_stop =
        m.goal_source == GoalKind::making_way && !MakeWay::traffic_clear(goals, m, m.route.route());
    const auto clearing =
        i < tick.clearing.size() && !control && !make_way_stop ? tick.clearing[i] : std::nullopt;
    step.target = make_way_stop ? m.body.position
                  : control     ? control->target
                  : clearing    ? m.body.position + *clearing * (motion.speed * motion.horizon)
                                : m.route.route().front();
    step.arrival = !clearing && (make_way_stop || (control ? control->arrival : m.route.route().size() == 1));
    step.controlled = make_way_stop || control.has_value();
}

void MoverSteering::begin_tick(std::size_t movers, const PerTickSettings &motion) {
    avoidance_limited_ = 0;
    record_.begin(std::views::iota(std::size_t{0}, movers),
                  keep_inputs_ ? DiagnosticInputs::kept : DiagnosticInputs::dropped);
    // What the last tick read; nothing while no inputs are kept.
    kept_.clear();
    if (keep_inputs_) {
        motion_ = motion;
        kept_.resize(movers);
    }
    valid_agents_.resize(movers);
}

void MoverSteering::run(MoverStep &step) {
    const std::size_t index = step.mover;
    const auto &goals = step.tick.goals;
    auto &m = goals.fleet.movers[index];
    // The mover as the snapshot holds it, which is how its neighbors see it.
    const Body &start = step.tick.snapshot[index];
    if (keep_inputs_)
        kept_[index] = {
            .steered = true, .body = m.body, .start = start, .target = step.target, .arrival = step.arrival};
    // Validated once for the steering calls, as the neighbors are.
    assign_valid(valid_agents_[index], m.body);
    const auto steered =
        steer(index, m, {m.body, start, step.target, step.arrival, *step.around, goals.motion});
    if (steered.limited)
        ++avoidance_limited_;
    if (steered.infeasible)
        ++infeasible_solves_;
    if (steered.unguarded)
        ++unguarded_solves_;
    step.infeasible = steered.infeasible;
}

void MoverSteering::replay(std::vector<Mover> &movers, std::span<const Surroundings> around) {
    for (std::size_t i = 0; i < kept_.size() && i < movers.size() && i < around.size(); ++i)
        if (kept_[i].steered && record_.diagnosed(i)) {
            const auto &kept = kept_[i];
            assign_valid(valid_agents_[i], kept.body);
            steer(i, movers[i], {kept.body, kept.start, kept.target, kept.arrival, around[i], motion_});
        }
}

namespace {
/// The neighbor of a solver's encounter, by its index in the span the solver took.
MoverEncounter encounter(const kinetra::Encounter &found, std::size_t neighbor) {
    return MoverEncounter{neighbor, found.time, found.agent, found.other};
}
} // namespace

ProfileSteering profile_steering(SteeringProfile profile) {
    switch (profile) {
    case SteeringProfile::original:
        return OriginalSteering{};
    case SteeringProfile::experimental_rvo:
        return ExperimentalRvoSteering{};
    case SteeringProfile::reciprocal:
        return ReciprocalSteering{};
    case SteeringProfile::improved:
        break;
    }
    return ImprovedSteering{};
}

struct MoverSteering::Call {
    std::size_t index;
    Mover &m;
    const SteeringRead &read;
    /// Priority steering's settings, which every profile's collision force uses.
    PrioritySteering settings;
    /// The mover, validated for the steering calls.
    const ValidBody &agent;
    /// Its aids, while it is aided; null otherwise.
    MoverAids *aids;
    /// Set by Reciprocal's steering when its avoidance was infeasible, and under the guarantee
    /// when a pair started outside it.
    bool infeasible{}, unguarded{};
};

MoverSteering::Steered MoverSteering::steer(std::size_t index, Mover &m, const SteeringRead &read) {
    const auto &around = read.around;
    const auto &motion = read.motion;
    Call call{.index = index,
              .m = m,
              .read = read,
              .settings =
                  {
                      .max_speed = motion.speed,
                      .max_acceleration = motion.acceleration_limit,
                      .arrival_radius = length(read.body.half_extents * 2) * 0.45f,
                      .border_distance = motion.scaled(border_distance_mm),
                      .border_strength = motion.border_strength,
                      .border_lookahead = motion.border_lookahead,
                      .prediction_steps = int(std::ceil(motion.horizon)),
                      .prediction_step = 1,
                      .safety_multiplier = 1.025f,
                      .response_time = motion.response_time,
                      .push_acceleration = motion.push_acceleration,
                      .push_range = motion.scaled(PrioritySteering{}.push_range),
                      .push_normal_distance = motion.scaled(PrioritySteering{}.push_normal_distance),
                  },
              .agent = valid_agents_[index],
              .aids = nullptr,
              .infeasible = false,
              .unguarded = false};
    if (record_.aided(index)) {
        call.aids = &record_.start_aids(index);
        call.aids->position = read.body.position;
        call.aids->range = around.reach;
        call.aids->border_range = around.border_limit;
        call.aids->movers = around.neighbor_ids;
        call.aids->borders = around.border_ids;
    }
    const bool limited = std::visit([&](const auto &profile) { return steer_as(profile, call); },
                                    profile_steering(motion.settings.profile));
    return {limited, call.infeasible, call.unguarded};
}

bool MoverSteering::steer_as(const OriginalSteering &, Call &call) {
    auto &m = call.m;
    const auto &around = call.read.around;
    // Original moves by priority steering's acceleration, with no border step after it.
    m.forces = priority_steer(call.agent, call.read.target, around.neighbors, around.edges, call.settings,
                              call.read.arrival);
    if (call.aids) {
        call.aids->wanted = m.forces.desired;
        if (m.forces.encounter)
            call.aids->encounter =
                encounter(*m.forces.encounter, around.neighbor_ids[m.forces.encounter->neighbor]);
    }
    return false;
}

void MoverSteering::collision_force(Call &call) {
    auto &m = call.m;
    const auto &around = call.read.around;
    // The other profiles take priority steering's collision force alone, unless a view shows
    // the rest or the aids need its wanted velocity.
    if (record_.records_forces() || call.aids)
        m.forces = priority_steer(call.agent, call.read.target, around.neighbors, around.edges, call.settings,
                                  call.read.arrival);
    else {
        m.forces = {};
        m.forces.collision =
            overlap_recovery(call.agent, around.neighbors, call.read.motion.push_acceleration,
                             call.settings.push_range, call.settings.push_normal_distance);
    }
    if (call.aids)
        call.aids->wanted = m.forces.desired;
}

namespace {
/// The id of a border among a guaranteed mover's avoidance agents: above every mover index, so
/// that no border shares an id with a mover.
constexpr std::uint64_t border_agent_id = std::uint64_t{1} << 32;

/// Border `edge`, horizontal or vertical, as a fixed box that guaranteed avoidance keeps a mover
/// centered at `position` the clearance `clearance` from, so that the mover itself may come
/// within `gap` of the border, as SAFETY STOP let it: the border moved by `clearance - gap`
/// away from the mover, onto the side the mover's center is not on, as thick as it moved, and
/// shortened by as much at each end. Shortened, a box keeps the clearance from a mover that slides
/// along the other border at a corner, within the gap of it; beside the end of a border, where the
/// mover's center may lie on either side of its line, the shortening keeps the box that far along
/// the border from the mover, on whichever side it lies.
kinetra::AvoidanceAgent border_agent(std::size_t id, const Segment &edge, Vec2 position, float clearance,
                                     float gap) {
    const float shift = clearance - gap;
    const bool horizontal = edge.start.y == edge.end.y;
    const Vec2 center = (edge.start + edge.end) / 2;
    const float length_along = horizontal ? edge.end.x - edge.start.x : edge.end.y - edge.start.y;
    const float half_length = std::max(std::abs(length_along) / 2 - shift, shift);
    // The side of the border away from the mover's center; on the line, either.
    const float away = (horizontal ? position.y < center.y : position.x < center.x) ? 1.f : -1.f;
    kinetra::AvoidanceAgent agent;
    agent.id = border_agent_id + id;
    agent.cooperative = false;
    agent.hard_only = true;
    // Its near face lies `shift` beyond the border, its far face twice that.
    const float offset = away * 1.5f * shift;
    agent.position = horizontal ? Vec2{center.x, center.y + offset} : Vec2{center.x + offset, center.y};
    agent.half_extents = horizontal ? Vec2{half_length, shift / 2} : Vec2{shift / 2, half_length};
    agent.radius = length(agent.half_extents);
    return agent;
}
} // namespace

kinetra::AvoidanceSettings reciprocal_avoidance(const PerTickSettings &motion) {
    kinetra::AvoidanceSettings avoidance;
    avoidance.max_speed = motion.speed;
    avoidance.max_acceleration = motion.acceleration_limit;
    avoidance.horizon = motion.horizon;
    avoidance.clearance = motion.scaled(clearance_mm);
    avoidance.overlap_horizon = motion.reaction;
    avoidance.relaxation = motion.relaxation();
    avoidance.passing_bias = motion.passing_bias;
    // The tolerances are relative: Kinetra derives them from the solver's speed and ignores the
    // fields.
    avoidance.tolerances = motion.tolerances();
    avoidance.predicates =
        motion.settings.geometry.exact_predicates ? Predicates::exact : Predicates::filtered;
    // A mover moves by its end velocity over its step (Advance), the displacement the guarantee
    // assumes by default, and brakes at the acceleration limit, its default deceleration.
    avoidance.guarantee =
        guaranteed_avoidance(motion.settings) ? AvoidanceGuarantee::hard : AvoidanceGuarantee::off;
    return avoidance;
}

bool cooperates(const Fleet &fleet, const kinetra::Body &body, std::size_t id) {
    // Movers stopped by traffic do not cooperate: the others avoid them alone.
    return body.motion != Motion::fixed && !fleet.movers[id].coordination.junction_waiting &&
           !fleet.movers[id].coordination.corridor_waiting;
}

std::span<const kinetra::AvoidanceAgent> MoverSteering::guarded_agents(const kinetra::Body &start,
                                                                       const Surroundings &around,
                                                                       float clearance,
                                                                       const PerTickSettings &motion) {
    guarded_agents_.assign(around.agents.begin(), around.agents.end());
    // The first entries of `edges` are the borders; the stop lines after them are traffic's, which
    // shape the preferred velocity only.
    for (std::size_t k = 0; k < around.border_ids.size(); ++k)
        guarded_agents_.push_back(border_agent(around.border_ids[k], around.edges[k], start.position,
                                               clearance, motion.scaled(border_gap_mm)));
    return guarded_agents_;
}

namespace {
/// The settings of kinetra::steer(): Improved's steering and Reciprocal's seek.
Steering steer_settings(const PerTickSettings &motion, bool arrival, float arrival_radius) {
    Steering settings;
    settings.max_speed = motion.speed;
    settings.max_acceleration = motion.acceleration_limit;
    settings.response_time = motion.response_time;
    // The response time relaxes over one step, the unit of i4sim's times.
    settings.relaxation = motion.relaxation();
    settings.step = 1;
    settings.slow_radius = arrival ? arrival_radius : motion.scaled(3);
    // A waypoint before the last is no goal to stop at: inside a neighbor, the bounded escape goes
    // around it.
    settings.final_target = arrival;
    settings.stop_radius = motion.scaled(0.01f);
    settings.lookahead = motion.horizon;
    settings.clearance = motion.scaled(clearance_mm);
    settings.rectangular_clearance = true;
    settings.travel_speed = motion.travel_speed;
    // The escape bounded per step, so that it cannot overshoot the edge of its look ahead and
    // chatter at the default step (#244).
    settings.avoidance = SteerAvoidance::bounded_escape;
    // The rounding guards are relative to the speeds they compare.
    settings.tolerances = motion.tolerances();
    return settings;
}
} // namespace

bool MoverSteering::steer_as(const ImprovedSteering &, Call &call) {
    collision_force(call);
    auto &m = call.m;
    const auto &read = call.read;
    const auto &around = read.around;
    const auto settings = steer_settings(read.motion, read.arrival, call.settings.arrival_radius);
    // The bounded escape takes the borders as walls, so that it does not choose a side one of
    // them closes.
    const std::span<const kinetra::Segment> walls(around.edges);
    if (call.aids) {
        // The same acceleration as steer(), with the encounter and the wanted velocity.
        const auto steered = kinetra::steer_forces(call.agent, read.target, around.neighbors, settings, walls,
                                                   around.neighbor_goals);
        m.forces.acceleration = steered.acceleration;
        call.aids->wanted = steered.desired;
        if (steered.encounter)
            call.aids->encounter =
                encounter(*steered.encounter, around.neighbor_ids[steered.encounter->neighbor]);
    } else {
        m.forces.acceleration =
            kinetra::steer(call.agent, read.target, around.neighbors, settings, walls, around.neighbor_goals);
    }
    constrain(call);
    return false;
}

bool MoverSteering::steer_as(const ExperimentalRvoSteering &, Call &call) {
    collision_force(call);
    const auto &read = call.read;
    const auto &motion = read.motion;
    // degenerate_distance is a rounding guard, relative to the positions it compares: left at its
    // default, which Kinetra then ignores.
    const TangentSteering defaults;
    call.m.forces.acceleration =
        tangent_steer(read.body, read.target, plain_neighbors(read.around), motion.speed,
                      motion.acceleration_limit, motion.horizon, read.arrival, motion.response_time,
                      {.push_gain = defaults.push_gain / motion.length_scale,
                       .degenerate_distance = defaults.degenerate_distance,
                       .min_slow_radius = motion.scaled(defaults.min_slow_radius),
                       .tolerances = motion.tolerances()});
    constrain(call);
    return false;
}

bool MoverSteering::steer_as(const ReciprocalSteering &, Call &call) {
    collision_force(call);
    auto &m = call.m;
    const auto &read = call.read;
    const auto &motion = read.motion;
    const Body &start = read.start;
    auto settings = steer_settings(motion, read.arrival, call.settings.arrival_radius);
    // Seek here only sets the preferred velocity, which the avoidance replaces with a velocity
    // of its own every step: what decides the path is how fast seek pulls that velocity back
    // toward the desired one, per second. The linear relaxation pulls at 1 / response time at
    // every step up to the response time; the exact one pulls at (1 - e^-h) / dt, 37 % weaker
    // at the default step, which widened the passing distance by up to 6 mm there and made it
    // converge at first order (#244). So seek stays linear; the overlap escape, which integrates
    // the velocity itself, relaxes exactly.
    settings.relaxation = kinetra::Relaxation::linear;
    const AvoidanceSettings avoidance = reciprocal_avoidance(motion);
    const bool guaranteed = avoidance.guarantee == AvoidanceGuarantee::hard;
    // steer_forces() returns steer()'s acceleration bit for bit, and with it the wanted
    // velocity of the aids.
    if (call.aids) {
        const auto seek = kinetra::steer_forces(start, read.target, {}, settings);
        m.forces.seek = seek.acceleration;
        call.aids->wanted = seek.desired;
    } else {
        m.forces.seek = kinetra::steer(start, read.target, {}, settings);
    }
    const auto &around = read.around;
    // Under the guarantee the border step and the stop lines shape the velocity the mover prefers,
    // and the borders bound the result by hard constraints: a border step after the avoidance
    // could turn its result into one that a hard constraint forbids.
    const Vec2 seek = guaranteed ? constrain_borders(call.agent, m.forces.seek, around.edges, call.settings)
                                 : m.forces.seek;
    const auto preferred = start.velocity + seek;
    // i4sim velocities and accelerations are per step: one control step is dt = 1.
    const kinetra::AvoidanceAgent self{call.index, start.position,    start.velocity, bounding_radius(start),
                                       true,       start.half_extents};
    const auto result =
        avoid_collisions(self, preferred,
                         guaranteed ? guarded_agents(start, around, avoidance.clearance, motion)
                                    : std::span<const kinetra::AvoidanceAgent>(around.agents),
                         1, avoidance);
    if (call.aids)
        if (const auto contact = kinetra::first_contact(self, around.agents, avoidance))
            call.aids->encounter = encounter(*contact, std::size_t(around.agents[contact->neighbor].id));
    m.forces.acceleration = result.acceleration;
    m.forces.predictive = result.acceleration - m.forces.seek;
    call.infeasible = !result.feasible;
    call.unguarded = result.unguarded > 0;
    if (guaranteed && length(m.forces.collision) == 0)
        m.forces.border = seek - m.forces.seek;
    else
        // An overlap's collision force overrides the result, outside the guarantee, and the
        // borders constrain it as they do without the guarantee.
        constrain(call);
    const float border_guard =
        rounding_guard(border_correction_epsilons, std::max(length(m.forces.acceleration),
                                                            length(m.forces.acceleration - m.forces.border)));
    return !result.feasible || length(m.forces.collision) > 0 || length(m.forces.border) > border_guard;
}

void MoverSteering::constrain(Call &call) {
    auto &m = call.m;
    if (length(m.forces.collision) > 0)
        m.forces.acceleration = limited(m.forces.collision, call.read.motion.acceleration_limit);
    const auto acceleration = m.forces.acceleration;
    m.forces.acceleration =
        constrain_borders(call.agent, acceleration, call.read.around.edges, call.settings);
    m.forces.border = m.forces.acceleration - acceleration;
}

const std::vector<Body> &MoverSteering::plain_neighbors(const Surroundings &around) {
    plain_neighbors_.clear();
    for (const auto &neighbor : around.neighbors)
        plain_neighbors_.push_back(neighbor.body());
    return plain_neighbors_;
}
} // namespace i4sim::detail
