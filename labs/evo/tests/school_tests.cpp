#include "evo/lessons.h"
#include "evo/school/demo_teacher.h"
#include "evo/school/dotio_teacher.h"
#include "evo/school/founders.h"
#include "evo/school/i4sim_teacher.h"
#include "evo/world.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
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

TEST_CASE(
    "watching a Dotio game gives lessons within range, with walls, neighbors and both kinds of attractor") {
    const auto lessons = evo::school::watch_dotio({1, 30});
    REQUIRE(lessons.size() > 500);
    std::size_t drawn = 0, free = 0, walls = 0, turned = 0;
    for (const auto &lesson : lessons) {
        for (std::size_t slot = 0; slot < evo::senses::count; ++slot) {
            CHECK(std::isfinite(lesson.senses[slot]));
            CHECK(std::abs(lesson.senses[slot]) <= 2.5f);
        }
        CHECK(std::abs(lesson.action.forward) <= 1);
        CHECK(std::abs(lesson.action.left) <= 1);
        const bool attractor = lesson.senses[evo::senses::attractor_forward] != 0 ||
                               lesson.senses[evo::senses::attractor_left] != 0;
        drawn += attractor;
        free += !attractor;
        bool wall = false;
        for (std::size_t sector = 0; sector < evo::senses::sectors; ++sector)
            wall |= lesson.senses[evo::senses::obstacles + sector] > 0;
        walls += wall;
        turned += std::abs(lesson.action.left) > 0.05f;
    }
    // Enemies that follow a route or see the player, and enemies that wander without either.
    CHECK(drawn > 0);
    CHECK(free > 0);
    CHECK(walls > lessons.size() / 2);
    CHECK(turned > 0);
}

TEST_CASE("watching the same Dotio game twice gives the same lessons, and a game without time is refused") {
    const auto first = evo::school::watch_dotio({2, 10}), second = evo::school::watch_dotio({2, 10});
    REQUIRE(first.size() == second.size());
    REQUIRE(!first.empty());
    for (std::size_t index = 0; index < first.size(); ++index) {
        CHECK(first[index].senses == second[index].senses);
        CHECK(first[index].action.forward == second[index].action.forward);
        CHECK(first[index].action.left == second[index].action.left);
    }
    CHECK_THROWS_AS(evo::school::watch_dotio({1, 0}), std::invalid_argument);
}

TEST_CASE("a pupil of Dotio's enemies imitates them") {
    const auto lessons = evo::school::watch_dotio({1, 30});
    std::mt19937 random(1);
    auto pupil = evo::Brain::random(random, 0.3f);
    evo::Schooling schooling;
    schooling.steps = 30000;
    const auto report = evo::teach(pupil, lessons, schooling, random);
    // How much school removes depends on how wrong the random brain started: over seeds 1
    // to 8 it kept between 29 and 60 % of the error. The pupils all end just below always
    // predicting zero: an enemy that wanders gives its senses little to go by.
    CHECK(report.after < report.before * 0.7f);
    CHECK(report.after < evo::mean_error(evo::Brain{}, lessons));
}

TEST_CASE("i4sim teaches movers to steer near walls and neighbors") {
    using evo::school::I4simShowcase;
    const auto lessons = evo::school::watch_i4sim(I4simShowcase::junction_crossing, 1, 12);
    const auto replay = evo::school::watch_i4sim(I4simShowcase::junction_crossing, 1, 12);
    REQUIRE(lessons.size() > 100);
    REQUIRE(lessons.size() == replay.size());
    // The north mover's first goal is down the factory's screen and to the right of its
    // initial east-facing body in Evo's coordinates.
    CHECK(lessons[1].senses[evo::senses::attractor_left] < -0.5f);
    bool sensed_wall = false, sensed_neighbor = false, turned = false;
    for (std::size_t index = 0; index < lessons.size(); ++index) {
        const auto &lesson = lessons[index];
        CHECK(lesson.senses == replay[index].senses);
        CHECK(lesson.action.forward == replay[index].action.forward);
        CHECK(lesson.action.left == replay[index].action.left);
        for (const auto value : lesson.senses) {
            CHECK(std::isfinite(value));
            CHECK(std::abs(value) <= 1.01f);
        }
        CHECK(std::abs(lesson.action.forward) <= 1);
        CHECK(std::abs(lesson.action.left) <= 1);
        for (std::size_t sector = 0; sector < evo::senses::sectors; ++sector) {
            sensed_wall |= lesson.senses[evo::senses::obstacles + sector] > 0;
            sensed_neighbor |= lesson.senses[evo::senses::neighbors + sector] > 0;
        }
        turned |= std::abs(lesson.action.left) > 0.01f;
    }
    CHECK(sensed_wall);
    CHECK(sensed_neighbor);
    CHECK(turned);
    CHECK_THROWS_AS(evo::school::watch_i4sim(I4simShowcase::junction_crossing, 1, 0), std::invalid_argument);
}

