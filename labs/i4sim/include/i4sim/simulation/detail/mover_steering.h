#pragma once
#include "i4sim/simulation/detail/motion_tick.h"
#include "i4sim/simulation/motion_aids.h"

#include <kinetra/simulation/diagnostic_record.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <optional>
#include <span>
#include <variant>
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

/// Improved: priority steering's collision force, then Kinetra's seek and avoidance
/// (kinetra::steer) toward the target, with the borders after.
struct ImprovedSteering {};
/// Original: priority steering alone, as in the original factory, without the border step.
struct OriginalSteering {};
/// Experimental RVO: priority steering's collision force, then tangent steering around the
/// neighbors' predicted conflicts, with the borders after.
struct ExperimentalRvoSteering {};
/// Reciprocal: priority steering's collision force, then a seek corrected by Kinetra's
/// reciprocal avoidance (kinetra::avoid_collisions), with the borders after; the only profile
/// whose avoidance can be limited.
struct ReciprocalSteering {};
/// The settings of Reciprocal's avoidance (kinetra::avoid_collisions) under `motion`: its limits,
/// horizon and clearance, its rounding guards, the switches of #245 that `motion` turns on, and
/// under guaranteed avoidance the hard constraints (kinetra::AvoidanceGuarantee::hard), for a
/// mover that moves by its end velocity over one step (dt = 1).
kinetra::AvoidanceSettings reciprocal_avoidance(const PerTickSettings &motion);
/// Whether the snapshot's mover `id`, `body`, shares avoidance with the movers that steer
/// around it: not when it stands fixed (held, standing, holding the right of way) or traffic
/// holds it at a junction or corridor; the others then avoid it alone.
bool cooperates(const Fleet &fleet, const kinetra::Body &body, std::size_t id);

/// The steering of each SteeringProfile, a closed set: one alternative per profile, which
/// MoverSteering visits. The alternatives carry no data; the setting stays the enum, which
/// files, the menu and the sweeps name.
using ProfileSteering =
    std::variant<ImprovedSteering, OriginalSteering, ExperimentalRvoSteering, ReciprocalSteering>;
/// The alternative that steers under `profile`.
ProfileSteering profile_steering(SteeringProfile profile);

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
    /// Mover-ticks, over the whole run, in which a mover's reciprocal avoidance was infeasible
    /// (kinetra::AvoidanceResult::feasible false): no velocity within the limits satisfied every
    /// constraint, so the minimax relaxation let a pair close. replay() does not count.
    std::uint64_t infeasible_solves() const { return infeasible_solves_; }
    /// Mover-ticks, over the whole run, in which guaranteed avoidance found a neighbor or border
    /// that started outside the guarantee (kinetra::AvoidanceResult::unguarded), closer than the
    /// clearance with the braking distances counted. replay() does not count.
    std::uint64_t unguarded_solves() const { return unguarded_solves_; }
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

    /// What changes while it runs, as lines of state text (kinetra/simulation/state_text.h), and
    /// back into one built from the same blueprint and settings (Simulation::store()).
    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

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

    /// What steer() tells of one mover's steering: whether it counts as limited, whether its
    /// reciprocal avoidance was infeasible (kinetra::AvoidanceResult::feasible false), and
    /// whether under the guarantee it had a pair outside it (AvoidanceResult::unguarded).
    struct Steered {
        bool limited{}, infeasible{}, unguarded{};
    };
    /// Steers mover `index`, the fleet's `m`, from `read` under its profile's alternative of
    /// ProfileSteering: writes `m.forces` and the aids when it is aided.
    Steered steer(std::size_t index, Mover &m, const SteeringRead &read);
    /// One mover's steering in a tick or a replay: what steer() hands every profile.
    struct Call;
    /// The steering of each profile, which steer() visits; each returns whether the mover
    /// counts as limited, and Reciprocal's sets the call's `infeasible`.
    bool steer_as(const ImprovedSteering &, Call &call);
    bool steer_as(const OriginalSteering &, Call &call);
    bool steer_as(const ExperimentalRvoSteering &, Call &call);
    bool steer_as(const ReciprocalSteering &, Call &call);
    /// The start of every profile but Original: priority steering's forces where a view reads
    /// them or the mover is aided, and otherwise its collision force alone.
    void collision_force(Call &call);
    /// The end of every profile but Original: the collision force overrides the acceleration,
    /// and the borders constrain it (kinetra::constrain_borders).
    void constrain(Call &call);

    std::size_t avoidance_limited_{};
    std::uint64_t infeasible_solves_{}, unguarded_solves_{};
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
    /// What guaranteed avoidance avoids: `around.agents`, and its borders as fixed boxes with hard
    /// constraints alone, which keep a mover the clearance from each (border_agent()).
    std::vector<kinetra::AvoidanceAgent> guarded_agents_;
    std::span<const kinetra::AvoidanceAgent> guarded_agents(const Surroundings &around,
                                                            const PerTickSettings &motion);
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
