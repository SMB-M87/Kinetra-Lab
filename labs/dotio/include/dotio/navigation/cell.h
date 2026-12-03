#pragma once

#include <kinetra/simulation/math.h>

namespace dotio::math {
/// A grid cell (row, column), or a grid size when used as GridSize. Rows grow down the
/// screen. {-1, -1} (null_grid_entry) marks no cell.
struct GridEntry {
  public:
    int row;
    int column;

    /// Cell (0, 0).
    GridEntry();
    /// A square size: `size` rows and `size` columns.
    explicit GridEntry(const int size);
    GridEntry(const int row, const int column);
    /// Whether `entry` lies inside a grid of `size`.
    static bool in_bounds(const GridEntry &entry, const GridEntry &size);
    /// Stores the cell containing `position` in `output` and returns whether it lies inside a
    /// grid of `grid_size`; `output` is set either way.
    static bool from_world(const kinetra::Vec2 &position, const kinetra::Vec2 &origin, const float cell_size,
                           const GridEntry &grid_size, GridEntry &output);
    bool operator==(const GridEntry &other) const;
    /// {-1, -1}: no cell.
    static GridEntry null_grid_entry;
};
using GridSize = GridEntry;
using GridPosition = GridEntry;
using GridCoordinates = GridEntry;
} // namespace dotio::math
