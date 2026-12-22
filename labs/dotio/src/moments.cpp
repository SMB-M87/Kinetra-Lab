#include "dotio/moments.h"
#include "dotio/ai/state.h"
#include "dotio/entities/enemy.h"

namespace dotio {

bool hunting(const Enemy &enemy) {
    return enemy.is<Pursue>() || enemy.is<Attack>() || enemy.is<Kamikaze>();
}

Moment moment_of(MomentKind kind, const Enemy &enemy) {
    return {.kind = kind,
            .at = enemy.body.position,
            .color = enemy.state_traits().color,
            .hunting = hunting(enemy)};
}

}
