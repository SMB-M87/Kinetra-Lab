#pragma once
// The fleet's state text (state.cpp), for Simulation::store(). Private to the simulation's sources.

#include "i4sim/simulation/detail/fleet.h"

#include <kinetra/simulation/state_text.h>

#include <cstddef>

namespace i4sim::detail {

/// Every mover's state, progress, traffic control and stop lines; not what the blueprint fixes.
void store_fleet(kinetra::StateWriter &out, const Fleet &fleet);
/// Into a fleet built from the same blueprint, whose floor has `zones` zones.
void restore_fleet(kinetra::StateReader &in, Fleet &fleet, std::size_t zones);

} // namespace i4sim::detail
