#pragma once
#include "i4sim/simulation/detail/motion_tick.h"
#include "i4sim/simulation/motion_aids.h"

#include <kinetra/simulation/physics.h>

#include <cstddef>
#include <optional>
#include <vector>

namespace i4sim::detail {
/// Where a mover steers in this tick, a step of its move: its next waypoint, unless something
/// overrides the route for the tick. A make-way trip whose route traffic closed stops where
/// it is; a traffic control (a corridor recovery, a passing plan) gives its own target; the
/// neighbor of a head-on holder of the right of way steers along its clearing direction.
struct ChooseTarget {
    /// Sets `step.target`, `step.arrival` and `step.controlled` for mover `step.mover`.
    void run(MoverStep &step) const;
};

/// The steering of a mover, a step of its move: the acceleration the mover takes in this tick
/// under the selected profile, written to its `forces`.
///
/// It steers the mover from its body in the snapshot toward the step's target around the
/// step's surroundings. It also holds what a view reads of the steering between ticks: how
/// many movers' reciprocal avoidance was limited, the diagnostic parts of the forces and the
/// motion aids. Those only observe: a run is the same tick for tick with or without them.
class MoverSteering {
  public:
    /// Starts a tick over a fleet of `movers`: no mover limited yet, no aids recorded yet.
    /// Call it once before the first mover of a tick.
    void begin_tick(std::size_t movers);
    /// Chooses mover `step.mover`'s acceleration and records its aids when it is aided.
    void run(MoverStep &step);

    /// Movers whose reciprocal avoidance was infeasible or overridden in the last tick.
    std::size_t avoidance_limited() const { return avoidance_limited_; }
    /// Whether steering fills the diagnostic parts of each mover's forces
    /// (Simulation::diagnose_forces()).
    void diagnose_forces(bool enabled) { diagnose_forces_ = enabled; }
    bool diagnosing_forces() const { return diagnose_forces_; }
    /// Which movers' aids steering records (Simulation::record_aids()), and what it recorded:
    /// what mover `mover`'s steering took into account in the last tick, while it is aided.
    /// Null for a mover that did not steer in that tick (held, standing, a manual target it
    /// reached) or is not aided, and while nothing is recorded. Valid until the next tick.
    void record_aids(AidedMovers movers, std::optional<std::size_t> selected) {
        aided_ = movers;
        aided_mover_ = selected;
        if (movers == AidedMovers::none)
            aids_.clear();
    }
    const MoverAids *aids(std::size_t mover) const {
        return mover < aids_.size() && aids_[mover] ? &*aids_[mover] : nullptr;
    }

  private:
    std::size_t avoidance_limited_{};
    bool diagnose_forces_{};
    AidedMovers aided_{AidedMovers::none};
    std::optional<std::size_t> aided_mover_;
    /// Per mover, while aided_ is not none: the aids of the last tick.
    std::vector<std::optional<MoverAids>> aids_;
    /// Per mover, its own body as steering last took it, kept from tick to tick so that
    /// assign_valid() checks only what changed.
    std::vector<kinetra::ValidBody> valid_agents_;
    /// The neighbors as plain bodies, for the experimental RVO profile's tangent steering.
    std::vector<kinetra::Body> plain_neighbors_;
    /// `around.neighbors` as plain bodies, in plain_neighbors_.
    const std::vector<kinetra::Body> &plain_neighbors(const Surroundings &around);
};
} // namespace i4sim::detail
