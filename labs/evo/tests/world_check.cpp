#include "evo/open_world.h"
#include "evo/world.h"
#include "random_state.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
struct Recorded {
    std::uint64_t ticks{}, fingerprint{};
};

constexpr std::array<Recorded, 2> native_open_world{
    {{36060, 13966168700396375879U}, {36600, 14056167553921737635U}}};

constexpr std::uint64_t native_layered_world = 18098372406199639121U,
                        native_turning_world = 4292678029309211415U, native_large_world = 491955238074850076U,
                        native_mortal_world = 15252995289405984486U, native_road_world = 4640413177354175190U,
                        native_stored_goods_world = 18391552614044522294U;

std::string stored(const evo::World &world) {
    std::ostringstream out;
    world.store(out);
    return out.str();
}

evo::World restored(const std::string &text, const evo::WorldSettings &rules) {
    std::istringstream in(text);
    return evo::World::restored(in, rules);
}

void run(evo::World &world, int ticks) {
    for (int tick = 0; tick < ticks; ++tick)
        world.tick();
}

bool passed(bool holds, std::string_view what) {
    std::cout << (holds ? "ok      " : "FAILED  ") << what << '\n';
    return holds;
}

bool open_world_goes_on_as_native() {
    auto world = evo::stored_open_world();
    bool holds = passed(stored(world) == evo::stored_open_world_text(),
                        "the stored open world is written back byte for byte");
    for (const auto &[ticks, fingerprint] : native_open_world) {
        while (world.ticks() < ticks)
            world.tick();
        const auto played = world.fingerprint();
        const bool same = passed(played == fingerprint, "the loaded open world at tick " +
                                                            std::to_string(ticks) + " is the native build's");
        if (!same)
            std::cout << "        recorded " << fingerprint << ", played " << played << '\n';
        holds = same && holds;
    }
    return holds;
}

bool layered_world_goes_on_as_native(evo::World world, std::uint64_t native, const std::string &name,
                                     const evo::WorldSettings &rules = {}) {
    run(world, 600);
    auto again = restored(stored(world), rules);
    run(world, 600);
    run(again, 600);
    const bool holds = passed(stored(again) == stored(world), "a stored " + name + " goes on");
    const auto played = world.fingerprint();
    const bool same = passed(played == native, "the " + name + " at tick " + std::to_string(world.ticks()) +
                                                   " is the native build's");
    if (!same)
        std::cout << "        recorded " << native << ", played " << played << '\n';
    return same && holds;
}

evo::WorldSettings with_layers(evo::WorldSettings settings, bool seasons) {
    settings.ground.mode = evo::GroundMode::on;
    settings.climate.seasons = seasons;
    return settings;
}

evo::WorldSettings with_births_and_deaths(evo::WorldSettings settings) {
    settings.carcasses.on = settings.growth.on = true;
    return settings;
}

evo::Brain homing() {
    evo::Genome genome{};
    constexpr std::size_t inputs = evo::senses::count + 1, outputs = inputs * evo::hidden_count;
    genome[0 * inputs + evo::senses::attractor_forward] = 4;
    genome[1 * inputs + evo::senses::attractor_left] = 4;
    genome[outputs + 0] = 4;
    genome[outputs + (evo::hidden_count + 1) + 1] = 4;
    return evo::Brain(genome);
}

evo::WorldSettings with_early_roads(evo::WorldSettings settings) {
    settings.roads.mode = evo::RoadMode::on;
    settings.roads.half_life_seconds = 60;
    settings.roads.road_from = 0.5f;
    settings.roads.most_counted = 1;
    return settings;
}

evo::WorldSettings village_rules() {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::rift;
    settings.settling = true;
    settings.founders = settings.rescue_below = 24;
    settings.sense.radii = 32;
    settings.material_per_second = 6;
    settings.material_limit = 60;
    settings.movement = evo::Movement::body;
    settings.stores.on = true;
    return with_early_roads(settings);
}

evo::World village_with_roads_and_stores() {
    std::uint8_t every_craft = 0;
    for (const auto craft : evo::ladder)
        every_craft |= static_cast<std::uint8_t>(craft);
    auto world = evo::World(
        village_rules(), 3,
        std::vector<evo::Founder>{{homing(), 0, evo::Role::grazer, evo::Handicap::none, every_craft}});
    constexpr std::uint64_t five_minutes = 18000;
    while (world.tally().hauls == 0 && world.ticks() < five_minutes)
        world.tick();
    return world;
}

std::vector<evo::Founder> founders_of(std::uint32_t seed) {
    std::mt19937 random(seed);
    std::vector<evo::Founder> founders;
    founders.push_back({evo::Brain::random(random, 0.6f), 0});
    founders.push_back({evo::Brain::random(random, 0.6f), 1});
    founders.push_back({evo::Brain::random(random, 0.6f), 2, evo::Role::hunter});
    return founders;
}

evo::World large_world_with_layers() {
    constexpr std::uint32_t seed = 3;
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::regions;
    settings.start = evo::Region::maze;
    settings.settling = true;
    return {with_layers(settings, true), seed, founders_of(seed)};
}

