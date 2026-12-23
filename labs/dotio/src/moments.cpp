#include "dotio/moments.h"
#include "dotio/ai/state.h"
#include "dotio/ai/tracker.h"
#include "dotio/entities/enemy.h"

#include <algorithm>

namespace dotio {

namespace {
bool in_hunting_state(const Enemy &enemy) {
    return enemy.is<Pursue>() || enemy.is<Attack>() || enemy.is<Kamikaze>() ||
           enemy.is<Hunt>();
}
}

bool hunting(const Enemy &enemy) {
    return enemy.is_active && !enemy.frozen && in_hunting_state(enemy);
}

Moment moment_of(MomentKind kind, const Enemy &enemy, Tracker<Enemy> &enemies) {
    const std::span all(enemies.get_instances(), enemies.get_size());
    return {.kind = kind,
            .at = enemy.body.position,
            .color = enemy.state_traits().color,
            .hunting = in_hunting_state(enemy),
            .slot = static_cast<std::size_t>(&enemy - all.data()),
            .generation = enemy.generation(),
            .hunters_left = static_cast<std::size_t>(std::ranges::count_if(
                all, [&](const Enemy &other) { return &other != &enemy && hunting(other); })),
            .size = enemy.body.radius / Enemy::radius};
}

}
