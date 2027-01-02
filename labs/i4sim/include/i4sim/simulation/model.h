#pragma once
#include "i4sim/blueprint/blueprint.h"

#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/route_follower.h>
#include <kinetra/simulation/steering.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace i4sim {
enum class SteeringProfile {
    original,
    reciprocal,
};
const char *profile_name(SteeringProfile profile);
constexpr bool supports_predictive_passing(SteeringProfile profile) {
    return profile == SteeringProfile::reciprocal;
}
constexpr bool supports_right_of_way(SteeringProfile profile) {
    return profile == SteeringProfile::reciprocal;
}
inline constexpr int longest_horizon_steps = kinetra::longest_prediction_steps;
inline constexpr unsigned fewest_steps_per_second = 1, most_steps_per_second = 100000;
template <typename Value> class ProfileChoice {
  public:
    constexpr ProfileChoice(Value chosen) : value_(chosen), followed_(chosen), chosen_(true) {}
    static constexpr ProfileChoice following(Value value) {
        ProfileChoice choice(value);
        choice.chosen_ = false;
        return choice;
    }
    constexpr Value operator=(Value chosen) {
        value_ = chosen;
        chosen_ = true;
        return chosen;
    }
    constexpr operator const Value &() const { return value_; }
    constexpr operator Value &() { return value_; }
    constexpr bool chosen() const { return chosen_ || value_ != followed_; }
    constexpr void follow(Value value) {
        chosen_ = chosen();
        followed_ = value;
        if (!chosen_)
            value_ = value;
    }

  private:
    Value value_, followed_;
    bool chosen_;
};
struct NumericsSettings {
    bool route_ties_by_travel{true};
};
struct GeometrySettings {
    bool exact_predicates{};
    bool guaranteed_avoidance{true};
    kinetra::GuaranteeMutation guarantee_mutation{kinetra::GuaranteeMutation::none};
};
enum class WorkAssignment { nearest, together };
enum class ReservationMutation { none, ignore_others };
struct PlanningSettings {
    bool wait_for_graph{true};
    bool detour_clearance{true};
    ProfileChoice<WorkAssignment> assignment{
        ProfileChoice<WorkAssignment>::following(WorkAssignment::together)};
    bool reservations{true};
    bool demand_parking{true};
    ReservationMutation reservation_mutation{ReservationMutation::none};
};

