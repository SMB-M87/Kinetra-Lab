#pragma once

#include "evo/world.h"

#include <kinetra/simulation/math.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace evo {

inline constexpr float cluster_reach_senses = 2;

float cluster_reach(const WorldSettings &settings);

struct CreatureCluster {
    kinetra::Vec2 center{};
    kinetra::Aabb bounds{};
    std::size_t count{};
    std::vector<std::size_t> tribes;
    std::size_t hunters{};
    std::uint8_t tribe{};
};

std::vector<CreatureCluster> creature_clusters(const World &world);

}
