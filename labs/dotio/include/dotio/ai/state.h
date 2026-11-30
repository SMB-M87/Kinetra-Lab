#pragma once

#include "dotio/difficulty.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/input.h>

#include <array>
#include <cstdint>

namespace dotio {
class Enemy;

/// The AI state of an enemy. Each state has a movement, run every update, and a decision,
/// run at every decision tick, which may choose the next state (execute() and decide()).
///
/// - Wander: roams until the player comes into sight, then attacks. EnemyTuning::wander
///   chooses how: by steering along Enemy::wander_heading (wander.h), or along a route
///   (plan_route) to a random free cell at most five cells away.
/// - Attack: holds a fear-dependent distance from a visible player and shoots ahead of it.
///   Loses sight: pursue; out of ammunition: recover; close, warrior fear and midway
///   ammunition at one hit left (fuzzy rule): kamikaze.
/// - Pursue: follows a route to the player after losing sight of it, replanned when the
///   player leaves the route's last cell. Sight: attack; DifficultySettings::pursuit_cycles
///   cooldowns without sight: wander. Recovers ammunition above six.
/// - Recover: out of ammunition, runs to a shelter out of the player's sight (plan_shelter)
///   and reloads two arrows per cooldown while unseen. Reloaded: pursue with a new, lower
///   fear. No shelter at one hit left: kamikaze.
/// - Kamikaze: runs straight at a visible player, or along a route to a hidden one, shoots
///   what it has left, and explodes on contact. Has no way out.
enum class EnemyState { wander, attack, pursue, recover, kamikaze };

/// Every state, in the order of their values.
inline constexpr std::array<EnemyState, 5> enemy_states{
    EnemyState::wander, EnemyState::attack, EnemyState::pursue, EnemyState::recover, EnemyState::kamikaze};

/// The color an enemy and its debug drawings have in each AI state; the PATHS parts of the
/// debug menu show them as swatches.
namespace state_color {
inline constexpr kinetra::Color wander{0, 0.5f, 1}, pursue{1, 0.65f, 0}, attack{1, 0, 0}, recover{0, 1, 0},
    kamikaze{1, 0.3f, 0.3f};
} // namespace state_color

/// What the debug views and the movement read per state: its label, its color and the force
/// of EnemyTuning it moves with.
struct EnemyStateTraits {
    /// Upper case, as the AI labels and the inspector show it.
    const char *label;
    kinetra::Color color;
    float EnemyTuning::*force;
};

/// The traits of `state`, from one table.
inline constexpr EnemyStateTraits traits(EnemyState state) {
    switch (state) {
    case EnemyState::wander:
        return {"WANDER", state_color::wander, &EnemyTuning::wander_force};
    case EnemyState::attack:
        return {"ATTACK", state_color::attack, &EnemyTuning::attack_force};
    case EnemyState::pursue:
        return {"PURSUE", state_color::pursue, &EnemyTuning::pursue_force};
    case EnemyState::recover:
        return {"RECOVER", state_color::recover, &EnemyTuning::recover_force};
    case EnemyState::kamikaze:
        return {"KAMIKAZE", state_color::kamikaze, &EnemyTuning::kamikaze_force};
    }
    return {"WANDER", state_color::wander, &EnemyTuning::wander_force};
}

/// The movement of `state` for one update over `delta` updates: accelerates `enemy`, which
/// must be in `state`.
void execute(EnemyState state, Enemy &enemy, float delta);

/// The decision of `state` at a decision tick: fires, plans routes and chooses the next
/// state of `enemy`, which must be in `state`.
void decide(EnemyState state, Enemy &enemy);

/// What a recovering enemy's last shelter search that found nothing was given. A search that
/// finds nothing settles every cell it may enter, which takes milliseconds, so it is not
/// repeated while the enemy's cell, the player's cell, the fear, the walls and the enemy's
/// spawn are the same: the state counts it as failed again, at a decision's cost.
struct ShelterSearch {
    int enemy_cell, player_cell;
    float fear;
    std::uint64_t walls, generation;
    bool operator==(const ShelterSearch &) const = default;
};
} // namespace dotio
