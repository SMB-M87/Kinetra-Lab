#pragma once

#include "evo/regions.h"
#include "evo/senses.h"

#include <kinetra/simulation/collision_grid.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <utility>
#include <vector>

namespace evo {

struct OpenTile {
    kinetra::Aabb area;
    Neighbor rock;
    bool shaded{}, explored{};
    std::array<kinetra::Aabb, region_walls_per_tile> wall_boxes{};
    std::size_t wall_count{};

    std::span<const kinetra::Aabb> walls() const { return std::span(wall_boxes).first(wall_count); }
};

class OpenTerrain {
  public:
    static constexpr float tile_size = 32;
    static constexpr float coordinate_limit = 1'000'000;

    OpenTerrain(std::uint32_t seed, float clearance, float smallest_rock, float largest_rock,
                bool with_regions = false);
    void reveal(kinetra::Aabb area);
    void explore(kinetra::Aabb area);
    const OpenTile *at(kinetra::Vec2 point) const;
    const OpenTile &reveal_at(kinetra::Vec2 point);
    std::size_t size() const { return tiles_.size(); }
    std::uint32_t seed() const { return seed_; }
    std::vector<kinetra::GridCell> revealed() const;
    void explore(kinetra::GridCell cell);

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
    bool with_regions_;
    std::map<std::pair<int, int>, OpenTile> tiles_;
    struct Recent {
        std::array<const OpenTile *, 64> slots{};
        Recent() = default;
        Recent(const Recent &) {}
        Recent &operator=(const Recent &) {
            slots = {};
            return *this;
        }
    };
    Recent recent_;

    static kinetra::GridCell cell(kinetra::Vec2 point);
    template <class Visit> void reveal_each(kinetra::Aabb area, Visit visit);
    OpenTile generate(kinetra::GridCell cell) const;
};

}
