#pragma once

#include "demo/world/motion_aids.h"

#include <kinetra/simulation/steering.h>

#include <cstddef>
#include <optional>
#include <vector>

namespace demo {

/// What the steering of the last tick recorded, for the views that draw it: the steering
/// forces of every steered body while forces are recorded, the motion aids of the aided
/// bodies, and how many awake agents' avoidance could not meet every constraint.
///
/// Entries are per body id of the last tick: begin_tick() sizes them for the tick's moving
/// bodies, the steering fills them, and forget() drops them when the bodies are renumbered.
/// Recording changes no motion. A value type.
class SteeringRecord {
  public:
    /// Whether ticks record the steering forces of every steered body.
    bool records_forces() const { return records_forces_; }
    /// For which bodies ticks record the motion aids.
    AidedBodies aided_bodies() const { return aided_; }
    /// The parts of the steering that set body `id`'s acceleration in the last tick, while
    /// forces are recorded. Legacy steering: kinetra::steer_forces(). Reciprocal avoidance:
    /// `seek` is the acceleration avoid_collisions() chooses with no neighbor, `avoidance` the
    /// result less `seek`, `separation` zero. Null for a body that was not steered (asleep, a
    /// prop, the player under manual control), while nothing is recorded, and after forget()
    /// until the next tick.
    const kinetra::SteerForces *forces(std::size_t id) const {
        return id < forces_.size() && forces_[id] ? &*forces_[id] : nullptr;
    }
    /// What body `id`'s steering took into account in the last tick, while it is aided;
    /// null for a body that was not steered or not aided, while nothing is recorded, and
    /// after forget() until the next tick.
    const MotionAids *aids(std::size_t id) const {
        return id < aids_.size() && aids_[id] ? &*aids_[id] : nullptr;
    }
    /// Awake agents whose avoidance could not meet every constraint in the last tick.
    std::size_t avoidance_limited() const { return avoidance_limited_; }

    /// Records the forces from the next tick on; off, a tick computes none and the recorded
    /// ones are dropped.
    void record_forces(bool record);
    /// Records the aids of `bodies` from the next tick on; AidedBodies::none drops the
    /// recorded ones and computes none.
    void record_aids(AidedBodies bodies);
    /// Starts a tick over `moving_count` moving bodies: no body has forces or aids yet, and
    /// no agent was limited. Under AidedBodies::selected, `selected` is the body aided in
    /// this tick, if any; otherwise it is ignored.
    void begin_tick(std::size_t moving_count, std::optional<std::size_t> selected);
    /// Drops the recorded forces and aids, which belong to body ids that changed.
    void forget();

    /// Whether the steering records the aids of body `id` in this tick.
    bool aided(std::size_t id) const {
        return aided_ == AidedBodies::all || (aided_body_ && *aided_body_ == id);
    }
    /// The aids of body `id` in this tick, new and empty; `id` is a moving body of the tick
    /// and aided().
    MotionAids &start_aids(std::size_t id) { return aids_[id].emplace(); }
    /// Records `forces` for body `id`, a moving body of the tick, while forces are recorded.
    void set_forces(std::size_t id, const kinetra::SteerForces &forces) { forces_[id] = forces; }
    /// Counts an agent whose avoidance could not meet every constraint in this tick.
    void count_limited() { ++avoidance_limited_; }

  private:
    bool records_forces_{};
    /// Per body id of the last tick, while records_forces_: the steering parts of each body
    /// that was steered.
    std::vector<std::optional<kinetra::SteerForces>> forces_;
    AidedBodies aided_{AidedBodies::none};
    /// The body whose aids a tick records under AidedBodies::selected; set per tick.
    std::optional<std::size_t> aided_body_;
    /// Per body id of the last tick, while aided_ is not none: the aids of each aided body.
    std::vector<std::optional<MotionAids>> aids_;
    std::size_t avoidance_limited_{};
};

} // namespace demo
