#pragma once

#include "dotio/entities/enemy.h"
#include "dotio/entities/hunts.h"
#include "dotio/navigation/grid.h"
#include "dotio/simulation.h"

#include <kinetra/simulation/math.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>

namespace dotio::testing {

enum class AiState { wander, attack, pursue, recover, kamikaze, hunt };

inline AiState state_of(const Enemy &enemy) {
    static_assert(EnemyStates::index_of<Wander> == 0 && EnemyStates::index_of<Attack> == 1 &&
                  EnemyStates::index_of<Pursue> == 2 && EnemyStates::index_of<Recover> == 3 &&
                  EnemyStates::index_of<Kamikaze> == 4 && EnemyStates::index_of<Hunt> == 5 &&
                  EnemyStates::size == 6);
    return static_cast<AiState>(enemy.states().index());
}

inline const char *name(AiState state) {
    switch (state) {
    case AiState::wander:
        return "wander";
    case AiState::attack:
        return "attack";
    case AiState::pursue:
        return "pursue";
    case AiState::recover:
        return "recover";
    case AiState::kamikaze:
        return "kamikaze";
    case AiState::hunt:
        return "hunt";
    }
    throw std::invalid_argument("Unknown Dotio AI state");
}

inline void enter(Enemy &enemy, AiState state) {
    switch (state) {
    case AiState::wander:
        return enemy.enter<Wander>();
    case AiState::attack:
        return enemy.enter<Attack>();
    case AiState::pursue:
        return enemy.enter<Pursue>();
    case AiState::recover:
        return enemy.enter<Recover>();
    case AiState::kamikaze:
        return enemy.enter<Kamikaze>();
    case AiState::hunt:
        return enemy.hunt(enemy.body.position);
    }
    throw std::invalid_argument("Unknown Dotio AI state");
}

inline void count_pursuit_cycles(Enemy &enemy, int cycles) {
    auto *pursuit = enemy.states().get_if<Pursue>();
    if (!pursuit)
        throw std::logic_error("The enemy is not pursuing");
    pursuit->cycles_used += cycles;
}

inline int pursuit_cycles(const Enemy &enemy) {
    const auto *pursuit = enemy.states().get_if<Pursue>();
    if (!pursuit)
        throw std::logic_error("The enemy is not pursuing");
    return pursuit->cycles_used;
}

inline const std::optional<ShelterSearch> &failed_shelter(const Enemy &enemy) {
    return enemy.states().memory<Recover>().failed_shelter;
}

inline bool pursuit_exhausted(Enemy &enemy) {
    const auto *pursuit = enemy.states().get_if<Pursue>();
    if (!pursuit)
        throw std::logic_error("The enemy is not pursuing");
    return pursuit->exhausted(enemy.simulation().difficulty_settings());
}

inline void move_by_state(Enemy &enemy, float delta = 1) {
    enemy.states().visit([&](const auto &state) { state.execute(enemy, delta); });
}

inline void decide_by_state(Enemy &enemy) {
    enemy.states().visit([&](auto &state) { state.decide(enemy); });
}

inline void open_map(Grid &grid) {
    for (int row = 0; row < Grid::rows; ++row)
        for (int column = 0; column < Grid::columns; ++column)
            grid.set_cell(row, column,
                          row == 0 || column == 0 || row == Grid::rows - 1 || column == Grid::columns - 1);
}

inline void carve(Grid &grid, int row, int column, int last_row, int last_column) {
    for (int y = row; y <= last_row; ++y)
        for (int x = column; x <= last_column; ++x)
            grid.set_cell(y, x, 0);
}

inline kinetra::Vec2 cell_center(int row, int column) {
    return {(float(column) + 0.5f) * Grid::cell_size, (float(row) + 0.5f) * Grid::cell_size};
}

inline std::unique_ptr<Simulation> fixture() {
    auto world = std::make_unique<Simulation>(Difficulty::easy);
    open_map(world->grid());
    world->set_player(Player(world.get(), {550, 550}, 0));
    world->set_ghost(Player(world.get(), {550, 550}, 0));
    world->get_player().cooldown = 0;
    world->add_enemy({850, 550}, {550, 550}, 8);
    world->get_enemies()[0].initialize();
    return world;
}

inline std::unique_ptr<Simulation> walled_world(std::uint32_t seed = 42) {
    auto world = std::make_unique<Simulation>();
    world->initialize(seed);
    world->grid().fill(1);
    carve(world->grid(), 150, 150, 150, 150);
    world->get_player().body.position = cell_center(150, 150);
    return world;
}

inline void call_hunter(Simulation &world, kinetra::Vec2 half = {640, 360}) {
    const float first = world.settings().first_hunter_seconds;
    world.settings().first_hunter_seconds = 0;
    world.stream_enemies(world.get_player().body.position, half, half * 9, half * 12.5f, 0);
    world.settings().first_hunter_seconds = first;
    if (!world.hunts().call())
        throw std::logic_error("No hunter was announced");
}

inline Enemy &send_hunter(Simulation &world, kinetra::Vec2 position, kinetra::Vec2 half = {640, 360}) {
    call_hunter(world, half);
    const float wait = float(Hunts::notice_seconds) + 1;
    world.stream_enemies(world.get_player().body.position, half, half * 9, half * 12.5f, wait);
    if (!world.hunter())
        throw std::logic_error("No hunter came");
    auto &hunter = *world.hunter();
    hunter.body.position = position;
    hunter.target = world.get_player().body.position;
    world.clear_moments();
    return hunter;
}

inline Enemy &wake(Simulation &world, std::size_t slot, kinetra::Vec2 position) {
    auto &enemy = world.get_enemies()[slot];
    enemy.body.position = position;
    enemy.body.velocity = {};
    enemy.is_active = true;
    enemy.frozen = false;
    return enemy;
}

inline void decision_tick(Simulation &world) {
    world.plan_pursuits();
    for (auto &enemy : world.get_enemies())
        if (enemy.is_active && !enemy.frozen)
            enemy.tick();
}

inline void enemy_update(Simulation &world, float delta = 1, bool invulnerable = false) {
    world.pass_enemies();
    world.update_enemies(delta, invulnerable);
}

inline void run(Simulation &world, int updates, int first = 0) {
    for (int update = first; update < first + updates; ++update) {
        if (update % 3 == 2)
            decision_tick(world);
        enemy_update(world);
    }
}

}
