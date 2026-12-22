#include "evo/regions.h"

#include "evo/world.h"

#include <kinetra/simulation/physics.h>

#include <algorithm>
#include <iterator>
#include <stdexcept>

namespace evo {

namespace {

constexpr float tile = OpenTerrain::tile_size;
constexpr float river_shift = 8, river_near = 22, river_stone_end = 40;
constexpr float rift_wall = 1, rift_gate_half = 12;
constexpr std::array<kinetra::Aabb, 2> maze_tile_walls{{{{7, 0}, {9.5f, 21}}, {{23, 11}, {25.5f, 32}}}};

constexpr std::array<RegionPlace, region_count> places{{
    {Region::meadow, {{-32, -20}, {river_near, 20}}, {0, 0}},
    {Region::maze, {{-96, 64}, {0, 160}}, {-48, 112}},
    {Region::rift, {{-160, -32}, {-96, 32}}, {-64, 0}},
    {Region::river, {{river_near, -20}, {river_stone_end, 20}}, {river_shift, 0}},
}};
constexpr std::array<std::string_view, region_count> names{"meadow", "maze", "rift", "river"};

constexpr kinetra::Aabb rift = places[static_cast<std::size_t>(Region::rift)].area;
constexpr kinetra::Aabb rift_gate{{rift.max.x - rift_wall, -rift_gate_half}, {rift.max.x, rift_gate_half}};
constexpr std::array<kinetra::Aabb, 5> rift_walls{{
    {rift.min, {rift.min.x + rift_wall, rift.max.y}},
    {rift.min, {rift.max.x, rift.min.y + rift_wall}},
    {{rift.min.x, rift.max.y - rift_wall}, rift.max},
    {{rift_gate.min.x, rift.min.y}, {rift.max.x, rift_gate.min.y}},
    {{rift_gate.min.x, rift_gate.max.y}, rift.max},
}};

River moved_river() {
    auto river = river_of(WorldSettings{});
    constexpr kinetra::Vec2 shift{river_shift, 0};
    constexpr float limit = OpenTerrain::coordinate_limit;
    river.near_x += shift.x;
    river.far_x += shift.x;
    river.stone_ground = {river.stone_ground.min + shift, river.stone_ground.max + shift};
    river.bounds = {{-limit, -limit}, {limit, limit}};
    return river;
}

}

std::string_view region_name(Region region) {
    return names.at(static_cast<std::size_t>(region));
}

std::optional<Region> region_named(std::string_view name) {
    for (const auto region : all_regions)
        if (name == region_name(region))
            return region;
    return std::nullopt;
}

std::span<const RegionPlace, region_count> region_places() {
    return places;
}

const RegionPlace &region_place(Region region) {
    return places.at(static_cast<std::size_t>(region));
}

River region_river() {
    static const River river = moved_river();
    return river;
}

kinetra::Aabb region_rift_gate() {
    return rift_gate;
}

bool region_in_sight(Region region, kinetra::Vec2 from, float sight) {
    auto area = region_place(region).area;
    if (region == Region::river) {
        const auto river = region_river();
        area = {{river.near_x, river.bounds.min.y}, {river.far_x, river.bounds.max.y}};
    }
    return area.expanded({sight, sight}).overlaps({from, from});
}

std::vector<kinetra::Aabb> region_stone_walls(kinetra::Aabb area) {
    std::vector<kinetra::Aabb> walls;
    const auto offer = [&](kinetra::Aabb wall) {
        if (wall.overlaps(area))
            walls.push_back(wall);
    };
    const auto maze = region_place(Region::maze).area;
    if (maze.overlaps(area)) {
        const auto first = kinetra::grid_cell(area.min, tile), last = kinetra::grid_cell(area.max, tile);
        const auto maze_first = kinetra::grid_cell(maze.min, tile),
                   maze_end = kinetra::grid_cell(maze.max, tile);
        for (int column = std::max(first.column, maze_first.column);
             column <= std::min(last.column, maze_end.column - 1); ++column)
            for (int row = std::max(first.row, maze_first.row); row <= std::min(last.row, maze_end.row - 1);
                 ++row) {
                const kinetra::Vec2 corner{static_cast<float>(column) * tile, static_cast<float>(row) * tile};
                for (const auto &wall : maze_tile_walls)
                    offer({corner + wall.min, corner + wall.max});
            }
    }
    for (const auto &wall : rift_walls)
        offer(wall);
    return walls;
}

bool region_wall_between(kinetra::Vec2 from, kinetra::Vec2 to) {
    const auto walls = region_stone_walls(kinetra::Aabb{from, from}.merged({to, to}));
    return std::ranges::any_of(walls, [&](const kinetra::Aabb &wall) {
        return kinetra::swept_box_overlaps(from, to, {}, kinetra::box_body(wall));
    });
}

std::vector<kinetra::Aabb> region_water(kinetra::Aabb area) {
    std::vector<kinetra::Aabb> water;
    for (auto stretch : region_river().walls()) {
        stretch.min.y = std::max(stretch.min.y, area.min.y - tile);
        stretch.max.y = std::min(stretch.max.y, area.max.y + tile);
        if (stretch.min.y < stretch.max.y && stretch.overlaps(area))
            water.push_back(stretch);
    }
    return water;
}

std::vector<kinetra::Aabb> region_walls(kinetra::Aabb area) {
    auto walls = region_stone_walls(area);
    std::ranges::copy(region_water(area), std::back_inserter(walls));
    return walls;
}

}
