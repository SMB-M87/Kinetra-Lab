#pragma once

#include "i4sim/simulation/detail/fleet.h"

#include <kinetra/simulation/state_text.h>

#include <cstddef>

namespace i4sim::detail {

void store_fleet(kinetra::StateWriter &out, const Fleet &fleet);
void restore_fleet(kinetra::StateReader &in, Fleet &fleet, std::size_t zones, bool planned);

}
