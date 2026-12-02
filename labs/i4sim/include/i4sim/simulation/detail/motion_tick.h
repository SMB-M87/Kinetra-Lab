#pragma once
// The context of a motion tick's pipeline: what its systems read and what they hand each
// other. Private to the i4sim library.
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/production.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/right_of_way.h>

#include <cstddef>
#include <optional>
#include <span>

namespace i4sim::detail {
/// The context of one motion tick, which the systems of `MotionStep`'s pipeline run on: the
/// simulation's components for this tick, and what a system hands the systems after it. Made
/// anew for every tick. Each handed-over span or pointer points into the system that wrote it
/// and is valid until that system runs again, so the context must not outlive its tick.
struct MotionTick {
    /// The goal view of this tick: floor, fleet, traffic, passing, event log, the motion
    /// settings at their step and the tick's number.
    Goals &goals;
    /// Production, which takes each product's travelled distance.
    Production &production;

    /// From `RightOfWayAdapter`: RIGHT OF WAY while it may hold a grant, null otherwise, as
    /// with the setting off.
    const kinetra::RightOfWay *right_of_way{};
    /// From `RightOfWayAdapter`: per mover, the direction in which it clears the leg of a
    /// head-on holder that RIGHT OF WAY names it for; no direction for a mover that yields to
    /// none, and empty while RIGHT OF WAY is off.
    std::span<const std::optional<Vec2>> clearing{};

    /// Whether mover `mover` holds the right of way in this tick.
    bool holds_right_of_way(std::size_t mover) const { return right_of_way && right_of_way->granted(mover); }
};
} // namespace i4sim::detail
