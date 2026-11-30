#pragma once

#include "dotio/entities/enemy.h"
#include "dotio/navigation/grid.h"
#include "dotio/world.h"

#include <kinetra/simulation/math.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>

/// Worlds that Dotio's suites build by hand, and the one place where they read or set an
/// enemy's AI state and wake an enemy by writing its fields. The class split changes these
/// helpers, not every case (docs/design/2026-11-30-dotio-classes.md).
namespace dotio::testing {

/// The AI states of an enemy as the suites name them.
enum class AiState { wander, attack, pursue, recover, kamikaze };

/// The state `enemy` is in.
inline AiState state_of(Enemy &enemy) {
    return enemy.is_attacking()    ? AiState::attack
           : enemy.is_pursueing()  ? AiState::pursue
           : enemy.is_recovering() ? AiState::recover
           : enemy.is_kamikazing() ? AiState::kamikaze
                                   : AiState::wander;
}

/// The name of `state`, in lower case.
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
    }
    throw std::invalid_argument("Unknown Dotio AI state");
}

/// Puts `enemy` in `state`, without running it.
inline void enter(Enemy &enemy, AiState state) {
    switch (state) {
    case AiState::wander:
        enemy.set_state(enemy.get_wander_state());
        return;
    case AiState::attack:
        enemy.set_state(enemy.get_attack_state());
        return;
    case AiState::pursue:
        enemy.set_state(enemy.get_pursue_state());
        return;
    case AiState::recover:
        enemy.set_state(enemy.get_recover_state());
        return;
    case AiState::kamikaze:
        enemy.set_state(enemy.get_kamikaze_state());
        return;
    }
    throw std::invalid_argument("Unknown Dotio AI state");
}

/// One update of the movement of `enemy`'s current state, alone: no passing approach and no
/// separation, as Enemy::update() would add.
inline void move_by_state(Enemy &enemy, float delta = 1) {
    enemy.get_state().execute(delta);
}

/// One decision of `enemy`'s current state, alone: no cooldown, contact or sight, as
/// Enemy::tick() would add.
inline void decide_by_state(Enemy &enemy) {
    enemy.get_state().update();
}

/// Turns `grid` into an empty arena with a one-cell wall along its border.
inline void open_map(Grid &grid) {
    for (int row = 0; row < Grid::rows; ++row)
        for (int column = 0; column < Grid::columns; ++column)
            grid.set_cell(row, column,
                          row == 0 || column == 0 || row == Grid::rows - 1 || column == Grid::columns - 1);
}

/// Opens the cells from (row, column) through (last_row, last_column), both included.
inline void carve(Grid &grid, int row, int column, int last_row, int last_column) {
    for (int y = row; y <= last_row; ++y)
        for (int x = column; x <= last_column; ++x)
            grid.set_cell(y, x, 0);
}

/// Center of a cell in legacy pixels.
inline kinetra::Vec2 cell_center(int row, int column) {
    return {(float(column) + 0.5f) * Grid::cell_size, (float(row) + 0.5f) * Grid::cell_size};
}

/// A small easy world on an open arena: player and Ghost at (550, 550) without cooldown,
/// and one wandering enemy in slot 0 at (850, 550) aimed at the player.
inline std::unique_ptr<World> fixture() {
    auto world = std::make_unique<World>(Difficulty::easy);
    open_map(world->grid());
    world->set_player(Player(world.get(), {550, 550}, 0));
    world->set_ghost(Player(world.get(), {550, 550}, 0));
    world->get_player().cooldown = 0;
    world->add_enemy({850, 550}, {550, 550}, 8);
    world->get_enemies()[0].initialize();
    return world;
}

/// A seeded Medium world whose grid is all wall but the cell (150, 150), where the player
/// stands sealed in, so it sees no enemy and every enemy keeps wandering. The pool is
/// dormant; a case carves its floor and wakes the enemies it needs.
inline std::unique_ptr<World> walled_world(std::uint32_t seed = 42) {
    auto world = std::make_unique<World>();
    world->initialize(seed);
    world->grid().fill(1);
    carve(world->grid(), 150, 150, 150, 150);
    world->get_player().position = cell_center(150, 150);
    return world;
}

/// Wakes pool slot `slot` of `world`: active, not frozen, at rest at `position`. Its state,
/// route and heading stay as they were.
inline Enemy &wake(World &world, std::size_t slot, kinetra::Vec2 position) {
    auto &enemy = world.get_enemies()[slot];
    enemy.position = position;
    enemy.velocity = {};
    enemy.is_active = true;
    enemy.frozen = false;
    return enemy;
}

/// The 20 Hz decision tick of every active enemy that is not frozen, as the application
/// runs it before every third update.
inline void decision_tick(World &world) {
    for (auto &enemy : world.get_enemies())
        if (enemy.is_active && !enemy.frozen)
            enemy.tick();
}

/// Runs `updates` 60 Hz enemy updates the way the application does: the decision tick
/// before every third one. `first` continues an earlier run. The player, props and
/// projectiles do not move.
inline void run(World &world, int updates, int first = 0) {
    for (int update = first; update < first + updates; ++update) {
        if (update % 3 == 2)
            decision_tick(world);
        world.update_enemies(1, false);
    }
}

} // namespace dotio::testing
