#include "evo/lessons.h"
#include "evo/school/demo_teacher.h"
#include "evo/world.h"

#include <doctest/doctest.h>

#include <cmath>
#include <random>
#include <stdexcept>
#include <vector>

namespace {
/// Pieces of food that thirty copies of `brain` eat in a minute in a meadow without birth,
/// death or mutation, where 60 pieces lie and 6 more grow every second: 420 at most.
std::uint64_t forage(const evo::Brain &brain, std::uint32_t seed) {
    evo::WorldSettings settings;
    settings.founders = 30;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1e9f;
    settings.breed_energy = settings.energy_limit = 1e9f;
    settings.mutation_chance = 0;
    settings.rescue_below = 0;
    settings.food_per_second = 6;
    settings.food_at_start = 60;
    const std::vector<evo::Founder> founders{{brain, 0}};
    evo::World world(settings, seed, founders);
    for (int tick = 0; tick < 60 * 60; ++tick)
        world.tick();
    return world.tally().eaten;
}
} // namespace

TEST_CASE("watching a Demo showcase gives lessons within the senses' and the action's range") {
    const auto lessons = evo::school::watch_demo({"crossing", 1, 8});
    REQUIRE(lessons.size() > 200);
    bool sensed_neighbor = false, turned = false;
    for (const auto &lesson : lessons) {
        for (std::size_t slot = 0; slot < evo::senses::count; ++slot) {
            CHECK(std::isfinite(lesson.senses[slot]));
            CHECK(std::abs(lesson.senses[slot]) <= 1.5f);
        }
        const auto direction = kinetra::Vec2{lesson.senses[evo::senses::attractor_forward],
                                             lesson.senses[evo::senses::attractor_left]};
        CHECK(kinetra::length(direction) <= 1.0001f);
        CHECK(std::abs(lesson.action.forward) <= 1);
        CHECK(std::abs(lesson.action.left) <= 1);
        for (std::size_t sector = 0; sector < evo::senses::sectors; ++sector)
            sensed_neighbor |= lesson.senses[evo::senses::neighbors + sector] > 0;
        turned |= std::abs(lesson.action.left) > 0.05f;
    }
    CHECK(sensed_neighbor);
    CHECK(turned);
}

TEST_CASE("watching the same showcase twice gives the same lessons") {
    const auto first = evo::school::watch_demo({"doorway", 3, 4}),
               second = evo::school::watch_demo({"doorway", 3, 4});
    REQUIRE(first.size() == second.size());
    REQUIRE(!first.empty());
    for (std::size_t index = 0; index < first.size(); ++index) {
        CHECK(first[index].senses == second[index].senses);
        CHECK(first[index].action.forward == second[index].action.forward);
        CHECK(first[index].action.left == second[index].action.left);
    }
}

TEST_CASE("an unknown showcase and a course without time are refused") {
    CHECK_THROWS_AS(evo::school::watch_demo({"no-such-showcase", 1, 5}), std::invalid_argument);
    CHECK_THROWS_AS(evo::school::watch_demo({"crossing", 1, 0}), std::invalid_argument);
    CHECK_THROWS_AS(evo::school::watch_demo({"crossing", 1, -3}), std::invalid_argument);
}

TEST_CASE("the curriculum names showcases that Demo knows") {
    CHECK(evo::school::demo_showcases().size() == 5);
    for (const auto name : evo::school::demo_showcases())
        CHECK(!evo::school::watch_demo({std::string(name), 1, 0.5}).empty());
}

TEST_CASE("a pupil of Demo's agents imitates them, and forages better than before school") {
    const auto lessons = evo::school::watch_demo({"crossing", 1, 20});
    std::mt19937 random(1);
    for (int pupil = 0; pupil < 3; ++pupil) {
        const auto untaught = evo::Brain::random(random, 0.3f);
        auto taught = untaught;
        evo::Schooling schooling;
        schooling.steps = 30000;
        const auto report = evo::teach(taught, lessons, schooling, random);
        CHECK(report.after < report.before / 3);
        // The agents head for their next waypoint; a creature's attractor is food.
        const auto before = forage(untaught, 1), after = forage(taught, 1);
        CAPTURE(pupil);
        CHECK(after > before);
        CHECK(after > 250);
    }
}
