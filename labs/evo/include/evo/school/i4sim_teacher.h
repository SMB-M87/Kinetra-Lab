#pragma once

#include "evo/lessons.h"
#include "evo/senses.h"

#include <cstdint>

namespace evo::school {

/// Tribe inherited by the descendants of graduates from i4sim.
inline constexpr std::uint8_t i4sim_tribe = 2;

/// A lesson source in the bundled i4sim catalog.
enum class I4simShowcase { junction_crossing, corridor_passing, predictive_passing, h_crossing };

/// Watches one headless shuttle showcase for `seconds` simulated seconds or until its time
/// cap. Returns complete decision windows for movers with a goal at the start of the window.
/// Throws std::invalid_argument for zero seconds or an unknown showcase, and std::runtime_error
/// if its bundled blueprint or scenario cannot be loaded or applied.
Lessons watch_i4sim(I4simShowcase showcase, std::uint32_t seed, unsigned seconds, SenseRange range = {});

/// Watches the junction, corridor and predictive passing showcases in that order.
Lessons watch_i4sim_showcases(std::uint32_t seed, SenseRange range = {});

} // namespace evo::school
