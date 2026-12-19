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
class Grid {
  public:
    static constexpr int rows = 155;
    static constexpr int columns = 155;
    static constexpr float cell_size = 100.0f;
    static inline const dotio::math::GridSize grid_size{rows, columns};
    static inline const kinetra::Vec2 origin{0.0f, 0.0f};
    Grid();

    static dotio::math::GridEntry cell_of(kinetra::Vec2 point) {
        const auto cell = kinetra::grid_cell(point, cell_size, origin);
        if (cell.row < 0 || cell.column < 0 || cell.row >= rows || cell.column >= columns)
            return {-1, -1};
        return {cell.row, cell.column};
    }
    static kinetra::Vec2 center_of(dotio::math::GridEntry cell) {
        return kinetra::grid_cell_center({cell.row, cell.column}, cell_size, origin);
    }

    int cell(int row, int column) const { return raster_.cell(row, column); }
    void set_cell(int row, int column, int value) { raster_.set_cell(row, column, value); }
    void fill(int value) { raster_.fill(value); }
    std::uint64_t revision() const { return raster_.revision(); }
    const kinetra::WeightedGrid &navigation() const { return raster_.navigation(); }

    kinetra::CollisionGrid collision_view() const { return raster_.view(); }
    void generate(std::uint32_t seed, int offset_row = 0, int offset_column = 0);
    int terrain_cell(std::uint32_t seed, int row, int column) const;

    void handle_grid_collision(dotio::PhysicsObject &object) const;

    static bool segment_intersects_circle(const kinetra::Segment &segment, const kinetra::Vec2 c,
                                          const float r);

    static uint8_t segment_circle_intersection(const kinetra::Segment &segment, const kinetra::Vec2 c,
                                               const float r, kinetra::Vec2 &out_intersection);

    bool is_intersecting_any_cell(kinetra::Segment segment, kinetra::Vec2 &intersection) const;

    dotio::math::GridEntry generate_grid_entry(dotio::math::GridEntry around, std::mt19937 &random) const;

    kinetra::Vec2 generate_position(std::mt19937 &random) const;

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    kinetra::OccupancyRaster raster_;
    mutable std::map<std::tuple<std::uint32_t, int, int>, std::array<int, std::size_t{32} * 32>>
        terrain_cache_;
};
}
