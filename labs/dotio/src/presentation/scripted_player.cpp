#include "dotio/presentation/scripted_player.h"

#include <kinetra/simulation/math.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>

namespace dotio {
namespace {
bool on_screen(const Enemy &enemy, const kinetra::Camera2D &camera, float margin = 0) {
    if (!enemy.is_active || enemy.frozen)
        return false;
    const auto point = camera.world_to_screen(to_world(enemy.body.position));
    return point.x >= margin && point.y >= margin && point.x <= camera.viewport.x - margin &&
           point.y <= camera.viewport.y - margin;
}

bool clear_shot(const Simulation &world, kinetra::Vec2 from, kinetra::Vec2 to) {
    kinetra::Vec2 hit{};
    if (world.grid().is_intersecting_any_cell({from, to}, hit))
        return false;
    for (const auto &crate : world.get_objects())
        if (kinetra::segment_circle(from, to, crate.body.position, crate.body.radius + Bolt::radius))
            return false;
    return true;
}

std::size_t legs_walked(double seconds) {
    return static_cast<std::size_t>(std::max(seconds, 0.0) / scripted_leg_seconds);
}
}

Enemy *scripted_target(Application &application, const kinetra::Camera2D &camera) {
    auto &world = application.simulation();
    const auto player = world.get_player().body.position;
    Enemy *nearest = nullptr;
    float nearest_distance = std::numeric_limits<float>::infinity();
    for (auto &enemy : world.get_enemies()) {
        if (!on_screen(enemy, camera))
            continue;
        const float distance = kinetra::length(enemy.body.position - player);
        if (distance < nearest_distance && clear_shot(world, player, enemy.body.position)) {
            nearest = &enemy;
            nearest_distance = distance;
        }
    }
    return nearest;
}

kinetra::Vec2 lead_offset(kinetra::Vec2 offset, kinetra::Vec2 velocity, float bolt_speed) {
    constexpr float equal_speed_tolerance = 1e-4f;
    const auto time = kinetra::intercept_time(offset, velocity, bolt_speed, equal_speed_tolerance);
    if (!time || *time > longest_lead_ticks)
        return offset;
    return offset + velocity * *time;
}

std::optional<kinetra::Vec2> scripted_aim(Application &application, const kinetra::Camera2D &camera) {
    const auto *enemy = scripted_target(application, camera);
    if (!enemy)
        return std::nullopt;
    const auto &player = application.simulation().get_player();
    const auto point = player.body.position + lead_offset(enemy->body.position - player.body.position,
                                                          enemy->body.velocity, player.shot_speed());
    const auto screen = camera.world_to_screen(to_world(point));
    return kinetra::Vec2{std::clamp(screen.x, 0.f, camera.viewport.x),
                         std::clamp(screen.y, 0.f, camera.viewport.y)};
}

bool recovery_in_view(Application &application, const kinetra::Camera2D &camera, float margin) {
    for (auto &enemy : application.simulation().get_enemies())
        if (on_screen(enemy, camera, margin) && enemy.is<Recover>())
            return true;
    return false;
}

kinetra::Key scripted_walk(double seconds) {
    constexpr std::array route{kinetra::Key::d, kinetra::Key::s, kinetra::Key::a, kinetra::Key::w};
    return route[legs_walked(seconds) % route.size()];
}

bool scripted_fire(double seconds) {
    return seconds - double(legs_walked(seconds)) * scripted_leg_seconds < scripted_fire_seconds;
}

kinetra::Input ScriptedPlayer::next(double elapsed, Application &application,
                                    const kinetra::Camera2D &camera) {
    seconds_ += elapsed;
    const auto aim = scripted_aim(application, camera);
    if (aim)
        pointer_ = aim;
    kinetra::Input input;
    input.mouse = pointer_.value_or(camera.viewport / 2);
    input.mouse_down = aim && scripted_fire(seconds_);
    input.held[static_cast<std::size_t>(scripted_walk(seconds_))] = true;
    return input;
}
}
