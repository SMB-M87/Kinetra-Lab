#include "demo/simulation.h"
#include "demo/testing/scenes.h"
#include "demo/world/rule_runner.h"

#include <kinetra/simulation/math.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace demo;
using demo::testing::max_penetration;
using demo::testing::position;
using demo::testing::tick;
using kinetra::Vec2;

namespace {

constexpr kinetra::Aabb west{{-21, -3}, {-17, 3}};

SceneLayout layout_with(std::vector<RulePlan> rules) {
    SceneLayout layout;
    layout.radius = 0.45f;
    layout.rules = std::move(rules);
    return layout;
}

RulePlan wave(std::size_t agents, kinetra::Aabb area = west, std::vector<Vec2> stops = {{-8, 0}}) {
    return {.at = 0.5f, .enter = {.agents = agents, .area = area, .stops = std::move(stops)}};
}

Simulation scene_of(const SceneLayout &layout) {
    return Simulation(layout, 7, "Rules");
}

std::size_t count(const Simulation &scene) {
    return scene.population().agents().size();
}

void run(Simulation &scene, int ticks, float dt = tick) {
    for (int i = 0; i < ticks; ++i)
        scene.update(dt, {});
}

void require_sound(const Simulation &scene) {
    REQUIRE(count(scene) <= RuleRunner::most_agents);
    REQUIRE(scene.rules().travellers().size() <= count(scene));
    REQUIRE(demo::testing::deepest_overlap(scene) <= max_penetration);
}

}

TEST_CASE("a wave enters at its tick, walks its stops and leaves at the last one (#911)") {
    auto scene = scene_of(layout_with({wave(6, west, {{-10, 0}, {-10, 6}})}));
    run(scene, 60);
    CHECK(count(scene) == 0);
    run(scene, 1);
    REQUIRE(count(scene) == 6);
    CHECK(scene.bodies().moving_count() == 7);
    for (std::size_t i = 0; i < 6; ++i) {
        CHECK(west.overlaps({position(scene, i), position(scene, i)}));
        CHECK(scene.population().agents()[i].goal() == Vec2{-10, 0});
        CHECK(scene.population().agents()[i].active());
    }
    bool second = false;
    for (int i = 0; i < 120 * 30 && count(scene) > 0; ++i) {
        run(scene, 1);
        require_sound(scene);
        for (const auto &traveller : scene.rules().travellers())
            second = second || traveller.next == 1;
    }
    CHECK(second);
    CHECK(count(scene) == 0);
    CHECK(scene.bodies().moving_count() == 1);
    run(scene, 240);
    CHECK(count(scene) == 0);
}

TEST_CASE("a wave comes back at its interval, as often as its rule says, at any tick rate (#911)") {
    for (const int rate : {60, 120, 240}) {
        CAPTURE(rate);
        auto rule = wave(2, {{-21, -3}, {-17, 3}}, {{20, 0}});
        rule.every = 1;
        rule.times = 3;
        auto scene = scene_of(layout_with({rule}));
        const float dt = 1.f / float(rate);
        run(scene, rate / 2, dt);
        for (std::size_t entered = 2; entered <= 6; entered += 2) {
            CHECK(count(scene) == entered - 2);
            run(scene, 1, dt);
            CHECK(count(scene) == entered);
            run(scene, rate - 1, dt);
        }
        run(scene, rate, dt);
        CHECK(count(scene) == 6);
    }
    auto endless = wave(1, west, {{20, 0}});
    endless.at = 0;
    endless.every = 1;
    auto scene = scene_of(layout_with({endless}));
    run(scene, 1);
    CHECK(count(scene) == 1);
    run(scene, 120 * 3);
    CHECK(count(scene) == 4);
}

TEST_CASE("agents that do not fit in the entrance wait outside, and none is lost (#911)") {
    const kinetra::Aabb narrow{{-21, -1}, {-18.8f, 1.2f}};
    auto scene = scene_of(layout_with({wave(11, narrow, {{-8, 0}})}));
    run(scene, 61);
    CHECK(count(scene) == 4);
    std::set<std::pair<std::uint32_t, std::uint32_t>> seen;
    for (int i = 0; i < 120 * 40 && (seen.size() < 11 || count(scene) > 0); ++i) {
        run(scene, 1);
        require_sound(scene);
        for (const auto &agent : scene.population().agents())
            seen.insert({agent.body().slot, agent.body().generation});
    }
    CHECK(seen.size() == 11);
    CHECK(count(scene) == 0);
}

