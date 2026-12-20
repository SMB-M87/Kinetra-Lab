#include "demo/presentation/effects.h"
#include "demo/presentation/renderer.h"

namespace demo {
namespace {
constexpr int walk_sparks = 12;
constexpr int teleport_sparks = 32;
constexpr float teleport_shake = 0.35f;
constexpr float refused_shake = 0.25f;
constexpr float spark_drag = 3;
constexpr float spark_min_speed = 1;
constexpr float spark_max_speed = 4;
constexpr float spark_min_life = 0.3f;
constexpr float spark_max_life = 0.7f;
constexpr float spark_size = 0.15f;
constexpr float shake_pixels = 24;
constexpr double shake_fade_seconds = 0.5;

void burst(kinetra::ParticleField &sparks, kinetra::Vec2 at, int count, kinetra::Color color,
           const kinetra::ui::Motion &motion) {
    sparks.emit({.position = at,
                 .count = count,
                 .min_speed = spark_min_speed,
                 .max_speed = spark_max_speed,
                 .min_life = spark_min_life,
                 .max_life = spark_max_life,
                 .size = spark_size,
                 .color = color},
                motion);
}
}

Effects::Effects(std::uint32_t seed)
    : sparks(seed, {}, spark_drag), shake(seed, shake_pixels, shake_fade_seconds) {
}

void Effects::advance(double elapsed, const Application &application, const kinetra::ui::Motion &motion) {
    sparks.advance(elapsed);
    shake.advance(elapsed);
    if (application.actions() == seen)
        return;
    seen = application.actions();
    const auto at = application.action_at();
    switch (application.last_action()) {
    case ActionResult::walking:
    case ActionResult::agent_goals_set:
        burst(sparks, at, walk_sparks, motion_color::controlled, motion);
        break;
    case ActionResult::teleported:
        burst(sparks, at, teleport_sparks, motion_color::player, motion);
        if (motion.shake_scale > 0)
            shake.add(teleport_shake);
        break;
    case ActionResult::no_route:
    case ActionResult::teleport_blocked:
        if (motion.shake_scale > 0)
            shake.add(refused_shake);
        break;
    case ActionResult::none:
        break;
    }
}

}
