#pragma once
#include "i4sim/simulation/events.h"

#include <kinetra/simulation/events.h>

namespace i4sim::detail {
using EventLog = kinetra::EventLog<SimulationEvent>;
}
