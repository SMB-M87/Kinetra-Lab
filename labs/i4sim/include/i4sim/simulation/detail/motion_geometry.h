#pragma once
// Geometry that the systems of a motion tick share: a mover's bounds, and the borders near a
// mover. Private to the i4sim library; millimeters in blueprint coordinates.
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

/// `kinetra::bounds(body)` for the bodies of a fleet: an unrotated box's directly, a rotated
/// box's remembered per mover until its position, extents or angle change. Each user keeps
/// its own, so it remembers the bodies as that user sees them.
class MoverBoxes {
  public:
    /// The bounds of `body`, which is mover `mover`'s; exactly what `kinetra::bounds(body)`
    /// returns.
    kinetra::Aabb of(std::size_t mover, const kinetra::Body &body);

  private:
    struct KnownBox {
        bool valid{};
        kinetra::Vec2 position, half_extents;
        float angle{};
        kinetra::Aabb box;
    };
    std::vector<KnownBox> known_;
};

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
const std::vector<std::size_t> &candidates(const FloorPlan &floor, BorderCandidates &known, kinetra::Aabb area,
                                           std::vector<std::size_t> &exact);
/// Writes into `result` what `floor.border_index().query(area, result)` writes: the borders
/// whose boxes overlap `area`, ascending, picked from candidates().
void borders_in(const FloorPlan &floor, BorderCandidates &known, kinetra::Aabb area,
                std::vector<std::size_t> &result);
} // namespace i4sim::detail
