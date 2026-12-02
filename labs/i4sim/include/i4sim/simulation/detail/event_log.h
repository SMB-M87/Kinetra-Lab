#pragma once
#include "i4sim/simulation/events.h"

#include <kinetra/simulation/events.h>

namespace i4sim::detail {
/// The simulation's event log: Kinetra's log over i4sim's events. Recording only observes:
/// no decision reads the log, and a caller that builds an event checks `recording()` first or
/// adds it with `add_from()`. A log by itself records from the start; `Simulation` stops its
/// own at construction, so recording is opt-in there (`Simulation::record_events`).
///
/// `events()` holds the passing, contact, stall, make-way, right-of-way and safety-stop events
/// recorded so far, oldest first. The log grows without bound while it records. The span is
/// valid until the next call that can record (a tick, a goal, a motion change); copy what must
/// outlive it.
using EventLog = kinetra::EventLog<SimulationEvent>;
} // namespace i4sim::detail
