#include "i4sim/simulation/inspector.h"

#include <cstdint>
#include <utility>

namespace i4sim {
namespace {
using kinetra::inspector_number;
using kinetra::inspector_vector;

const char *lifecycle_name(MoverLifecycle lifecycle) {
    switch (lifecycle) {
    case MoverLifecycle::moving:
        return "MOVING";
    case MoverLifecycle::unreachable:
        return "UNREACHABLE";
    case MoverLifecycle::idle:
        return "IDLE";
    }
    return "";
}

const char *goal_name(GoalKind goal) {
    switch (goal) {
    case GoalKind::automatic:
        return "AUTOMATIC";
    case GoalKind::manual:
        return "MANUAL";
    case GoalKind::parking_staging:
        return "PARKING STAGING";
    case GoalKind::making_way:
        return "MAKE WAY";
    }
    return "";
}
} // namespace

kinetra::InspectorSnapshot inspect_mover(const Simulation &simulation, std::size_t index) {
    using kinetra::InspectorGroup;
    const auto &mover = simulation.fleet().movers.at(index);
    const auto &settings = simulation.motion_settings();
    const char *acceleration_unit = " MM/S/S";
    // A mover's velocity and accelerations are per step; the inspector shows them per second.
    const double rate = settings.steps_per_second;
    const auto per_second = [rate](Vec2 value) { return value * float(rate); };
    const auto per_second_squared = [rate](Vec2 value) { return value * float(rate * rate); };
    InspectorGroup route{"ROUTE",
                         {{"GOAL", inspector_vector(mover.destination, " MM")},
                          {"GOAL TYPE", goal_name(mover.goal_source)},
                          {"WAYPOINTS LEFT", std::to_string(mover.route.route().size())}}};
    for (std::size_t i = 0; i < mover.route.route().size(); ++i)
        route.rows.push_back({std::to_string(i + 1), inspector_vector(mover.route.route()[i], " MM")});
    InspectorGroup passing{
        "PASSING",
        {{"ENABLED",
          settings.predictive_passing && supports_predictive_passing(settings.profile) ? "YES" : "NO"}}};
    if (const auto active = simulation.passing().details(index)) {
        passing.rows.push_back({"PLAN", std::to_string(active->id)});
        passing.rows.push_back({"PARTNER", simulation.fleet().movers.at(active->partner).definition.id});
        passing.rows.push_back(
            {"PHASE", active->waiting ? "YIELDING" : (active->crossing ? "CROSSING" : "ENTRY")});
        passing.rows.push_back({"TARGET", inspector_vector(active->target, " MM")});
    } else {
        passing.rows.push_back({"PLAN", "NONE"});
    }
    // Times show in seconds, never in ticks: the step is a numerical choice, not part of the factory.
    const auto seconds = [&](std::uint64_t ticks) {
        return double(ticks) / simulation.motion_settings().steps_per_second;
    };
    const auto stall = simulation.stalls().details(index);
    InspectorGroup state{"STATE",
                         {{"LIFECYCLE", lifecycle_name(mover.lifecycle)},
                          {"COORDINATION", mover.coordination.corridor_retreating ? "CORRIDOR RETREAT"
                                           : mover.coordination.passing           ? "PASSING DETOUR"
                                           : mover.coordination.right_of_way      ? "RIGHT OF WAY"
                                                                                  : "NONE"},
                          {"HELD", mover.operator_held ? "YES" : "NO"},
                          {"PRODUCT", mover.product ? std::to_string(*mover.product) : "NONE"},
                          {"STALLED", stall ? "YES" : "NO"},
                          {"CURRENT WAIT", inspector_number(simulation.waiting(index).current) + " S"},
                          {"TOTAL WAIT", inspector_number(simulation.waiting(index).total) + " S"},
                          {"DISTANCE", inspector_number(mover.distance) + " MM"},
                          {"CONTACT", inspector_number(seconds(mover.collision_ticks)) + " S"}}};
    if (stall) {
        state.rows.push_back({"STALL REASON", std::string(name(stall->reason))});
        state.rows.push_back(
            {"STALL DETECTED", "AT " + inspector_number(seconds(stall->detected_at)) + " S"});
        if (stall->blocker)
            state.rows.push_back(
                {"STALL NEIGHBOR", simulation.fleet().movers.at(*stall->blocker).definition.id});
    }
    return {
        "MOVER " + std::to_string(index) + " / " + mover.definition.id,
        {std::move(state),
         {"MOTION",
          {{"PROFILE", profile_name(settings.profile)},
           {"STEP", std::to_string(settings.steps_per_second) + " STEPS/S"},
           {"SPEED LIMIT", inspector_number(settings.speed) + " MM/S"},
           {"FORCE LIMIT", inspector_number(settings.acceleration_limit) + acceleration_unit},
           {"HORIZON", inspector_number(settings.horizon) + " S"},
           {"SPEED", inspector_number(kinetra::length(per_second(mover.body.velocity))) + " MM/S"},
           {"ACCELERATION", inspector_vector(per_second_squared(mover.body.acceleration), acceleration_unit)},
           {"SEEK", inspector_vector(per_second_squared(mover.forces.seek), acceleration_unit)},
           {"BORDER", inspector_vector(per_second_squared(mover.forces.border), acceleration_unit)},
           {"COLLISION", inspector_vector(per_second_squared(mover.forces.collision), acceleration_unit)},
           {"PREDICTIVE", inspector_vector(per_second_squared(mover.forces.predictive), acceleration_unit)}}},
         std::move(passing),
         std::move(route)}};
}

} // namespace i4sim
