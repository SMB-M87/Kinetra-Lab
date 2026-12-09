#pragma once

#include "evo/world.h"

#include <cmath>
#include <cstddef>

/// Brains and small worlds that the tests of the world and of settling share.
namespace evo::testing {

/// A brain that steers toward its attractor and stands without one: a hidden unit for each
/// direction of the attractor, passed on to the action of the same direction.
inline Brain chaser() {
    Genome genome{};
    constexpr std::size_t inputs = senses::count + 1, outputs = inputs * hidden_count;
    genome[0 * inputs + senses::attractor_forward] = 4;
    genome[1 * inputs + senses::attractor_left] = 4;
    genome[outputs + 0] = 4;
    genome[outputs + (hidden_count + 1) + 1] = 4;
    return Brain(genome);
}

/// A brain whose actions are `forward` and `left` exactly, whatever it senses: a bias so large
/// that the squash of 1 rounds to 1 in floats, times the share asked.
inline Brain steady(float forward, float left) {
    constexpr float huge = 1e9f;
    Genome genome{};
    constexpr std::size_t outputs = (senses::count + 1) * hidden_count;
    // squash(b) = b / (1 + |b|): a share s of 1 needs b = s / (1 - |s|), and 1 a huge one.
    const auto bias = [&](float share) {
        return share == 1 ? huge : share == -1 ? -huge : share / (1 - std::abs(share));
    };
    genome[outputs + hidden_count] = bias(forward);
    genome[outputs + (hidden_count + 1) + hidden_count] = bias(left);
    return Brain(genome);
}

/// A small meadow without rocks, food or rescue, with exact copies of its founders.
inline WorldSettings bare(int grazers, int hunters) {
    WorldSettings settings;
    settings.half_extents = {12, 10};
    settings.rocks = 0;
    settings.food_at_start = 0;
    settings.food_per_second = 0;
    settings.founders = grazers;
    settings.hunters = hunters;
    settings.mutate_founders = false;
    settings.rescue_below = settings.hunter_rescue_below = 0;
    return settings;
}

inline void run(World &world, int ticks) {
    for (int tick = 0; tick < ticks; ++tick)
        world.tick();
}

} // namespace evo::testing
