#pragma once

#include "dotio/ai/tracker.h"
#include "dotio/difficulty.h"
#include "dotio/entities/enemy.h"
#include "dotio/entities/player.h"

#include <kinetra/simulation/events.h>
#include <kinetra/simulation/passing_coordinator.h>
#include <kinetra/simulation/state_text.h>

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace dotio {
class Grid;

/// PASSING: enemies that follow a route (pursue, recover, path wander) pass each other
/// head-on in agreed side lanes, through kinetra::PassingCoordinator. One mover per pool slot,
/// so plans keep their indices while slots fill and empty; the player is the mover after the
/// last slot and never joins a plan. Off in a new simulation.
///
/// What happens to a plan is recorded in a kinetra::EventLog, cleared before every update.
class EnemyPassing {
  public:
    /// Whether passing is on.
    bool on() const { return on_; }
    /// Turns passing on or off; turning it off ends every plan, and its participants plan
    /// their routes again on `grid`.
    void set(bool on, Tracker<Enemy> &enemies, const Grid &grid);
    /// One passing step before the enemies move: ends the plan of a slot that a new lifetime
    /// took, steps the coordinator, sets every enemy's passing_target, and plans again the
    /// route of every enemy whose plan ended. The forces of `tuning` times the movement
    /// multiplier of `settings` give the speeds it predicts with; enemies that cannot move
    /// pass nobody.
    void step(Tracker<Enemy> &enemies, const Player &player, const Grid &grid, const EnemyTuning &tuning,
              const DifficultySettings &settings);
    /// Ends every plan and clears the enemies' passing targets; `replan` plans the routes of
    /// the participants again.
    void end(Tracker<Enemy> &enemies, const Grid &grid, bool replan);
    /// Ends every plan without planning again, as end() with `replan` false, and turns passing
    /// off: a new simulation starts without it.
    void stop(Tracker<Enemy> &enemies, const Grid &grid) {
        end(enemies, grid, false);
        on_ = false;
    }
    /// Forgets the events of the last update, before the next one.
    void clear_events() { events_.clear(); }
    /// The active plans. Mover indices are pool slots; the player is the index after the last
    /// slot.
    std::vector<kinetra::PassingPlanState> plans() const { return coordinator_.plans(); }
    /// What happened to plans in the last update, in order, with the indices of plans(). The
    /// log only observes: no decision reads it.
    std::span<const kinetra::PassingEvent> events() const { return events_.events(); }

    /// Writes what changes while it runs to `out` as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    bool on_{};
    kinetra::PassingCoordinator coordinator_;
    /// Per pool slot, the Enemy::generation() of its occupant at the last passing step.
    std::array<std::uint64_t, 666> generations_{};
    /// The events since the last clear_events(), for the debug views, tools and tests.
    kinetra::EventLog<kinetra::PassingEvent> events_;

    /// Replaces the log's events by `events`.
    void record(std::span<const kinetra::PassingEvent> events);
};
} // namespace dotio
