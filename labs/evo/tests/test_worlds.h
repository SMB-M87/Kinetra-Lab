#pragma once

#include "evo/world.h"

#include "kinetra_lab/testing/test_support.h"

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

namespace evo::testing {

inline Brain chaser() {
    Genome genome{};
    constexpr std::size_t inputs = senses::count + 1, outputs = inputs * hidden_count;
    genome[0 * inputs + senses::attractor_forward] = 4;
    genome[1 * inputs + senses::attractor_left] = 4;
    genome[outputs + 0] = 4;
    genome[outputs + (hidden_count + 1) + 1] = 4;
    return Brain(genome);
}

inline Brain steady(float forward, float left) {
    constexpr float huge = 1e9f;
    Genome genome{};
    constexpr std::size_t outputs = (senses::count + 1) * hidden_count;
    const auto bias = [&](float share) {
        return share == 1 ? huge : share == -1 ? -huge : share / (1 - std::abs(share));
    };
    genome[outputs + hidden_count] = bias(forward);
    genome[outputs + (hidden_count + 1) + hidden_count] = bias(left);
    return Brain(genome);
}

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

inline World craftsmen() {
    auto settings = bare(3, 0);
    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.population_limit = 3;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    settings.fire_wood_seconds = 1e6f;
    std::uint8_t all = 0;
    for (const auto craft : ladder)
        all |= static_cast<std::uint8_t>(craft);
    return {settings, 5, std::vector<Founder>{{chaser(), 2, Role::grazer, Handicap::none, all}}};
}

inline World industry() {
    auto world = craftsmen();
    const auto complete = [&] {
        if (world.camps().empty())
            return false;
        const auto &camp = world.camps()[0];
        return camp.fire && camp.hut_count > 0 && camp.field && camp.carts > 0 && camp.kiln &&
               camp.kiln->working && camp.engine && camp.metal > 0 && camp.mine;
    };
    for (int tick = 0; tick < 60 * 600 && !complete(); ++tick)
        world.tick();
    return world;
}

inline std::string stored(const World &world) {
    std::ostringstream out;
    world.store(out);
    return out.str();
}

inline std::uint64_t pulse(const World &world) {
    kinetra::Fingerprint hash;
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

}
