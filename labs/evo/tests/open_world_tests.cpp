#include "evo/graduates.h"
#include "evo/open_world.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
std::string stored(const evo::World &world) {
    std::ostringstream text;
    world.store(text);
    return text.str();
}
} // namespace

TEST_CASE("the stored open world is the settling world of the graduates, where each school's tribe lives") {
    // Read under today's rules: a change that cannot read the release's world fails here.
    const auto world = evo::stored_open_world();
    CHECK(world.settings().habitat == evo::Habitat::open);
    CHECK(world.settings().settling);
    CHECK_FALSE(world.settings().tools);
    CHECK(world.seed() == evo::open_world_seed);
    CHECK(world.ticks() > 0);
    CHECK(std::ranges::equal(world.founders(), evo::graduate_founders(evo::stored_schools()),
                             [](const evo::Founder &one, const evo::Founder &other) {
                                 return one.tribe == other.tribe && one.role == other.role &&
                                        one.brain.genome() == other.brain.genome();
                             }));
    const auto count = evo::census(world);
    REQUIRE(count.tribes.size() == evo::habitats.size());
    for (const auto living : count.tribes)
        CHECK(living > 0);
    CHECK(count.hunters == 0);
    CHECK_FALSE(world.camps().empty());

    // The file is what a world writes: nothing in it was changed by hand.
    std::ostringstream again;
    world.store(again);
    CHECK(again.str() == std::string(evo::stored_open_world_text()));
}

TEST_CASE("the stored open world lives on, and takes the rules it is given") {
    evo::WorldSettings rules;
    rules.habitat = evo::Habitat::maze;
    rules.settling = false;
    rules.imitation_rate = 0.25f;
    auto world = evo::stored_open_world(rules);
    CHECK(world.settings().habitat == evo::Habitat::open);
    CHECK(world.settings().settling);
    CHECK(world.settings().imitation_rate == 0.25f);
    const auto stood = world.ticks();
    for (int tick = 0; tick < 120; ++tick)
        world.tick();
    CHECK(world.ticks() == stood + 120);
    CHECK_FALSE(world.creatures().empty());
}

TEST_CASE("a release admits graduates of depleted schools and keeps the world's living creatures") {
    auto rules = evo::testing::bare(11, 1);
    rules.habitat = evo::Habitat::open;
    const auto brain = evo::testing::chaser();
    std::vector<evo::Founder> founders(9, {brain, 0});
    founders.insert(founders.end(), {{brain, 1}, {brain, 1}, {brain, 2, evo::Role::hunter}});
    evo::World world(rules, evo::open_world_seed, founders);
    world.tick();
    auto same = world;
    const auto previous = same.creatures();

    REQUIRE(evo::admit_release_graduates(world) == 22);
    CHECK(evo::census(world).tribes == std::vector<std::size_t>{9, 8, 8, 8});
    CHECK(evo::census(world).hunters == 1);
    CHECK(world.ticks() == 1);
    CHECK(world.tally().rescued == 22);
    CHECK(world.tally().births == 0);
    CHECK(world.founders().size() == founders.size());
    for (std::size_t index = 0; index < previous.size(); ++index) {
        const auto &kept = world.creatures()[index];
        CHECK(kept.id == previous[index].id);
        CHECK(kept.position == previous[index].position);
        CHECK(kept.age == previous[index].age);
        CHECK(kept.brain.genome() == previous[index].brain.genome());
    }

    std::array<std::size_t, evo::habitats.size()> admitted{};
    const auto &schools = evo::stored_schools();
    auto next_id = previous.back().id + 1;
    for (const auto &creature : world.creatures().subspan(previous.size())) {
        REQUIRE(creature.tribe < schools.size());
        const auto graduate = admitted[creature.tribe]++;
        CHECK(creature.id == next_id);
        ++next_id;
        CHECK(creature.parent == creature.id);
        CHECK(creature.generation == 0);
        REQUIRE(graduate < schools[creature.tribe].graduates.size());
        CHECK(creature.brain.genome() == schools[creature.tribe].graduates[graduate].brain.genome());
    }

    const auto text = stored(world);
    CHECK(evo::admit_release_graduates(world) == 0);
    CHECK(stored(world) == text);
    CHECK(evo::admit_release_graduates(same) == 22);
    CHECK(stored(same) == text);

    std::istringstream input(text);
    auto reopened = evo::World::restored(input, rules);
    world.tick();
    reopened.tick();
    CHECK(stored(reopened) == stored(world));
}

TEST_CASE("a release without room for all its graduates keeps the world as it was") {
    auto rules = evo::testing::bare(8, 0);
    rules.habitat = evo::Habitat::open;
    rules.population_limit = 16;
    const std::array founders{evo::Founder{evo::testing::chaser(), 0}};
    evo::World world(rules, evo::open_world_seed, founders);
    const auto before = stored(world);
    CHECK_THROWS_WITH_AS(evo::admit_release_graduates(world),
                         "The release world has no room for all its school graduates", std::runtime_error);
    CHECK(stored(world) == before);
}
