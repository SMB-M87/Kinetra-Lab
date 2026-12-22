#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/rules.h"
#include "evo/tick_systems.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace evo::testing;

namespace {

evo::World restored(const std::string &text, const evo::WorldSettings &settings) {
    std::istringstream in(text);
    return evo::World::restored(in, settings);
}

std::vector<evo::Founder> wanderers() {
    std::mt19937 random(3);
    return {{evo::Brain::random(random, 0.6f), 0}, {evo::Brain::random(random, 0.6f), 1}};
}

evo::WorldSettings feeding() {
    auto settings = bare(2, 0);
    settings.food_per_second = 3;
    settings.food_limit = 100000;
    return settings;
}

evo::WorldSettings nights() {
    auto settings = feeding();
    settings.night.on = true;
    settings.night.edge = 2;
    settings.night.day_seconds = 2;
    settings.night.night_seconds = 2;
    settings.rest_cost = settings.speed_cost = 0;
    settings.population_limit = 200;
    return settings;
}

std::size_t hunters(const evo::World &world) {
    return static_cast<std::size_t>(std::ranges::count_if(
        world.creatures(), [](const evo::Creature &creature) { return creature.role == evo::Role::hunter; }));
}

std::size_t pack_at_nightfall(evo::World world) {
    while (!world.night())
        world.tick();
    while (hunters(world) == 0 && world.night())
        world.tick();
    return hunters(world);
}

float grown_food(const evo::World &from, float share, int ticks) {
    auto world = from;
    auto rules = world.rules();
    rules.food_share = share;
    world.set_rules(rules);
    const auto before = world.food().size();
    run(world, ticks);
    std::size_t eaten = 0;
    for (const auto &creature : world.creatures())
        eaten += static_cast<std::size_t>(creature.eaten);
    return static_cast<float>(world.food().size() + eaten - before);
}

std::string rules_line(const evo::World &world) {
    std::istringstream text(stored(world));
    for (std::string line; std::getline(text, line);)
        if (line.starts_with("rules"))
            return line;
    return {};
}

std::string without_rules_values(std::string text, std::string_view from, std::string_view to) {
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    return text.replace(at, from.size(), to);
}

}

TEST_CASE(
    "a changed food growth counts from the next tick, and a drought still scales what is left (#1203)") {
    auto settings = feeding();
    settings.creature_radius = 0.01f;
    evo::World world(settings, 4, wanderers());
    const float own = grown_food(world, 1, 600);
    CHECK(own == doctest::Approx(30).epsilon(0.1));
    CHECK(grown_food(world, 2, 600) == doctest::Approx(2 * own).epsilon(0.1));
    CHECK(grown_food(world, 0, 600) == 0);
    REQUIRE(world.start_drought());
    const float dry = grown_food(world, 1, 600);
    CHECK(dry == doctest::Approx(own * settings.drought_factor).epsilon(0.2));
    CHECK(grown_food(world, 2, 600) == doctest::Approx(2 * dry).epsilon(0.2));
}

TEST_CASE("the food share scales the wild plants of a world with energy flows (#1203)") {
    auto settings = feeding();
    settings.ecology = evo::Ecology::flow;
    const auto light = [&](float share) {
        evo::World world(settings, 5, wanderers());
        world.set_rules({.food_share = share, .mutation_chance = settings.mutation_chance});
        const auto before = world.plants()->ledger().light;
        run(world, 1200);
        return world.plants()->ledger().light - before;
    };
    CHECK(light(0) == 0);
    CHECK(light(1) > 0);
    CHECK(light(2) > light(1));
}

TEST_CASE("a mutation chance of 0 breeds copies, and a higher one does not (#1203)") {
    auto settings = feeding();
    settings.food_at_start = 200;
    settings.birth_energy = 1;
    settings.breed_energy = 1.1f;
    settings.rest_cost = settings.speed_cost = 0;
    settings.population_limit = 60;
    const auto copies = [&](float chance) {
        evo::World world(settings, 6, std::vector<evo::Founder>{{chaser(), 0}});
        auto rules = world.rules();
        rules.mutation_chance = chance;
        world.set_rules(rules);
        run(world, 900);
        std::size_t children = 0, same = 0;
        for (const auto &creature : world.creatures())
            if (creature.generation > 0) {
                ++children;
                same += creature.brain.genome() == chaser().genome();
            }
        REQUIRE(children > 5);
        return static_cast<float>(same) / static_cast<float>(children);
    };
    CHECK(copies(0) == 1);
    CHECK(copies(0.25f) < 0.1f);
}

TEST_CASE("the night's hunters follow the rule from the next nightfall on (#1203)") {
    evo::World world(nights(), 7, wanderers());
    CHECK_FALSE(world.rules().night_hunters);
    CHECK(pack_at_nightfall(world) >= 1);
    for (const int pack : {0, 1, 5, 8}) {
        CAPTURE(pack);
        auto ruled = world;
        ruled.set_rules({.mutation_chance = world.settings().mutation_chance, .night_hunters = pack});
        CHECK(pack_at_nightfall(ruled) == static_cast<std::size_t>(pack));
    }
    while (hunters(world) == 0)
        world.tick();
    const auto at_work = hunters(world);
    world.set_rules({.mutation_chance = world.settings().mutation_chance, .night_hunters = 0});
    world.tick();
    CHECK(hunters(world) == at_work);
}

