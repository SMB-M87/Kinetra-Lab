#pragma once

#include "evo/regions.h"
#include "evo/senses.h"

#include <kinetra/simulation/collision_grid.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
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
    std::uint32_t seed() const { return layout_.seed; }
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

    template <class Visit> void each_also_unseen(kinetra::Aabb area, Visit visit) const {
        const auto first = cell(area.min), last = cell(area.max);
        for (int x = first.column; x <= last.column; ++x)
            for (int y = first.row; y <= last.row; ++y) {
                const auto seen = tiles_.find({x, y});
                visit(seen != tiles_.end() ? seen->second : generate({.row = y, .column = x}));
            }
    }

  private:
    friend class TerrainLook;
    struct Layout {
        std::uint32_t seed{};
        float clearance{}, smallest_rock{}, largest_rock{};
        bool with_regions{};
        bool operator==(const Layout &) const = default;
    };
    struct Cells {
        kinetra::GridCell first, last;
    };
    using Tiles = std::map<std::pair<int, int>, OpenTile>;
    Layout layout_;
    Tiles tiles_;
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
    static std::optional<Cells> cells_near_middle(kinetra::Aabb area, float farthest);
    template <class Visit> void reveal_each(kinetra::Aabb area, Visit visit);
    OpenTile generate(kinetra::GridCell cell) const;
};

class TerrainLook {
  public:
    static constexpr float farthest = 1024;
    static constexpr std::size_t kept_tiles = 4096;

    template <class Visit> void each(const OpenTerrain &terrain, kinetra::Aabb area, Visit visit) {
        const auto cells = OpenTerrain::cells_near_middle(area, farthest);
        if (!cells)
            return;
        prepare(terrain, *cells);
        for (int x = cells->first.column; x <= cells->last.column; ++x)
            for (int y = cells->first.row; y <= cells->last.row; ++y)
                visit(tile(terrain, {.row = y, .column = x}));
    }
    template <class Visit> void each_from_above(const OpenTerrain &terrain, kinetra::Aabb area, Visit visit) {
        if (whole_)
            each(terrain, area, visit);
        else
            terrain.each(area, visit);
    }
    void show_whole_land() { whole_ = true; }
    std::size_t kept() const { return unrevealed_.size(); }

  private:
    void prepare(const OpenTerrain &terrain, const OpenTerrain::Cells &cells);
    const OpenTile &tile(const OpenTerrain &terrain, kinetra::GridCell cell);

    OpenTerrain::Layout layout_;
    OpenTerrain::Tiles unrevealed_;
    bool whole_{};
};

}
