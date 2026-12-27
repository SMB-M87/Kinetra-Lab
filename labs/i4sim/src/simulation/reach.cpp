#include "i4sim/simulation/detail/reach.h"
#include "i4sim/simulation/detail/floor_plan.h"

#include <algorithm>
#include <cstddef>

namespace i4sim::detail {
using namespace kinetra;
namespace {
bool joined(const WeightedGrid &grid, int cell, int next, Vec2 half_extents) {
    const int width = grid.width();
    if (grid.blocked(next) || grid.blocked(cell / width * width + next % width) ||
        grid.blocked(next / width * width + cell % width))
        return false;
    const Vec2 here = grid.center(cell), there = grid.center(next);
    return grid.clear(here, there, half_extents, RouteTies::travel) ||
           grid.clear(there, here, half_extents, RouteTies::travel);
}
}
std::vector<int> open_cells_around(const WeightedGrid &grid, Vec2 point, float rounding, int beyond) {
    const Vec2 slack{rounding, rounding};
    const int low = grid.cell(point - slack), high = grid.cell(point + slack), width = grid.width();
    std::vector<int> cells;
    if (low < 0 || high < 0)
        return cells;
    const int bottom = std::min(high / width + beyond, grid.height() - 1);
    const int right = std::min(high % width + beyond, width - 1);
    for (int row = std::max(low / width - beyond, 0); row <= bottom; ++row)
        for (int column = std::max(low % width - beyond, 0); column <= right; ++column)
            if (const int cell = row * width + column; !grid.blocked(cell))
                cells.push_back(cell);
    return cells;
}
CellRegions::CellRegions(const WeightedGrid &grid, Vec2 half_extents)
    : half_extents_(half_extents), regions_(std::size_t(grid.width()) * std::size_t(grid.height())) {
}
int CellRegions::region_from(const WeightedGrid &grid, int start) {
    if (const int known = region(start))
        return known;
    const int width = grid.width();
    regions_[std::size_t(start)] = ++count_;
    std::vector<int> cells{start};
    while (!cells.empty()) {
        const int cell = cells.back(), column = cell % width, row = cell / width;
        cells.pop_back();
        for (int y = std::max(row - 1, 0); y <= std::min(row + 1, grid.height() - 1); ++y)
            for (int x = std::max(column - 1, 0); x <= std::min(column + 1, width - 1); ++x)
                if (const int next = y * width + x;
                    !region(next) && joined(grid, cell, next, half_extents_)) {
                    regions_[std::size_t(next)] = count_;
                    cells.push_back(next);
                }
    }
    return count_;
}
CellRegions &FloorRegions::of(const WeightedGrid &grid, Vec2 half_extents) {
    const auto known = std::ranges::find(sizes_, half_extents, &CellRegions::half_extents);
    return known != sizes_.end() ? *known : sizes_.emplace_back(grid, half_extents);
}
PlacesInReach::PlacesInReach(const FloorPlan &floor, FloorRegions &regions, Vec2 from, Vec2 half_extents)
    : floor_(floor), cells_(regions.of(floor.grid(), half_extents)), from_(from) {
    const auto &grid = floor.grid();
    auto &cells = regions.of(grid, half_extents);
    for (const int cell : open_cells_around(grid, from, floor.same_point(), 1))
        if (grid.clear(from, grid.center(cell), half_extents, RouteTies::travel))
            if (const int region = cells.region_from(grid, cell);
                std::ranges::find(regions_, region) == regions_.end())
                regions_.push_back(region);
}
bool PlacesInReach::may_reach_center(int cell) const {
    return std::ranges::find(regions_, cells_.region(cell)) != regions_.end();
}
bool PlacesInReach::may_reach(Vec2 place) const {
    const auto &grid = floor_.grid();
    const auto clear = [&](Vec2 from) {
        return grid.clear(from, place, cells_.half_extents(), RouteTies::travel);
    };
    return clear(from_) ||
           std::ranges::any_of(open_cells_around(grid, place, floor_.same_point(), 1),
                               [&](int cell) { return may_reach_center(cell) && clear(grid.center(cell)); });
}
}