TEST_CASE("a rule out of its range is refused, and the world keeps the rules it had (#1203)") {
    evo::World world(feeding(), 8, wanderers());
    const auto before = world.rules();
    const auto hash = world.fingerprint();
    for (const auto &rules : std::vector<evo::WorldRules>{{.food_share = 2.6f, .mutation_chance = 0.1f},
                                                          {.food_share = -0.1f, .mutation_chance = 0.1f},
                                                          {.food_share = 1, .mutation_chance = 0.26f},
                                                          {.food_share = 1, .mutation_chance = -0.1f},
                                                          {.mutation_chance = 0.1f, .night_hunters = 9},
                                                          {.mutation_chance = 0.1f, .night_hunters = -1}})
        CHECK_THROWS_AS(world.set_rules(rules), std::invalid_argument);
    CHECK(world.rules() == before);
    CHECK(world.fingerprint() == hash);
}

TEST_CASE("an unchanged world stores as before, and a changed rule goes with the snapshot (#1203)") {
    evo::World world(nights(), 9, wanderers());
    run(world, 100);
    const auto plain = stored(world);
    const auto hash = world.fingerprint();
    CHECK(rules_line(world).empty());
    const auto own = world.rules();
    world.set_rules({.food_share = 0.5f, .mutation_chance = 0.2f, .night_hunters = 6});
    CHECK(world.fingerprint() != hash);
    CHECK(stored(world).starts_with("evo-world 10\n"));

    auto copy = restored(stored(world), world.settings());
    CHECK(copy.rules() == world.rules());
    CHECK(copy.fingerprint() == world.fingerprint());
    run(world, 400);
    run(copy, 400);
    CHECK(copy.fingerprint() == world.fingerprint());
    CHECK(stored(copy) == stored(world));

    auto back = restored(plain, world.settings());
    back.set_rules({.food_share = 0.5f, .mutation_chance = 0.2f});
    back.set_rules(own);
    CHECK(stored(back) == plain);
    CHECK(back.fingerprint() == hash);
}

TEST_CASE("a pack of a world's own is a rule that can go back to the draw (#1203)") {
    auto settings = nights();
    settings.night.pack = 2;
    evo::World world(settings, 10, wanderers());
    CHECK(world.rules().night_hunters == 2);
    CHECK(rules_line(world).empty());
    world.set_rules({.mutation_chance = settings.mutation_chance});
    CHECK(rules_line(world) == "rules hunters auto");
    CHECK_FALSE(restored(stored(world), world.settings()).rules().night_hunters);
}

TEST_CASE("a switched-off system goes with the snapshot by its name (#1203)") {
    evo::World world(feeding(), 11, wanderers());
    kinetra::switch_system(world.tick_pipeline(), evo::tick_systems, "grow_food", false);
    kinetra::switch_system(world.tick_pipeline(), evo::tick_systems, "breed_and_die", false);
    CHECK(rules_line(world) == "rules off breed_and_die off grow_food");
    auto copy = restored(stored(world), world.settings());
    run(world, 200);
    run(copy, 200);
    CHECK(copy.fingerprint() == world.fingerprint());
    CHECK(copy.tick_pipeline().enabled(evo::tick_systems[0].index));
    CHECK(rules_line(copy) == rules_line(world));
}

TEST_CASE("a world stopped in the night with its night system off resumes with the pack (#1203)") {
    evo::World world(nights(), 12, wanderers());
    world.set_rules({.mutation_chance = world.settings().mutation_chance, .night_hunters = 3});
    while (hunters(world) == 0)
        world.tick();
    kinetra::switch_system(world.tick_pipeline(), evo::tick_systems, "turn_night", false);
    while (world.night())
        world.tick();
    run(world, 10);
    auto copy = restored(stored(world), world.settings());
    CHECK(copy.fingerprint() == world.fingerprint());
    for (auto *each : {&world, &copy})
        kinetra::switch_system(each->tick_pipeline(), evo::tick_systems, "turn_night", true);
    run(world, 300);
    run(copy, 300);
    CHECK(copy.fingerprint() == world.fingerprint());
}

TEST_CASE("a snapshot with rules it cannot hold is refused with its reason (#1203)") {
    evo::World world(nights(), 13, wanderers());
    world.set_rules({.mutation_chance = world.settings().mutation_chance, .night_hunters = 6});
    const auto text = stored(world);
    const auto refused = [&](std::string_view line, const char *reason) {
        INFO(line);
        try {
            static_cast<void>(
                restored(without_rules_values(text, "rules hunters 6", line), world.settings()));
            FAIL_CHECK("restored");
        } catch (const std::runtime_error &error) {
            CHECK_MESSAGE(std::string_view(error.what()).find(reason) != std::string_view::npos,
                          error.what());
        }
    };
    refused("rules hunters 9", "hunters takes auto or a whole number from 0 to 8");
    refused("rules hunters many", "not a number: many");
    refused("rules hunters 6 hunters 5", "names 'hunters' twice");
    refused("rules rain 6", "names no rule: 'rain'");
    refused("rules off rain", "names no system of the tick: 'rain'");
}

