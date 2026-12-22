#include "evo/open_world.h"
#include "evo/world.h"
#include "random_state.h"

#include <array>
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

bool meadow_goes_on(int before) {
    constexpr std::uint32_t seed = 3;
    constexpr int after = 600;
    evo::WorldSettings settings;
    settings.hunters = 6;
    std::mt19937 random(seed);
    std::vector<evo::Founder> founders;
    founders.push_back({evo::Brain::random(random, 0.6f), 0});
    founders.push_back({evo::Brain::random(random, 0.6f), 1});
    founders.push_back({evo::Brain::random(random, 0.6f), 2, evo::Role::hunter});
    evo::World world(settings, seed, founders);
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
}

int main() {
    try {
        bool holds = open_world_goes_on_as_native();
        for (const int before : {0, 50, 900})
            holds = meadow_goes_on(before) && holds;
        for (const unsigned drawn : {0U, 1U, 624U, 1000U})
            holds = stream_goes_on(drawn) && holds;
        std::cout << (holds ? "Every stored world goes on as the original\n"
                            : "A stored world does not go on as the original\n");
        return holds ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
