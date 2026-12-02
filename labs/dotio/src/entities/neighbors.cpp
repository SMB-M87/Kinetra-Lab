#include "dotio/entities/neighbors.h"
#include "dotio/entities/physics_adapter.h"

#include <kinetra/simulation/physics.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>

namespace dotio {
namespace {
constexpr std::size_t npos = std::numeric_limits<std::size_t>::max();
} // namespace

void Neighbors::index(Tracker<Enemy> &enemies) {
    pool_ = enemies.get_instances();
    capacity_ = enemies.get_capacity();
    slots_.clear();
    for (std::size_t slot = 0; slot < capacity_; ++slot)
        if (const auto &enemy = pool_[slot]; enemy.is_active && !enemy.frozen)
            slots_.push_back(slot);
    rebuild();
}

void Neighbors::rebuild() {
    positions_.clear();
    boxes_.clear();
    entries_.assign(capacity_, npos);
    std::erase_if(slots_, [&](std::size_t slot) { return !kinetra::finite(pool_[slot].position); });
    for (const auto slot : slots_) {
        entries_[slot] = positions_.size();
        positions_.push_back(pool_[slot].position);
        boxes_.push_back(kinetra::bounds(physics_body(pool_[slot])));
    }
    grid_.rebuild(boxes_);
    drift_ = 0;
}

void Neighbors::moved(const Enemy &enemy) {
    const std::less<const Enemy *> before;
    if (!pool_ || before(&enemy, pool_) || !before(&enemy, pool_ + capacity_))
        return;
    const auto entry = entries_[std::size_t(&enemy - pool_)];
    if (entry == npos)
        return;
    const auto offset = enemy.position - positions_[entry];
    const float moved = std::max(std::abs(offset.x), std::abs(offset.y));
    // Also a nonfinite move rebuilds, which leaves the enemy out.
    if (!(moved <= cell_size))
        rebuild();
    else
        drift_ = std::max(drift_, moved);
}

const std::vector<std::size_t> &Neighbors::query(kinetra::Aabb area) {
    result_.clear();
    if (!kinetra::finite(area.min) || !kinetra::finite(area.max))
        return result_;
    grid_.query(area.expanded({drift_, drift_}), found_);
    for (const auto entry : found_)
        result_.push_back(slots_[entry]);
    return result_;
}
} // namespace dotio
