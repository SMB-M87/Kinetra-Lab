#pragma once

#include "demo/world/motion_aids.h"

#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/steering.h>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace demo {

/// What the steering of the last tick recorded, for the views that draw it: the steering
/// forces of every steered body while forces are recorded, the motion aids of the aided
/// bodies, and how many awake agents' avoidance could not meet every constraint.
///
/// Entries are per mover of the last tick, by its handle: begin_tick() starts them for the
/// tick's movers, the steering fills them, and forget() drops them when streaming changes the
/// movers. Recording changes no motion. A value type.
class SteeringRecord {
  public:
    /// Whether ticks record the steering forces of every steered body.
    bool records_forces() const { return records_forces_; }
    /// For which bodies ticks record the motion aids.
    AidedBodies aided_bodies() const { return aided_; }
    /// The parts of the steering that set body `body`'s acceleration in the last tick, while
    /// forces are recorded. Legacy steering: kinetra::steer_forces(). Reciprocal avoidance:
    /// `seek` is the acceleration avoid_collisions() chooses with no neighbor, `avoidance` the
    /// result less `seek`, `separation` zero. Null for a body that was not steered (asleep, a
    /// prop, the player under manual control, terrain), while nothing is recorded, and after
    /// forget() until the next tick.
    const kinetra::SteerForces *forces(kinetra::BodyHandle body) const {
        const auto *entry = find(body);
        return entry && entry->forces ? &*entry->forces : nullptr;
    }
    /// What body `body`'s steering took into account in the last tick, while it is aided;
    /// null for a body that was not steered or not aided, while nothing is recorded, and
    /// after forget() until the next tick.
    const MotionAids *aids(kinetra::BodyHandle body) const {
        const auto *entry = find(body);
        return entry && entry->aids ? &*entry->aids : nullptr;
    }
    /// Awake agents whose avoidance could not meet every constraint in the last tick.
    std::size_t avoidance_limited() const { return avoidance_limited_; }

    /// Records the forces from the next tick on; off, a tick computes none and the recorded
    /// ones are dropped.
    void record_forces(bool record);
    /// Records the aids of `bodies` from the next tick on; AidedBodies::none drops the
    /// recorded ones and computes none.
    void record_aids(AidedBodies bodies);
    /// Starts a tick over the movers `movers`: no body has forces or aids yet, and no agent
    /// was limited. Under AidedBodies::selected, `selected` is the body aided in this tick, if
    /// any; otherwise it is ignored.
    void begin_tick(std::span<const kinetra::BodyHandle> movers, std::optional<kinetra::BodyHandle> selected);
    /// Starts the last tick's entries again, for the same movers `movers`, under the forces
    /// and aided bodies chosen now, with `selected` as in begin_tick(); keeps
    /// avoidance_limited(). The steering's kept inputs then fill them (record_steering()).
    void restart(std::span<const kinetra::BodyHandle> movers, std::optional<kinetra::BodyHandle> selected);
    /// Whether the entries hold what the last tick recorded under the forces and aided bodies
    /// chosen now, with `selected` the selected agent's body: false after record_forces(true),
    /// record_aids() with other bodies, or another selection under AidedBodies::selected,
    /// until the next tick or restart().
    bool current(std::optional<kinetra::BodyHandle> selected) const {
        return filled_forces_ == records_forces_ && filled_aids_ == aided_ &&
               aided_body_ == (aided_ == AidedBodies::selected ? selected : std::nullopt);
    }
    /// Drops the recorded forces and aids, after streaming changed the movers.
    void forget();

    /// Whether the steering records the aids of body `body` in this tick.
    bool aided(kinetra::BodyHandle body) const {
        return aided_ == AidedBodies::all || (aided_body_ && *aided_body_ == body);
    }
    /// The aids of body `body` in this tick, new and empty; `body` is a mover of the tick and
    /// aided().
    MotionAids &start_aids(kinetra::BodyHandle body) { return entry(body).aids.emplace(); }
    /// Records `forces` for body `body`, a mover of the tick, while forces are recorded.
    void set_forces(kinetra::BodyHandle body, const kinetra::SteerForces &forces) {
        entry(body).forces = forces;
    }
    /// Counts an agent whose avoidance could not meet every constraint in this tick.
    void count_limited() { ++avoidance_limited_; }

  private:
    /// What one mover's steering recorded.
    struct Entry {
        /// The mover; a default handle for a slot that no mover of the tick holds.
        kinetra::BodyHandle body;
        std::optional<kinetra::SteerForces> forces;
        std::optional<MotionAids> aids;
    };

    bool records_forces_{};
    AidedBodies aided_{AidedBodies::none};
    /// The body whose aids a tick records under AidedBodies::selected; set per tick.
    std::optional<kinetra::BodyHandle> aided_body_;
    /// What the entries were filled for: forces or not, and for which bodies the aids.
    bool filled_forces_{};
    AidedBodies filled_aids_{AidedBodies::none};
    /// Per handle slot of the last tick's movers, while forces or aids are recorded.
    std::vector<Entry> entries_;
    std::size_t avoidance_limited_{};

    /// The entry of `body`, or null when it was no mover of the last tick.
    const Entry *find(kinetra::BodyHandle body) const {
        return body.slot < entries_.size() && entries_[body.slot].body == body ? &entries_[body.slot]
                                                                               : nullptr;
    }
    /// The entry of `body`, a mover of this tick.
    Entry &entry(kinetra::BodyHandle body) { return entries_[body.slot]; }
};

} // namespace demo
