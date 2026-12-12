#pragma once
// What the player has seen of the endless maze, for the minimap (SMB-M87/Kinetra-Lab#489).
// The maze is generated from the seed and a cell's absolute position, so a cell once seen never
// changes: the map keeps one bit per cell and the cell's wall, by district, and never asks the
// generator again while drawing.

#include <bitset>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <utility>

namespace dotio {

/// The cells of the unbounded maze seen in one life, each with whether it is a wall.
///
/// Cells are absolute: the row and column of the unbounded world (Simulation::window_corner()
/// plus a cell of the resident window), so streaming does not move them. Storage is a district
/// of district_size x district_size cells at a time, two bits per cell (seen, wall), allocated
/// when the district's first cell is marked: 256 bytes per district, whatever the length of
/// the life. An ordinary value type.
class ExploredMap {
  public:
    /// Edge of a district in cells, as Grid::terrain_cell() generates the maze.
    static constexpr int district_size = 32;
    /// A rectangle of absolute cells, both corners included. Empty when a last row or column
    /// lies before its first.
    struct CellRange {
        int first_row{}, first_column{}, last_row{-1}, last_column{-1};
        bool empty() const { return last_row < first_row || last_column < first_column; }
        bool operator==(const CellRange &) const = default;
    };
    /// Whether absolute cell (row, column) is a wall.
    using WallOf = std::function<bool(int row, int column)>;
    /// A stretch of explored cells of one row that are all walls or all floor: `count` cells
    /// from `first_column` on.
    struct Run {
        int row{}, first_column{}, count{};
        bool wall{};
        bool operator==(const Run &) const = default;
    };

    /// Marks every cell of `range` as seen. A district met for the first time asks `wall` for
    /// each of its cells, once; a district already held keeps the walls it has. An empty range
    /// marks nothing.
    void mark(CellRange range, const WallOf &wall);
    /// Whether absolute cell (row, column) has been seen.
    bool explored(int row, int column) const;
    /// Whether absolute cell (row, column) is a wall: known for every cell of a held district,
    /// seen or not; false outside them.
    bool wall(int row, int column) const;
    /// The smallest range that holds every seen cell; none before the first mark().
    std::optional<CellRange> bounds() const { return bounds_; }
    /// Number of districts held: those with a seen cell.
    std::size_t districts() const { return districts_.size(); }
    /// Number of seen cells.
    std::size_t cells() const;
    /// Forgets every cell, as at a new life.
    void clear();
    /// Calls `visit` for every longest run of seen cells in `range` that are all walls or all
    /// floor, row by row from `range.first_row`, columns ascending; runs cross districts. Cost
    /// grows with the range's rows times its districts across, plus the cells of held districts
    /// in the range; unheld districts cost one lookup a row.
    void for_each_run(CellRange range, const std::function<void(const Run &)> &visit) const;

  private:
    struct District {
        std::bitset<std::size_t{district_size} * district_size> seen, walls;
    };
    /// Districts by (district row, district column), in that order.
    std::map<std::pair<int, int>, District> districts_;
    std::optional<CellRange> bounds_;

    const District *find(int row, int column) const;
};

} // namespace dotio
