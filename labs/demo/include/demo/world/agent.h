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

/// Patrol entity driving a simulation-owned physics body, which it names by its stable
/// kinetra::BodyHandle. Seeded wander, commanded travel, route, visibility and replanning
/// share one lifecycle.
///
/// An agent wanders around its home until retarget() commands a goal. Commanded travel
/// always follows a planned route. Wandering either steers without a route or plans short
/// routes, as WanderTuning::mode says; both turn back beyond the home range. An agent that
/// holds on arrival stays where its commanded travel ends instead of wandering, until the
/// next retarget(); a Showcase uses it to send agents from stop to stop.
///
/// Commanded travel and each wander leg are a trip of a kinetra::RouteFollower: it keeps
/// the goal, the waypoints ahead, the replan time and the arrival, with the route planned
/// on the simulation's Navigation and followed by kinetra::route_target(). A trip is planned
/// again every two seconds, its goal moves to the end of every route found, a plan that
/// finds none drops the route, and an agent within 0.6 units of its goal arrives before it
/// steers in that tick. Holding, steering wander and a wander leg that could not be chosen
/// are no trip.
///
/// What the agent does is one state of a kinetra::StateMachine: Wandering, Travelling or
/// Holding. Whether it is awake is not part of it: an agent keeps its activity while it
/// sleeps and goes on with it when it wakes.
class Agent {
  public:
    /// An agent driving world body `body`, wandering around `home`. Its random sequence is
    /// derived from `seed` and `mover`, its body's mover index when it was added
    /// (BodyStore::movers()), so agents of one simulation wander differently but repeatably.
    /// It starts dormant: update_visibility() wakes it. Its arrival distance, route lookahead
    /// and wander legs are times `length_scale`, the simulation's.
    Agent(kinetra::BodyHandle body, std::size_t mover, kinetra::Vec2 home, std::uint32_t seed = 0,
          float length_scale = 1);

    /// Handle of the agent's body in the simulation's world; it names the body for the
    /// agent's whole life.
    kinetra::BodyHandle body() const { return body_; }
    /// Drives body `body` from now on: Simulation::arrange() replaces every body of the world,
    /// and each agent takes the new body at its old body's mover index.
    void rebind(kinetra::BodyHandle body) { body_ = body; }
    /// Where the agent was placed; the center of the range it wanders in.
    kinetra::Vec2 home() const { return home_; }
    /// The point the agent heads for: the goal of its trip (a commanded goal or the end of
    /// its wander route), the point it holds at, the point it steers at while it wanders
    /// without a route, or where it stood when it found no wander leg.
    kinetra::Vec2 goal() const { return trip_.following() ? *trip_.goal() : goal_; }
    /// Waypoints still ahead; empty outside a trip and while a trip has no route.
    std::span<const kinetra::Vec2> route() const { return trip_.route(); }
    /// Whether the agent is awake: its body overlapped the active view at the last
    /// update_visibility(). Dormant agents neither steer nor take commands.
    bool active() const { return active_; }
    /// Simulated seconds until the trip's route is planned again; zero or less means at the
    /// next active tick. Nothing outside a trip, where no route is planned.
    std::optional<float> replan_in() const {
        return trip_.following() ? std::optional<float>{trip_.replan_in()} : std::nullopt;
    }
    /// Whether the agent wanders or holds, rather than travelling to a commanded goal.
    bool wandering() const { return !activity_.is<Travelling>(); }
    /// Whether the agent stands at the end of its commanded travel (hold_on_arrival()). A
    /// holding agent also counts as wandering().
    bool holding() const { return activity_.is<Holding>(); }
    /// Whether the last active tick wandered by steering. Such an agent follows no route, so
    /// only local avoidance keeps it clear of terrain, and there is no route to draw. False
    /// during route wander and commanded travel, and for a dormant agent. It records the last
    /// active tick, not the activity: after retarget() or hold_on_arrival() it stays as it
    /// was until the next active tick.
    bool steers_without_route() const { return steers_without_route_; }

