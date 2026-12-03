#pragma once
#include "i4sim/simulation/detail/contact_resolver.h"
#include "i4sim/simulation/detail/event_log.h"
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/motion_tick.h"
#include "i4sim/simulation/detail/mover_motion.h"
#include "i4sim/simulation/detail/mover_steering.h"
#include "i4sim/simulation/detail/neighbor_query.h"
#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/right_of_way_adapter.h"
#include "i4sim/simulation/detail/safety_stop.h"
#include "i4sim/simulation/motion_aids.h"

#include <kinetra/simulation/pipeline.h>

#include <cstddef>
#include <cstdint>
#include <optional>

namespace i4sim::detail {
/// Route preparation, a system of a motion tick. With coordination on (junction or corridor
/// traffic on a floor that has such zones, or predictive passing in a fleet of more than
/// one), it follows every mover's route before coordination reads the routes, and says so
/// (`MotionTick::routes_prepared`); otherwise each mover follows its route in its own step.
struct PrepareRoutes {
    void run(MotionTick &tick) const;
};

/// Traffic and passing coordination, a system of a motion tick: it clears the stop lines,
/// controls and coordination flags of the last tick, marks the holders of the right of way
/// again, and then lets corridor recovery and predictive passing claim movers before zone
/// admission, which skips the zones of the movers they claimed. It reads the tick's snapshot.
struct CoordinateTraffic {
    void run(MotionTick &tick) const;
};

/// The steps of one mover's move in a motion tick, in the order they run: what it steers
/// around, where it steers, the acceleration its profile chooses, its new velocity, SAFETY
/// STOP, the move, its route progress and its arrival. `NeighborQuery`, `MoverSteering` and
/// `SafetyStop` keep state from mover to mover and tick to tick; the others are stateless.
///
/// Of the pipeline's switches only `SafetyStop`'s leaves a tick that runs: switched off, it
/// gives the run of `MotionSettings::safety_stop` off. The other steps hand the next what it
/// cannot do without (the surroundings, the target, the velocity), and a mover that skips one
/// has no defined move.
using MoverPipeline = kinetra::Pipeline<MoverStep, NeighborQuery, ChooseTarget, MoverSteering, Accelerate,
                                        SafetyStop, Advance, TrackProgress, Arrive>;
/// The positions in `MoverPipeline` of the steps that code reaches by `system<>()`.
namespace mover_step {
inline constexpr std::size_t neighbors = 0, steering = 2, safety_stop = 4;
} // namespace mover_step

/// The movers' moves, a system of a motion tick: every mover that moves takes its steps
/// (`MoverPipeline`), one mover after the other in fleet order.
///
/// The movers move in turn, not step by step across the fleet: SAFETY STOP keeps a mover
/// clear of its neighbors where they stand now, those earlier in the fleet having moved
/// already, and a mover that follows its route in its own step replans it around the fleet
/// as it stands then. A mover without a product counts an idle tick; a held or standing
/// mover takes no step.
class MoveMovers {
  public:
    void run(MotionTick &tick);

    /// The steps, to read a step's state between ticks, or to switch a step off, which is a
    /// debug function (kinetra::Pipeline): no simulation setting or command does it.
    MoverPipeline &steps() { return steps_; }
    const MoverPipeline &steps() const { return steps_; }

  private:
    MoverPipeline steps_;
};

/// The systems of a motion tick, in the order they run: RIGHT OF WAY's decisions from the
/// last tick's state, route preparation, the snapshot of the bodies, traffic and passing
/// coordination, every mover's move, and the contacts.
///
/// Of the pipeline's switches only `RightOfWayAdapter`'s gives the run of a setting: switched
/// off, no mover holds a right of way, as with `MotionSettings::right_of_way` off from the
/// start. `SnapshotBodies` cannot be switched off: the systems after it read its snapshot.
using MotionPipeline = kinetra::Pipeline<MotionTick, RightOfWayAdapter, PrepareRoutes, SnapshotBodies,
                                         CoordinateTraffic, MoveMovers, ContactResolver>;
/// The positions in `MotionPipeline` of the systems that code reaches by `system<>()`.
namespace motion_system {
inline constexpr std::size_t right_of_way = 0, movers = 4, contacts = 5;
} // namespace motion_system

/// One movement tick for every mover: route following, traffic and passing coordination,
/// steering under the selected profile, integration, arrival, and contact resolution. It is
/// the pipeline of a motion tick (`MotionPipeline`) and the view of what the tick's systems
/// keep and count.
///
/// Every mover steers against the same snapshot of the bodies taken before anyone moves,
/// so what a mover steers around does not depend on mover order. Contacts are counted before
/// they are resolved: a pair that keeps touching counts as one contact for as long as it
/// lasts. The systems hold all state of the motion from tick to tick, and the pipeline holds
/// them by value: a copy of a motion step runs on independently. Every system and step is
/// on; nothing here switches one off.
class MotionStep {
  public:
    /// Moves all movers by one tick. Adds each mover's travelled distance to its product.
    void run(Goals &goals, Production &production) {
        MotionTick tick{goals, production};
        pipeline_.run(tick);
    }

