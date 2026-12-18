#pragma once

#include "dotio/record.h"

#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>

/// The end of a Dotio round: what killed the player, the round's numbers and whether it counts
/// for the record. Headless; Simulation::end_round() fills it at the player's death.
namespace dotio {

/// What a Simulation does when the player's health reaches zero.
enum class AfterDeath {
    /// Starts the next round at once, at the point of the tick where the player died: what
    /// every run without a person uses (the bench, Evo's teacher, the captures, the tour).
    restart,
    /// Ends the round and waits for Simulation::continue_round(): the player is inert while the
    /// world runs on (the dying ticks). Dotio's interactive session.
    wait,
};

/// What took the player's last health.
enum class DeathCause {
    arrow,
    kamikaze,
};

/// The end of one round, recorded at the player's death.
struct RoundEnd {
    /// How many samples health_trace holds: 5 simulated seconds at 10 a second.
    static constexpr std::size_t trace_samples = 50;

    /// Difficulty, simulated seconds survived, kills (enemies the player's bolts killed in the
    /// round, without the cap of Player::kills) and the speed of the fastest bolt shot in the
    /// round, in legacy pixels per update.
    RoundNumbers numbers;
    DeathCause cause{DeathCause::arrow};
    /// Unit direction from the player toward where the hit came from, in legacy coordinates (+Y
    /// down): against the arrow's velocity, or toward the kamikaze's center. Zero when the two
    /// stood on the same point.
    kinetra::Vec2 from{};
    /// The player's health as a share of its maximum over the round's last 5 simulated seconds,
    /// oldest first, every tenth of a second; the last sample is the death, at 0. A round
    /// shorter than that is padded at the front with 1, the full health it started with.
    std::array<float, trace_samples> health_trace{};
    /// INVULNERABLE was on in at least one tick of the round.
    bool invulnerable_used{};
    /// The balance (Simulation::settings() or enemy_tuning()) differed from its difficulty's
    /// preset in at least one tick of the round: debug tuning or an edited balance.
    bool balance_changed{};

    /// Whether the logic lets the round count for the record: no INVULNERABLE and the preset
    /// balance throughout. The session adds its own conditions (the run's speed).
    [[nodiscard]] bool counts() const { return !invulnerable_used && !balance_changed; }
};

} // namespace dotio
