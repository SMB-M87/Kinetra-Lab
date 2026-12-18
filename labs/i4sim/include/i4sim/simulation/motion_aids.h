#pragma once

#include <kinetra/simulation/diagnostic_record.h>
#include <kinetra/simulation/math.h>

#include <cstddef>
#include <optional>
#include <vector>

namespace i4sim {

struct MoverEncounter {
    std::size_t neighbor{};
    float steps{};
    kinetra::Vec2 mover{}, other{};
};

struct MoverAids {
    kinetra::Vec2 position{};
    kinetra::Vec2 wanted{};
    std::optional<MoverEncounter> encounter;
    float range{}, border_range{};
    std::vector<std::size_t> movers, borders;
};

}
