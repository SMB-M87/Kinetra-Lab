#pragma once

#include "dotio/record.h"

#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>

namespace dotio {

enum class AfterDeath {
    restart,
    wait,
};

enum class DeathCause {
    arrow,
    kamikaze,
    hunter,
};

struct RoundEnd {
    static constexpr std::size_t trace_samples = 50;

    RoundNumbers numbers;
    DeathCause cause{DeathCause::arrow};
    kinetra::Vec2 from{};
    std::array<float, trace_samples> health_trace{};
    bool invulnerable_used{};
    bool balance_changed{};

    [[nodiscard]] bool counts() const { return !invulnerable_used && !balance_changed; }
};

}
