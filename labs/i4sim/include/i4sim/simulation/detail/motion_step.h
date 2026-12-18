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
#include <kinetra/simulation/state_text.h>
#include <kinetra/view/debug_steer.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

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
/// gives the run of `MotionSettings::safety_stop` off, which stays its switch, so the debug
/// menu has no row for it. The other steps hand the next what it cannot do without (the
/// surroundings, `MoverStep::around`, the target, the velocity), and a mover that skips one
/// has no defined move.
using MoverPipeline = kinetra::Pipeline<MoverStep, NeighborQuery, ChooseTarget, MoverSteering, Accelerate,
                                        SafetyStop, Advance, TrackProgress, Arrive>;
/// The positions in `MoverPipeline` of the steps that code reaches by `system<>()`.
namespace mover_step {
inline constexpr std::size_t neighbors = 0, steering = 2, safety_stop = 4, progress = 6;
} // namespace mover_step

/// The movers' moves, a system of a motion tick: every mover that moves takes its steps
/// (`MoverPipeline`), one mover after the other in fleet order.
///
/// The movers move in turn, not step by step across the fleet: SAFETY STOP keeps a mover
/// clear of its neighbors where they stand now, those earlier in the fleet having moved
/// already, and a mover that follows its route in its own step replans it around the fleet
/// as it stands then. A mover without a product counts an idle tick; a held or standing
/// mover takes no step.
///
/// While SAFETY STOP is on, the steps run in phases across the fleet instead: every mover up to its velocity,
/// SAFETY STOP's plan of every move at once (SafetyStop::plan()), every mover's cut and move, and then every
/// mover's progress and arrival, in fleet order within each phase.
class MoveMovers {
  public:
    void run(MotionTick &tick);

    /// The steps, to read a step's state between ticks, or to switch a step off, which is a
    /// debug function (kinetra::Pipeline): no simulation setting or command does it.
    MoverPipeline &steps() { return steps_; }
    const MoverPipeline &steps() const { return steps_; }

    /// What changes while it runs, as lines of state text (kinetra/simulation/state_text.h), and
    /// back into one built from the same blueprint and settings (Simulation::store()).
    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    MoverPipeline steps_;
    /// The steps of the movers that move in this tick, while they run in phases; kept from tick
    /// to tick for its storage. A step refers to its tick, so a copy starts empty: it holds
    /// nothing between ticks.
    struct Moving {
        std::vector<MoverStep> steps;
        Moving() = default;
        Moving(const Moving &) {}
        Moving(Moving &&) noexcept = default;
        Moving &operator=(const Moving &) {
            steps.clear();
            return *this;
        }
        Moving &operator=(Moving &&) noexcept = default;
        ~Moving() = default;
    } moving_;
};

/// The systems of a motion tick, in the order they run: RIGHT OF WAY's decisions from the
/// last tick's state, route preparation, the snapshot of the bodies, traffic and passing
/// coordination, every mover's move, and the contacts.
///
/// Of the pipeline's switches only `RightOfWayAdapter`'s gives the run of a setting: switched
/// off, no mover holds a right of way, as with `MotionSettings::right_of_way` off from the
/// start. `SnapshotBodies` cannot be switched off: the systems after it read its snapshot.
/// Which systems the debug menu switches, and why, is in `motion_systems`.
using MotionPipeline = kinetra::Pipeline<MotionTick, RightOfWayAdapter, PrepareRoutes, SnapshotBodies,
                                         CoordinateTraffic, MoveMovers, ContactResolver>;
/// The positions in `MotionPipeline` of the systems that code reaches by `system<>()` or
/// switches.
namespace motion_system {
inline constexpr std::size_t right_of_way = 0, prepare_routes = 1, snapshot = 2, coordination = 3, movers = 4,
                             contacts = 5;
} // namespace motion_system

/// Every system of `MotionPipeline`, in tick order, with the label the debug menu's SYSTEMS
/// section and the `systems off` line give it. Switching one off is a debug function
/// (kinetra::Pipeline); only two leave a tick that runs and are not already a setting's:
/// - PREPARE ROUTES: off, every mover follows its route in its own step, after coordination
///   read the routes as the last tick left them (`MotionTick::routes_prepared` stays false).
/// - RESOLVE CONTACTS: off, touching movers are neither counted nor pushed apart; nothing
///   after it in the tick reads what it writes.
///
/// The others have no row. RIGHT OF WAY is switched by `MotionSettings::right_of_way`, which
/// gives the same run. SNAPSHOT BODIES hands every later system its snapshot and spatial index
/// (`MotionTick::index`), which they read without a guard. COORDINATE TRAFFIC clears the last
/// tick's stop lines and controls: off, they would hold movers for good; the traffic and
/// passing settings are its switches. MOVE MOVERS off would stand the fleet while production
/// and time run on, and the frame's steering refill would replay an older tick. SAFETY STOP,
/// a step of MOVE MOVERS, has its setting as its switch too.
inline constexpr std::array<kinetra::SystemSwitch, MotionPipeline::size> motion_systems{{
    {"RIGHT OF WAY", motion_system::right_of_way, false},
    {"PREPARE ROUTES", motion_system::prepare_routes},
    {"SNAPSHOT BODIES", motion_system::snapshot, false},
    {"COORDINATE TRAFFIC", motion_system::coordination, false},
    {"MOVE MOVERS", motion_system::movers, false},
    {"RESOLVE CONTACTS", motion_system::contacts},
}};

