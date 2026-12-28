#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/detail/reach.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/model.h"

#include <kinetra/simulation/grid_areas.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/spatial_grid.h>
#include <kinetra/simulation/state_text.h>
#include <kinetra/simulation/weighted_grid.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
struct ZoneGeometry {
    Vec2 center, half_extents;
    bool corridor{};
    bool vertical{};
};

class FloorPlan {
  public:
    explicit FloorPlan(const Blueprint &blueprint);

    const kinetra::WeightedGrid &grid() const { return grid_; }
    int area(Vec2 position) const { return areas_told_apart_ ? areas_.area(position) : 0; }
    CellRegions &regions(Vec2 half_extents) const { return regions_.of(grid_, half_extents); }
    std::span<const kinetra::Segment> borders() const { return borders_; }
    const kinetra::SpatialGrid &border_index() const { return border_index_; }
    std::span<const kinetra::Aabb> border_boxes() const { return border_boxes_; }
    std::span<const kinetra::Body> border_walls() const { return border_walls_; }
    std::span<const ZoneGeometry> zones() const { return zones_; }
    std::size_t junction_count() const { return junction_count_; }
    std::size_t corridor_count() const { return zones_.size() - junction_count_; }
    Vec2 junction_center(std::size_t index) const;
    kinetra::Aabb corridor_bounds(std::size_t index) const;
    static constexpr int aisle_reach = 2;
    static constexpr float closed_weight = 4096;
    bool aisle_origin(int cell) const;
    std::vector<int> aisle_cells(int origin) const;
    kinetra::Aabb aisle_bounds(int origin) const;
    bool aisle_closed(int origin) const;
    void close_aisle(int origin, bool closed);
    void restore_closed(std::span<const int> origins);
    std::vector<int> closed_aisles() const;
    std::vector<int> closed_aisles_at(Vec2 position) const;
    bool closed_cell(int cell) const;
    bool closed_for(int cell, std::span<const int> allowed) const;
    bool any_closed() const { return !closed_.empty(); }
    bool crosses_closed(Vec2 from, std::span<const Vec2> route, std::span<const int> allowed) const;
    const kinetra::SpatialGrid &zone_index() const { return zone_index_; }

    Vec2 cell_size() const { return cell_size_; }
    Vec2 dimension() const { return dimension_; }
    float mover_max_extent() const { return mover_max_extent_; }
    float length_scale() const { return length_scale_; }
    float same_point() const;
    Vec2 clearance() const { return {clearance_mm * length_scale_, clearance_mm * length_scale_}; }
    Vec2 processing_goal(Vec2 processing_position) const {
        return processing_position + Vec2{mover_max_extent_, mover_max_extent_} / 2;
    }
    std::vector<Vec2> processing_goals() const;
    bool processing_cell(int id) const { return processing_cells_[std::size_t(id)]; }
    bool passage_cell(int id) const;
    bool behind_stations(int id) const { return behind_stations_[std::size_t(id)]; }

    bool processing_clear(kinetra::Aabb footprint) const;

    void update_heatmap(std::span<const Mover> movers, bool enabled, kinetra::RouteTies ties);
    void count_presence(std::span<const Mover> movers);
    std::span<const std::uint64_t> presence() const { return presence_; }
    void carry_over(const FloorPlan &before);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    kinetra::WeightedGrid grid_;
    kinetra::WeightedGrid closed_grid_;
    bool areas_told_apart_{};
    kinetra::GridAreas areas_;
    mutable FloorRegions regions_;
    kinetra::SpatialGrid zone_index_, border_index_;
    std::vector<kinetra::Segment> borders_;
    std::vector<kinetra::Aabb> border_boxes_;
    std::vector<kinetra::Body> border_walls_;
    std::vector<ZoneGeometry> zones_;
    std::size_t junction_count_{};
    std::vector<bool> processing_cells_;
    std::vector<bool> behind_stations_;
    std::vector<std::uint64_t> presence_;
    std::vector<kinetra::Aabb> processing_reservations_;
    struct ClosedAisle {
        int origin;
        std::vector<int> cells;
    };
    std::vector<ClosedAisle> closed_;
    std::vector<std::uint16_t> closed_cells_;
    void mark_closed(int origin, bool closed);
    Vec2 cell_size_, dimension_;
    float mover_max_extent_{}, length_scale_{1};
    void find_junctions();
    void find_places_behind_stations();
    void find_corridors();
};
}
