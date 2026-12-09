#pragma once

#include "evo/world.h"

#include "kinetra_lab/testing/test_support.h"

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>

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

/// `world` as World::store() writes it.
inline std::string stored(const World &world) {
    std::ostringstream out;
    world.store(out);
    return out.str();
}

/// A hash of what a tick changes most: the creatures' places, motion, energy, grains and
/// actions, the food, and under flow every count of the ledger; cheap enough for every tick.
inline std::uint64_t pulse(const World &world) {
    kinetra_lab::testing::Fingerprint hash;
    for (const auto &creature : world.creatures()) {
        hash.add(creature.position);
        hash.add(creature.velocity);
        hash.add(creature.energy);
        hash.add(creature.action.forward);
        hash.add(creature.action.left);
        hash.add(static_cast<std::uint64_t>(creature.grains));
    }
    for (const auto piece : world.food())
        hash.add(piece);
    if (const auto *plants = world.plants()) {
        const auto &ledger = plants->ledger();
        for (const auto value : {ledger.light, ledger.plants, ledger.fruit, ledger.litter, ledger.heat,
                                 ledger.eaten, ledger.returned, ledger.soil, ledger.plant_grains,
                                 ledger.litter_grains, ledger.lost_grains, ledger.weathered, ledger.explored})
            hash.add(static_cast<std::uint64_t>(value));
        hash.add(std::bit_cast<std::uint64_t>(plants->ledger().bodies));
        hash.add(plants->sleeps());
    }
    return hash.value();
}

/// Restores `world` from its stored text under `rules`, runs both for `seconds` and requires
/// that they stay alike: the pulse every tick, the stored text every second.
template <class Require>
void restore_and_compare(World &world, const WorldSettings &rules, int seconds, Require require) {
    const auto text = stored(world);
    std::istringstream in(text);
    auto restored = World::restored(in, rules);
    require(stored(restored) == text);
    const auto ticks = static_cast<int>(ticks_per_second(world.settings()));
    for (int second = 0; second < seconds; ++second) {
        for (int tick = 0; tick < ticks; ++tick) {
            world.tick();
            restored.tick();
            require(pulse(world) == pulse(restored));
        }
        require(stored(world) == stored(restored));
    }
}

} // namespace evo::testing
