#include "evo/open_terrain.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>
#include <random>

namespace evo {
namespace {
kinetra::Vec2 limit_coordinates(kinetra::Vec2 point) {
    constexpr float limit = OpenTerrain::coordinate_limit;
    return {std::clamp(point.x, -limit, limit), std::clamp(point.y, -limit, limit)};
}
} // namespace

OpenTerrain::OpenTerrain(std::uint32_t seed, float clearance, float smallest_rock, float largest_rock)
    : seed_(seed), clearance_(clearance), smallest_rock_(smallest_rock), largest_rock_(largest_rock) {
}

kinetra::GridCell OpenTerrain::cell(kinetra::Vec2 point) {
    return kinetra::grid_cell(limit_coordinates(point), tile_size);
}

OpenTile OpenTerrain::generate(kinetra::GridCell grid) const {
    std::seed_seq seed{seed_, static_cast<std::uint32_t>(grid.column), static_cast<std::uint32_t>(grid.row)};
    std::mt19937 random(seed);
    const auto center = kinetra::grid_cell_center(grid, tile_size);
    constexpr float half = tile_size / 2;
    constexpr kinetra::Vec2 extents{half, half};
    OpenTile tile{{center - extents, center + extents}, {}, kinetra::uniform_unit(random) < .5f};
    const float radius = kinetra::uniform_between(random, smallest_rock_, largest_rock_);
    // Keep rock surfaces on their own square, with room for a creature at every seam.
    const float room = half - radius - clearance_;
    if (radius > 0 && room > 0) {
        const kinetra::Vec2 offset{kinetra::uniform_between(random, -room, room),
                                   kinetra::uniform_between(random, -room, room)};
        tile.rock = {center + offset, radius};
    }
    return tile;
}

void OpenTerrain::reveal(kinetra::Aabb area) {
    constexpr float maximum_view_half = 256;
    // A zoomed-out or externally supplied view still has a bounded cost per reveal.
    if (!std::isfinite(area.min.x) || !std::isfinite(area.min.y) || !std::isfinite(area.max.x) ||
        !std::isfinite(area.max.y))
        return;
    area = {limit_coordinates(area.min), limit_coordinates(area.max)};
    const auto view = area.center();
    constexpr kinetra::Vec2 limit{maximum_view_half, maximum_view_half};
    const auto low = view - limit, high = view + limit;
    const auto first = cell({std::max(area.min.x, low.x), std::max(area.min.y, low.y)});
    const auto last = cell({std::min(area.max.x, high.x), std::min(area.max.y, high.y)});
    // One search per column, then a walk up its rows: the squares of a column lie next to
    // each other in tiles_, and a missing one goes in just before the one found after it.
    for (int x = first.column; x <= last.column; ++x) {
        auto tile = tiles_.lower_bound({x, first.row});
        for (int y = first.row; y <= last.row; ++y) {
            if (tile == tiles_.end() || tile->first != std::pair{x, y})
                tile = tiles_.emplace_hint(tile, std::pair{x, y}, generate({y, x}));
            ++tile;
        }
    }
}

const OpenTile &OpenTerrain::reveal_at(kinetra::Vec2 point) {
    // A square's area is exactly the points cell() maps to it: its edges are whole multiples
    // of tile_size, which divides a coordinate exactly. Beyond the limit, the clamped point's
    // square does not hold the point, so it is looked up.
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

void OpenTerrain::reveal(kinetra::GridCell cell) {
    if (!tiles_.contains({cell.column, cell.row}))
        tiles_.emplace(std::pair{cell.column, cell.row}, generate(cell));
}

const OpenTile *OpenTerrain::at(kinetra::Vec2 point) const {
    const auto grid = cell(point);
    const auto found = tiles_.find({grid.column, grid.row});
    return found == tiles_.end() ? nullptr : &found->second;
}

} // namespace evo
