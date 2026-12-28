#pragma once

#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/world.h"

#include "kinetra_lab/testing/test_support.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <stdexcept>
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

inline Founder calling(float bias) {
    Genome genome{};
    genome[(senses::count + 1) * hidden_count + 2 * (hidden_count + 1) + hidden_count] = bias;
    return {Brain(genome), 0};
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

inline World one_line() {
    return {regions_settings(Region::meadow), 3, graduate_founders(stored_schools())};
}

inline World craftsmen(bool stores = false) {
    auto settings = bare(3, 0);
    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.population_limit = 3;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    settings.fire_wood_seconds = 1e6f;
    settings.stores.on = stores;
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

namespace stores {
inline World restored(const std::string &text, const WorldSettings &rules) {
    std::istringstream in(text);
    return World::restored(in, rules);
}

inline std::string changed(std::string text, const std::string &from, const std::string &to) {
    const auto at = text.find(from);
    if (at == std::string::npos)
        throw std::logic_error("The stored world has no: " + from);
    return text.replace(at, from.size(), to);
}

inline std::string hex(float value) {
    std::ostringstream out;
    out << std::hex << std::setw(8) << std::setfill('0') << std::bit_cast<std::uint32_t>(value);
    return out.str();
}

inline std::string with_cells(const std::string &text, const std::vector<std::array<int, 2>> &cells,
                              float richness) {
    std::string lines = "\nground " + std::to_string(cells.size()) + "\n";
    for (const auto &[column, row] : cells)
        lines += "g " + std::to_string(column) + ' ' + std::to_string(row) + ' ' + hex(richness) + '\n';
    return changed(text, "\nground 0\n", lines);
}
}

inline World with_richness(const World &world, const std::vector<std::array<int, 2>> &cells, float richness,
                           GroundMode mode = GroundMode::on) {
    auto settings = world.settings();
    settings.ground.mode = mode;
    const auto fresh = stored(stores::restored(stored(world), settings));
    return stores::restored(cells.empty() ? fresh : stores::with_cells(fresh, cells, richness), settings);
}

inline World with_wear(const World &world, const std::vector<RoadSquare> &squares,
                       RoadMode mode = RoadMode::on) {
    auto settings = world.settings();
    settings.roads.mode = mode;
    std::string lines = "\nroads " + std::to_string(squares.size()) + "\n";
    for (const auto &[column, row, wear] : squares)
        lines += "o " + std::to_string(column) + ' ' + std::to_string(row) + ' ' + stores::hex(wear) + '\n';
    const auto fresh = stored(stores::restored(stored(world), settings));
    return stores::restored(stores::changed(fresh, "\nroads 0\n", lines), settings);
}

inline World storehouse() {
    auto world = craftsmen(true);
    for (int tick = 0; tick < 60 * 600 && (world.camps().empty() || !world.camps()[0].store); ++tick)
        world.tick();
    return world;
}

inline World with_stock(const World &world, int wood, int stone) {
    std::istringstream in(stored(world));
    std::string text;
    for (std::string line; std::getline(in, line);) {
        if (line.starts_with("k ")) {
            std::istringstream split(line);
            std::vector<std::string> words;
            for (std::string word; split >> word;)
                words.push_back(word);
            words.at(4) = std::to_string(wood);
            words.at(5) = std::to_string(stone);
            line.clear();
            for (const auto &word : words)
                line += (line.empty() ? "" : " ") + word;
        }
        text += line + '\n';
    }
    return stores::restored(text, world.settings());
}

template <class Change> World with_creature_words(const World &world, Change change) {
    std::istringstream in(stored(world));
    std::ostringstream out;
    std::size_t creature = 0;
    for (std::string line; std::getline(in, line);) {
        if (line.starts_with("c ")) {
            std::istringstream split(line);
            std::vector<std::string> words;
            for (std::string word; split >> word;)
                words.push_back(word);
            change(creature++, words);
            line.clear();
            for (const auto &word : words)
                line += (line.empty() ? "" : " ") + word;
        }
        out << line << '\n';
    }
    return stores::restored(out.str(), world.settings());
}

inline World with_creature_at(const World &world, std::size_t moved, kinetra::Vec2 place) {
    return with_creature_words(world, [&](std::size_t creature, std::vector<std::string> &words) {
        if (creature != moved)
            return;
        words[15] = stores::hex(place.x);
        words[16] = stores::hex(place.y);
    });
}

inline World with_energy(const World &world, std::size_t fed, float energy) {
    const std::size_t word = world.settings().movement == Movement::body ? 22 : 21;
    return with_creature_words(world, [&](std::size_t creature, std::vector<std::string> &words) {
        if (creature == fed)
            words[word] = stores::hex(energy);
    });
}

inline World with_age(const World &world, std::size_t aged, float age) {
    const std::size_t word = world.settings().movement == Movement::body ? 23 : 22;
    return with_creature_words(world, [&](std::size_t creature, std::vector<std::string> &words) {
        if (creature == aged)
            words[word] = stores::hex(age);
    });
}

inline WorldSettings calm(int grazers, int most) {
    auto settings = bare(grazers, 0);
    settings.rest_cost = 1e-4f;
    settings.speed_cost = settings.call_cost = 0;
    settings.population_limit = most;
    return settings;
}

inline World with_a_birth(WorldSettings settings = calm(1, 2)) {
    const World world{settings, 3, std::vector<Founder>{{steady(0, 0), 0}}};
    return with_energy(world, 0, settings.breed_energy * 1.1f);
}

inline World family_and_friends(bool bonds = true, int seconds = 12, bool open = false) {
    auto settings = calm(3, 4);
    if (open) {
        settings.habitat = Habitat::open;
        settings.half_extents = {32, 32};
    }
    settings.bodies = false;
    settings.mutation_chance = 0;
    settings.bonds.on = bonds;
    World world{settings, 1, std::vector<Founder>{{steady(0, 0), 0}, {steady(0, 0), 1}}};
    const std::array<kinetra::Vec2, 3> places{{{0, 0}, {2, 0}, {2, 2}}};
    for (std::size_t creature = 0; creature < places.size(); ++creature)
        world = with_creature_at(world, creature, places[creature]);
    world = with_energy(world, 0, settings.breed_energy * 1.01f);
    run(world, seconds * ticks_per_second(settings));
    return world;
}

struct Friends {
    std::uint32_t one{}, other{};
    float familiarity{1};
};

inline World befriended(const World &world, const std::vector<Friends> &pairs) {
    std::string rows;
    std::size_t knowing = 0;
    for (const auto &creature : world.creatures()) {
        std::string row;
        std::size_t many = 0;
        for (const auto &[one, other, familiarity] : pairs)
            if (creature.id == one || creature.id == other) {
                row +=
                    ' ' + std::to_string(creature.id == one ? other : one) + ' ' + stores::hex(familiarity);
                ++many;
            }
        if (many == 0)
            continue;
        rows += "\nknows " + std::to_string(creature.id) + " 0 " + std::to_string(many) + row;
        ++knowing;
    }
    return stores::restored(stores::changed(stored(world), "\nacquaintances 0",
                                            "\nacquaintances " + std::to_string(knowing) + rows),
                            world.settings());
}

inline WorldSettings choosing(int grazers, int most = 320) {
    auto settings = calm(grazers, most);
    settings.bodies = false;
    settings.mutation_chance = 0;
    settings.bonds.on = settings.bonds.two_parents = true;
    settings.bonds.preference_drift = 0;
    return settings;
}

inline World couple_with_a_child(bool open = false) {
    auto settings = choosing(2, 3);
    if (open) {
        settings.habitat = Habitat::open;
        settings.half_extents = {32, 32};
    }
    World world{settings, 1, std::vector<Founder>{{steady(0, 0), 0}, {steady(0, 0), 1}}};
    const std::array<kinetra::Vec2, 3> places{{{-2, 0}, {0.9f, 0}, {0, 2}}};
    for (const std::size_t creature : {0u, 1u}) {
        world = with_creature_at(world, creature, places[creature]);
        world = with_energy(world, creature, settings.breed_energy * 1.01f);
    }
    world = befriended(world, {{1, 2}});
    world.tick();
    return with_creature_at(world, 2, places[2]);
}

struct LastDay {
    std::size_t creature{};
    Cause cause{Cause::aged};
};

inline World with_last_days(const World &world, const std::vector<LastDay> &ends) {
    const std::size_t energy = world.settings().movement == Movement::body ? 22 : 21;
    return with_creature_words(world, [&](std::size_t creature, std::vector<std::string> &words) {
        for (const auto &end : ends)
            if (end.creature == creature)
                words[end.cause == Cause::starved ? energy : energy + 1] =
                    stores::hex(end.cause == Cause::starved ? 1e-6f : 1e6f);
    });
}

inline World with_every_death(bool carcasses = false) {
    auto settings = bare(12, 4);
    settings.population_limit = 16;
    settings.carcasses.on = carcasses;
    const World world{settings, 5, std::vector<Founder>{{steady(0, 0), 0}, {chaser(), 1, Role::hunter}}};
    return with_last_days(world, {{0, Cause::starved}, {1, Cause::aged}});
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