struct MotionSettings {
    SteeringProfile profile{SteeringProfile::reciprocal};
    bool path_planning{true};
    ProfileChoice<bool> heatmap{ProfileChoice<bool>::following(false)};
    bool route_recovery{};
    ProfileChoice<bool> parking_traffic{ProfileChoice<bool>::following(true)};
    bool junction_traffic{};
    bool corridor_traffic{};
    bool predictive_passing{};
    double speed{400}, acceleration_limit{24000}, horizon{0.16};
    unsigned steps_per_second{200};
    ProfileChoice<bool> make_way{ProfileChoice<bool>::following(true)};
    ProfileChoice<bool> departure_check{ProfileChoice<bool>::following(true)};
    bool right_of_way{};
    NumericsSettings numerics;
    GeometrySettings geometry;
    PlanningSettings planning;
};
constexpr MotionSettings with_profile_defaults(MotionSettings settings) {
    const bool original = settings.profile == SteeringProfile::original;
    settings.heatmap.follow(original);
    settings.parking_traffic.follow(!original);
    settings.make_way.follow(!original);
    settings.departure_check.follow(!original);
    settings.planning.assignment.follow(original ? WorkAssignment::nearest : WorkAssignment::together);
    return settings;
}
constexpr MotionSettings settings_in_force(MotionSettings settings) {
    settings = with_profile_defaults(settings);
    auto &planning = settings.planning;
    if (settings.profile != SteeringProfile::reciprocal) {
        settings.geometry.guaranteed_avoidance = settings.numerics.route_ties_by_travel = false;
        planning.wait_for_graph = planning.detour_clearance = planning.demand_parking = false;
    }
    if (settings.profile != SteeringProfile::reciprocal || !settings.path_planning)
        planning.reservations = false;
    if (!planning.reservations)
        planning.reservation_mutation = ReservationMutation::none;
    return settings;
}
constexpr bool guaranteed_avoidance(const MotionSettings &settings) {
    return settings_in_force(settings).geometry.guaranteed_avoidance;
}
constexpr bool plans_drive(const MotionSettings &settings) {
    return settings_in_force(settings).planning.reservations;
}
constexpr bool can_drive_by_plans(const MotionSettings &settings) {
    return settings.path_planning && settings_in_force(settings).planning.wait_for_graph &&
           guaranteed_avoidance(settings);
}
constexpr bool safety_stop_on(const MotionSettings &settings) {
    return !guaranteed_avoidance(settings);
}
float speed_per_step(const MotionSettings &settings);
float acceleration_limit_per_step(const MotionSettings &settings);
float horizon_steps(const MotionSettings &settings);
std::uint64_t steps_in(double seconds, const MotionSettings &settings);
enum class ProductKind { trimmer, personalized };
enum class ProductState {
    waiting,
    transporting,
    queued,
    processing,
    completed,
};
std::span<const Interaction> recipe(ProductKind kind);
enum class MoverLifecycle {
    idle,
    moving,
    unreachable,
};
enum class GoalKind {
    automatic,
    manual,
    parking_staging,
    making_way,
};
struct Coordination {
    bool junction_waiting{};
    bool exit_waiting{};
    bool corridor_waiting{};
    bool corridor_retreating{};
    bool passing{};
    bool right_of_way{};
};
inline constexpr kinetra::RouteFollowerSettings route_settings{
    .replan_interval = std::numeric_limits<float>::infinity(),
    .arrival_distance = 0,
    .replan_goal = kinetra::ReplanGoal::kept,
    .failed_replan = kinetra::FailedReplan::keeps_route,
};
struct Mover {
    MoverDefinition definition;
    kinetra::Body body;
    Vec2 previous_position;
    Vec2 parking, destination;
    MoverLifecycle lifecycle{MoverLifecycle::idle};
    GoalKind goal_source{GoalKind::automatic};
    bool operator_held{};
    std::optional<std::uint64_t> product;
    kinetra::RouteFollower route{route_settings};
    kinetra::SteeringForces forces;
    std::uint64_t idle_ticks{}, transport_ticks{}, interactions{}, collision_ticks{};
    double distance{}, contact_seconds{};
    bool detour{};
    bool stepped_aside{};
    Coordination coordination;
    bool contacting{};
    bool moving() const { return lifecycle == MoverLifecycle::moving; }
    float away_from(Vec2 place) const {
        const float apart = kinetra::distance(body.position, place);
        return lifecycle == MoverLifecycle::idle ? std::min(apart, kinetra::distance(destination, place))
                                                 : apart;
    }
};
enum class MoverStatus { held, corridor_retreat, passing_detour, unreachable, allocated, available };
MoverStatus mover_status(const Mover &mover);
enum class GoalRejection {
    held,
    carrying,
    blocked,
    no_room,
    unreachable,
    aisle_closed,
};
struct GoalResult {
    std::optional<GoalRejection> rejection;
    explicit operator bool() const { return !rejection; }
};
struct Producer {
    ProducerDefinition definition;
    bool blocked{};
    std::vector<std::uint64_t> queue;
    std::optional<std::uint64_t> product;
    unsigned remaining{};
    std::uint64_t interactions{}, processing_ticks{}, idle_ticks{};
};
struct Product {
    std::uint64_t id{};
    ProductKind kind{};
    ProductState state{ProductState::waiting};
    std::size_t step{};
    std::optional<std::size_t> mover, producer;
    std::uint64_t created{}, finished{}, transport_ticks{}, processing_ticks{};
    double distance{};
    bool rush{};
};
struct PassingDetails {
    std::uint64_t id;
    std::size_t partner;
    bool crossing, waiting;
    Vec2 target;
};
}
