#pragma once

#include "evo/senses.h"

#include <kinetra/simulation/collision_grid.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace evo {

/// A square of open terrain. A zero-radius rock means clear ground.
struct OpenTile {
    kinetra::Aabb area;
    Neighbor rock;
    bool shaded{};
};

/// Seeded terrain indexed by square. Visiting new land leaves existing squares in place.
class OpenTerrain {
  public:
    static constexpr float tile_size = 32;
    /// Bounds queries to where floats can still resolve the smallest terrain details.
    static constexpr float coordinate_limit = 1'000'000;

    OpenTerrain(std::uint32_t seed, float clearance, float smallest_rock, float largest_rock);
    /// Generates the squares touching a bounded finite world rectangle.
    void reveal(kinetra::Aabb area);
    /// Gets the previously revealed square under `point` if there is one.
    const OpenTile *at(kinetra::Vec2 point) const;
    std::size_t size() const { return tiles_.size(); }
    /// The seed its squares are generated from.
    std::uint32_t seed() const { return seed_; }
    /// The revealed squares by their cells, in a fixed order: what a stored world keeps of
    /// the terrain, since a cell and the seed give its square again.
    std::vector<kinetra::GridCell> revealed() const;
    /// Reveals the square of `cell`, as reveal() does for an area over it.
    void reveal(kinetra::GridCell cell);

    /// Calls `visit` for revealed squares touching `area`, in coordinate order.
    template <class Visit> void each(kinetra::Aabb area, Visit visit) const {
        const auto first = cell(area.min), last = cell(area.max);
        for (int x = first.column; x <= last.column; ++x) {
            auto tile = tiles_.lower_bound({x, first.row});
            for (; tile != tiles_.end() && tile->first.first == x && tile->first.second <= last.row; ++tile)
                visit(tile->second);
        }
    }

  private:
    std::uint32_t seed_;
    float clearance_, smallest_rock_, largest_rock_;
    std::map<std::pair<int, int>, OpenTile> tiles_;

    static kinetra::GridCell cell(kinetra::Vec2 point);
    OpenTile generate(kinetra::GridCell cell) const;
};

} // namespace evo