TEST_CASE("each rule's steps, words and values agree (#1203)") {
    for (const auto rule : evo::live_rules) {
        CAPTURE(evo::rule_name(rule));
        CHECK(evo::rule_named(evo::rule_name(rule)) == rule);
        for (std::size_t step = 0; step < evo::rule_steps(rule); ++step) {
            const float value = evo::rule_at(rule, step);
            CHECK(evo::rule_step(rule, value) == step);
            CHECK(evo::rule_value(rule, evo::rule_word(rule, value)) == value);
        }
    }
    CHECK_FALSE(evo::rule_named("rain"));
    CHECK(evo::rule_at(evo::LiveRule::food, 25) == evo::most_food_share);
    CHECK(evo::rule_at(evo::LiveRule::mutation, 25) == evo::most_mutation_chance);
    CHECK(evo::rule_at(evo::LiveRule::hunters, 0) == evo::automatic_hunters);
    CHECK(evo::rule_at(evo::LiveRule::hunters, 9) == static_cast<float>(evo::most_night_hunters));
}

TEST_CASE("RESTART keeps the changed rules and the reset puts the world's own back (#1203)") {
    evo::Application application(14, wanderers(), nights());
    std::vector<std::string> commands;
    application.executed = [&](std::string_view line) { commands.emplace_back(line); };
    application.change_rule(evo::LiveRule::food, 0.5f);
    application.change_rule(evo::LiveRule::food, 0.5f);
    application.change_rule(evo::LiveRule::hunters, 3);
    application.change_rule(evo::LiveRule::speed, 4);
    CHECK(commands == std::vector<std::string>{"rule food 0.5", "rule hunters 3", "rule speed 4"});
    application.restart();
    CHECK(application.world().ticks() == 0);
    CHECK(application.rule(evo::LiveRule::food) == 0.5f);
    CHECK(application.rule(evo::LiveRule::hunters) == 3);
    CHECK(application.speed() == 4);
    application.reset_rules();
    CHECK(commands.back() == "rule reset");
    for (const auto rule : evo::live_rules)
        CHECK(application.rule(rule) == application.own_rule(rule));
    application.reset_rules();
    CHECK(commands.size() == 4);
}

TEST_CASE("the speed runs the clock from an eighth to eight times, and the V key takes over (#1203)") {
    for (const double speed : evo::run_speeds) {
        CAPTURE(speed);
        evo::Application application(15, wanderers(), feeding());
        application.change_rule(evo::LiveRule::speed, static_cast<float>(speed));
        kinetra::Camera2D camera;
        camera.viewport = {1280, 800};
        for (int frame = 0; frame < 480; ++frame)
            application.advance(1.0 / 60, {}, camera);
        CHECK(static_cast<double>(application.world().ticks()) == doctest::Approx(480 * speed).epsilon(0.01));
    }
    evo::Application application(15, wanderers(), feeding());
    application.change_rule(evo::LiveRule::speed, 8);
    application.time().slower();
    CHECK(application.speed() == 0.5);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    application.advance(1.0 / 60, {}, camera);
    application.time().faster();
    CHECK(application.speed() == 1);
    CHECK_THROWS_WITH_AS(application.change_rule(evo::LiveRule::speed, 3),
                         "speed takes 0.125, 0.25, 0.5, 1, 2, 4 or 8", std::invalid_argument);
}

TEST_CASE("the rules read as the world's owner would say them (#1203)") {
    evo::Application application(16, wanderers(), nights());
    CHECK(application.rule_text(evo::LiveRule::food) == "3 A SECOND");
    application.change_rule(evo::LiveRule::food, 0.5f);
    CHECK(application.rule_text(evo::LiveRule::food) == "1.5 A SECOND");
    application.change_rule(evo::LiveRule::mutation, 0.12f);
    CHECK(application.rule_text(evo::LiveRule::mutation) == "12%");
    CHECK(application.rule_text(evo::LiveRule::hunters) == "AUTO");
    application.change_rule(evo::LiveRule::hunters, 0);
    CHECK(application.rule_text(evo::LiveRule::hunters) == "0");
    application.change_rule(evo::LiveRule::speed, 0.125f);
    CHECK(application.rule_text(evo::LiveRule::speed) == "x1/8");
    application.change_rule(evo::LiveRule::speed, 8);
    CHECK(application.rule_text(evo::LiveRule::speed) == "x8");

    auto flowing = feeding();
    flowing.ecology = evo::Ecology::flow;
    evo::Application flow(16, wanderers(), flowing);
    CHECK(flow.rule_text(evo::LiveRule::food) == "100%");
    CHECK_FALSE(flow.rule_counts(evo::LiveRule::hunters));
    CHECK_THROWS_WITH_AS(flow.change_rule(evo::LiveRule::hunters, 3), "hunters: this world has no nights",
                         std::invalid_argument);
}