bool meadow_goes_on(int before) {
    constexpr std::uint32_t seed = 3;
    constexpr int after = 600;
    evo::WorldSettings settings;
    settings.hunters = 6;
    evo::World world(settings, seed, founders_of(seed));
    run(world, before);
    auto again = restored(stored(world), settings);
    run(world, after);
    run(again, after);
    return passed(stored(again) == stored(world),
                  "a meadow stored at tick " + std::to_string(before) + " goes on as the one that ran on");
}

bool stream_goes_on(unsigned drawn) {
    constexpr int draws = 2000;
    std::mt19937 stream(4);
    stream.discard(drawn);
    auto again = evo::random_state::engine_of(evo::random_state::text_of(stream));
    bool same = again.has_value();
    for (int draw = 0; same && draw < draws; ++draw)
        same = stream() == (*again)();
    return passed(same, "a stream stored after " + std::to_string(drawn) + " draws draws on as the original");
}

std::vector<std::uint32_t> standard_words(std::uint32_t seed, std::size_t count) {
    std::vector<std::uint32_t> words{seed};
    while (words.size() < count) {
        const auto at = words.size();
        if (at < 624) {
            words.push_back(1812433253U * (words[at - 1] ^ (words[at - 1] >> 30U)) +
                            static_cast<std::uint32_t>(at));
            continue;
        }
        const auto joined = (words[at - 624] & 0x80000000U) | (words[at - 623] & 0x7fffffffU);
        words.push_back(words[at - 227] ^ (joined >> 1U) ^ ((joined & 1U) != 0 ? 0x9908b0dfU : 0U));
    }
    return words;
}

std::string standard_text(std::uint32_t seed, std::size_t drawn) {
    const auto words = standard_words(seed, drawn + 624);
    std::string text = std::to_string(words[drawn]);
    for (std::size_t at = drawn + 1; at < words.size(); ++at)
        text += ' ' + std::to_string(words[at]);
    return text;
}

bool stream_is_written_as_the_standard_says(std::size_t drawn) {
    std::mt19937 stream(4);
    stream.discard(drawn);
    return passed(evo::random_state::text_of(stream) == standard_text(4, drawn),
                  "a stream stored after " + std::to_string(drawn) +
                      " draws is the standard's last 624 words");
}

bool standard_text_draws_the_standard_number() {
    constexpr std::uint32_t ten_thousandth = 4123659995U;
    auto stream = evo::random_state::engine_of(standard_text(std::mt19937::default_seed, 9999));
    return passed(stream && (*stream)() == ten_thousandth,
                  "a default stream read after 9999 draws draws the number the standard names");
}

bool meadow_stored_again_and_again_goes_on() {
    constexpr std::uint32_t seed = 5;
    constexpr int legs = 12, leg = 37;
    evo::WorldSettings settings;
    settings.hunters = 6;
    evo::World world(settings, seed, founders_of(seed));
    auto again = restored(stored(world), settings);
    bool same = true;
    for (int at = 0; at < legs; ++at) {
        run(world, leg);
        run(again, leg);
        again = restored(stored(again), settings);
        same = stored(again) == stored(world) && same;
    }
    return passed(same, "a meadow stored and loaded every 37 ticks goes on as the one that ran on");
}
}

int main() {
    try {
        bool holds = open_world_goes_on_as_native();
        holds = layered_world_goes_on_as_native(evo::stored_open_world(with_layers({}, false)),
                                                native_layered_world, "open world with a ground") &&
                holds;
        holds =
            layered_world_goes_on_as_native(evo::stored_open_world(with_layers({}, true)),
                                            native_turning_world, "open world with a ground and seasons") &&
            holds;
        holds = layered_world_goes_on_as_native(large_world_with_layers(), native_large_world,
                                                "large world with a ground and seasons") &&
                holds;
        holds = layered_world_goes_on_as_native(
                    evo::stored_open_world(with_births_and_deaths(with_layers({}, true))),
                    native_mortal_world, "open world with carcasses and growth") &&
                holds;
        const auto on_roads = evo::stored_open_world(with_early_roads({}));
        holds =
            layered_world_goes_on_as_native(on_roads, native_road_world, "open world with roads") && holds;
        const auto village = village_with_roads_and_stores();
        holds = passed(village.tally().hauls > 0, "the village hauls between its camps") && holds;
        holds = layered_world_goes_on_as_native(village, native_stored_goods_world,
                                                "village with roads and stores", village_rules()) &&
                holds;
        for (const int before : {0, 50, 900})
            holds = meadow_goes_on(before) && holds;
        for (const unsigned drawn : {0U, 1U, 624U, 1000U})
            holds = stream_goes_on(drawn) && holds;
        for (const std::size_t drawn : {0U, 1U, 227U, 623U, 624U, 625U, 1000U})
            holds = stream_is_written_as_the_standard_says(drawn) && holds;
        holds = standard_text_draws_the_standard_number() && holds;
        holds = meadow_stored_again_and_again_goes_on() && holds;
        std::cout << (holds ? "Every stored world goes on as the original\n"
                            : "A stored world does not go on as the original\n");
        return holds ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