TEST_CASE("an entrance smaller than an agent lets them in one by one, and a walled one lets none in (#911)") {
    const Vec2 spot{-19, 0};
    auto layout = layout_with({wave(3, {spot, spot})});
    auto scene = scene_of(layout);
    run(scene, 61);
    REQUIRE(count(scene) == 1);
    CHECK(kinetra::distance(position(scene, 0), spot) < 0.1f);
    run(scene, 240);
    CHECK(count(scene) == 3);

    layout.walls.push_back(Wall::box(spot, {1, 1}));
    auto walled = scene_of(layout);
    run(walled, 240);
    CHECK(count(walled) == 0);
    auto blocked = layout_with({wave(1, {spot, spot})});
    blocked.player = spot;
    auto occupied = scene_of(blocked);
    run(occupied, 240);
    CHECK(count(occupied) == 0);
}

TEST_CASE(
    "no more than 200 agents are in the scene at once, and the longest waiting group goes first (#911)" *
    doctest::test_suite("long")) {
    auto layout = layout_with({});
    for (int row = 0; row < 14; ++row)
        for (int column = 0; column < 14; ++column)
            layout.homes.push_back({-2.f + 1.2f * float(column), -12.f + 1.2f * float(row)});
    auto early = wave(5, west, {{-16, 0}}), late = wave(5, {{-21, 5}, {-17, 11}}, {{-16, 8}});
    early.every = 1;
    late.at = 1;
    layout.rules = {early, late};
    auto scene = scene_of(layout);
    scene.set_reciprocal_avoidance(false);
    run(scene, 121);
    REQUIRE(count(scene) == 200);
    std::set<std::pair<std::uint32_t, std::uint32_t>> seen[2];
    for (int i = 0; i < 120 * 10 && seen[1].size() < 5; ++i) {
        run(scene, 1);
        require_sound(scene);
        for (const auto &traveller : scene.rules().travellers())
            seen[traveller.rule].insert({traveller.body.slot, traveller.body.generation});
    }
    CHECK(seen[1].size() == 5);
    CHECK(seen[0].size() == 5);
}

TEST_CASE("the agents of a script move as they do without the rules until a wave comes near (#911)") {
    auto layout = layout_with({});
    layout.homes = {{-4, 11}, {4, 12}, {-4, 9}};
    layout.script = ShuttlePlan{.stops = {{{4, 11}, {-4, 11}}, {{-4, 12}, {4, 12}}, {{4, 9}, {-4, 9}}},
                                .turn = Turn::alone,
                                .pause = 0.5f};
    auto without = scene_of(layout);
    auto rule = wave(4, {{-21, -12}, {-17, -6}}, {{0, -10}});
    rule.every = 3;
    layout.rules = {rule};
    auto with = scene_of(layout);
    std::size_t most = 0;
    for (int i = 0; i < 120 * 20; ++i) {
        CAPTURE(i);
        run(without, 1);
        run(with, 1);
        most = std::max(most, count(with));
        for (std::size_t agent = 0; agent < 3; ++agent) {
            REQUIRE(position(with, agent) == position(without, agent));
            REQUIRE(with.population().agents()[agent].goal() == without.population().agents()[agent].goal());
        }
    }
    CHECK(most >= 7);
    CHECK(with.showcase().showcase()->agent_count() == 3);
}

TEST_CASE("an agent of a wave that the player sends away goes there and takes up its route again (#911)") {
    auto layout = layout_with({wave(3, west, {{0, 0}, {8, 0}})});
    layout.homes = {{-4, 11}, {4, 12}};
    layout.script = ShuttlePlan{.stops = {{{4, 11}, {-4, 11}}, {{-4, 12}, {4, 12}}}, .turn = Turn::together};
    for (const bool all : {false, true}) {
        CAPTURE(all);
        auto scene = scene_of(layout);
        scene.set_passing(true);
        run(scene, 90);
        REQUIRE(count(scene) == 5);
        const Vec2 away{-12, -10};
        if (all)
            scene.target_agents(away);
        else
            scene.command_agent(3, away);
        CHECK(scene.population().agents()[0].goal() == (all ? away : Vec2{4, 11}));
        const auto sent = scene.population().agents()[3].body();
        CHECK(scene.population().agents()[3].goal() == away);
        bool was_there = false;
        int i = 0;
        for (; i < 120 * 60 && scene.bodies().moves(sent); ++i) {
            run(scene, 1);
            was_there = was_there || (scene.bodies().moves(sent) &&
                                      kinetra::distance(scene.bodies().body(sent).position, away) < 1);
        }
        CHECK(was_there);
        CHECK_FALSE(scene.bodies().moves(sent));
        for (; i < 120 * 60 && count(scene) > 2; ++i)
            run(scene, 1);
        CHECK(count(scene) == 2);
        CHECK(scene.showcase().showcase().has_value());
    }
}

