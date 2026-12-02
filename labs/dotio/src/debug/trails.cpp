#include "dotio/debug/trails.h"

#include "dotio/simulation.h"

#include <algorithm>
#include <utility>

namespace dotio {
void AidTrails::update(bool shown, Simulation &simulation, double time,
                       const std::vector<std::optional<kinetra::Vec2>> &before,
                       const std::vector<std::optional<kinetra::Vec2>> &after, double interpolation) {
    std::vector<Kept> kept;
    if (shown) {
        const auto offset = simulation.world_offset();
        auto &enemies = simulation.get_enemies();
        for (std::size_t slot = 0; slot < enemies.get_size(); ++slot) {
            const auto &enemy = enemies[slot];
            if (!enemy.is_active || !enemy.aided)
                continue;
            Kept trail{slot, enemy.generation(), kinetra::Trail{seconds_}};
            for (auto &old : trails_)
                if (old.slot == slot && old.generation == enemy.generation())
                    trail.trail = std::move(old.trail);
            // The enemy's object follows the player in moving_objects().
            const std::size_t object = slot + 1;
            auto drawn = enemy.body.position + offset;
            if (object < before.size() && object < after.size() && before[object] && after[object] &&
                *after[object] == drawn)
                drawn = *before[object] + (*after[object] - *before[object]) * float(interpolation);
            const auto times = trail.trail.times();
            trail.trail.add(times.empty() ? time : std::max(time, times.back()), drawn);
            kept.push_back(std::move(trail));
        }
    }
    trails_ = std::move(kept);
}

const kinetra::Trail *AidTrails::find(std::size_t slot) const {
    for (const auto &kept : trails_)
        if (kept.slot == slot)
            return &kept.trail;
    return nullptr;
}
} // namespace dotio
