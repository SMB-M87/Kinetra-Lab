#pragma once
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/motion_step.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/planning.h"
#include "i4sim/simulation/detail/predictive_passing.h"
#include "i4sim/simulation/detail/traffic.h"

#include <kinetra/simulation/graph.h>

#include <cstddef>
#include <optional>

namespace i4sim::detail {
bool stands_on_its_way(const Mover &mover, const PerTickSettings &motion);

std::optional<std::size_t> nearest_on_route(const Fleet &fleet, const PerTickSettings &motion,
                                            std::size_t mover);

kinetra::WaitForGraph wait_graph(const Fleet &fleet, const Traffic &traffic, const PredictivePassing &passing,
                                 const MotionStep &motion_step, const PerTickSettings &motion,
                                 const Planning *planning = nullptr);
}
