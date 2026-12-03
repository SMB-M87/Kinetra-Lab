#pragma once
#include "i4sim/simulation/detail/motion_tick.h"
#include "i4sim/simulation/motion_aids.h"

#include <kinetra/simulation/diagnostic_record.h>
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
/// many movers' reciprocal avoidance was limited, and the record of the diagnosis: whether
/// steering fills the diagnostic parts of the forces, which it writes into each mover's
/// `forces`, and the motion aids of the aided movers, by fleet index. Those only observe: a
/// run is the same tick for tick with or without them. While keep_inputs() is on, it keeps
/// what each mover's steering read in the last tick, so that the refill step
/// (kinetra::RefillDiagnostics with ReplaySteering) can fill the forces and aids again for
/// another choice while no tick runs.
class MoverSteering {
  public:
    /// What steering diagnoses per mover, by fleet index: the choice of the diagnostic forces
    /// and of the aided movers, and the aids. The forces stay in each mover's `forces`.
    using Record = kinetra::DiagnosticRecord<MoverAids, kinetra::NoForces, std::size_t>;

    /// Starts a tick over a fleet of `movers` under the step's motion settings `motion`: no
    /// mover limited or steered yet, no aids recorded yet, and the record begun for the
    /// fleet, its movers kept while keep_inputs() is on. Call it once before the first mover
    /// of a tick.
    void begin_tick(std::size_t movers, const PerTickSettings &motion);
    /// Chooses mover `step.mover`'s acceleration and records its aids when it is aided.
    void run(MoverStep &step);
    /// Steers every mover of `movers`, the fleet of the last tick, that steered in that tick
    /// and that the record, begun again (Record::restart()), diagnoses under its choice now,
    /// again from what it read then: its forces with their diagnostic parts and its aids, bit
    /// for bit what that tick would have given under this choice. Its acceleration and every
    /// other field stay as they were, and so does avoidance_limited(). `around` holds what
    /// each of them steered around in that tick (NeighborQuery::surroundings()). The replay
    /// of the refill step (ReplaySteering), for a simulation that runs no tick, so that a
    /// view shows the choice at once; the record is replayable only after a tick under
    /// keep_inputs().
    void replay(std::vector<Mover> &movers, std::span<const Surroundings> around);

    /// Movers whose reciprocal avoidance was infeasible or overridden in the last tick.
    std::size_t avoidance_limited() const { return avoidance_limited_; }
    /// Whether each tick keeps what the movers' steering read, for refill() (Simulation::
    /// keep_steering()); off by default, so a headless run copies nothing. Takes effect from
    /// the next tick.
    void keep_inputs(bool keep) { keep_inputs_ = keep; }
    bool keeps_inputs() const { return keep_inputs_; }
    /// Whether steering fills the diagnostic parts of each mover's forces
    /// (Simulation::diagnose_forces()).
    void diagnose_forces(bool enabled) { record_.record_forces(enabled); }
    bool diagnosing_forces() const { return record_.records_forces(); }
    /// Which movers' aids steering records (Simulation::record_aids()), and what it recorded:
    /// what mover `mover`'s steering took into account in the last tick, while it is aided.
    /// Null for a mover that did not steer in that tick (held, standing, a manual target it
    /// reached) or is not aided, and while nothing is recorded. Valid until the next tick.
    void record_aids(kinetra::AidedBodies movers, std::optional<std::size_t> selected) {
        record_.record_aids(movers);
        record_.select(selected);
    }
    const MoverAids *aids(std::size_t mover) const { return record_.aids(mover); }
    /// The record, which the refill step begins again and fills (ReplaySteering).
    Record &record() { return record_; }
    const Record &record() const { return record_; }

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

    /// What one mover's steering reads: in a tick the step's, in replay() the kept ones.
    struct SteeringRead {
        /// Its body as the fleet holds it, and as the snapshot does.
        const kinetra::Body &body, &start;
        Vec2 target;
        bool arrival;
        const Surroundings &around;
        const PerTickSettings &motion;
    };

    /// Steers mover `index`, the fleet's `m`, from `read`: writes `m.forces` and the aids when
    /// it is aided. Returns whether it counts as limited.
    bool steer(std::size_t index, Mover &m, const SteeringRead &read);

    std::size_t avoidance_limited_{};
    bool keep_inputs_{};
    /// The choice of the diagnosis and the aids of the last tick, or of the last refill.
    Record record_;
    /// The motion settings of the last tick, and per mover what its steering read then
    /// besides its surroundings.
    PerTickSettings motion_;
    std::vector<Kept> kept_;
    /// Per mover, its own body as steering last took it, kept from tick to tick so that
    /// assign_valid() checks only what changed.
    std::vector<kinetra::ValidBody> valid_agents_;
    /// The neighbors as plain bodies, for the experimental RVO profile's tangent steering.
    std::vector<kinetra::Body> plain_neighbors_;
    /// `around.neighbors` as plain bodies, in plain_neighbors_.
    const std::vector<kinetra::Body> &plain_neighbors(const Surroundings &around);
};

/// What the replay of the movers' steering works on: the steering, the fleet of the last
/// tick and what each mover steered around in it. Made for one run of the refill step.
struct SteeringReplay {
    MoverSteering &steering;
    std::vector<Mover> &movers;
    std::span<const Surroundings> around;
};

/// The replay of the last tick's steering, which kinetra::RefillDiagnostics runs when the
/// steering's record chose otherwise since its fill (MotionStep::refill_steering()): it
/// steers the diagnosed movers again from their kept inputs (MoverSteering::replay()).
struct ReplaySteering {
    /// The record the replay fills: the steering's.
    MoverSteering::Record &record(SteeringReplay &replay) const { return replay.steering.record(); }
    void run(SteeringReplay &replay) const { replay.steering.replay(replay.movers, replay.around); }
};
} // namespace i4sim::detail
