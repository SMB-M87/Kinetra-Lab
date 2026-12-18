#pragma once

#include "demo/world/agent.h"

#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <span>
#include <vector>

namespace demo {

/// What every showcase script keeps of its agents alike: per agent, the seconds it has held
/// since its last command and whether a command of the user owns it, and the agents the
/// current update commanded. Agent i of the simulation is agent i here. A script starts an
/// agent's leg only through send(), which skips a dormant agent.
///
/// Times are simulated seconds. A value type: a copy is independent.
class ShowcaseLegs {
  public:
    /// `count` agents, each owned by the script and having held for `held` seconds already.
    ShowcaseLegs(std::size_t count, float held) : legs_(count, Leg{held, false}) {}

    /// Number of agents.
    std::size_t size() const { return legs_.size(); }
    /// Seconds agent `index` has held since its last command, or since it last moved.
    /// Throws std::out_of_range for an index beyond size().
    float held(std::size_t index) const { return legs_.at(index).held; }
    /// Whether a command of the user owns agent `index` until it holds. Throws
    /// std::out_of_range for an index beyond size().
    bool released(std::size_t index) const { return legs_.at(index).released; }
    /// The agents commanded since begin(), in the order they were sent.
    std::span<const std::size_t> commanded() const { return commanded_; }

    /// Starts an update of `dt` seconds: forgets the commanded agents; an agent of `agents`
    /// that holds is the script's again and has held `dt` seconds longer, any other has held
    /// for none. `agents` holds size() agents; the caller checks it.
    void begin(float dt, std::span<const Agent> agents);
    /// Leaves agent `index` to a command of the user until it holds. Throws
    /// std::out_of_range for an index beyond size().
    void release(std::size_t index) { legs_.at(index).released = true; }
    /// Starts the leg of agent `index`, `agent`, unless it is dormant: records it as
    /// commanded, resets its time held, then retargets it to `goal()`. A dormant agent
    /// ignores commands, so its leg begins once it is awake again and `goal` is not called.
    template <class Goal> void send(std::size_t index, Agent &agent, Goal &&goal) {
        if (!agent.active())
            return;
        commanded_.push_back(index);
        legs_[index].held = 0;
        agent.retarget(goal());
    }

    /// Writes what changes while it runs to `out`, as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    struct Leg {
        float held{};
        bool released{};
    };

    std::vector<Leg> legs_;
    std::vector<std::size_t> commanded_;
};
} // namespace demo
