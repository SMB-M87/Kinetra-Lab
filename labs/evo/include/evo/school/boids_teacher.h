#pragma once

#include "evo/lessons.h"
#include "evo/senses.h"

#include <cstdint>

namespace evo::school {

struct BoidsCourse {
    std::uint32_t seed{1};
    double seconds{30};
    int flocks{3}, boids{16};
};

inline constexpr int boids_limit = 256;

Lessons watch_boids(const BoidsCourse &course, SenseRange range = {});

}