/// One movement tick for every mover: route following, traffic and passing coordination,
/// steering under the selected profile, integration, arrival, and contact resolution. It is
/// the pipeline of a motion tick (`MotionPipeline`) and the view of what the tick's systems
/// keep and count.
///
/// Every mover steers against the same snapshot of the bodies taken before anyone moves,
/// so what a mover steers around does not depend on mover order. Contacts are counted before
/// they are resolved: a pair that keeps touching counts as one contact for as long as it
/// lasts. The systems hold all state of the motion from tick to tick, and the pipeline holds
/// them by value: a copy of a motion step runs on independently, with the same systems on.
/// Every system and step is on unless switch_system() turned a system off, a debug function.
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
    /// Of contact_ticks(), those of mover-border pairs.
    std::uint64_t border_contact_ticks() const { return contacts().border_contact_ticks(); }
    /// Movers whose reciprocal avoidance was infeasible or overridden in the last tick.
    std::size_t avoidance_limited() const { return steering().avoidance_limited(); }
    /// Mover-ticks, over the whole run, in which reciprocal avoidance was infeasible
    /// (`MoverSteering::infeasible_solves()`).
    std::uint64_t infeasible_solves() const { return steering().infeasible_solves(); }
    /// Mover-ticks, over the whole run, in which guaranteed avoidance had a pair outside the
    /// guarantee (`MoverSteering::unguarded_solves()`).
    std::uint64_t unguarded_solves() const { return steering().unguarded_solves(); }
    /// SAFETY STOP: stops that started, over the whole run, and ticks summed over every
    /// mover that the safety stop shortened. A mover stopped in consecutive ticks counts once;
    /// each stop is a tick in which steering would have let it touch.
    std::uint64_t safety_stops() const { return safety_stop().stops(); }
    std::uint64_t safety_stop_ticks() const { return safety_stop().stop_ticks(); }
    /// SAFETY STOP's every cut, over the whole run: mover-ticks in which it shortened a move
    /// by any amount, and those of them by a negligible amount (`SafetyStop::cuts()`).
    std::uint64_t safety_cuts() const { return safety_stop().cuts(); }
    std::uint64_t negligible_safety_cuts() const { return safety_stop().negligible_cuts(); }
    /// Of safety_stop_ticks(), those a border cut and those after an infeasible solve of the
    /// mover's reciprocal avoidance (`SafetyStop::border_stop_ticks()`).
    std::uint64_t border_safety_stop_ticks() const { return safety_stop().border_stop_ticks(); }
    std::uint64_t infeasible_safety_stop_ticks() const { return safety_stop().infeasible_stop_ticks(); }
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
    /// Whether the system at `index` of `MotionPipeline` runs. Throws std::out_of_range when
    /// `index >= MotionPipeline::size`.
    bool system_on(std::size_t index) const { return pipeline_.enabled(index); }
    /// Switches the system at `index` of `MotionPipeline` on or off: it is not called while it
    /// is off, and its own state stays as it was (kinetra::Pipeline). A debug function;
    /// Simulation::switch_system says what else a switch does. Throws std::out_of_range when
    /// `index >= MotionPipeline::size`.
    void switch_system(std::size_t index, bool on) {
        if (on)
            pipeline_.enable(index);
        else
            pipeline_.disable(index);
    }
    /// The labels of the systems that are off (`motion_systems`), in tick order; empty while
    /// every one runs.
    std::vector<std::string_view> systems_off() const {
        return kinetra::systems_off(pipeline_, motion_systems);
    }

    /// Ends every right of way at once, with an event per holder; for turning RIGHT OF WAY off
    /// or choosing a profile that ignores it.
    void end_right_of_way(Fleet &fleet, std::uint64_t tick, EventLog &log) {
        RightOfWayAdapter &right_of_way = pipeline_.system<motion_system::right_of_way>();
        right_of_way.end(fleet, tick, log);
    }

    /// What changes while it runs, as lines of state text (kinetra/simulation/state_text.h), and
    /// back into one built from the same blueprint and settings (Simulation::store()), whose
    /// fleet has `movers` movers.
    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t movers);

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
