#pragma once

#include "demo/world/agent.h"
#include "demo/world/tick.h"

#include <kinetra/simulation/passing_coordinator.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <span>
#include <vector>

namespace demo {

/// The passing coordinator's tuning for a tick of `dt` seconds under `motion`, in world units
/// and ticks, with the simulation's length scale `scale`: Demo's passing geometry times it,
/// its speeds per tick and its times in whole ticks. The lane guard's sample interval and the
/// progress a plan must make keep their values at reference_tick_seconds, so that they mean
/// the same at every tick. `dt` is positive.
kinetra::PassingCoordination passing_coordination(const MotionTuning &motion, float dt, float scale);

/// PASSING: agents on commanded travel pass each other head-on in agreed side lanes, through
/// kinetra::PassingCoordinator. A system of the simulation's tick pipeline, between the agents'
/// navigation and their steering, which keeps its plans from one tick to the next. Off in a
/// new simulation.
///
/// The coordinator's movers are the tick's moving bodies, so its mover indices are mover
/// indices (BodyStore::movers()): the player and the props take part as movers that never
/// join a plan, sleeping agents as standing ones. Eviction changes mover indices, so the
/// simulation calls end() before it evicts; new movers come after the others and change none.
/// Whenever a plan ends, its agents plan their routes again from where they are. A value
/// type: a copy runs on independently.
class PassingAdapter {
  public:
    /// Whether passing is on; off in a new adapter.
    bool on() const { return on_; }
    /// Turns passing on or off for the next ticks. Turning it off ends every plan, and its
    /// participants among `agents` plan their routes again.
    void set(bool on, std::span<Agent> agents);
    /// The active plans; mover indices are indices into BodyStore::movers().
    std::vector<kinetra::PassingPlanState> plans() const { return coordinator_.plans(); }
    /// What happened to plans in the last passing step, in order; mover indices are those of
    /// that tick. Empty after clear_events() until the next step.
    std::span<const kinetra::PassingEvent> events() const { return events_; }

    /// Forgets the events of the last tick, before the next one.
    void clear_events() { events_.clear(); }
    /// Ends the plan of body `body`, if it has one, because its agent got a new goal; the
    /// agents of that plan, among `agents`, plan their routes again. Records no event.
    void cancel(kinetra::BodyHandle body, std::span<Agent> agents);
    /// Ends every plan, and the participants among `agents` plan their routes again;
    /// called before mover indices change. Records no event.
    void end(std::span<Agent> agents);
    /// Moves every point of the plans and of the last tick's events by `offset`, for a
    /// simulation whose origin moved (kinetra::PassingCoordinator::translate()): the plans
    /// go on as if they had been agreed in the moved frame. A zero component of `offset`
    /// changes nothing on its axis. Throws std::invalid_argument for a nonfinite offset,
    /// before changing anything.
    void translate(kinetra::Vec2 offset);

    /// The tick's passing step while passing is on: steps the coordinator over the tick's
    /// snapshot, keeps its events, replans the routes of the agents whose plan ended, and
    /// replaces the target in `tick.targets` of every agent in a plan by its lane target. The
    /// lanes are clear when no loaded terrain lies in their sweep; the speeds come from
    /// `tick.tuning` in units per tick. While passing is off it only forgets the events of
    /// the last tick, which the ShowcaseRunner cleared already unless SYSTEMS switched it off.
    void run(TickContext &tick);

    /// Writes what changes while it runs to `out`, as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules, whose movers are
    /// bodies of `world`. Throws std::runtime_error, changing nothing, for text it did not
    /// write and for a mover that names no body of `world`.
    void restore_state(kinetra::StateReader &in, const kinetra::World &world);

  private:
    bool on_{};
    kinetra::PassingCoordinator coordinator_;
    /// The events of the last passing step, for the debug views, tools and tests.
    std::vector<kinetra::PassingEvent> events_;
    /// The movers of the last passing step, by mover index: what the plans' indices name.
    std::vector<kinetra::BodyHandle> movers_;
    /// Plans the routes of the agents in `events`' ended plans again, from where they are.
    void replan_after(std::span<const kinetra::PassingEvent> events, std::span<Agent> agents) const;
};
} // namespace demo
