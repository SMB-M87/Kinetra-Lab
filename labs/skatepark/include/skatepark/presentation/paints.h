#pragma once

#include "skatepark/parts.h"

#include <kinetra/runtime/surface.h>
#include <kinetra/simulation/solid3.h>

#include <cstddef>
#include <optional>
#include <vector>

namespace skatepark {

struct Paint {
    kinetra::Vec3 toward;
    float straight;
    kinetra::Mural mural;
};

std::vector<Paint> part_paints(const Part &part, std::size_t which);
std::optional<kinetra::Mural> coping_paint(const Part &part, const kinetra::Solid &solid);

}