    /// Commands an awake agent to travel to `destination` for at most 20 active simulated
    /// seconds; a dormant agent ignores it, and so does every agent for a `destination`
    /// that is not finite. Keeps the displayed route until the next active tick computes a
    /// replacement. Ends a hold; travel commanded to a holding agent, or after
    /// hold_on_arrival(), ends in a hold again.
    void retarget(kinetra::Vec2 destination);
    /// From now on, commanded travel that ends, by arrival or by its time limit, leaves the
    /// agent holding: it steers at the point where the travel ended, without a route, until
    /// the next retarget(). An agent that wanders holds at once, at its goal(), which for a
    /// new agent is its home.
    void hold_on_arrival();
    /// Moves the point a holding agent holds at, and goal() with it, to `point`, as a formation
    /// slot that the agent tracks moves (#247, step 12); nothing for an agent that does not
    /// hold, and for a `point` that is not finite.
    void hold_at(kinetra::Vec2 point);
    /// Plans the route again at the next active tick, for example after terrain changed;
    /// an agent that found no wander leg tries again then.
    void invalidate_route();
    /// Plans the trip's route again at the next active tick, as invalidate_route() does,
    /// unless the trip's last plan is less than off_route_replan_seconds old: for an agent
    /// that avoidance pushed off its route, so that terrain blocks its way to the next
    /// waypoint (NavigateAgents), which may stay off it for several ticks.
    void replan_off_route();
    /// Shortest time between two plans of a trip that replan_off_route() starts: a quarter of
    /// a second, so that an agent pressed off its route plans every few ticks, not every one.
    static constexpr float off_route_replan_seconds = 0.25f;
    /// Moves every point the agent holds by `offset`, for a simulation whose origin moved
    /// (Simulation::origin()): its home, the goal it reports, and its trip's goal and route
    /// (kinetra::RouteFollower::translate()). Its activity, timers and replan time stay. A
    /// zero component of `offset` changes nothing on its axis. Throws std::invalid_argument
    /// for a nonfinite offset, before changing anything.
    void translate(kinetra::Vec2 offset);
    /// Wakes the agent when `body`, its own body, overlaps `view`, and puts it to sleep
    /// otherwise. Falling asleep drops the route and keeps the activity, the goal and the
    /// replan time; waking up replans the route.
    void update_visibility(kinetra::Aabb view, const kinetra::Body &body);

    /// Advance active patrol/replanning state and consume reached waypoints.
    /// Dormant agents preserve their activity, goals and timers but discard routes; failed
    /// plans target the current pose.
    ///
    /// Returns the point to steer `body` toward during this tick of `dt` seconds. `tuning`
    /// must pass validate(); it may change between ticks, and a change of wander mode takes
    /// effect on the next wandering tick. Of the motion values only `max_speed` is read, to
    /// tell a body that makes no headway from one that travels. A steering wanderer's angle
    /// drifts once per reference_tick_seconds of ticks, whatever `dt`.
    kinetra::Vec2 advance_navigation(float dt, const kinetra::Body &body,
                                     const kinetra::Navigation &navigation, const Tuning &tuning);
    /// advance_navigation() whose trips plan and follow their routes as `planning` asks: over
    /// its navigation, smoothed and steered by its policy (#247).
    kinetra::Vec2 advance_navigation(float dt, const kinetra::Body &body, const RoutePlanning &planning,
                                     const Tuning &tuning);
    /// advance_navigation() whose commanded travel, given `guide`, steers along its flow field
    /// (#247, step 11): until the agent is within the guide's radius of its own goal or at the
    /// bottom of the field, and while the field has a direction where it stands, it heads the
    /// look-ahead of a route (2 units times `length_scale`) along that direction and plans no
    /// route; then it plans a route of its own, afresh when it leaves the field. An agent on the field steers
    /// without a route (steers_without_route()), so local avoidance meets the terrain.
    kinetra::Vec2 advance_navigation(float dt, const kinetra::Body &body, const RoutePlanning &planning,
                                     const Tuning &tuning, const FlowGuide *guide);
    /// Whether the last advance_navigation() steered along a flow field.
    bool on_field() const { return on_field_; }
    /// Ends the trip of commanded travel, or of a wander leg that has a route, when `body`
    /// stands within the arrival distance of its goal: the agent then holds, or wanders on.
    /// Returns whether it arrived. advance_navigation() calls it first; a caller may call it
    /// after a move, so that an arrival counts at the state that reached it.
    bool arrive(const kinetra::Body &body);

    /// Writes what changes while it runs to `out`, as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// The agent store_state() wrote, its length scale included. Throws std::runtime_error for
    /// text it did not write.
    static Agent restored_state(kinetra::StateReader &in);

  private:
    /// The agent wanders around its home, by steering or along short routes.
    struct Wandering {
        /// Simulated seconds until the next wander leg is chosen; a new visit starts at zero,
        /// so a wanderer chooses its first leg at once.
        float leg_left{};
    };
    /// The agent travels to a commanded goal, the goal of its trip.
    struct Travelling {
        /// Active simulated seconds the travel has left; at zero it ends where the agent stands.
        float time_left{};
        /// Whether the travel ends in a hold rather than in wander (hold_on_arrival()).
        bool hold_after{};
    };
    /// The agent stands at the end of its commanded travel until the next retarget().
    struct Holding {};
    /// The agent's activity; a new agent wanders.
    using Activity = kinetra::StateMachine<Wandering, Travelling, Holding>;

