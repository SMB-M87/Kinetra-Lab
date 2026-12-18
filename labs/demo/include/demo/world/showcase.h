#pragma once

#include "demo/world/agent.h"
#include "demo/world/showcase_legs.h"
#include "demo/world/showcase_scripts.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace demo {

/// The script of a Demo showcase: it tells the agents of an authored scenario where to go
/// next, so its motion repeats without input. It commands agents only through
/// Agent::retarget(), and each agent must hold on arrival (Agent::hold_on_arrival()), which
/// is how the script sees that a leg has ended. Agent i of the simulation is agent i here.
/// The script is one of a closed set held in a std::variant (ShuttleScript, RoamScript,
/// FollowScript); the ShowcaseLegs beside it keep what the three share: the time each agent
/// held, the user's release and the agents commanded.
///
/// Distances are world units, times simulated seconds. A value type: a copy is an
/// independent script.
class Showcase {
  public:
    /// Agent i cycles through `stops[i]`, starting at its first stop, and waits `pause`
    /// seconds at each stop; `turn` says whether agents turn together or alone. The first
    /// update() sends every agent to its second stop at once. Throws std::invalid_argument
    /// for an agent with fewer than two stops, a non-finite stop or a negative or
    /// non-finite pause.
    static Showcase shuttle(std::vector<std::vector<kinetra::Vec2>> stops, Turn turn, float pause);
    /// `agents` agents each travel to a random point of `area`, hold there for `pause`
    /// seconds and choose the next point; the points come from `seed`. Throws
    /// std::invalid_argument for an empty area or a negative or non-finite pause.
    static Showcase roam(std::size_t agents, kinetra::Aabb area, float pause, std::uint32_t seed);
    /// Agent i follows `slots[i]` of `lures`. Every quarter second each agent is sent to its
    /// slot, half a second ahead of its lure's motion; with `rotate` the offsets turn with
    /// the lure's heading, as in a formation. Throws std::invalid_argument for a lure with
    /// fewer than two corners, a loop of zero length, a negative or non-finite speed, or a
    /// slot that names no lure or has a non-finite offset.
    static Showcase follow(std::vector<Lure> lures, std::vector<Slot> slots, bool rotate);

    /// Number of agents the script expects.
    std::size_t agent_count() const { return legs_.size(); }
    /// Current position of lure `index` of a follow script. Throws std::out_of_range for
    /// another index, and in a shuttle or roam script, which has no lures.
    kinetra::Vec2 lure_position(std::size_t index) const;
    /// Number of lures: those of a follow script, none in a shuttle or roam script (#255).
    std::size_t lure_count() const;
    /// The corners of lure `index`'s loop in a follow script (#255). Throws as lure_position().
    std::span<const kinetra::Vec2> lure_loop(std::size_t index) const;
    /// The stop that agent `index` of a shuttle heads for or holds at; none in a roam or
    /// follow script. Throws std::out_of_range for an index beyond agent_count().
    std::optional<kinetra::Vec2> stop(std::size_t index) const;
    /// All stops of agent `index` of a shuttle, in the order it visits them; none in a roam
    /// or follow script (#255). Throws std::out_of_range for an index beyond agent_count().
    std::span<const kinetra::Vec2> stops(std::size_t index) const;
    /// Where agent `index` of a follow script heads now: its slot, half a second ahead of
    /// its lure. Throws std::out_of_range for an index beyond the slots, and in a shuttle or
    /// roam script, which has no slots.
    kinetra::Vec2 slot_target(std::size_t index) const;
    /// Where the slot of agent `index` of a follow script is now (FollowScript::slot_position()).
    /// Throws as slot_target().
    kinetra::Vec2 slot_position(std::size_t index) const;
    /// The velocity that holds agent `index` of a follow script, `agent` at `position` with top
    /// speed `max_speed`, in its slot (FollowScript::tracking_velocity(), #247 step 12): for an
    /// awake agent the script owns that holds, after an update whose SlotKeeping tracked; none
    /// for any other agent, and in a shuttle or roam script. Throws std::out_of_range for an
    /// index beyond agent_count().
    std::optional<kinetra::Vec2> tracking_velocity(std::size_t index, const Agent &agent,
                                                   kinetra::Vec2 position, float max_speed) const;

    /// Advances the script by `dt` seconds and commands the awake agents whose leg begins.
    /// A dormant agent waits until it wakes. In a shared turn the group does not wait for a
    /// dormant agent that holds, and the agent joins the first turn after it wakes, at the
    /// group's stop; one that fell asleep during its leg holds the group until it wakes (the
    /// authored scenarios keep every agent awake). An agent released to a user's command misses
    /// the shared turns until it holds, then joins the next one at the group's stop.
    /// Returns the indices of the agents it commanded, valid until the next update(), so
    /// the caller can end what their old goal started (a passing plan). A follow script keeps
    /// its slots as `keeping` says (#247, step 12); the other scripts ignore it. Throws
    /// std::invalid_argument, before anything changes, for a negative or non-finite `dt`,
    /// or when `agents` holds another number of agents than agent_count(), and what
    /// FollowScript::update() throws.
    std::span<const std::size_t> update(float dt, std::span<Agent> agents, const SlotKeeping &keeping = {});
    /// Leaves agent `index` to a command of the user until it holds at that goal; then the
    /// script takes it back. Throws std::out_of_range for an index beyond agent_count().
    void release(std::size_t index);

    /// Writes the showcase to `out`, its rules included, as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// The showcase store_state() wrote. Throws std::runtime_error for text it did not write.
    static Showcase restored_state(kinetra::StateReader &in);

  private:
    /// The closed set of scripts.
    using Script = std::variant<ShuttleScript, RoamScript, FollowScript>;

    Script script_;
    /// Whether the last update's SlotKeeping tracked the slots by velocity.
    bool tracking_{};
    /// Per agent, the seconds held and the user's release, and the agents commanded by the
    /// last update().
    ShowcaseLegs legs_;

    /// Runs `script`, whose agents have held for `held` seconds already.
    Showcase(Script script, float held);
};

} // namespace demo
