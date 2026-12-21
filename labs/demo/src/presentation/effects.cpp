#include "demo/presentation/effects.h"
#include "demo/presentation/renderer.h"

namespace demo {
namespace {
constexpr int walk_sparks = 12;
constexpr int teleport_sparks = 32;
constexpr float refused_share = 0.5f;
constexpr float refused_shake = kinetra::feedback_neutral.shake_trauma * refused_share;
constexpr float spark_drag = 3;
constexpr float spark_min_speed = 1;
constexpr float spark_max_speed = 4;
constexpr float spark_min_life = 0.3f;
constexpr float spark_max_life = 0.7f;
constexpr float spark_size = 0.15f;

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
    : sparks(seed, {}, spark_drag),
      shake(seed, kinetra::feedback_neutral.shake_offset, kinetra::feedback_neutral.shake_fade_seconds) {
}

void Effects::follow_origin(kinetra::Vec2 now) {
    if (now == origin)
        return;
    for (auto &shown : rings)
        shown.at += origin - now;
    origin = now;
}

void Effects::ring(kinetra::Vec2 at, kinetra::Color color) {
    auto &next = rings[next_ring];
    next_ring = (next_ring + 1) % rings.size();
    next.at = at;
    next.color = color;
    next.pulse.trigger();
}

void Effects::advance(double elapsed, const Application &application, const kinetra::ui::Motion &motion) {
    sparks.advance(elapsed);
    shake.advance(elapsed);
    for (auto &shown : rings)
        shown.pulse.advance(elapsed);
    follow_origin(application.simulation().origin());
    if (application.actions() == seen)
        return;
    seen = application.actions();
    const auto at = application.action_at();
    switch (application.last_action()) {
    case ActionResult::walking:
    case ActionResult::agent_goals_set:
        burst(sparks, at, walk_sparks, motion_color::controlled, motion);
        ring(at, motion_color::controlled);
        break;
    case ActionResult::teleported:
        burst(sparks, at, teleport_sparks, motion_color::player, motion);
        ring(at, motion_color::player);
        if (motion.shake_scale > 0)
            shake.add(kinetra::feedback_neutral.shake_trauma);
        break;
    case ActionResult::no_route:
    case ActionResult::teleport_blocked:
        ring(at, motion_color::refused);
        if (motion.shake_scale > 0)
            shake.add(refused_shake);
        break;
    case ActionResult::none:
        break;
    }
}

}
