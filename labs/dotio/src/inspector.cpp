#include "dotio/application.h"

#include <algorithm>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace dotio {
void Application::select_enemy(kinetra::Vec2 point) {
    const auto local = from_world(point);
    auto &enemies = simulation_->get_enemies();
    float nearest = std::numeric_limits<float>::infinity();
    for (std::size_t slot = 0; slot < enemies.get_size(); ++slot) {
        const auto &enemy = enemies[slot];
        if (!enemy.is_active)
            continue;
        const auto delta = enemy.body.position - local;
        const float distance_squared = delta.x * delta.x + delta.y * delta.y;
        if (distance_squared <= enemy.body.radius * enemy.body.radius && distance_squared < nearest) {
            nearest = distance_squared;
            selected_enemy_ = EnemySelection{slot, enemy.generation()};
        }
    }
}

void Application::select_enemy_in(std::size_t slot) {
    const auto &enemy = simulation_->get_enemies()[slot];
    if (enemy.is_active)
        selected_enemy_ = EnemySelection{slot, enemy.generation()};
}

const Enemy *Application::selected_enemy() const {
    if (!selected_enemy_)
        return nullptr;
    const auto &enemy = simulation_->get_enemies()[selected_enemy_->slot];
    return enemy.is_active && enemy.generation() == selected_enemy_->generation ? &enemy : nullptr;
}

std::optional<kinetra::InspectorSnapshot> Application::inspect_enemy() const {
    auto snapshot =
        selected_enemy_ ? inspect_enemy(selected_enemy_->slot, selected_enemy_->generation) : std::nullopt;
    if (snapshot)
        snapshot->lock = camera_locked;
    return snapshot;
}

std::optional<kinetra::InspectorSnapshot> Application::inspect_enemy(std::size_t slot,
                                                                     std::uint64_t generation) const {
    auto &enemies = simulation_->get_enemies();
    if (slot >= enemies.get_size())
        return std::nullopt;
    auto &live = enemies[slot];
    if (!live.is_active || live.generation() != generation)
        return std::nullopt;
    const auto *enemy = &live;
    using kinetra::inspector_number;
    using kinetra::inspector_vector;
    const auto &tuning = simulation_->enemy_tuning();
    const char *activity = live.state_traits().label;
    const float force = live.state_force();
    const auto offset = simulation_->world_offset();
    const auto location = [&](kinetra::Vec2 point) {
        point += offset;
        return inspector_vector(point, " PX");
    };
    const auto tuning_multiplier = simulation_->difficulty_settings().movement_multiplier;
    const auto steering = enemy->steering();
    kinetra::InspectorGroup route{
        "ROUTE",
        {{"GOAL", enemy->route.following() ? location(*enemy->route.goal()) : "NONE"},
         {"WAYPOINTS LEFT", std::to_string(enemy->route.route().size())}}};
    if (live.is<Attack>() || live.is<Pursue>() || live.is<Kamikaze>() || live.is<Hunt>())
        route.rows.push_back({"PLAYER TARGET", location(enemy->target)});
    if (live.is<Wander>() && tuning.wander == WanderMode::steering)
        route.rows.push_back({"HEADING", inspector_number(enemy->wander_heading) + " RAD"});
    std::size_t i = 0;
    for (const auto point : enemy->route.route())
        route.rows.push_back({std::to_string(++i), location(point)});
    const auto &group = live.is<Hunt>() ? simulation_->hunter_search() : simulation_->pursuit_group();
    std::string members;
    for (const auto member : group ? group->slots : std::vector<std::size_t>{})
        members += (members.empty() ? "" : " ") + std::to_string(member);
    const bool member =
        group && std::find(group->slots.begin(), group->slots.end(), slot) != group->slots.end();
    kinetra::InspectorGroup search{
        "SEARCH",
        {{"STRENGTH", std::to_string(tuning.strength)},
         {"GROUP", members.empty() ? "NONE" : members},
         {"MEMBER", member ? "YES" : "NO"},
         {"PURSUIT GOAL", enemy->pursuit_goal ? location(*enemy->pursuit_goal) : "NONE"}}};
    if (member) {
        search.rows.push_back({"METHOD", group->monte_carlo ? "MONTE CARLO" : "ALPHA-BETA"});
        search.rows.push_back({"DEPTH", std::to_string(group->depth) + " ROUNDS"});
        search.rows.push_back({"NODES", std::to_string(group->nodes)});
    }
    return kinetra::InspectorSnapshot{
        "ENEMY " + std::to_string(slot) + "-" + std::to_string(generation),
        {{"STATE",
          {{"ACTIVITY", activity},
           {"FROZEN", enemy->frozen ? "YES" : "NO"},
           {"HITS LEFT", std::to_string(enemy->hits_remaining)},
           {"POSITION", location(enemy->body.position)}}},
         {"MOTION",
          {{"WANDER MODE", tuning.wander == WanderMode::steering ? "STEERING" : "ROUTE"},
           {"MOVEMENT MULTIPLIER", inspector_number(tuning_multiplier)},
           {"STATE FORCE", inspector_number(force) + " PX/UPDATE/UPDATE"},
           {"FRICTION", inspector_number(enemy->get_friction())},
           {"SPEED", inspector_number(kinetra::length(enemy->body.velocity)) + " PX/UPDATE"},
           {"STEERING", inspector_vector(steering, " PX/UPDATE")}}},
         std::move(route),
         std::move(search)}};
}
}