    /// Wander without a route (Reynolds' wander behavior): aim at a point on a circle that
    /// lies `reach` ahead along the direction of travel. The point sits on the circle at the
    /// wander angle, which drifts by a seeded random amount every tick, so the course bends
    /// smoothly instead of jumping between goals. Beyond leash_start_fraction of the home
    /// range the direction is blended toward home, fully at the range. A stalled body has no
    /// direction of travel: it uses its stored heading and turns that on the spot. Returns
    /// the point and reports it as goal().
    kinetra::Vec2 steer_wander(Wandering &wandering, float dt, const kinetra::Body &body,
                               const Tuning &tuning);

    /// Evolve a seeded heading through short reachable legs. Bounded steering
    /// acceleration smooths changing targets into curves. Bounded attempts and retries
    /// avoid spinning in enclosed terrain. Beyond the home range a leg starts toward home.
    void choose_wander_goal(Wandering &wandering, const kinetra::Body &body, const RoutePlanning &planning,
                            const WanderTuning &wander);
    /// Whether commanded travel that ends now, or the next one commanded, ends in a hold.
    bool holds_on_arrival() const;
    /// A seeded random value in [0, 1).
    float unit() { return kinetra::uniform_unit(random_); }
    /// Ends commanded travel: the agent holds at its goal when it holds on arrival, and
    /// wanders otherwise.
    void end_travel();
    /// Active simulated seconds a command lasts.
    static constexpr float command_time_limit = 20;
    /// Ends the trip, if any, for an agent that holds, steers or found no wander leg:
    /// goal() becomes `goal`.
    void leave_trip(kinetra::Vec2 goal);
    /// Simulated seconds between two plans of the same route.
    static constexpr float replan_interval = 2;
    /// Distance in world units to the goal of a trip below which the agent arrives.
    static constexpr float arrival_distance = 0.6f;
    /// The settings of every trip, as the class comment describes them.
    static constexpr kinetra::RouteFollowerSettings trip_settings{replan_interval, arrival_distance,
                                                                  kinetra::ReplanGoal::route_end,
                                                                  kinetra::FailedReplan::drops_route};
    /// One full turn in radians.
    static constexpr float full_turn = 6.283185307f;
    /// Share of the home range inside which steering wander is free; beyond it the agent
    /// is pulled toward home, fully at the range itself.
    static constexpr float leash_start_fraction = 0.6f;
    /// Share of the top speed below which a steering wanderer counts as stalled: a free one
    /// travels at nearly top speed, so this slow it is blocked, and its velocity no longer
    /// says where it wants to go. A larger share frees agents sooner but weakens the pull
    /// toward home in a crowd, where everyone is slow.
    static constexpr float stall_speed_fraction = 0.3f;
    /// Radians per second by which a stalled steering wanderer turns its heading: half a
    /// turn in about 1.5 seconds, slower than a moving agent can turn.
    static constexpr float stall_turn_rate = 2;
    /// Seconds of being stalled after which the pull toward home has faded completely; it
    /// returns over the same time once the body travels again.
    static constexpr float stall_release = 1;
    kinetra::BodyHandle body_;
    /// `goal_`: the point goal() reports outside a trip.
    kinetra::Vec2 home_, goal_;
    /// The simulation's length scale.
    float length_scale_;
    /// Commanded travel or the current wander leg; follows nothing otherwise.
    kinetra::RouteFollower trip_;
    bool active_{};
    Activity activity_{Wandering{}};
    /// What steers_without_route() reports: a record of the last active tick.
    bool steers_without_route_{};
    /// Whether the last advance_navigation() steered along a flow field.
    bool on_field_{};
    /// `heading_`: direction in radians of the last wander leg, or of the last travel while
    /// steering. `wander_angle_`: where on the wander circle the agent aims, in radians
    /// relative to its direction of travel. `stalled_`: seconds a steering wanderer was
    /// recently stalled, between zero and stall_release.
    float heading_{}, wander_angle_{}, stalled_{};
    /// Seconds of steering wander not yet covered by a drift of the wander angle, below
    /// reference_tick_seconds after every tick. In double, so that ticks that divide the
    /// reference tick by a power of two add up to it exactly.
    double wander_drift_due_{};
    std::mt19937 random_;
};

} // namespace demo
