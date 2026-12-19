#include "evo/snapshot.h"
#include "evo/world.h"

#include <doctest/doctest.h>
#include <kinetra/control/record.h>

#include <cstdint>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::vector<evo::Founder> founders(std::uint32_t seed) {
    std::mt19937 random(seed);
    return {{evo::Brain::random(random, 0.6f), 0},
            {evo::Brain::random(random, 0.6f), 1},
            {evo::Brain::random(random, 0.6f), 2, evo::Role::hunter}};
}

evo::WorldSettings settings(const kinetra::RunRecord &record) {
    evo::WorldSettings rules;
    rules.hunters = std::stoi(record.setting("hunters").value_or("0"));
    return rules;
}

kinetra::ReplayTarget target(evo::World &world) {
    return {.frame = [&world](std::uint64_t) { world.tick(); },
            .tick = [&world] { return world.ticks(); },
            .fingerprint = [&world] { return world.fingerprint(); }};
}

std::string recorded(std::uint32_t seed, int ticks) {
    kinetra::RunRecord header{.kind = std::string(evo::snapshot_kind),
                              .version = evo::snapshot_version,
                              .seed = seed,
                              .config = {{"hunters", "2"}}};
    evo::World world(settings(header), seed, founders(seed));
    header.start = {world.ticks(), world.fingerprint()};
    std::ostringstream file;
    kinetra::RunRecorder recorder(file, header);
    for (int tick = 0; tick < ticks; ++tick) {
        world.tick();
        recorder.frame(world.ticks(), world.fingerprint());
    }
    recorder.end();
    return file.str();
}

kinetra::RunRecord read(const std::string &text) {
    std::istringstream in(text);
    return kinetra::read_run_record(in, evo::snapshot_kind);
}

}

TEST_CASE("an Evo run recorded from its seed replays to a tick with the recorded fingerprints") {
    const auto record = read(recorded(13, 300));
    REQUIRE(record.frames.size() == 300);
    CHECK(record.commands.empty());
    const auto seed = static_cast<std::uint32_t>(record.seed);
    evo::World world(settings(record), seed, founders(seed));
    const auto result = kinetra::replay(record, target(world), {.to_tick = 240});
    CHECK(result.passed());
    CHECK(world.ticks() == 240);
    CHECK(result.reached == record.frames[239].state);
}

TEST_CASE("an Evo replay that runs one tick too many at tick 50 names that tick") {
    const auto record = read(recorded(13, 120));
    evo::World world(settings(record), 13, founders(13));
    const kinetra::ReplayTarget hurried{.frame =
                                            [&world](std::uint64_t) {
                                                world.tick();
                                                if (world.ticks() == 50)
                                                    world.tick();
                                            },
                                        .tick = [&world] { return world.ticks(); },
                                        .fingerprint = [&world] { return world.fingerprint(); }};
    const auto result = kinetra::replay(record, hurried);
    REQUIRE(result.divergence);
    CHECK(result.divergence->frame == 49);
    CHECK(result.divergence->reason == "tick");
    CHECK(result.divergence->expected == record.frames[49].state);
    CHECK(result.divergence->actual.tick == 51);
    CHECK(result.frames == 50);
    CHECK_FALSE(result.passed());
}
