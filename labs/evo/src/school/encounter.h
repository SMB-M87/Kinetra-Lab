#pragma once
// What the teachers share to read a lab's debug layer AIDS into a lesson (#633).

#include "evo/brain.h"
#include "evo/senses.h"

#include <cstddef>
#include <optional>

namespace evo::school {

/// The slot of `objects`, as sense() filled them for `sensor` within `range`, that holds the
/// neighbor centered at `position` with `radius`: the moving object (kin, stranger or hunter)
/// whose direction and nearness are those sense() gives that neighbor, within a rounding's
/// tolerance; the first such slot, or none when the neighbor is not among the objects.
std::optional<std::size_t> encounter_slot(const Objects &objects, const Sensor &sensor, SenseRange range,
                                          kinetra::Vec2 position, float radius);

} // namespace evo::school
