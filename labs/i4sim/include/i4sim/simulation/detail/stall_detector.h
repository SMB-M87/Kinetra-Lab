#pragma once
#include "i4sim/simulation/detail/event_log.h"
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/per_tick_settings.h"

#include <kinetra/simulation/stall_detector.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace i4sim::detail {
/// The factory's tuning of stall observation, in millimeters and ticks; RIGHT OF WAY uses it
/// too, so a push means the same to both.
kinetra::StallObservation stall_observation(const PerTickSettings &motion);

/// Observes route stalls after each completed tick with Kinetra's `StallDetector`: it tells
/// the detector what each mover is in the factory and how long it went without route
/// progress, and records the episodes in the event log. Never writes to fleet or traffic
/// state.
class StallDetector {
  public:
    /// Observes a fleet of `movers` movers.
    explicit StallDetector(std::size_t movers) : movers_(movers) {}
    /// Observes the same fleet, in the same order, once after each tick.
    void observe(const Fleet &fleet, const PerTickSettings &motion, std::uint64_t tick, EventLog &log);
    /// Current episode's onset diagnosis. Throws std::out_of_range for an unknown mover.
    std::optional<StallDetails> details(std::size_t mover) const;

    /// What changes while it runs, as lines of state text (kinetra/simulation/state_text.h), and
    /// back into one built from the same blueprint and settings (Simulation::store()).
    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t movers);

  private:
    std::size_t movers_;
    kinetra::StallDetector detector_;
    /// What the detector reads of each mover every tick, refilled without allocating.
    std::vector<kinetra::StallProgress> progress_;
    /// The movers in full, refilled only in a tick in which the detector asks for them.
    std::vector<kinetra::StallMover> observed_;
};
} // namespace i4sim::detail
