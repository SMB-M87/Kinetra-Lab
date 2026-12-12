#include "dotio/navigation/explored.h"

#include <algorithm>

namespace dotio {

namespace {

constexpr int size = ExploredMap::district_size;

/// The district that holds absolute cell `cell` on one axis: rounded toward minus infinity,
/// so cell -1 lies in district -1, as in Grid::terrain_cell().
int district_of(int cell) {
    const int inside = (cell % size + size) % size;
    return (cell - inside) / size;
}

/// The bit of absolute cell (row, column) inside its district.
std::size_t bit_of(int row, int column) {
    const int index = (row - district_of(row) * size) * size + (column - district_of(column) * size);
    return static_cast<std::size_t>(index);
}

} // namespace

const ExploredMap::District *ExploredMap::find(int row, int column) const {
    const auto found = districts_.find({district_of(row), district_of(column)});
    return found == districts_.end() ? nullptr : &found->second;
}

void ExploredMap::mark(CellRange range, const WallOf &wall) {
    if (range.empty())
        return;
    for (int district_row = district_of(range.first_row); district_row <= district_of(range.last_row);
         ++district_row)
        for (int district_column = district_of(range.first_column);
             district_column <= district_of(range.last_column); ++district_column) {
            const auto [found, added] = districts_.try_emplace({district_row, district_column});
            auto &district = found->second;
            if (added)
                for (int row = 0; row < size; ++row)
                    for (int column = 0; column < size; ++column) {
                        const int absolute_row = district_row * size + row,
                                  absolute_column = district_column * size + column;
                        district.walls[bit_of(absolute_row, absolute_column)] =
                            wall(absolute_row, absolute_column);
                    }
            const int first_row = std::max(range.first_row, district_row * size),
                      last_row = std::min(range.last_row, district_row * size + size - 1),
                      first_column = std::max(range.first_column, district_column * size),
                      last_column = std::min(range.last_column, district_column * size + size - 1);
            for (int row = first_row; row <= last_row; ++row)
                for (int column = first_column; column <= last_column; ++column)
                    district.seen[bit_of(row, column)] = true;
        }
    if (!bounds_)
        bounds_ = range;
    else
        bounds_ = CellRange{std::min(bounds_->first_row, range.first_row),
                            std::min(bounds_->first_column, range.first_column),
                            std::max(bounds_->last_row, range.last_row),
                            std::max(bounds_->last_column, range.last_column)};
}

bool ExploredMap::explored(int row, int column) const {
    const auto *district = find(row, column);
    return district && district->seen[bit_of(row, column)];
}

bool ExploredMap::wall(int row, int column) const {
    const auto *district = find(row, column);
    return district && district->walls[bit_of(row, column)];
}

std::size_t ExploredMap::cells() const {
    std::size_t count = 0;
    for (const auto &[key, district] : districts_)
        count += district.seen.count();
    return count;
}

void ExploredMap::clear() {
    districts_.clear();
    bounds_.reset();
}

void ExploredMap::for_each_run(CellRange range, const std::function<void(const Run &)> &visit) const {
    if (range.empty())
        return;
    for (int row = range.first_row; row <= range.last_row; ++row) {
        std::optional<Run> run;
        const auto close = [&] {
            if (run)
                visit(*run);
            run.reset();
        };
        for (int district_column = district_of(range.first_column);
             district_column <= district_of(range.last_column); ++district_column) {
            const auto found = districts_.find({district_of(row), district_column});
            if (found == districts_.end()) {
                close();
                continue;
            }
            const auto &district = found->second;
            const int first = std::max(range.first_column, district_column * size),
                      last = std::min(range.last_column, district_column * size + size - 1);
            for (int column = first; column <= last; ++column) {
                const auto bit = bit_of(row, column);
                if (!district.seen[bit]) {
                    close();
                    continue;
                }
                const bool is_wall = district.walls[bit];
                if (run && run->wall == is_wall && run->first_column + run->count == column)
                    ++run->count;
                else {
                    close();
                    run = Run{row, column, 1, is_wall};
                }
            }
        }
        close();
    }
}

} // namespace dotio
