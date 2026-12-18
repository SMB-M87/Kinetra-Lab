#pragma once

#include "i4sim/simulation/simulation.h"

#include <kinetra/view/inspector.h>

namespace i4sim {
kinetra::InspectorSnapshot inspect_mover(const Simulation &simulation, std::size_t index);

}
