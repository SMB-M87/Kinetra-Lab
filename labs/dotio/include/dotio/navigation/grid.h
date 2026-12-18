#pragma once

#include "dotio/entities/physics_object.h"
#include "dotio/navigation/cell.h"
#include <kinetra/simulation/collision_grid.h>
#include <kinetra/simulation/occupancy_raster.h>
#include <kinetra/simulation/state_text.h>
#include <kinetra/simulation/weighted_grid.h>

#include <array>
#include <cstdint>
#include <map>
#include <random>
#include <tuple>

namespace dotio {
/// Occupancy raster of a world's resident window: wall cells for collision, sight lines,
/// projectile sweeps and routes. One instance per Simulation; nonzero cells are walls.
///
/// Cell (row, column) covers `origin + (column, row) * cell_size` to one cell further, in
/// legacy pixels; +Y points down the screen.
///
/// The walls and the route planner are a kinetra::OccupancyRaster: a kinetra::WeightedGrid
/// with one planning cell per raster cell in the same legacy coordinates, which every write
/// through set_cell() blocks or frees too, so routes and collision always see the same walls.
class Grid {
  public:
    static constexpr int rows = 155;
    static constexpr int columns = 155;
    /// Edge length of one square cell, in legacy pixels.
    static constexpr float cell_size = 100.0f;
    static inline const dotio::math::GridSize grid_size{rows, columns};
    /// Legacy position of the corner of cell (0, 0).
    static inline const kinetra::Vec2 origin{0.0f, 0.0f};
    /// A floor-only grid: every cell 0.
    Grid();

    /// The cell that contains `point`, in legacy pixels, or {-1, -1} outside the grid.
    static dotio::math::GridEntry cell_of(kinetra::Vec2 point) {
        const auto cell = kinetra::grid_cell(point, cell_size, origin);
        if (cell.row < 0 || cell.column < 0 || cell.row >= rows || cell.column >= columns)
            return {-1, -1};
        return {cell.row, cell.column};
    }
    /// The center of `cell` in legacy pixels.
    static kinetra::Vec2 center_of(dotio::math::GridEntry cell) {
        return kinetra::grid_cell_center({cell.row, cell.column}, cell_size, origin);
    }

    /// Value of cell (row, column): nonzero for a wall. Throws std::out_of_range outside the
    /// grid.
    int cell(int row, int column) const { return raster_.cell(row, column); }
    /// Writes cell (row, column), nonzero for a wall, and blocks or frees its planning cell.
    /// Throws std::out_of_range outside the grid.
    void set_cell(int row, int column, int value) { raster_.set_cell(row, column, value); }
    /// Writes every cell, as set_cell() does.
    void fill(int value) { raster_.fill(value); }
    /// Counts the writes through set_cell(): equal values mean the same walls, so a result
    /// computed from the walls can be kept until it changes.
    std::uint64_t revision() const { return raster_.revision(); }
    /// The route planner: cell id `row * columns + column`, positions in legacy pixels.
    const kinetra::WeightedGrid &navigation() const { return raster_.navigation(); }

    /// A borrowed view of the raster for Kinetra's grid queries; valid while this grid lives.
    kinetra::CollisionGrid collision_view() const { return raster_.view(); }
    /// Fills the raster with the seeded terrain whose cell (offset_row, offset_column) is cell
    /// (0, 0) of the window.
    void generate(std::uint32_t seed, int offset_row = 0, int offset_column = 0);
    /// Terrain of the absolute cell (row, column) for `seed`: 1 for a wall, 0 for floor.
    /// Independent of the raster; remembers recently generated districts. Draws only raw
    /// std::mt19937 bits and kinetra::uniform_index, so a seed gives the same terrain with every
    /// standard library.
    int terrain_cell(std::uint32_t seed, int row, int column) const;

    /// Pushes `object` out of every wall cell it overlaps.
    void handle_grid_collision(dotio::PhysicsObject &object) const;

    /// Whether `segment` meets the circle around `c` of radius `r`, in legacy pixels.
    static bool segment_intersects_circle(const kinetra::Segment &segment, const kinetra::Vec2 c,
                                          const float r);

    /// Where `segment` first meets the circle around `c` of radius `r`: bit 1 set when it
    /// does (with the point in `out_intersection`), bit 2 when the start lies inside the
    /// circle, bit 4 when the end does.
    static uint8_t segment_circle_intersection(const kinetra::Segment &segment, const kinetra::Vec2 c,
                                               const float r, kinetra::Vec2 &out_intersection);

    /// Whether `segment` meets a wall cell or leaves the window; `intersection` receives the
    /// first point it does.
    bool is_intersecting_any_cell(kinetra::Segment segment, kinetra::Vec2 &intersection) const;

    /// A free cell at most five cells from `around` in each direction, drawn from `random`.
    /// Throws std::runtime_error when there is none.
    dotio::math::GridEntry generate_grid_entry(dotio::math::GridEntry around, std::mt19937 &random) const;

    /// Center of a free cell at least three cells inside the window, drawn from `random`.
    /// Draws until it finds one; the window must have a free cell there.
    kinetra::Vec2 generate_position(std::mt19937 &random) const;

    /// Writes what changes while it runs to `out` as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules; the terrain it
    /// caches follows from the seed. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    kinetra::OccupancyRaster raster_;
    /// Generated 32-cell districts by (seed, district row, district column).
    mutable std::map<std::tuple<std::uint32_t, int, int>, std::array<int, std::size_t{32} * 32>>
        terrain_cache_;
};
} // namespace dotio
