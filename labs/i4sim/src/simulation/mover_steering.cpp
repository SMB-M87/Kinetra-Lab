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
/// Acceleration in millimeters per step squared above which the border correction counts as
/// acting, so that Reciprocal's avoidance counts as limited: a rounding guard on a difference
/// of two accelerations, which rounding alone leaves nonzero.
constexpr float border_correction_mm = 0.00001f;
/// The same with relative rounding guards (`NumericsSettings::relative_guards`): this many
/// float epsilons of the larger of the two accelerations. The largest power of two whose guard
/// at the default acceleration limit, 0.6 mm per step squared, stays within
/// `border_correction_mm`: 9.2e-6 mm per step squared.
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
    if (steer(index, m, {m.body, start, step.target, step.arrival, *step.around, goals.motion}))
        ++avoidance_limited_;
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
};

bool MoverSteering::steer(std::size_t index, Mover &m, const SteeringRead &read) {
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
              .aids = nullptr};
    if (record_.aided(index)) {
        call.aids = &record_.start_aids(index);
        call.aids->position = read.body.position;
        call.aids->range = around.reach;
        call.aids->border_range = around.border_limit;
        call.aids->movers = around.neighbor_ids;
        call.aids->borders = around.border_ids;
    }
    return std::visit([&](const auto &profile) { return steer_as(profile, call); },
                      profile_steering(motion.settings.profile));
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
    settings.stop_radius = motion.scaled(0.01f);
    settings.lookahead = motion.horizon;
    settings.clearance = motion.scaled(clearance_mm);
    settings.rectangular_clearance = true;
    settings.travel_speed = motion.travel_speed;
    // The escape bounded per step, so that it cannot overshoot the edge of its look ahead and
    // chatter at the default step (NumericsSettings::bounded_escape).
    if (motion.settings.numerics.bounded_escape)
        settings.avoidance = SteerAvoidance::bounded_escape;
    // The two rounding guards scale with the floor, or are relative to the speeds they compare.
    settings.tolerances = motion.tolerances();
    if (!motion.relative_guards()) {
        settings.min_avoidance_speed = motion.scaled(settings.min_avoidance_speed);
        settings.parallel_speed = motion.scaled(settings.parallel_speed);
    }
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
    // them closes; the plain escape reads none.
    const auto walls = read.motion.settings.numerics.bounded_escape
                           ? std::span<const kinetra::Segment>(around.edges)
                           : std::span<const kinetra::Segment>{};
    if (call.aids) {
        // The same acceleration as steer(), with the encounter and the wanted velocity.
        const auto steered =
            kinetra::steer_forces(call.agent, read.target, around.neighbors, settings, walls);
        m.forces.acceleration = steered.acceleration;
        call.aids->wanted = steered.desired;
        if (steered.encounter)
            call.aids->encounter =
                encounter(*steered.encounter, around.neighbor_ids[steered.encounter->neighbor]);
    } else {
        m.forces.acceleration = kinetra::steer(call.agent, read.target, around.neighbors, settings, walls);
    }
    constrain(call);
    return false;
}

bool MoverSteering::steer_as(const ExperimentalRvoSteering &, Call &call) {
    collision_force(call);
    const auto &read = call.read;
    const auto &motion = read.motion;
    // degenerate_distance is a rounding guard: scaled with the floor, or relative to the
    // positions it compares and then left at its default, which Kinetra ignores.
    const TangentSteering defaults;
    call.m.forces.acceleration = tangent_steer(
        read.body, read.target, plain_neighbors(read.around), motion.speed, motion.acceleration_limit,
        motion.horizon, read.arrival, motion.response_time,
        {.push_gain = defaults.push_gain / motion.length_scale,
         .degenerate_distance = motion.relative_guards() ? defaults.degenerate_distance
                                                         : motion.scaled(defaults.degenerate_distance),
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
    AvoidanceSettings avoidance;
    avoidance.max_speed = motion.speed;
    avoidance.max_acceleration = motion.acceleration_limit;
    avoidance.horizon = motion.horizon;
    avoidance.clearance = settings.clearance;
    avoidance.overlap_horizon = motion.reaction;
    avoidance.relaxation = motion.relaxation();
    avoidance.passing_bias = motion.passing_bias;
    // The tolerances, rounding guards in world units by default, scale with the floor: a
    // velocity by the length scale, a squared speed by its square. Relative, Kinetra derives
    // them from the solver's speed and ignores the fields.
    avoidance.tolerances = motion.tolerances();
    if (!motion.relative_guards()) {
        avoidance.velocity_tolerance *= motion.length_scale;
        avoidance.disc_line_tolerance *= double(motion.length_scale) * motion.length_scale;
        avoidance.feasibility_tolerance = motion.scaled(avoidance.feasibility_tolerance);
    }
    // steer_forces() returns steer()'s acceleration bit for bit, and with it the wanted
    // velocity of the aids.
    if (call.aids) {
        const auto seek = kinetra::steer_forces(start, read.target, {}, settings);
        m.forces.seek = seek.acceleration;
        call.aids->wanted = seek.desired;
    } else {
        m.forces.seek = kinetra::steer(start, read.target, {}, settings);
    }
    const auto preferred = start.velocity + m.forces.seek;
    // i4sim velocities and accelerations are per step: one control step is dt = 1.
    const kinetra::AvoidanceAgent self{call.index, start.position,    start.velocity, bounding_radius(start),
                                       true,       start.half_extents};
    const auto &around = read.around;
    const auto result = avoid_collisions(self, preferred, around.agents, 1, avoidance);
    if (call.aids)
        if (const auto contact = kinetra::first_contact(self, around.agents, avoidance))
            call.aids->encounter = encounter(*contact, std::size_t(around.agents[contact->neighbor].id));
    m.forces.acceleration = result.acceleration;
    m.forces.predictive = result.acceleration - m.forces.seek;
    constrain(call);
    const float border_guard = motion.relative_guards()
                                   ? rounding_guard(border_correction_epsilons,
                                                    std::max(length(m.forces.acceleration),
                                                             length(m.forces.acceleration - m.forces.border)))
                                   : motion.scaled(border_correction_mm);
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
