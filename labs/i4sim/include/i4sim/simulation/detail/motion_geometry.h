#pragma once
// Geometry that the systems of a motion tick share: the borders near a mover. Private to the
// i4sim library; millimeters in blueprint coordinates.
#include "i4sim/simulation/detail/floor_plan.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <cstddef>
#include <vector>

namespace i4sim::detail {
/// Margin in millimeters beyond a mover's reach within which its borders are searched: beyond
/// the steering reach for the borders it steers around, beyond its own corner for the borders
/// it may touch.
inline constexpr float border_search_margin_mm = 10;

/// The borders that a query of the floor's border index over a wider square found, kept for
/// the areas inside it.
struct BorderCandidates {
    bool valid{};
    kinetra::Aabb wide;
    std::vector<std::size_t> ids;
    /// Whether `ids` serve `area`: it lies inside the square they were found for.
    bool covers(kinetra::Aabb area) const {
        return valid && area.min.x >= wide.min.x && area.min.y >= wide.min.y && area.max.x <= wide.max.x &&
               area.max.y <= wide.max.y;
    }
};
/// Borders, ascending, among them every border whose box overlaps `area`. They are
/// `known.ids`, which a query of the floor's border index refills, for a square wider than
/// `area`, only when `area` leaves the one it holds. When the index rejects the wider
/// square, `known` is invalid and they are what the exact query writes into `exact`,
/// which throws for an area the index rejects too.
const std::vector<std::size_t> &candidates(const FloorPlan &floor, BorderCandidates &known,
                                           kinetra::Aabb area, std::vector<std::size_t> &exact);
/// Writes into `result` what `floor.border_index().query(area, result)` writes: the borders
/// whose boxes overlap `area`, ascending, picked from candidates().
void borders_in(const FloorPlan &floor, BorderCandidates &known, kinetra::Aabb area,
                std::vector<std::size_t> &result);
} // namespace i4sim::detail
