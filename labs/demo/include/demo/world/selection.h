#pragma once

#include "demo/world/agent.h"
#include "demo/world/body_store.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <optional>
#include <span>

namespace demo {

/// The agent the user selected, kept by its home, which also names it on the command line
/// (the inspector's selector). Distances are world units. A value type.
class Selection {
  public:
    /// Home of the selected agent, if one is selected.
    std::optional<kinetra::Vec2> home() const { return home_; }

    /// Selects the first awake agent of `agents` whose body in `bodies` lies within one unit
    /// of `point`, as a click does. Returns false, changing nothing, when there is none.
    bool pick(std::span<const Agent> agents, const BodyStore &bodies, kinetra::Vec2 point);
    /// Forgets the selected agent.
    void clear() { home_.reset(); }
    /// Moves the selected home by `offset`, as Agent::translate() moves the agents' homes, so
    /// that it names the same agent after the simulation's origin moved.
    void translate(kinetra::Vec2 offset) {
        if (home_ && offset.x != 0)
            home_->x += offset.x;
        if (home_ && offset.y != 0)
            home_->y += offset.y;
    }
    /// Whether `agent`'s home is exactly the selected one, as eviction compares it.
    bool holds(const Agent &agent) const { return home_ && agent.home() == *home_; }
    /// Index into `agents` of the selected agent: the first whose home lies within 0.001
    /// units of the selected one. None when nothing is selected or the agent is gone.
    std::optional<std::size_t> index(std::span<const Agent> agents) const;

    /// Writes what changes while it runs to `out`, as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    std::optional<kinetra::Vec2> home_;
};
} // namespace demo
