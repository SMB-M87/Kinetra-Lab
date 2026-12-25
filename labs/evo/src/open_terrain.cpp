#include "evo/open_terrain.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>

namespace evo {
namespace {
kinetra::Vec2 limit_coordinates(kinetra::Vec2 point) {
    constexpr float limit = OpenTerrain::coordinate_limit;
    return {std::clamp(point.x, -limit, limit), std::clamp(point.y, -limit, limit)};
}
}

OpenTerrain::OpenTerrain(std::uint32_t seed, float clearance, float smallest_rock, float largest_rock,
                         bool with_regions)
    : layout_{seed, clearance, smallest_rock, largest_rock, with_regions} {
}

kinetra::GridCell OpenTerrain::cell(kinetra::Vec2 point) {
    return kinetra::grid_cell(limit_coordinates(point), tile_size);
}

OpenTile OpenTerrain::generate(kinetra::GridCell grid) const {
    std::seed_seq seed{layout_.seed, static_cast<std::uint32_t>(grid.column),
                       static_cast<std::uint32_t>(grid.row)};
    std::mt19937 random(seed);
    const auto center = kinetra::grid_cell_center(grid, tile_size);
    constexpr float half = tile_size / 2;
    constexpr kinetra::Vec2 extents{half, half};
    OpenTile tile{{center - extents, center + extents}, {}, kinetra::uniform_unit(random) < .5f};
    const float radius = kinetra::uniform_between(random, layout_.smallest_rock, layout_.largest_rock);
    const float room = half - radius - layout_.clearance;
    if (radius > 0 && room > 0) {
        const kinetra::Vec2 offset{kinetra::uniform_between(random, -room, room),
                                   kinetra::uniform_between(random, -room, room)};
        tile.rock = {center + offset, radius};
    }
    if (layout_.with_regions) {
        const auto walls = region_walls(tile.area.expanded({region_wall_reach, region_wall_reach}));
        if (walls.size() > tile.wall_boxes.size())
            throw std::logic_error("A tile of the large world lists more walls than it holds");
        std::ranges::copy(walls, tile.wall_boxes.begin());
        tile.wall_count = walls.size();
        if (!walls.empty())
            tile.rock = {};
    }
    return tile;
}

std::optional<OpenTerrain::Cells> OpenTerrain::cells_near_middle(kinetra::Aabb area, float farthest) {
    if (!std::isfinite(area.min.x) || !std::isfinite(area.min.y) || !std::isfinite(area.max.x) ||
        !std::isfinite(area.max.y))
        return std::nullopt;
    area = {limit_coordinates(area.min), limit_coordinates(area.max)};
    const auto view = area.center();
    const kinetra::Vec2 limit{farthest, farthest};
    const auto low = view - limit, high = view + limit;
    return Cells{cell({std::max(area.min.x, low.x), std::max(area.min.y, low.y)}),
                 cell({std::min(area.max.x, high.x), std::min(area.max.y, high.y)})};
}

template <class Visit> void OpenTerrain::reveal_each(kinetra::Aabb area, Visit visit) {
    constexpr float maximum_view_half = 256;
    const auto cells = cells_near_middle(area, maximum_view_half);
    if (!cells)
        return;
    const auto [first, last] = *cells;
    for (int x = first.column; x <= last.column; ++x) {
        auto tile = tiles_.lower_bound({x, first.row});
        for (int y = first.row; y <= last.row; ++y) {
            if (tile == tiles_.end() || tile->first != std::pair{x, y})
                tile = tiles_.emplace_hint(tile, std::pair{x, y}, generate({y, x}));
            visit(tile->second);
            ++tile;
        }
    }
}

void OpenTerrain::reveal(kinetra::Aabb area) {
    reveal_each(area, [](const OpenTile &) {});
}

void OpenTerrain::explore(kinetra::Aabb area) {
    reveal_each(area, [](OpenTile &tile) { tile.explored = true; });
}

const OpenTile &OpenTerrain::reveal_at(kinetra::Vec2 point) {
    const OpenTile **recent = nullptr;
    if (std::abs(point.x) < coordinate_limit && std::abs(point.y) < coordinate_limit) {
        const auto column = static_cast<int>(point.x * (1 / tile_size)),
                   row = static_cast<int>(point.y * (1 / tile_size));
        recent = &recent_.slots[static_cast<std::size_t>(((column & 7) << 3) | (row & 7))];
        if (const auto *tile = *recent; tile && point.x >= tile->area.min.x && point.x < tile->area.max.x &&
                                        point.y >= tile->area.min.y && point.y < tile->area.max.y)
            return *tile;
    }
    const auto grid = cell(limit_coordinates(point));
    const std::pair key{grid.column, grid.row};
    auto tile = tiles_.lower_bound(key);
    if (tile == tiles_.end() || tile->first != key)
        tile = tiles_.emplace_hint(tile, key, generate(grid));
    if (recent)
        *recent = &tile->second;
    return tile->second;
}

std::vector<kinetra::GridCell> OpenTerrain::revealed() const {
    std::vector<kinetra::GridCell> cells;
    cells.reserve(tiles_.size());
    for (const auto &tile : tiles_)
        cells.push_back({.row = tile.first.second, .column = tile.first.first});
    return cells;
}

void OpenTerrain::explore(kinetra::GridCell cell) {
    const std::pair key{cell.column, cell.row};
    auto tile = tiles_.find(key);
    if (tile == tiles_.end())
        tile = tiles_.emplace(key, generate(cell)).first;
    tile->second.explored = true;
}

const OpenTile *OpenTerrain::at(kinetra::Vec2 point) const {
    const auto grid = cell(point);
    const auto found = tiles_.find({grid.column, grid.row});
    return found == tiles_.end() ? nullptr : &found->second;
}

void TerrainLook::prepare(const OpenTerrain &terrain, const OpenTerrain::Cells &cells) {
    if (layout_ != terrain.layout_) {
        unrevealed_.clear();
        layout_ = terrain.layout_;
    }
    if (unrevealed_.size() > kept_tiles)
        std::erase_if(unrevealed_, [&](const auto &entry) {
            const auto [x, y] = entry.first;
            return x < cells.first.column || x > cells.last.column || y < cells.first.row ||
                   y > cells.last.row;
        });
}

const OpenTile &TerrainLook::tile(const OpenTerrain &terrain, kinetra::GridCell cell) {
    const std::pair key{cell.column, cell.row};
    if (const auto revealed = terrain.tiles_.find(key); revealed != terrain.tiles_.end())
        return revealed->second;
    auto tile = unrevealed_.lower_bound(key);
    if (tile == unrevealed_.end() || tile->first != key)
        tile = unrevealed_.emplace_hint(tile, key, terrain.generate(cell));
    return tile->second;
}

}
