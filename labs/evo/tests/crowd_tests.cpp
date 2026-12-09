#include "evo/crowd.h"
#include "evo/graduates.h"

#include "kinetra_lab/testing/test_support.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

TEST_CASE("a crowd's world grows with its population at the density of the lab's game") {
    const evo::WorldSettings base;
    const auto same = evo::crowd_settings(base, evo::crowd_reference_population);
    CHECK(same.half_extents.x == doctest::Approx(base.half_extents.x));
    CHECK(same.food_limit == base.food_limit);
    CHECK(same.founders == evo::crowd_reference_population);
    CHECK(same.population_limit == evo::crowd_reference_population);

    const auto large = evo::crowd_settings(base, 4 * evo::crowd_reference_population);
    // Four times the creatures: twice the width and height, four times the food and rocks.
    CHECK(large.half_extents.x == doctest::Approx(2 * base.half_extents.x));
    CHECK(large.half_extents.y == doctest::Approx(2 * base.half_extents.y));
    CHECK(large.rocks == 4 * base.rocks);
    CHECK(large.food_per_second == doctest::Approx(4 * base.food_per_second));
    CHECK(large.food_limit == 4 * base.food_limit);
    CHECK(large.food_at_start == 4 * base.food_at_start);
    // A meadow that does not settle keeps its material untouched.
    CHECK(large.material_limit == base.material_limit);
    // Every rule other than the size stays the lab's.
    CHECK(large.lifespan == base.lifespan);
    CHECK(large.sense.radii == base.sense.radii);
}

TEST_CASE("a settling crowd's material grows with it too") {
    evo::WorldSettings base;
    base.habitat = evo::Habitat::open;
    base.settling = true;
    const auto large = evo::crowd_settings(base, 3 * evo::crowd_reference_population);
    CHECK(large.material_per_second == doctest::Approx(3 * base.material_per_second));
    CHECK(large.material_limit == 3 * base.material_limit);
    CHECK(large.habitat == evo::Habitat::open);
}

TEST_CASE("a crowd needs a creature and settings a world accepts") {
    CHECK_THROWS_AS(evo::crowd_settings({}, 0), std::invalid_argument);
    evo::WorldSettings broken;
    broken.lifespan = -1;
    CHECK_THROWS_AS(evo::crowd_settings(broken, 10), std::invalid_argument);
}

namespace {

/// Founders of a crowd: the graduates of the stored schools, and a hunter that chases.
std::vector<evo::Founder> crowd_founders() {
    auto founders = evo::graduate_founders(evo::stored_schools());
    founders.push_back({evo::testing::chaser(), 7, evo::Role::hunter});
    return founders;
}

/// A meadow of `population` at the lab's density, with hunters and imitation.
evo::WorldSettings hunted_crowd(int population) {
    auto settings = evo::crowd_settings({}, population);
    settings.hunters = population / 10;
    settings.imitation_rate = 0.02f;
    return settings;
}

/// An open, settling world of `population` at the lab's density.
evo::WorldSettings settling_crowd(int population) {
    evo::WorldSettings base;
    base.habitat = evo::Habitat::open;
    base.settling = true;
    return evo::crowd_settings(base, population);
}

/// Everything a tick of a crowd changes: the creatures with what they sensed, heard,
/// learned and carry, the food in its order, and the tally.
std::uint64_t crowd_fingerprint(const evo::World &world) {
    kinetra_lab::testing::Fingerprint hash;
    for (const auto &creature : world.creatures()) {
        hash.add(creature.position);
        hash.add(creature.velocity);
        hash.add(creature.energy);
        hash.add(std::uint64_t{creature.id});
        hash.add(std::uint64_t{creature.heard_from.value_or(0xffffffffu)});
        for (const float sensed : creature.felt)
            hash.add(sensed);
        for (const float gene : creature.learned.genome())
            hash.add(gene);
        for (const auto carried : creature.carried)
            hash.add(std::uint64_t{carried});
    }
    for (const auto piece : world.food())
        hash.add(piece);
    hash.add(world.tally().births);
    hash.add(world.tally().eaten);
    hash.add(world.tally().caught);
    hash.add(world.tally().gathered);
    return hash.value();
}

} // namespace

TEST_CASE("a crowd senses through the index of places what it senses among every creature") {
    // A decision looks its neighbors, food and rocks up by place (#649); senses_of() passes
    // over all of them. Taken just before a tick that decides, the two must agree bit for bit.
    // A decision hears the calls of this decision from the creatures before it and of the last
    // from those after it, so the crowd is mute here; the fingerprints below cover the calls.
    auto founders = crowd_founders();
    for (auto &founder : founders)
        founder.handicap = evo::Handicap::mute;
    evo::World world(hunted_crowd(400), 5, founders);
    std::size_t compared = 0, smelling = 0, crowded = 0, near_rock = 0;
    for (int decision = 0; decision < 12; ++decision) {
        // What each creature senses now, by its ID: the tick's births and deaths reorder them.
        std::map<std::uint32_t, evo::Senses> expected;
        for (const auto &creature : world.creatures())
            expected[creature.id] = world.senses_of(creature);
        world.tick();
        for (const auto &creature : world.creatures()) {
            const auto found = expected.find(creature.id);
            if (found == expected.end())
                continue;
            const auto &felt = found->second;
            CHECK(creature.felt == felt);
            ++compared;
            if (felt[evo::senses::attractor_near] > 0)
                ++smelling;
            const auto sensed = [&](std::size_t first) {
                return std::ranges::any_of(std::span(felt).subspan(first, evo::senses::sectors),
                                           [](float near) { return near > 0; });
            };
            if (sensed(evo::senses::neighbors))
                ++crowded;
            if (sensed(evo::senses::obstacles))
                ++near_rock;
        }
        for (int tick = 1; tick < world.settings().decision_ticks; ++tick)
            world.tick();
    }
    // The comparison saw creatures that smelled their attractor, saw a neighbor or a rock.
    CHECK(compared > 4000);
    CHECK(smelling > 1000);
    CHECK(crowded > 1000);
    CHECK(near_rock > 100);
}

TEST_CASE("crowds keep the fingerprints they had before the index of places") {
    // Recorded with the passes over every creature and piece of food that the index replaced
    // (#649): looking things up by place changes no result. Recorded before creatures had
    // bodies (#626), so without them. Recorded again with the schools #713 held, whose
    // graduates found these crowds.
    const auto founders = crowd_founders();
    auto hunted_settings = hunted_crowd(300), settling_settings = settling_crowd(300);
    hunted_settings.bodies = settling_settings.bodies = false;
    evo::World hunted(hunted_settings, 3, founders);
    evo::testing::run(hunted, 1200);
    CHECK(crowd_fingerprint(hunted) == 16094800353887133752u);
    evo::World settling(settling_settings, 4, founders);
    evo::testing::run(settling, 1200);
    CHECK(crowd_fingerprint(settling) == 10239994818489273110u);
}
