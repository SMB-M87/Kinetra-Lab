#pragma once

#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"

#include <kinetra/simulation/state_text.h>

#include <cstddef>

namespace i4sim::detail {

void store_fleet(kinetra::StateWriter &out, const Fleet &fleet);
void restore_fleet(kinetra::StateReader &in, Fleet &fleet, std::size_t zones, bool planned);
void store_left_goals(kinetra::StateWriter &out, const Fleet &fleet);
void restore_left_goals(kinetra::StateReader &in, Fleet &fleet, const FloorPlan &floor, bool reservations);

}
