#pragma once

#include "evo/river.h"

#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace evo {

enum class Region : std::uint8_t { meadow, maze, rift, river };
inline constexpr std::size_t region_count = 4;
inline constexpr std::array<Region, region_count> all_regions{Region::meadow, Region::maze, Region::rift,
                                                              Region::river};

inline constexpr std::uint32_t region_layout = 4;
inline constexpr float region_wall_reach = 4;
inline constexpr std::size_t region_walls_per_tile = 6;
inline constexpr int rift_store = 40;

struct RegionPlace {
    Region region{Region::meadow};
    kinetra::Aabb area;
    kinetra::Vec2 start;
};

std::string_view region_name(Region region);
std::optional<Region> region_named(std::string_view name);

std::span<const RegionPlace, region_count> region_places();
const RegionPlace &region_place(Region region);

River region_river();
kinetra::Aabb region_rift_gate();
bool region_in_sight(Region region, kinetra::Vec2 from, float sight);

std::vector<kinetra::Aabb> region_stone_walls(kinetra::Aabb area);
bool region_wall_between(kinetra::Vec2 from, kinetra::Vec2 to);
std::vector<kinetra::Aabb> region_water(kinetra::Aabb area);
std::vector<kinetra::Aabb> region_walls(kinetra::Aabb area);

}
