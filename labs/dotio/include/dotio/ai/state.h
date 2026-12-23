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

namespace state_color {
inline constexpr kinetra::Color wander{0.337f, 0.706f, 0.914f}, pursue{0.941f, 0.894f, 0.259f},
    attack{0.835f, 0.369f, 0}, recover{0, 0.620f, 0.451f}, kamikaze{0.55f, 0.2f, 0.75f},
    hunt{0.77f, 0.11f, 0.2f};
inline constexpr kinetra::Color floor{0, 0, 0};
inline constexpr std::array all{wander, pursue, attack, recover, kamikaze, hunt};
}

namespace elite_color {
inline constexpr kinetra::Color left{1, 0.78f, 0.2f}, spent{0.45f, 0.45f, 0.45f};
}

enum class StateGlyph {
    wave,
    chevron,
    cross,
    plus,
    exclamation,
    triangle,
};

struct EnemyStateTraits {
    const char *label;
    kinetra::Color color;
    StateGlyph glyph;
    float EnemyTuning::*force;
};

struct ShelterSearch {
    int enemy_cell, player_cell;
    float fear;
    std::uint64_t walls, generation;
    bool operator==(const ShelterSearch &) const = default;
};

struct Wander {
    static constexpr EnemyStateTraits traits{"WANDER", state_color::wander, StateGlyph::wave,
                                             &EnemyTuning::wander_force};
    void execute(Enemy &enemy, float delta) const;
    void decide(Enemy &enemy);
};

struct Attack {
    static constexpr EnemyStateTraits traits{"ATTACK", state_color::attack, StateGlyph::cross,
                                             &EnemyTuning::attack_force};
    void execute(Enemy &enemy, float delta) const;
    void decide(Enemy &enemy);
};

struct Pursue {
    static constexpr EnemyStateTraits traits{"PURSUE", state_color::pursue, StateGlyph::chevron,
                                             &EnemyTuning::pursue_force};
    int cycles_used{};
    bool exhausted(const DifficultySettings &settings) const {
        return cycles_used >= settings.pursuit_cycles;
    }
    void execute(Enemy &enemy, float delta) const;
    void decide(Enemy &enemy);
};

struct Recover {
    static constexpr EnemyStateTraits traits{"RECOVER", state_color::recover, StateGlyph::plus,
                                             &EnemyTuning::recover_force};
    struct Memory {
        std::optional<ShelterSearch> failed_shelter;
    };
    Memory memory;
    void execute(Enemy &enemy, float delta) const;
    void decide(Enemy &enemy);
};

struct Kamikaze {
    static constexpr EnemyStateTraits traits{"KAMIKAZE", state_color::kamikaze, StateGlyph::exclamation,
                                             &EnemyTuning::kamikaze_force};
    void execute(Enemy &enemy, float delta) const;
    void decide(Enemy &enemy);
};

struct Hunt {
    static constexpr EnemyStateTraits traits{"HUNT", state_color::hunt, StateGlyph::triangle,
                                             &EnemyTuning::pursue_force};
    int touch_wait{};
    void execute(Enemy &enemy, float delta) const;
    void decide(Enemy &enemy);
};

using EnemyStates = kinetra::StateMachine<Wander, Attack, Pursue, Recover, Kamikaze, Hunt>;
}
