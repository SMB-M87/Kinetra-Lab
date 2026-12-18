#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/model.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/spatial_grid.h>
#include <kinetra/simulation/state_text.h>
#include <kinetra/simulation/weighted_grid.h>

#include <cstddef>
#include <span>
#include <vector>

namespace i4sim::detail {
/// Where one traffic zone lies: a junction cell or a straight single-cell corridor.
struct ZoneGeometry {
    /// Center and half size of the zone, in millimeters.
    Vec2 center, half_extents;
    /// True for a corridor, false for a junction.
    bool corridor{};
    /// For a corridor: true when it runs along the y axis.
    bool vertical{};
};

/// The static topology of a factory floor, built once from a blueprint: the weighted route
/// grid with its blocked cells, the borders of the free space, and the traffic zones.
///
/// Only the heatmap weights change after construction. Junctions come first in `zones()`,
/// then corridors, so zone `j` is a junction exactly when `j < junction_count()`.
class FloorPlan {
  public:
    /// Blocks the blueprint's forbidden zones and producer footprints, then finds the
    /// junctions and corridors (see docs/factory-simulation-architecture.md).
    explicit FloorPlan(const Blueprint &blueprint);

    /// The route grid: blocked cells and heatmap weights.
    const kinetra::WeightedGrid &grid() const { return grid_; }
    /// Segments between free and blocked cells and along the outer edge.
    std::span<const kinetra::Segment> borders() const { return borders_; }
    /// The bounding box of every border, by its index in borders(): a query returns the
    /// borders that can lie within an area, ascending, as a loop over borders() meets them.
    const kinetra::SpatialGrid &border_index() const { return border_index_; }
    /// The boxes border_index() holds, by border index.
    std::span<const kinetra::Aabb> border_boxes() const { return border_boxes_; }
    /// Every border as the fixed box that contact resolution pushes a mover out of, by border
    /// index: centered on the segment, at least 0.001 mm (times the length scale) thick on each
    /// axis.
    std::span<const kinetra::Body> border_walls() const { return border_walls_; }
    /// All traffic zones: junctions first, then corridors.
    std::span<const ZoneGeometry> zones() const { return zones_; }
    /// Number of isolated single-cell junctions, which are the first zones.
    std::size_t junction_count() const { return junction_count_; }
    /// Number of straight single-cell corridors between rooms, which follow the junctions.
    std::size_t corridor_count() const { return zones_.size() - junction_count_; }
    /// Center of junction `index`. Throws std::out_of_range for an unknown junction.
    Vec2 junction_center(std::size_t index) const;
    /// Bounds of corridor `index`. Throws std::out_of_range for an unknown corridor.
    kinetra::Aabb corridor_bounds(std::size_t index) const;
    /// Spatial index over the zones, each grown by the clearance; ids are zone indices.
    const kinetra::SpatialGrid &zone_index() const { return zone_index_; }

    /// Size of one grid cell, in millimeters.
    Vec2 cell_size() const { return cell_size_; }
    /// Size of the whole floor, in millimeters.
    Vec2 dimension() const { return dimension_; }
    /// The blueprint's largest mover extent, in millimeters.
    float mover_max_extent() const { return mover_max_extent_; }
    /// The blueprint's `length_scale`: world units per millimeter of the simulation's own lengths.
    float length_scale() const { return length_scale_; }
    /// `clearance_mm` in world units, on both axes.
    Vec2 clearance() const { return {clearance_mm * length_scale_, clearance_mm * length_scale_}; }
    /// Where a mover stands to be processed at a producer whose processing corner is
    /// `processing_position`.
    Vec2 processing_goal(Vec2 processing_position) const {
        return processing_position + Vec2{mover_max_extent_, mover_max_extent_} / 2;
    }
    /// True when grid cell `id` holds a producer's processing goal; holding places avoid
    /// those cells.
    bool processing_cell(int id) const { return processing_cells_[std::size_t(id)]; }
    /// True when grid cell `id` is free and a passage one cell wide: blocked, or off the floor,
    /// on both sides along one axis. A mover standing there closes the way through.
    bool passage_cell(int id) const;

    /// True when a footprint in millimeters, including any desired clearance, stays
    /// outside all producer processing places. Touching a reservation counts as overlap.
    bool processing_clear(kinetra::Aabb footprint) const;

    /// Sets each cell's route cost from the movers whose footprint corners lie in it, or to
    /// zero when `enabled` is false.
    void update_heatmap(std::span<const Mover> movers, bool enabled);

    /// What changes while it runs, as lines of state text (kinetra/simulation/state_text.h), and
    /// back into one built from the same blueprint and settings (Simulation::store()).
    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    kinetra::WeightedGrid grid_;
    kinetra::SpatialGrid zone_index_, border_index_;
    std::vector<kinetra::Segment> borders_;
    std::vector<kinetra::Aabb> border_boxes_;
    std::vector<kinetra::Body> border_walls_;
    std::vector<ZoneGeometry> zones_;
    std::size_t junction_count_{};
    std::vector<bool> processing_cells_;
    std::vector<kinetra::Aabb> processing_reservations_;
    Vec2 cell_size_, dimension_;
    float mover_max_extent_{}, length_scale_{1};
    void find_junctions();
    void find_corridors();
};
} // namespace i4sim::detail
