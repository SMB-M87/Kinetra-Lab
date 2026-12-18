#pragma once

#include "evo/brain.h"
#include "evo/senses.h"

#include <cstddef>
#include <optional>

namespace evo::school {

std::optional<std::size_t> encounter_slot(const Objects &objects, const Sensor &sensor, SenseRange range,
                                          kinetra::Vec2 position, float radius);

}
