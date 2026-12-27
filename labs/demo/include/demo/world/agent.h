#pragma once

#include "demo/world/flow_fields.h"
#include "demo/world/route.h"
#include "demo/world/tuning.h"

#include <kinetra/simulation/navigation.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/random.h>
#include <kinetra/simulation/route_follower.h>
#include <kinetra/simulation/state_machine.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>

namespace demo {

class Agent {
  public:
    Agent(kinetra::BodyHandle body, std::size_t mover, kinetra::Vec2 home, std::uint32_t seed = 0,
          float length_scale = 1);

    kinetra::BodyHandle body() const { return body_; }
    void rebind(kinetra::BodyHandle body) { body_ = body; }
    kinetra::Vec2 home() const { return home_; }
    kinetra::Vec2 goal() const { return trip_.following() ? *trip_.goal() : goal_; }
    std::span<const kinetra::Vec2> route() const { return trip_.route(); }
    bool active() const { return active_; }
    std::optional<float> replan_in() const {
        return trip_.following() ? std::optional<float>{trip_.replan_in()} : std::nullopt;
    }
    bool wandering() const { return !activity_.is<Travelling>(); }
    bool holding() const { return activity_.is<Holding>(); }
    bool steers_without_route() const { return steers_without_route_; }

    void retarget(kinetra::Vec2 destination);
    void hold_on_arrival();
    void hold_at(kinetra::Vec2 point);
    void invalidate_route();
    void replan_off_route();
    static constexpr float off_route_replan_seconds = 0.25f;
    void translate(kinetra::Vec2 offset);
    void update_visibility(kinetra::Aabb view, const kinetra::Body &body);

    kinetra::Vec2 advance_navigation(float dt, const kinetra::Body &body,
                                     const kinetra::Navigation &navigation, const Tuning &tuning);
    kinetra::Vec2 advance_navigation(float dt, const kinetra::Body &body, const RoutePlanning &planning,
                                     const Tuning &tuning);
    kinetra::Vec2 advance_navigation(float dt, const kinetra::Body &body, const RoutePlanning &planning,
                                     const Tuning &tuning, const FlowGuide *guide);
    bool on_field() const { return on_field_; }
    kinetra::Vec2 steering_point(kinetra::Vec2 position, const RoutePlanning &planning) const;
    bool arrive(const kinetra::Body &body);

    void store_state(kinetra::StateWriter &out) const;
    static Agent restored_state(kinetra::StateReader &in);

  private:
    struct Wandering {
        float leg_left{};
    };
    struct Travelling {
        float time_left{};
        bool hold_after{};
    };
    struct Holding {};
    using Activity = kinetra::StateMachine<Wandering, Travelling, Holding>;

    kinetra::Vec2 steer_wander(Wandering &wandering, float dt, const kinetra::Body &body,
                               const Tuning &tuning);

    void choose_wander_goal(Wandering &wandering, const kinetra::Body &body, const RoutePlanning &planning,
                            const WanderTuning &wander);
    kinetra::Vec2 along_field(kinetra::Vec2 position) const {
        return position + field_heading_ * (2 * length_scale_);
    }
    bool holds_on_arrival() const;
    float unit() { return kinetra::uniform_unit(random_); }
    void end_travel();
    static constexpr float command_time_limit = 20;
    void leave_trip(kinetra::Vec2 goal);
    static constexpr float replan_interval = 2;
    static constexpr float arrival_distance = 0.6f;
    static constexpr kinetra::RouteFollowerSettings trip_settings{replan_interval, arrival_distance,
                                                                  kinetra::ReplanGoal::route_end,
                                                                  kinetra::FailedReplan::drops_route};
    static constexpr float full_turn = 6.283185307f;
    static constexpr float leash_start_fraction = 0.6f;
    static constexpr float stall_speed_fraction = 0.3f;
    static constexpr float stall_turn_rate = 2;
    static constexpr float stall_release = 1;
    kinetra::BodyHandle body_;
    kinetra::Vec2 home_, goal_;
    float length_scale_;
    kinetra::RouteFollower trip_;
    bool active_{};
    Activity activity_{Wandering{}};
    bool steers_without_route_{};
    bool on_field_{};
    kinetra::Vec2 field_heading_{};
    float heading_{}, wander_angle_{}, stalled_{};
    double wander_drift_due_{};
    std::mt19937 random_;
};

}
