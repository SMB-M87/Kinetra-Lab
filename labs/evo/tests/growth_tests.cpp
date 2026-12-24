#include "evo/genes.h"
#include "evo/overlays.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::run;

evo::WorldSettings growing() {
    auto settings = bare(1, 0);
    settings.growth.on = true;
    settings.rest_cost = settings.speed_cost = settings.call_cost = 0;
    settings.breed_energy = 2.5f;
    settings.birth_energy = 1;
    settings.half_extents = {24, 20};
    return settings;
}

std::vector<evo::Founder> grazer(float forward = 0) {
    return {{evo::testing::steady(forward, 0), 0}};
}

evo::Creature aged(float age, bool born = true, evo::Body body = {}) {
    evo::Creature creature;
    creature.id = 7;
    creature.parent = born ? 3 : 7;
    creature.age = age;
    creature.body = body;
    return creature;
}
}

TEST_CASE("a child grows from half its size to full in the first fifth of its life (#637)") {
    const auto settings = growing();
    const auto adult = evo::scale_of(evo::Body{});
    const auto newborn = evo::scale_of(aged(0), settings), halfway = evo::scale_of(aged(9), settings),
               grown = evo::scale_of(aged(18), settings);
    CHECK(evo::body_radius(aged(0), settings) == doctest::Approx(0.25f));
    CHECK(evo::body_radius(aged(9), settings) == doctest::Approx(0.375f));
    CHECK(evo::body_radius(aged(18), settings) == 0.5f);
    CHECK(evo::most_energy(aged(0), settings) == doctest::Approx(2.5f));
    CHECK(evo::most_energy(aged(9), settings) == doctest::Approx(3.75f));
    CHECK(evo::most_energy(aged(18), settings) == 5);
    CHECK(newborn.speed == doctest::Approx(0.7f * adult.speed));
    CHECK(newborn.forward == doctest::Approx(0.7f * adult.forward));
    CHECK(halfway.speed == doctest::Approx(0.85f * adult.speed));
    CHECK(grown.speed == adult.speed);
    CHECK(newborn.kleiber == adult.kleiber);
    CHECK(evo::flesh_of(aged(0), settings) == doctest::Approx(0.15f));
    CHECK(evo::flesh_of(aged(18), settings) == doctest::Approx(0.6f));

    const evo::Body large{2, 1.5f};
    const float youth = 0.2f * settings.lifespan * evo::scale_of(large).lifetime;
    CHECK(evo::scale_of(aged(0.99f * youth, true, large), settings).grown < 1);
    CHECK(evo::scale_of(aged(1.01f * youth, true, large), settings).grown == 1);
    CHECK(evo::body_radius(aged(0, true, large), settings) == doctest::Approx(0.5f));
}

TEST_CASE("who was not born here is grown, and without growth everyone is (#637)") {
    auto settings = growing();
    CHECK(evo::scale_of(aged(0, false), settings).grown == 1);
    settings.growth.on = false;
    CHECK(evo::scale_of(aged(0), settings).grown == 1);
    CHECK(evo::body_radius(aged(0), settings) == 0.5f);

    auto peopled = bare(4, 2);
    peopled.growth.on = true;
    peopled.rescue_below = 6;
    peopled.lifespan = 1;
    auto founders = grazer();
    founders.push_back({evo::testing::steady(0, 0), 1, evo::Role::hunter});
    evo::World world(peopled, 3, founders);
    run(world, 180);
    REQUIRE(world.tally().rescued > 0);
    for (const auto &creature : world.creatures())
        CHECK(evo::scale_of(creature, world.settings()).grown == 1);
    REQUIRE(world.release_hunters({}, founders[1]) > 0);
    CHECK(evo::scale_of(world.creatures().back(), world.settings()).grown == 1);
}

TEST_CASE("a newborn drives at seven tenths of its parent's speed until it is grown (#637)") {
    auto settings = growing();
    settings.movement = evo::Movement::body;
    settings.habitat = evo::Habitat::open;
    settings.birth_energy = 1.5f;
    settings.breed_energy = 1.51f;
    settings.bodies = false;
    settings.lifespan = 1000;
    evo::World world(settings, 3, grazer(1));
    int tick = 0;
    for (; tick < 600 && world.creatures().size() < 2; ++tick) {
        world.scatter_food(world.creatures()[0].position);
        world.tick();
    }
    REQUIRE(world.creatures().size() >= 2);
    run(world, 180);
    const auto &parent = world.creatures()[0], &child = world.creatures()[1];
    REQUIRE(child.parent == parent.id);
    CHECK(kinetra::length(child.velocity) / kinetra::length(parent.velocity) ==
          doctest::Approx(0.7).epsilon(0.03));
}

TEST_CASE("a growing body along a wall never passes it (#637)") {
    auto settings = growing();
    settings.habitat = evo::Habitat::maze;
    settings.founders = 12;
    settings.food_per_second = 40;
    settings.food_at_start = 200;
    settings.lifespan = 20;
    evo::World world(settings, 4, {{{evo::testing::chaser(), 0}}});
    std::size_t young = 0, inside = 0;
    for (int tick = 0; tick < 15 * 60; ++tick) {
        world.tick();
        for (const auto &creature : world.creatures()) {
            young += evo::scale_of(creature, world.settings()).grown < 1 ? 1u : 0u;
            for (const auto &wall : world.walls())
                inside += wall.overlaps({creature.position, creature.position}) ? 1u : 0u;
        }
    }
    CHECK(young > 0);
    CHECK(inside == 0);
}
