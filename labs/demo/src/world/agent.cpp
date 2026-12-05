#include "demo/world/agent.h"

#include "demo/world/route.h"

#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace demo {
Agent::Agent(kinetra::BodyHandle body, std::size_t mover, kinetra::Vec2 home, std::uint32_t seed,
             float length_scale)
    : body_(body), home_(home), goal_(home), length_scale_(length_scale),
      trip_(scaled(trip_settings, length_scale)), random_(seed ^ (std::uint32_t(mover) * 2654435761u)) {
    heading_ = unit() * full_turn;
}

void Agent::retarget(kinetra::Vec2 destination) {
    if (!active_ || !kinetra::finite(destination))
        return;
    // The route of an earlier trip stays until the next active tick plans this one.
    trip_.head_for(destination);
    activity_.change<Travelling>(*this, Travelling{command_time_limit, holds_on_arrival()});
}

void Agent::hold_on_arrival() {
    if (auto *travelling = activity_.get_if<Travelling>())
        travelling->hold_after = true;
    else if (activity_.is<Wandering>()) {
        activity_.change<Holding>(*this);
        leave_trip(goal());
    }
}

bool Agent::holds_on_arrival() const {
    const auto *travelling = activity_.get_if<Travelling>();
    return activity_.is<Holding>() || (travelling && travelling->hold_after);
}

void Agent::leave_trip(kinetra::Vec2 goal) {
    goal_ = goal;
    trip_.stop();
}

void Agent::hold_at(kinetra::Vec2 point) {
    if (holding() && kinetra::finite(point))
        goal_ = point;
}

void Agent::invalidate_route() {
    trip_.invalidate();
    // A wanderer that found no leg chooses one at once.
    if (auto *wandering = activity_.get_if<Wandering>(); wandering && !trip_.following())
        wandering->leg_left = 0;
}

void Agent::replan_off_route() {
    if (trip_.replan_in() <= trip_.settings().replan_interval - off_route_replan_seconds)
        trip_.invalidate();
}

void Agent::translate(kinetra::Vec2 offset) {
    // A zero component keeps its axis bit for bit, as RouteFollower::translate() does.
    if (offset.x != 0) {
        home_.x += offset.x;
        goal_.x += offset.x;
    }
    if (offset.y != 0) {
        home_.y += offset.y;
        goal_.y += offset.y;
    }
    trip_.translate(offset);
}

void Agent::end_travel() {
    if (holds_on_arrival())
        activity_.change<Holding>(*this);
    else
        activity_.change<Wandering>(*this, Wandering{});
}

bool Agent::arrive(const kinetra::Body &body) {
    // Commanded travel arrives, and so does a wander leg that still has a route.
    if (holding() || (wandering() && trip_.route().empty()))
        return false;
    const std::optional<kinetra::Vec2> trip_goal = trip_.goal();
    if (!trip_.arrive(body.position))
        return false;
    leave_trip(*trip_goal);
    end_travel();
    return true;
}

void Agent::update_visibility(kinetra::Aabb view, const kinetra::Body &body) {
    const bool was_active = active_;
    active_ = view.overlaps(kinetra::bounds(body));
    if (!active_) {
        trip_.drop_route();
        steers_without_route_ = false;
    } else if (!was_active)
        invalidate_route();
}

kinetra::Vec2 Agent::advance_navigation(float dt, const kinetra::Body &body,
                                        const kinetra::Navigation &navigation, const Tuning &tuning) {
    return advance_navigation(dt, body, RoutePlanning{.navigation = navigation}, tuning);
}

kinetra::Vec2 Agent::advance_navigation(float dt, const kinetra::Body &body, const RoutePlanning &planning,
                                        const Tuning &tuning) {
    return advance_navigation(dt, body, planning, tuning, nullptr);
}

