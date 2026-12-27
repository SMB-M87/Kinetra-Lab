#include "dotio/entities/cages.h"

#include "dotio/entities/player.h"
#include "dotio/navigation/grid.h"

#include <algorithm>

namespace dotio {
void Cages::clear() {
    cages_.clear();
    opened_.clear();
}

void Cages::populate(std::span<const DeadEnd> ends, math::GridEntry corner) {
    cages_.clear();
    for (const auto &end : ends)
        if (!end.gift)
            cages_.push_back(
                {.cell = end.cell,
                 .position = Grid::center_of({end.cell.row - corner.row, end.cell.column - corner.column}),
                 .opened = std::ranges::find(opened_, end.cell) != opened_.end()});
}

const Cage *Cages::closed_at(const Player &player) const {
    const auto touched = std::ranges::find_if(cages_, [&](const Cage &cage) {
        return !cage.opened &&
               kinetra::length(cage.position - player.body.position) <= radius + player.body.radius;
    });
    return touched == cages_.end() ? nullptr : &*touched;
}

void Cages::open(math::GridEntry cell) {
    opened_.push_back(cell);
    for (auto &cage : cages_)
        cage.opened = cage.opened || cage.cell == cell;
}
}
