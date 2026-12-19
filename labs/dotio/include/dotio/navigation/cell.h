#pragma once

#include <kinetra/simulation/math.h>

namespace dotio::math {
struct GridEntry {
  public:
    int row;
    int column;

    GridEntry();
    explicit GridEntry(const int size);
    GridEntry(const int row, const int column);
    static bool in_bounds(const GridEntry &entry, const GridEntry &size);
    static bool from_world(const kinetra::Vec2 &position, const kinetra::Vec2 &origin, const float cell_size,
                           const GridEntry &grid_size, GridEntry &output);
    bool operator==(const GridEntry &other) const;
    static GridEntry null_grid_entry;
};
using GridSize = GridEntry;
using GridPosition = GridEntry;
using GridCoordinates = GridEntry;
}