kinetra::Vec2 Agent::advance_navigation(float dt, const kinetra::Body &body, const RoutePlanning &planning,
                                        const Tuning &tuning, const FlowGuide *guide) {
    const bool was_on_field = on_field_;
    on_field_ = false;
    if (!active_)
        return body.position;
    if (auto *travelling = activity_.get_if<Travelling>()) {
        travelling->time_left -= dt;
        if (travelling->time_left <= 0) {
            end_travel();
            // A leg that ran out of time holds where it is, not at the goal it missed.
            if (holding())
                goal_ = body.position;
        }
    }
    if (auto *wandering = activity_.get_if<Wandering>())
        wandering->leg_left -= dt;
    arrive(body);
    if (holding()) {
        // A hold that the time limit started holds where the agent stands.
        if (trip_.following())
            leave_trip(goal_);
        steers_without_route_ = false;
        return goal_;
    }
    auto *wandering = activity_.get_if<Wandering>();
    steers_without_route_ = wandering && tuning.wander.mode == WanderMode::steering;
    if (steers_without_route_)
        return steer_wander(*wandering, dt, body, tuning);
    if (guide && !wandering && !guide->reached(body.position) && !guide->bottom(body.position)) {
        const kinetra::Vec2 direction = guide->direction(body.position);
        if (direction != kinetra::Vec2{}) {
            on_field_ = true;
            steers_without_route_ = true;
            return body.position + direction * (2 * length_scale_);
        }
    }
    // Off the field, the route is planned afresh from where the field left the agent.
    if (was_on_field)
        trip_.invalidate();
    const auto target = route_target(planning, length_scale_);
    // A leg is chosen when the last one is over, or when its route was lost and is due again.
    const bool lost_leg = trip_.following() && trip_.route().empty() && trip_.replan_in() - dt <= 0;
    if (wandering && (wandering->leg_left <= 0 || lost_leg)) {
        choose_wander_goal(*wandering, body, planning, tuning.wander);
        // The new leg's replan time has just started, so no time passes on it in this tick.
        return trip_.advance(body.position, 0, target);
    }
    return trip_.advance(body.position, dt, route_planner(planning), target);
}

kinetra::Vec2 Agent::steer_wander(Wandering &wandering, float dt, const kinetra::Body &body,
                                  const Tuning &tuning) {
    using namespace kinetra;
    const WanderTuning &wander = tuning.wander;
    // A switch to route wander plans its first leg at once.
    leave_trip(goal());
    wandering.leg_left = 0;
    // The angle drifts by one draw per reference tick, at any tick rate: a random walk whose
    // spread per second does not depend on the tick, which a draw per tick scaled by the tick
    // would make shrink at finer ticks.
    wander_drift_due_ += dt;
    while (wander_drift_due_ >= double(reference_tick_seconds)) {
        wander_drift_due_ -= double(reference_tick_seconds);
        wander_angle_ = wrapped_angle(wander_angle_ + kinetra::uniform_signed_unit(random_) * wander.jitter *
                                                          reference_tick_seconds);
    }
    if (length(body.velocity) > tuning.motion.max_speed * stall_speed_fraction) {
        heading_ = kinetra::atan2(body.velocity.y, body.velocity.x);
        stalled_ = std::max(stalled_ - dt, 0.f);
    } else {
        // The target always lies within a narrow cone around the heading, so a body
        // that avoidance stopped or slowed to a crawl in front of terrain or other
        // agents would keep aiming into them. It turns on the spot instead, to the
        // side its wander angle points at, until the way ahead is free.
        heading_ = wrapped_angle(heading_ + std::copysign(stall_turn_rate * dt, wander_angle_));
        stalled_ = std::min(stalled_ + dt, stall_release);
    }
    Vec2 direction = unit_vector(heading_);
    const Vec2 to_home = home_ - body.position;
    const float away = length(to_home);
    const float leash_start = wander.range * leash_start_fraction;
    if (away > leash_start) {
        // Blend toward home gradually, so the agent turns back in a curve instead of
        // reversing at the edge of its range. The pull fades while the body is
        // stalled: when terrain blocks the straight way home, the agent first walks
        // out of the pocket it is in, and the pull returns as it travels.
        const float pull = std::min((away - leash_start) / (wander.range - leash_start), 1.f) *
                           (1 - stalled_ / stall_release);
        const Vec2 homeward = to_home / away;
        const Vec2 blended = normalized(lerp(direction, homeward, pull));
        // Exactly opposed directions cancel halfway through the blend.
        direction = length(blended) > 0 ? blended : homeward;
    }
    goal_ = body.position + direction * wander.reach + rotated(direction, wander_angle_) * (wander.reach / 2);
    return goal_;
}

void Agent::choose_wander_goal(Wandering &wandering, const kinetra::Body &body, const RoutePlanning &planning,
                               const WanderTuning &wander) {
    auto planner = route_planner(planning);
    const kinetra::Vec2 to_home = home_ - body.position;
    const float heading =
        kinetra::length(to_home) > wander.range ? kinetra::atan2(to_home.y, to_home.x) : heading_;
    for (int attempt = 0; attempt < 12; ++attempt) {
        const float turn = kinetra::uniform_signed_unit(random_) * (attempt < 6 ? 0.7f : 3.14159265f);
        const float distance = (4 + unit() * 4) * length_scale_;
        auto candidate = body.position + kinetra::rotated({distance, 0}, heading + turn);
        auto path = planner(body.position, candidate);
        if (path.empty() || kinetra::length(path.back() - body.position) < 2 * length_scale_)
            continue;
        trip_.follow(std::move(path));
        heading_ = heading + turn;
        wandering.leg_left = 0.8f + unit() * 0.8f;
        return;
    }
    // Try again after the replan interval.
    leave_trip(body.position);
    wandering.leg_left = replan_interval;
}
} // namespace demo
