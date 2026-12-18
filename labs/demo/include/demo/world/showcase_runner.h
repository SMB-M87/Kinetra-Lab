#pragma once

#include "demo/world/agent.h"
#include "demo/world/passing_adapter.h"
#include "demo/world/showcase.h"
#include "demo/world/tick.h"

#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <optional>
#include <span>

namespace demo {

/// The showcase of an authored scenario: the script that moves its agents without input. The
/// first system of the simulation's tick pipeline, which keeps the script from one tick to the
/// next. None in a new runner, in Terrain and in Gravity.
///
/// A new goal ends the passing plan agreed for the old one, as a user's command does, so
/// every agent the script commands cancels its plan in the tick's PassingAdapter. A value
/// type: a copy runs on independently.
class ShowcaseRunner {
  public:
    /// The script, if one runs.
    const std::optional<Showcase> &showcase() const { return showcase_; }

    /// Lets `showcase` move `agents` from the next tick on: every agent then holds on
    /// arrival, and the first legs start at once, ending the passing plans in `passing` of
    /// the agents they command. Throws std::invalid_argument, before changing anything, when
    /// the showcase expects another number of agents.
    void start(Showcase showcase, std::span<Agent> agents, PassingAdapter &passing);
    /// Removes the script; the agents keep their goals.
    void stop() { showcase_.reset(); }
    /// Leaves agent `index` to a command of the user until it holds at that goal, when a
    /// script runs (Showcase::release()); nothing without one. The caller releases only an
    /// awake agent, since a dormant one ignores the command. Throws std::out_of_range for an
    /// index beyond the script's agents.
    void release(std::size_t index);

    /// The tick's first step: clears the passing events of the last tick, then advances the
    /// script by `tick.dt` and ends the passing plans of the agents it commanded, so the
    /// agents' navigation in this tick plans their new routes. Records no passing event.
    /// With the tuning's slot assignment (#247, step 12), the script assigns its slots from
    /// where the agents stand, and with reciprocal avoidance fills `tick.slot_velocities` for
    /// the agents that track their slots, each of which then holds at its slot
    /// (Agent::hold_at()). Throws what Showcase::update() throws.
    void run(TickContext &tick);

    /// Writes what changes while it runs to `out`, as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    std::optional<Showcase> showcase_;

    /// Advances the script by `dt` seconds, keeping its slots as `keeping` says, and ends the
    /// passing plans of the agents it commanded.
    void advance(float dt, std::span<Agent> agents, PassingAdapter &passing, const SlotKeeping &keeping = {});
};
} // namespace demo
