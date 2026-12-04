#pragma once

#include "demo/world/agent.h"
#include "demo/world/showcase_legs.h"
#include "demo/world/tuning.h"

#include <kinetra/simulation/math.h>

#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
#include <utility>
#include <vector>

namespace demo {

/// When the agents of a shuttle turn toward their next stop.
enum class Turn {
    /// All at once, when every agent has held for the pause (as i4sim's showcase scenes do).
    together,
    /// Each agent on its own, when it has held for the pause.
    alone,
};

/// A closed loop that a lure travels at a fixed speed, for a FollowScript.
struct Lure {
    /// Corners of the loop in world units, at least two; the last one connects to the first.
    std::vector<kinetra::Vec2> loop;
    /// Units per second along the loop.
    float speed{};
    /// Where the lure starts, as a distance along the loop in world units.
    float start{};
};

/// An agent's place behind a lure, for a FollowScript.
struct Slot {
    /// Index into the lures.
    std::size_t lure{};
    /// Offset from the lure in world units: in the lure's frame (x ahead, y to its left) when
    /// the script rotates slots, in the world's frame otherwise.
    kinetra::Vec2 offset;
};

// The three scripts of a Showcase, one alternative each of its std::variant. A script decides
// which agents start a leg in an update and where they go; the ShowcaseLegs it is handed keep
// what all three share (the time held, the user's release, the agents commanded) and start
// the leg. Agent i of the simulation is agent i of a script. Distances are world units, times
// simulated seconds. Value types: a copy is an independent script.

/// Agents cycle through their own stops and wait at each one.
class ShuttleScript {
  public:
    /// Agent i cycles through `stops[i]`, starting at its first stop, and waits `pause`
    /// seconds at each stop; `turn` says whether agents turn together or alone. The agents
    /// hold at their first stop for the whole pause already, so the first update sends
    /// every agent to its second stop at once. Throws std::invalid_argument for a negative
    /// or non-finite pause, then for an agent with fewer than two stops or a non-finite stop.
    ShuttleScript(std::vector<std::vector<kinetra::Vec2>> stops, Turn turn, float pause);

    /// Number of agents.
    std::size_t agent_count() const { return stops_.size(); }
    /// Seconds an agent waits at a stop.
    float pause() const { return pause_; }
    /// The stop that agent `index` heads for or holds at. Throws std::out_of_range for an
    /// index beyond agent_count().
    kinetra::Vec2 stop(std::size_t index) const { return stops_.at(index)[next_.at(index)]; }

    /// Sends on, after `dt` more seconds, the agents whose pause is over: together, the
    /// group of agents `legs` does not release once every one of them holds, with an awake
    /// one among them, and the group has held for the pause, each to the group's next stop;
    /// alone, every agent that has held for the pause, to its own next stop.
    void update(float dt, std::span<Agent> agents, ShowcaseLegs &legs);

  private:
    std::vector<std::vector<kinetra::Vec2>> stops_;
    /// Per agent, the index into its stops of the stop it heads for or holds at.
    std::vector<std::size_t> next_;
    Turn turn_;
    float pause_;
    /// Together: seconds every agent has held at once.
    float group_held_;
    /// Together: the shared turns so far; a turn sends its agents to this stop of their lists.
    std::size_t turns_{};

    /// Sends agent `index` to its next stop, unless it is dormant.
    void send(std::size_t index, Agent &agent, ShowcaseLegs &legs);
};

/// Agents travel to random points of an area and wait at each one.
class RoamScript {
  public:
    /// `agents` agents each travel to a random point of `area`, hold there for `pause`
    /// seconds and choose the next point; the points come from `seed`. The agents hold for
    /// the whole pause already, so the first update sends them all. Throws
    /// std::invalid_argument for a negative or non-finite pause, then for an area that is
    /// not finite or empty.
    RoamScript(std::size_t agents, kinetra::Aabb area, float pause, std::uint32_t seed);

    /// Number of agents.
    std::size_t agent_count() const { return agents_; }
    /// Seconds an agent waits at a point.
    float pause() const { return pause_; }

    /// Sends every agent that has held for the pause to the next random point; the points
    /// are drawn in agent order, x before y, only for the agents sent.
    void update(float dt, std::span<Agent> agents, ShowcaseLegs &legs);

  private:
    std::size_t agents_;
    kinetra::Aabb area_;
    float pause_;
    std::mt19937 random_;
};

/// Agents follow slots behind lures that travel closed loops.
class FollowScript {
  public:
    /// Agent i follows `slots[i]` of `lures`. Every quarter second each agent is sent to its
    /// slot, half a second ahead of its lure's motion, starting with the first update; with
    /// `rotate` the offsets turn with the lure's heading, as in a formation. Throws
    /// std::invalid_argument for a lure with fewer than two corners, a loop of zero length,
    /// a negative or non-finite speed, or a slot that names no lure.
    FollowScript(std::vector<Lure> lures, std::vector<Slot> slots, bool rotate);

    /// Number of agents.
    std::size_t agent_count() const { return slots_.size(); }
    /// Current position of lure `index`. Throws std::out_of_range for another index.
    kinetra::Vec2 lure_position(std::size_t index) const;
    /// Where agent `index` heads now: its slot, half a second ahead of its lure. Throws
    /// std::out_of_range for an index beyond the slots.
    kinetra::Vec2 slot_target(std::size_t index) const;

    /// Moves the lures on by `dt` seconds and, every quarter second, sends every agent that
    /// `legs` does not release to its slot. Per tick (the default) a command is due a quarter
    /// second after the tick that gave the last one, so the interval rounds up to whole ticks
    /// and its length depends on the tick; with `numerics.rules_in_seconds` it is due a quarter
    /// second after the last one was due, four commands per second at every tick rate, at the
    /// same ticks as per tick at 120 ticks per second (for runs shorter than about 55 hours,
    /// after which the float tick, a little longer than 1/120 s, puts one command a tick early).
    void update(float dt, std::span<Agent> agents, ShowcaseLegs &legs, const NumericsSettings &numerics = {});

  private:
    /// Seconds between two commands of a following agent.
    static constexpr float follow_interval = 0.25f;
    /// Seconds of its lure's travel by which a following agent's target leads the lure.
    static constexpr float follow_lead = 0.5f;

    std::vector<Lure> lures_;
    std::vector<Slot> slots_;
    bool rotate_;
    /// How far along its loop each lure is, kept within one lap, so a long run keeps its
    /// precision.
    std::vector<float> travelled_;
    /// Seconds until the next command, per tick.
    float until_command_{};
    /// Seconds until the next command with the rules in seconds; in double, so that the
    /// remainder it keeps does not drift by a float's rounding per command.
    double command_due_{};

    /// Whether a command is due after `dt` more seconds, as update() describes.
    bool command_due(float dt, const NumericsSettings &numerics);

    /// Position and unit direction of `lure` after `distance` units along its loop.
    static std::pair<kinetra::Vec2, kinetra::Vec2> along(const Lure &lure, float distance);
};
} // namespace demo
