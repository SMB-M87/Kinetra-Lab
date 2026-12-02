#include "dotio/navigation/cell.h"

#include <kinetra/simulation/collision_grid.h>

namespace dotio::math {
GridEntry::GridEntry() : GridEntry(0) {
}
GridEntry::GridEntry(const int cell_row, const int cell_column) : row(cell_row), column(cell_column) {
}
GridEntry::GridEntry(const int size) : GridEntry(size, size) {
}
bool GridEntry::in_bounds(const GridEntry &entry, const GridEntry &size) {
    return !(entry.row >= size.row || entry.column >= size.column || entry.row < 0 || entry.column < 0);
}

bool GridEntry::from_world(const kinetra::Vec2 &position, const kinetra::Vec2 &origin, const float cell_size,
                           const GridEntry &grid_size, GridEntry &output) {
    const auto cell = kinetra::grid_cell(position, cell_size, origin);
    output = {cell.row, cell.column};
    return in_bounds(output, grid_size);
}

bool GridEntry::operator==(const GridEntry &other) const {
    return this->row == other.row && this->column == other.column;
}

GridEntry GridEntry::null_grid_entry = {-1, -1};
} // namespace dotio::math
