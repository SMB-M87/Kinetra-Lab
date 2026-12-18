#include "encounter.h"

#include <algorithm>
#include <cmath>

namespace evo::school {

std::optional<std::size_t> encounter_slot(const Objects &objects, const Sensor &sensor, SenseRange range,
                                          kinetra::Vec2 position, float radius) {
    constexpr float tolerance = 1e-4f;
    const auto offset = position - sensor.position;
    const auto direction = to_body(kinetra::normalized(offset), sensor.facing);
    const float reach = range.radii * sensor.radius;
    const float gap = kinetra::length(offset) - radius - sensor.radius;
    const float near = std::clamp(1 - gap / reach, 0.f, 1.f);
    for (std::size_t slot = 0; slot < objects::slots; ++slot) {
        const auto &object = objects[slot];
        if (object[objects::kin] == 0 && object[objects::stranger] == 0 && object[objects::hunter] == 0)
            continue;
        if (std::abs(object[objects::forward] - direction.x) < tolerance &&
            std::abs(object[objects::left] - direction.y) < tolerance &&
            std::abs(object[objects::near] - near) < tolerance)
            return slot;
    }
    return std::nullopt;
}

}
