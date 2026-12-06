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
    for (int x = first.column; x <= last.column; ++x)
        for (int y = first.row; y <= last.row; ++y)
            if (!tiles_.contains({x, y}))
                tiles_.emplace(std::pair{x, y}, generate({y, x}));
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
