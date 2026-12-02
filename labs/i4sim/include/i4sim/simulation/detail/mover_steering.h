#pragma once
#include "i4sim/simulation/detail/motion_tick.h"
#include "i4sim/simulation/motion_aids.h"

#include <kinetra/simulation/physics.h>

#include <cstddef>
#include <optional>
#include <span>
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
/// While keep_inputs() is on, it keeps what each mover's steering read in the last tick, so
/// that refill() can fill the forces and aids again for another choice while no tick runs.
class MoverSteering {
  public:
    /// Starts a tick over a fleet of `movers` under the step's motion settings `motion`: no
    /// mover limited or steered yet, no aids recorded yet. Call it once before the first
    /// mover of a tick.
    void begin_tick(std::size_t movers, const StepMotion &motion);
    /// Chooses mover `step.mover`'s acceleration and records its aids when it is aided.
    void run(MoverStep &step);
    /// Steers every mover of `movers`, the fleet of the last tick, that steered in that tick
    /// again from what it read then, when the diagnosis or the aided movers chosen now differ
    /// from those the last tick or refill filled: its forces with their diagnostic parts and
    /// its aids, bit for bit what that tick would have given under this choice. Its
    /// acceleration and every other field stay as they were, and so does avoidance_limited().
    /// `around` holds what each of them steered around in that tick
    /// (NeighborQuery::surroundings()). For a simulation that runs no tick, so that a view
    /// shows the choice at once. Does nothing while keep_inputs() is off.
    void refill(std::vector<Mover> &movers, std::span<const Surroundings> around);

    /// Movers whose reciprocal avoidance was infeasible or overridden in the last tick.
    std::size_t avoidance_limited() const { return avoidance_limited_; }
    /// Whether each tick keeps what the movers' steering read, for refill() (Simulation::
    /// keep_steering()); off by default, so a headless run copies nothing. Takes effect from
    /// the next tick.
    void keep_inputs(bool keep) { keep_inputs_ = keep; }
    bool keeps_inputs() const { return keep_inputs_; }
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
        if (movers == AidedMovers::none) {
            aids_.clear();
            filled_aids_ = AidedMovers::none;
            filled_mover_.reset();
        }
    }
    const MoverAids *aids(std::size_t mover) const {
        return mover < aids_.size() && aids_[mover] ? &*aids_[mover] : nullptr;
    }

  private:
    /// What one mover's steering read in the last tick.
    struct Kept {
        /// Whether it steered in that tick; nothing else holds when not.
        bool steered{};
        /// Its body as the fleet held it, and as the snapshot did, which its neighbors saw.
        kinetra::Body body, start;
        Vec2 target{};
        bool arrival{};
    };

    /// What one mover's steering reads: in a tick the step's, in refill() the kept ones.
    struct SteeringRead {
        /// Its body as the fleet holds it, and as the snapshot does.
        const kinetra::Body &body, &start;
        Vec2 target;
        bool arrival;
        const Surroundings &around;
        const StepMotion &motion;
    };

    /// Steers mover `index`, the fleet's `m`, from `read`: writes `m.forces` and the aids when
    /// it is aided. Returns whether it counts as limited.
    bool steer(std::size_t index, Mover &m, const SteeringRead &read);
    /// Whether mover `index` is aided under the choice now.
    bool aided(std::size_t index) const {
        return aided_ == AidedMovers::all || (aided_ == AidedMovers::selected && aided_mover_ == index);
    }

    std::size_t avoidance_limited_{};
    bool keep_inputs_{};
    bool diagnose_forces_{};
    AidedMovers aided_{AidedMovers::none};
    std::optional<std::size_t> aided_mover_;
    /// Per mover, while aided_ is not none: the aids of the last tick.
    std::vector<std::optional<MoverAids>> aids_;
    /// What the forces and aids were filled for: diagnosed or not, and the aided movers.
    bool filled_diagnosis_{};
    AidedMovers filled_aids_{AidedMovers::none};
    std::optional<std::size_t> filled_mover_;
    /// The motion settings of the last tick, and per mover what its steering read then
    /// besides its surroundings.
    StepMotion motion_;
    std::vector<Kept> kept_;
    /// Per mover, its own body as steering last took it, kept from tick to tick so that
    /// assign_valid() checks only what changed.
    std::vector<kinetra::ValidBody> valid_agents_;
    /// The neighbors as plain bodies, for the experimental RVO profile's tangent steering.
    std::vector<kinetra::Body> plain_neighbors_;
    /// `around.neighbors` as plain bodies, in plain_neighbors_.
    const std::vector<kinetra::Body> &plain_neighbors(const Surroundings &around);
};
} // namespace i4sim::detail