TEST_CASE(
    "agents that enter at the same place are told apart, and one that leaves is no longer selected (#911)") {
    const Vec2 spot{-19, 0};
    auto rule = wave(1, {spot, spot}, {{-4, 0}});
    rule.every = 1;
    rule.times = 3;
    auto scene = scene_of(layout_with({rule}));
    run(scene, 60 + 2 * 120 + 1);
    REQUIRE(count(scene) == 3);
    for (std::size_t i = 0; i < 3; ++i) {
        const auto body = scene.population().agents()[i].body();
        REQUIRE(scene.select(body));
        CHECK(scene.selected_body() == body);
    }
    const auto last = scene.population().agents()[2].body();
    for (int i = 0; i < 120 * 20 && count(scene) > 1; ++i)
        run(scene, 1);
    REQUIRE(count(scene) == 1);
    CHECK(scene.selected_body() == last);
    for (int i = 0; i < 120 * 20 && count(scene) > 0; ++i)
        run(scene, 1);
    CHECK(count(scene) == 0);
    CHECK_FALSE(scene.selection().home());
}

TEST_CASE(
    "a group that stays settles around its last stop, and goes back there when it is sent away (#911)") {
    auto rule = wave(20, {{-21, -5}, {-15, 5}}, {{0, 0}});
    rule.enter.leave = false;
    auto scene = scene_of(layout_with({rule}));
    const auto settled = [&] { return std::ranges::all_of(scene.rules().travellers(), &Traveller::arrived); };
    run(scene, 61);
    REQUIRE(count(scene) == 20);
    int i = 0;
    for (; i < 120 * 90 && !settled(); ++i)
        run(scene, 1);
    CHECK(settled());
    run(scene, 120 * 5);
    CHECK(settled());
    CHECK(count(scene) == 20);
    scene.command_agent(0, {15, 10});
    run(scene, 1);
    CHECK_FALSE(settled());
    for (i = 0; i < 120 * 90 && !settled(); ++i)
        run(scene, 1);
    CHECK(settled());
    CHECK(kinetra::length(position(scene, 0)) < 8);
}

TEST_CASE("an agent that cannot reach its stop waits and tries again instead of leaving (#911)") {
    auto layout = layout_with({wave(1, west, {{10, 0}})});
    layout.walls = {Wall::box({0, 0}, {0.5f, 14})};
    auto scene = scene_of(layout);
    int sent = 0;
    bool travelled = false;
    for (int i = 0; i < 120 * 50; ++i) {
        run(scene, 1);
        const bool travels = count(scene) > 0 && !scene.population().agents()[0].holding();
        sent += travels && !travelled;
        travelled = travels;
    }
    CHECK(sent == 3);
    REQUIRE(count(scene) == 1);
    CHECK(position(scene, 0).x < 0);
    CHECK(scene.rules().travellers()[0].next == 0);
}

TEST_CASE("placing or arranging the agents ends the rules, and a script starts beside a wave (#911)") {
    auto rule = wave(2, west, {{20, 0}});
    rule.every = 1;
    auto layout = layout_with({rule});
    layout.homes = {{0, 8}};
    auto scene = scene_of(layout);
    run(scene, 61);
    REQUIRE(count(scene) == 3);
    scene.set_showcase(Showcase::shuttle({{{4, 8}, {-4, 8}}}, Turn::alone, 0));
    run(scene, 60);
    CHECK(scene.showcase().showcase()->agent_count() == 1);

    auto placed = scene;
    placed.place_agents(placed.bodies().movers().subspan(1), 7);
    CHECK(placed.rules().rules().empty());
    run(placed, 240);
    CHECK(count(placed) == 3);

    std::vector<kinetra::Body> movers;
    for (const auto mover : scene.bodies().movers())
        movers.push_back(scene.bodies().body(mover));
    scene.arrange(movers, 0, {}, demo::testing::arena_area);
    CHECK(scene.rules().travellers().empty());
    run(scene, 240);
    CHECK(count(scene) == 3);
}

TEST_CASE("a layout refuses rules that cannot run (#911)") {
    const auto refused = [](auto change) {
        auto rule = wave(2);
        change(rule);
        CHECK_THROWS_AS(scene_of(layout_with({rule})), std::invalid_argument);
    };
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    refused([](RulePlan &rule) { rule.at = -1; });
    refused([](RulePlan &rule) { rule.at = nan; });
    refused([](RulePlan &rule) { rule.every = -1; });
    refused([](RulePlan &rule) { rule.every = nan; });
    refused([](RulePlan &rule) { rule.times = 2; });
    refused([](RulePlan &rule) { rule.enter.agents = 0; });
    refused([](RulePlan &rule) { rule.enter.stops.clear(); });
    refused([](RulePlan &rule) { rule.enter.stops.push_back({nan, 0}); });
    refused([](RulePlan &rule) { rule.enter.area = {{1, 0}, {0, 1}}; });
    refused([](RulePlan &rule) { rule.enter.area = {{nan, 0}, {0, 1}}; });
    auto layout = layout_with({wave(2)});
    layout.radius = 0;
    CHECK_THROWS_AS(scene_of(layout), std::invalid_argument);
}