TEST_CASE("i4sim keeps lessons from movers waiting for a turn in the corridor") {
    const auto lessons = evo::school::watch_i4sim(evo::school::I4simShowcase::corridor_passing, 1, 12);
    CHECK(std::ranges::any_of(lessons, [](const evo::Lesson &lesson) {
        return lesson.senses[evo::senses::attractor_forward] != 0 && lesson.senses[evo::senses::speed] == 0 &&
               lesson.action.forward == 0 && lesson.action.left == 0;
    }));
}

TEST_CASE("a pupil of i4sim's movers reduces its error on an unseen showcase") {
    const auto lessons = evo::school::watch_i4sim_showcases(1);
    const auto held_out = evo::school::watch_i4sim(evo::school::I4simShowcase::h_crossing, 1, 12);
    REQUIRE(lessons.size() > 400);
    REQUIRE(held_out.size() > 100);
    std::mt19937 random(1);
    auto pupil = evo::Brain::random(random, 0.3f);
    const float before = evo::mean_error(pupil, held_out);
    evo::teach(pupil, lessons, {}, random);
    const float after = evo::mean_error(pupil, held_out);
    CHECK(after < before * 0.75f);
    // At cruising speed the velocity changes very little. Beating the random pupil alone
    // could therefore reward a pupil that simply predicts zero acceleration everywhere: on
    // the floors it was taught, it must do better than that. On the unseen hall it does about
    // as well as zero (measured over seeds 1 to 8: four better, four worse), so that is not
    // asserted.
    CHECK(evo::mean_error(pupil, lessons) < evo::mean_error(evo::Brain{}, lessons) * 0.9f);
}

TEST_CASE("a census counts the living per tribe") {
    std::mt19937 random(3);
    const std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.5f), 0},
                                             {evo::Brain::random(random, 0.5f), 1}};
    const evo::World world({}, 1, founders);
    const auto count = evo::census(world);
    REQUIRE(count.tribes.size() == 2);
    CHECK(count.tribes[0] == 24);
    CHECK(count.tribes[1] == 24);
}

TEST_CASE("founders without school are one random brain per seed, and hunters change no grazer founder") {
    using evo::school::HunterSchool;
    using evo::school::Schools;
    const auto grazers = evo::school::grazer_founders(5, Schools::none);
    REQUIRE(grazers.size() == 1);
    CHECK(grazers[0].tribe == 0);
    CHECK(grazers[0].role == evo::Role::grazer);
    CHECK(grazers[0].brain.genome() == evo::school::grazer_founders(5, Schools::none)[0].brain.genome());
    CHECK(grazers[0].brain.genome() != evo::school::grazer_founders(6, Schools::none)[0].brain.genome());

    const auto hunted = evo::school::founders(5, Schools::none, HunterSchool::random);
    REQUIRE(hunted.size() == 2);
    CHECK(hunted[0].brain.genome() == grazers[0].brain.genome());
    CHECK(hunted[1].role == evo::Role::hunter);
    CHECK(hunted[1].tribe == 0);
    // The hunter's brain comes from a stream of its own.
    CHECK(hunted[1].brain.genome() != grazers[0].brain.genome());
    CHECK(hunted[1].brain.genome() == evo::school::hunter_founder(5, HunterSchool::random).brain.genome());
    CHECK(evo::school::founders(5, Schools::none, std::nullopt).size() == 1);
}

TEST_CASE("a founder that went to school is the pupil its school's recipe gives, and is reported") {
    using evo::school::HunterSchool;
    using evo::school::Schools;
    // i4sim's school is the shortest of the three; the other two differ only in what they watch.
    const std::uint32_t seed = 4;
    std::vector<evo::school::Graduation> reported;
    std::vector<std::string> schools;
    const auto report = [&](const evo::school::Graduation &pupil) {
        reported.push_back(pupil);
        schools.emplace_back(pupil.school);
    };
    const auto grazers = evo::school::grazer_founders(seed, Schools::i4sim, report);
    const auto hunter = evo::school::hunter_founder(seed, HunterSchool::i4sim, report);
    REQUIRE(grazers.size() == 1);
    CHECK(grazers[0].tribe == evo::school::i4sim_tribe);
    CHECK(grazers[0].role == evo::Role::grazer);
    CHECK(hunter.tribe == evo::school::i4sim_tribe);
    CHECK(hunter.role == evo::Role::hunter);

    // The recipe: a random brain from the seed's stream, taught the school's lessons.
    const auto lessons = evo::school::watch_i4sim_showcases(seed);
    std::mt19937 random(seed);
    auto by_hand = evo::Brain::random(random, evo::Schooling{}.initial_scale);
    const auto taught = evo::teach(by_hand, lessons, {}, random);
    CHECK(grazers[0].brain.genome() == by_hand.genome());
    CHECK(hunter.brain.genome() != by_hand.genome());

    REQUIRE(reported.size() == 2);
    CHECK(schools == std::vector<std::string>{"i4sim", "i4sim"});
    CHECK_FALSE(reported[0].hunter);
    CHECK(reported[1].hunter);
    CHECK(reported[0].lessons == lessons.size());
    CHECK(reported[0].report.before == taught.before);
    CHECK(reported[0].report.after == taught.after);
    CHECK(reported[0].report.after < reported[0].report.before);
}
