#include "evo/graduates.h"
#include "evo/open_world.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <sstream>
#include <string>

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