    /// Contacts that started, over the whole run: a mover pair or mover-border pair that keeps
    /// touching counts once.
    std::uint64_t collisions() const { return contacts().collisions(); }
    /// Ticks summed over all touching mover and mover-border pairs.
    std::uint64_t contact_ticks() const { return contacts().contact_ticks(); }
    /// Movers whose reciprocal avoidance was infeasible or overridden in the last tick.
    std::size_t avoidance_limited() const { return steering().avoidance_limited(); }
    /// SAFETY STOP: stops that started, over the whole run, and ticks summed over every
    /// mover that the safety stop shortened. A mover stopped in consecutive ticks counts once;
    /// each stop is a tick in which steering would have let it touch.
    std::uint64_t safety_stops() const { return safety_stop().stops(); }
    std::uint64_t safety_stop_ticks() const { return safety_stop().stop_ticks(); }
    /// Whether steering fills the diagnostic parts of each mover's forces
    /// (Simulation::diagnose_forces()).
    void diagnose_forces(bool enabled) { steering().diagnose_forces(enabled); }
    bool diagnosing_forces() const { return steering().diagnosing_forces(); }
    /// Which movers' aids steering records (Simulation::record_aids()), and what it recorded:
    /// what mover `mover`'s steering took into account in the last tick, while it is aided.
    /// Null for a mover that did not steer in that tick (held, standing, a manual target it
    /// reached) or is not aided, and while nothing is recorded. Valid until the next tick.
    void record_aids(kinetra::AidedBodies movers, std::optional<std::size_t> selected) {
        steering().record_aids(movers, selected);
    }
    const MoverAids *aids(std::size_t mover) const { return steering().aids(mover); }
    /// Whether each tick keeps what the movers' steering read, for refill_steering().
    void keep_steering(bool keep) { steering().keep_inputs(keep); }
    /// The refill step of a frame, after its ticks: kinetra::RefillDiagnostics with
    /// ReplaySteering, which fills the forces of `fleet`'s movers and the aids again from what
    /// the last tick's steering read, when the diagnosis or the aided movers changed since
    /// (MoverSteering::replay()). Only after a tick under keep_steering().
    void refill_steering(std::vector<Mover> &fleet) {
        SteeringReplay replay{steering(), fleet,
                              movers().steps().system<mover_step::neighbors>().surroundings()};
        refill_.run(replay);
    }
    /// Ends every right of way at once, with an event per holder; for turning RIGHT OF WAY off
    /// or choosing a profile that ignores it.
    void end_right_of_way(Fleet &fleet, std::uint64_t tick, EventLog &log) {
        RightOfWayAdapter &right_of_way = pipeline_.system<motion_system::right_of_way>();
        right_of_way.end(fleet, tick, log);
    }

  private:
    // Each accessor names its system's type, so a position that no longer holds that system
    // does not compile.
    const ContactResolver &contacts() const { return pipeline_.system<motion_system::contacts>(); }
    const MoveMovers &movers() const { return pipeline_.system<motion_system::movers>(); }
    MoveMovers &movers() { return pipeline_.system<motion_system::movers>(); }
    const MoverSteering &steering() const { return movers().steps().system<mover_step::steering>(); }
    MoverSteering &steering() { return movers().steps().system<mover_step::steering>(); }
    const SafetyStop &safety_stop() const { return movers().steps().system<mover_step::safety_stop>(); }

    MotionPipeline pipeline_;
    /// The step that fills the steering's record again between ticks (refill_steering()).
    kinetra::RefillDiagnostics<ReplaySteering> refill_;
};
} // namespace i4sim::detail
