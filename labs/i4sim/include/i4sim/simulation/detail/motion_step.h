#pragma once
#include "i4sim/simulation/detail/contact_resolver.h"
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/motion_tick.h"
#include "i4sim/simulation/detail/mover_motion.h"
#include "i4sim/simulation/detail/mover_steering.h"
#include "i4sim/simulation/detail/neighbor_query.h"
#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/right_of_way_adapter.h"
#include "i4sim/simulation/detail/safety_stop.h"
#include "i4sim/simulation/motion_aids.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace i4sim::detail {
/// One movement tick for every mover: route following, traffic and passing coordination,
/// steering under the selected profile, integration, arrival, and contact resolution.
///
/// Every mover steers against the same snapshot of the bodies taken before anyone moves,
/// so the result does not depend on mover order. Contacts are counted before they are
/// resolved: a pair that keeps touching counts as one contact for as long as it lasts.
class MotionStep {
  public:
    /// Moves all movers by one tick. Adds each mover's travelled distance to its product.
    void run(Goals &goals, Production &production);

    /// Contacts that started, over the whole run: a mover pair or mover-border pair that keeps
    /// touching counts once.
    std::uint64_t collisions() const { return contacts_.collisions(); }
    /// Ticks summed over all touching mover and mover-border pairs.
    std::uint64_t contact_ticks() const { return contacts_.contact_ticks(); }
    /// Movers whose reciprocal avoidance was infeasible or overridden in the last tick.
    std::size_t avoidance_limited() const { return steering_.avoidance_limited(); }
    /// SAFETY STOP: stops that started, over the whole run, and ticks summed over every
    /// mover that the safety stop shortened. A mover stopped in consecutive ticks counts once;
    /// each stop is a tick in which steering would have let it touch.
    std::uint64_t safety_stops() const { return safety_stop_.stops(); }
    std::uint64_t safety_stop_ticks() const { return safety_stop_.stop_ticks(); }
    /// Whether steering fills the diagnostic parts of each mover's forces
    /// (Simulation::diagnose_forces()).
    void diagnose_forces(bool enabled) { steering_.diagnose_forces(enabled); }
    bool diagnosing_forces() const { return steering_.diagnosing_forces(); }
    /// Which movers' aids steering records (Simulation::record_aids()), and what it recorded:
    /// what mover `mover`'s steering took into account in the last tick, while it is aided.
    /// Null for a mover that did not steer in that tick (held, standing, a manual target it
    /// reached) or is not aided, and while nothing is recorded. Valid until the next tick.
    void record_aids(AidedMovers movers, std::optional<std::size_t> selected) {
        steering_.record_aids(movers, selected);
    }
    const MoverAids *aids(std::size_t mover) const { return steering_.aids(mover); }
    /// Ends every right of way at once, with an event per holder; for turning RIGHT OF WAY off
    /// or choosing a profile that ignores it.
    void end_right_of_way(Fleet &fleet, std::uint64_t tick, EventLog &log) {
        right_of_way_.end(fleet, tick, log);
    }

  private:
    /// The contacts: the touching pairs, kept from tick to tick, and their counters.
    ContactResolver contacts_;
    /// SAFETY STOP: its counters, and per mover when it last stopped it.
    SafetyStop safety_stop_;
    /// RIGHT OF WAY: its grants, kept from tick to tick.
    RightOfWayAdapter right_of_way_;

    static bool follow_route(Goals &goals, std::size_t mover);
    /// The snapshot of the tick and each mover's surroundings in it.
    SnapshotBodies snapshot_;
    NeighborQuery neighbors_;
    /// The steering: what a view reads of it between ticks, and its buffers.
    MoverSteering steering_;
};
} // namespace i4sim::detail
