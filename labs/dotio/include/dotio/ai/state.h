#pragma once

#include "dotio/difficulty.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/state_machine.h>
#include <kinetra/view/input.h>

#include <array>
#include <cstdint>
#include <optional>

namespace dotio {
class Enemy;

/// The color an enemy and its debug drawings have in each AI state; the PATHS parts of the
/// debug menu show them as swatches. Safe for everyone (SMB-M87/Kinetra-Lab#501): Okabe-Ito's
/// sky blue, yellow, vermilion and bluish green, and a deep violet for kamikaze, at least
/// kinetra::distinct_distance apart under normal, protan, deutan and tritan vision
/// (palette_tests).
namespace state_color {
inline constexpr kinetra::Color wander{0.337f, 0.706f, 0.914f}, pursue{0.941f, 0.894f, 0.259f},
    attack{0.835f, 0.369f, 0}, recover{0, 0.620f, 0.451f}, kamikaze{0.55f, 0.2f, 0.75f};
/// The maze's floor, which the world is cleared to, and the ink of the state glyphs
/// (StateGlyph), so a glyph reads as a hole in the body.
inline constexpr kinetra::Color floor{0, 0, 0};
/// Every state's color, in the order of the states: wander, pursue, attack, recover, kamikaze.
inline constexpr std::array all{wander, pursue, attack, recover, kamikaze};
} // namespace state_color

/// The glyph an enemy shows inside its body in each AI state, the second cue beside its color
/// (SMB-M87/Kinetra-Lab#501, the user's pick of 2026-12-11): it tells the states apart at any
/// color vision.
enum class StateGlyph {
    /// WANDER: a wave.
    wave,
    /// PURSUE: a chevron pointing ahead.
    chevron,
    /// ATTACK: a cross.
    cross,
    /// RECOVER: a plus.
    plus,
    /// KAMIKAZE: an exclamation mark.
    exclamation,
};

/// What the debug views and the movement read per state: its label, its color, its glyph and
/// the force of EnemyTuning it moves with. Every state type names its own as `traits`.
struct EnemyStateTraits {
    /// Upper case, as the AI labels and the inspector show it.
    const char *label;
    kinetra::Color color;
    StateGlyph glyph;
    float EnemyTuning::*force;
};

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

// The AI states of an enemy, one type each. A state has a movement, execute(), run every
// update, which accelerates the enemy, and a decision, decide(), run at every decision tick,
// which fires, plans routes and may enter the next state (Enemy::enter). An object of a state
// type holds the data of one visit to the state, so entering a state starts that data afresh;
// what a state keeps beyond a visit it declares as its `Memory` (kinetra::StateWithMemory).
// The enemy passed to execute() and decide() must be the one in that state.

/// Roams until the player comes into sight, then attacks. EnemyTuning::wander chooses how:
/// by steering along Enemy::wander_heading (wander.h), or along a route (plan_route) to a
/// random free cell at most five cells away.
struct Wander {
    static constexpr EnemyStateTraits traits{"WANDER", state_color::wander, StateGlyph::wave,
                                             &EnemyTuning::wander_force};
    void execute(Enemy &enemy, float delta) const;
    void decide(Enemy &enemy);
};

/// Holds a fear-dependent distance from a visible player and shoots ahead of it. Loses sight:
/// pursue; out of ammunition: recover; close, warrior fear and midway ammunition at one hit
/// left (fuzzy rule): kamikaze.
struct Attack {
    static constexpr EnemyStateTraits traits{"ATTACK", state_color::attack, StateGlyph::cross,
                                             &EnemyTuning::attack_force};
    void execute(Enemy &enemy, float delta) const;
    void decide(Enemy &enemy);
};

/// Follows a route to the player after losing sight of it, replanned when the player leaves
/// the route's last cell; in the pursuit group (#248), through its Enemy::pursuit_goal. Sight:
/// attack; DifficultySettings::pursuit_cycles cooldowns without sight: wander. Recovers
/// ammunition above six.
struct Pursue {
    static constexpr EnemyStateTraits traits{"PURSUE", state_color::pursue, StateGlyph::chevron,
                                             &EnemyTuning::pursue_force};
    /// Cooldowns spent in this pursuit without sight; a new pursuit starts at zero.
    int cycles_used{};
    /// Whether this pursuit has used all the cycles of `settings`.
    bool exhausted(const DifficultySettings &settings) const {
        return cycles_used >= settings.pursuit_cycles;
    }
    void execute(Enemy &enemy, float delta) const;
    void decide(Enemy &enemy);
};

/// Out of ammunition, runs to a shelter out of the player's sight (plan_shelter) and reloads
/// two arrows per cooldown while unseen. Reloaded: pursue with a new, lower fear. No shelter
/// at one hit left: kamikaze.
struct Recover {
    static constexpr EnemyStateTraits traits{"RECOVER", state_color::recover, StateGlyph::plus,
                                             &EnemyTuning::recover_force};
    /// What outlives a visit: the last shelter search that found nothing, if any. A search
    /// with the same inputs is not repeated (ShelterSearch), also not by a later visit.
    struct Memory {
        std::optional<ShelterSearch> failed_shelter;
    };
    Memory memory;
    void execute(Enemy &enemy, float delta) const;
    void decide(Enemy &enemy);
};

/// Runs straight at a visible player, or along a route to a hidden one (through its
/// Enemy::pursuit_goal in the pursuit group, #248), shoots what it has left, and explodes on
/// contact. Has no way out.
struct Kamikaze {
    static constexpr EnemyStateTraits traits{"KAMIKAZE", state_color::kamikaze, StateGlyph::exclamation,
                                             &EnemyTuning::kamikaze_force};
    void execute(Enemy &enemy, float delta) const;
    void decide(Enemy &enemy);
};

/// The current AI state of an enemy, out of the five, with Recover's memory kept between its
/// visits. A new machine is in Wander.
using EnemyStates = kinetra::StateMachine<Wander, Attack, Pursue, Recover, Kamikaze>;
} // namespace dotio
