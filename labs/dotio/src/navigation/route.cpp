#include "dotio/navigation/route.h"

#include "dotio/navigation/grid.h"

#include <cmath>
#include <cstdlib>
#include <span>
#include <utility>
#include <vector>

namespace dotio {
namespace {
/// Which sides of the player's cell the enemy started on, per axis, with the player's own
/// row or column counting as both sides. The original search kept to these sides.
struct Sides {
    bool up, down, left, right;

    /// Whether a cell at `rows` and `columns` from the player's cell (positive: down, right)
    /// may be entered: on the enemy's side along one axis, the player's line included, and
    /// strictly on its side along the other.
    bool admit(int rows, int columns) const {
        const bool rows_inclusive = (up && rows <= 0) || (down && rows >= 0);
        const bool rows_strict = (up && rows < 0) || (down && rows > 0);
        const bool columns_inclusive = (left && columns <= 0) || (right && columns >= 0);
        const bool columns_strict = (left && columns < 0) || (right && columns > 0);
        return (rows_inclusive && columns_strict) || (columns_inclusive && rows_strict);
    }
};
} // namespace

kinetra::Vec2 PassWithin::operator()(kinetra::Vec2 position, std::vector<kinetra::Vec2> &route) const {
    kinetra::Vec2 point = route.front();
    if (kinetra::length(point - position) < reach) {
        route.erase(route.begin());
        if (!route.empty())
            point = route.front();
    }
    return point;
}

kinetra::Vec2 FollowRoute::operator()(kinetra::Vec2 position, std::vector<kinetra::Vec2> &route) const {
    if (pursuit && route.size() > 1)
        return kinetra::pursuit_target(position, route, lookahead);
    return PassWithin{reach}(position, route);
}

SmoothedRoute smooth_route(const Grid &grid, kinetra::Vec2 from, std::vector<kinetra::Vec2> route,
                           const PathSettings &paths, float radius, float fillet_radius) {
    if (paths.smoothing == kinetra::PathSmoothing::none || route.empty())
        return {std::move(route), 0};
    const kinetra::Vec2 footprint{radius, radius};
    const auto &navigation = grid.navigation();
    const auto clear = [&navigation, footprint](kinetra::Vec2 a, kinetra::Vec2 b) {
        return navigation.clear(a, b, footprint);
    };
    // A start in or against a wall keeps its first leg: smoothing starts where it ends.
    const bool departs = route.size() > 1 && !clear(from, from);
    const kinetra::PathSmoothingSettings settings{.method = paths.smoothing,
                                                  .spacing = 0.5f * Grid::cell_size,
                                                  .grid = {Grid::origin, {Grid::cell_size, Grid::cell_size}},
                                                  .fillet_radius = fillet_radius};
    auto path = kinetra::smooth_path(departs ? route.front() : from,
                                     std::span(route).subspan(departs ? 1 : 0), clear, settings);
    if (departs)
        path.waypoints.insert(path.waypoints.begin(), route.front());
    return {std::move(path.waypoints), path.fallbacks};
}

std::vector<kinetra::Vec2> plan_route(const Grid &grid, kinetra::Vec2 from, kinetra::Vec2 to) {
    return grid.navigation().path(from, to);
}

std::vector<kinetra::Vec2> plan_shelter(const Grid &grid, kinetra::Vec2 from, kinetra::Vec2 player,
                                        float fear) {
    const auto start = Grid::cell_of(from);
    const auto hunter = Grid::cell_of(player);
    if (start.row < 0 || hunter.row < 0)
        return {};
    const int rows = start.row - hunter.row, columns = start.column - hunter.column;
    const Sides sides{rows <= 0, rows >= 0, columns <= 0, columns >= 0};
    const auto enter = [&](int id) {
        const int row = id / Grid::columns - hunter.row, column = id % Grid::columns - hunter.column;
        // Next to the player is no shelter, and no way past it either.
        return sides.admit(row, column) && (std::abs(row) > 1 || std::abs(column) > 1);
    };
    int hidden = 0;
    const auto accept = [&](int id) {
        const auto center = grid.navigation().center(id);
        kinetra::Vec2 hit{};
        if (!grid.is_intersecting_any_cell({center, player}, hit))
            return false;
        // The count includes this cell; a fear of 2.5 takes the third hidden cell.
        return float(++hidden) > fear;
    };
    return grid.navigation().search(from, accept, enter);
}
} // namespace dotio
