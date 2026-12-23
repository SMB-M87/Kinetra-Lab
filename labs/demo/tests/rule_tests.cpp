#include "demo/debug/trails.h"
#include "demo/simulation.h"
#include "demo/testing/scenes.h"
#include "demo/world/rule_runner.h"

#include <kinetra/simulation/math.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <sstream>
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

namespace {

using BodyKey = std::pair<std::uint32_t, std::uint32_t>;

BodyKey key(kinetra::BodyHandle body) {
    return {body.slot, body.generation};
}

int ticks_until_gone(Simulation scene, int most) {
    run(scene, 1);
    REQUIRE(count(scene) == 1);
    for (int i = 1; i < most; ++i) {
        run(scene, 1);
        if (count(scene) == 0)
            return i;
    }
    FAIL("the agent never left");
    return most;
}

void check_script_undisturbed(SceneLayout layout, bool slots, bool passing) {
    const auto prepared = [&] {
        auto scene = scene_of(layout);
        scene.tuning().paths.slot_assignment = slots;
        scene.set_passing(passing);
        return scene;
    };
    auto without = prepared();
    auto rule = wave(4, {{-21, -12}, {-17, -6}}, {{-12, -10}});
    rule.enter.leave = false;
    layout.rules = {rule};
    auto with = prepared();
    for (int i = 0; i < 120 * 12; ++i) {
        CAPTURE(i);
        run(without, 1);
        run(with, 1);
        for (std::size_t agent = 0; agent < layout.homes.size(); ++agent) {
            REQUIRE(position(with, agent) == position(without, agent));
            REQUIRE(with.population().agents()[agent].goal() == without.population().agents()[agent].goal());
        }
    }
    CHECK(count(with) == layout.homes.size() + 4);
}

}

TEST_CASE("a rule whose first moment is the start lets its group in on the first tick, once (#911)") {
    for (const std::uint64_t times : {0u, 1u}) {
        CAPTURE(times);
        auto rule = wave(2, west, {{20, 0}});
        rule.at = 0;
        rule.times = times;
        auto scene = scene_of(layout_with({rule}));
        CHECK(count(scene) == 0);
        run(scene, 1);
        CHECK(count(scene) == 2);
        run(scene, 120 * 4);
        CHECK(count(scene) == 2);
    }
}

TEST_CASE("a change of the tick rate neither repeats nor skips a wave, nor moves its second (#911)") {
    auto rule = wave(1, west, {{20, 0}});
    rule.at = 1;
    rule.every = 1;
    rule.times = 5;
    auto scene = scene_of(layout_with({rule}));
    std::size_t entered = 0;
    run(scene, 60, 1.f / 60);
    for (const int rate : {60, 240, 120, 60, 240}) {
        CAPTURE(rate);
        CHECK(count(scene) == entered);
        run(scene, 1, 1.f / float(rate));
        CHECK(count(scene) == ++entered);
        run(scene, rate - 1, 1.f / float(rate));
    }
    run(scene, 120);
    CHECK(count(scene) == 5);
}

TEST_CASE("a wave keeps its second after many intervals, at any tick rate (#911)") {
    constexpr int waves = 40;
    for (const int rate : {60, 120, 240}) {
        CAPTURE(rate);
        const kinetra::Aabb area{{-21, -13}, {-13, 13}};
        auto rule = wave(1, area, {{20, 0}});
        rule.at = 0;
        rule.every = 1.01f;
        auto scene = scene_of(layout_with({rule}));
        scene.set_reciprocal_avoidance(false);
        std::set<BodyKey> seen;
        int ticks = 0;
        while (seen.size() < waves + 1 && ticks < rate * 60) {
            run(scene, 1, 1.f / float(rate));
            ++ticks;
            for (const auto &traveller : scene.rules().travellers())
                seen.insert(key(traveller.body));
        }
        REQUIRE(seen.size() == waves + 1);
        const double second = double(ticks - 1) / rate;
        CHECK(std::abs(second - waves * 1.01) < 1.5 / rate);
    }
}

TEST_CASE("an agent stands at each of its stops, in their order, before it leaves (#911)") {
    const std::vector<Vec2> stops{{-10, 0}, {-10, 8}, {-10, 0}, {-2, 0}};
    auto scene = scene_of(layout_with({wave(3, west, stops)}));
    scene.set_passing(true);
    std::map<BodyKey, std::size_t> reached;
    for (int i = 0; i < 120 * 60; ++i) {
        run(scene, 1);
        for (const auto &agent : scene.population().agents()) {
            auto &next = reached[key(agent.body())];
            if (agent.holding() && next < stops.size() &&
                kinetra::distance(scene.bodies().body(agent.body()).position, stops[next]) < 2)
                ++next;
        }
        if (reached.size() == 3 && count(scene) == 0)
            break;
    }
    CHECK(count(scene) == 0);
    REQUIRE(reached.size() == 3);
    for (const auto &[body, stood] : reached)
        CHECK(stood == stops.size());
}

TEST_CASE("an agent that enters on the tick another leaves starts a trail of its own (#911)") {
    const Vec2 spot{-19, 0};
    auto first = wave(1, {spot, spot}, {{-8, 0}});
    first.at = 0;
    const int left = ticks_until_gone(scene_of(layout_with({first})), 120 * 20);
    auto second = first;
    second.at = float(double(left) / 120);
    auto scene = scene_of(layout_with({first, second}));
    AidTrails trails(3);
    const auto drawn = [&](kinetra::BodyHandle body) { return scene.bodies().body(body).position; };
    const auto follow = [&](int i) {
        trails.update(kinetra::AidedBodies::all, scene, double(i) / 120, drawn);
    };
    for (int i = 0; i < left; ++i) {
        run(scene, 1);
        follow(i);
    }
    REQUIRE(count(scene) == 1);
    const auto before = scene.population().agents()[0].body();
    run(scene, 1);
    follow(left);
    REQUIRE(count(scene) == 1);
    const auto after = scene.population().agents()[0].body();
    REQUIRE(after != before);
    REQUIRE(trails.find(after) != nullptr);
    CHECK(trails.find(after)->points().size() == 1);
}

TEST_CASE("a script that keeps slots or roams does not notice a wave that stays away from it (#911)") {
    auto follow = layout_with({});
    follow.homes = {{12, 8}, {14, 8}, {12, 6}, {14, 6}};
    follow.script =
        ShuttlePlan{.stops = {{{18, 8}, {12, 8}}, {{20, 8}, {14, 8}}, {{18, 6}, {12, 6}}, {{20, 6}, {14, 6}}},
                    .turn = Turn::together,
                    .pause = 0.25f};
    auto roam = follow;
    roam.script = RoamPlan{.area = {{8, 2}, {20, 12}}, .pause = 0.25f};
    for (const auto &layout : {follow, roam})
        for (const bool on : {false, true}) {
            CAPTURE(on);
            check_script_undisturbed(layout, on, on);
        }
}

TEST_CASE("opposing waves lose nobody, stay sound and repeat bit for bit under clicks and passing (#911)" *
          doctest::test_suite("long")) {
    const kinetra::Aabb east{{18.5f, -1}, {21, 1}};
    auto right = wave(6, west, {{0, 1}, {19, 0}}), left = wave(5, east, {{0, -1}, {-19, 0}});
    auto same = wave(4, west, {{-10, 8}});
    right.every = 2;
    right.times = 3;
    left.every = 3;
    left.times = 2;
    auto layout = layout_with({right, left, same});
    layout.homes = {{-4, 11}, {4, 12}};
    layout.script = ShuttlePlan{.stops = {{{4, 11}, {-4, 11}}, {{-4, 12}, {4, 12}}}, .turn = Turn::together};
    layout.walls = {Wall::box({0, 7}, {3, 0.4f}), Wall::circle({4, 0}, 1)};
    for (const bool fields : {false, true}) {
        CAPTURE(fields);
        auto scene = scene_of(layout);
        scene.set_passing(true);
        scene.tuning().paths.flow_fields = fields;
        std::optional<Simulation> again;
        std::set<BodyKey> seen[3];
        int i = 0;
        const auto act = [&i](Simulation &world) {
            if (i == 400)
                world.command_agent(world.population().agents().size() - 1, {10, -10});
            if (i == 700)
                world.select(world.population().agents()[2].body());
            if (i == 900)
                world.target_agents({0, -8});
        };
        for (; i < 120 * 90; ++i) {
            CAPTURE(i);
            if (i == 300) {
                std::stringstream text;
                scene.store(text);
                again.emplace(Simulation::restored(text));
            }
            act(scene);
            run(scene, 1);
            if (again) {
                act(*again);
                run(*again, 1);
                if (i % 30 == 0)
                    REQUIRE(again->fingerprint() == scene.fingerprint());
                if (i == 1100)
                    again.reset();
            }
            if (i % 10 == 0)
                require_sound(scene);
            const auto agents = scene.population().agents();
            const auto travellers = scene.rules().travellers();
            REQUIRE(agents.size() == travellers.size() + 2);
            REQUIRE(scene.bodies().moving_count() == agents.size() + 1);
            for (std::size_t at = 0; at < travellers.size(); ++at) {
                REQUIRE(agents[at + 2].body() == travellers[at].body);
                seen[travellers[at].rule].insert(key(travellers[at].body));
            }
            if (i > 1200 && travellers.empty())
                break;
        }
        CHECK(count(scene) == 2);
        CHECK(seen[0].size() == 18);
        CHECK(seen[1].size() == 10);
        CHECK(seen[2].size() == 4);
    }
}

TEST_CASE("a scene that is full of its own agents lets nobody in (#911)" * doctest::test_suite("long")) {
    auto layout = layout_with({});
    for (int row = 0; row < 20; ++row)
        for (int column = 0; column < 10; ++column)
            layout.homes.push_back({-2.f + 1.2f * float(column), -12.f + 1.2f * float(row)});
    auto rule = wave(1);
    rule.at = 0;
    layout.rules = {rule};
    auto full = scene_of(layout);
    run(full, 120);
    CHECK(count(full) == 200);
    layout.homes.pop_back();
    auto room = scene_of(layout);
    run(room, 1);
    CHECK(count(room) == 200);
}

TEST_CASE("each repeat enters on its own second while the tick rate changes, and none too many (#911)") {
    auto rule = wave(2, {{-21, -13}, {-13, 13}}, {{20, 0}});
    rule.at = 0.7f;
    rule.every = 1.013f;
    rule.times = 30;
    auto scene = scene_of(layout_with({rule}));
    scene.set_reciprocal_avoidance(false);
    std::set<BodyKey> seen;
    std::size_t groups = 0;
    double second = 0;
    for (int part = 0; part < 80; ++part) {
        const int rate = std::vector{60, 240, 120}[std::size_t(part % 3)];
        for (int i = 0; i < rate / 2; ++i) {
            run(scene, 1, 1.f / float(rate));
            for (const auto &traveller : scene.rules().travellers())
                seen.insert(key(traveller.body));
            if (seen.size() > 2 * groups) {
                CAPTURE(groups);
                CHECK(std::abs(second - (0.7 + double(groups) * 1.013)) < 0.6 / rate);
                ++groups;
                CHECK(seen.size() == 2 * groups);
            }
            second += 1.0 / rate;
        }
    }
    CHECK(groups == 30);
}

TEST_CASE("a rule far in the future never starts, and of two on one tick the earlier goes first (#911)") {
    const Vec2 spot{-19, 0};
    auto never = wave(1);
    never.at = std::numeric_limits<float>::max();
    never.every = std::numeric_limits<float>::max();
    auto later = wave(1, {spot, spot}, {{-8, 0}}), earlier = later;
    later.at = 0.502f;
    for (const int rate : {60, 120}) {
        CAPTURE(rate);
        auto scene = scene_of(layout_with({never, later, earlier}));
        run(scene, rate / 2 + 1, 1.f / float(rate));
        REQUIRE(count(scene) == 1);
        CHECK(scene.rules().travellers()[0].rule == 2);
        run(scene, 5 * rate, 1.f / float(rate));
        CHECK(std::ranges::none_of(scene.rules().travellers(),
                                   [](const Traveller &traveller) { return traveller.rule == 0; }));
    }
}

TEST_CASE("an agent that enters some ticks after another left starts a trail of its own (#911)") {
    const Vec2 spot{-19, 0};
    auto first = wave(1, {spot, spot}, {{-8, 0}});
    first.at = 0;
    const int left = ticks_until_gone(scene_of(layout_with({first})), 120 * 20);
    auto second = first;
    second.at = float(double(left + 3) / 120);
    auto scene = scene_of(layout_with({first, second}));
    AidTrails trails(3);
    const auto follow = [&] {
        trails.update(kinetra::AidedBodies::all, scene, 0,
                      [&](kinetra::BodyHandle body) { return scene.bodies().body(body).position; });
    };
    run(scene, left);
    follow();
    const auto before = scene.population().agents()[0].body();
    const Vec2 home = scene.population().agents()[0].home();
    run(scene, 8);
    follow();
    REQUIRE(count(scene) == 1);
    const auto after = scene.population().agents()[0].body();
    REQUIRE(after != before);
    REQUIRE(scene.population().agents()[0].home() == home);
    CHECK(trails.find(before) == nullptr);
    REQUIRE(trails.find(after) != nullptr);
    CHECK(trails.find(after)->points().size() == 1);
}

TEST_CASE("an entrance is refused outside the field and lets agents in across all of it (#911)") {
    const auto field = Simulation::scenario_area;
    for (const float radius : {0.45f, 0.001f})
        for (const kinetra::Aabb area : {kinetra::Aabb{{1e8f, 1e8f}, {2e8f, 2e8f}},
                                         {{-1e8f, -1e8f}, {1e8f, 1e8f}},
                                         {{-1e4f, 0}, {0, 0}},
                                         {{0, -1e4f}, {0, 0}},
                                         {{0, 0}, {1e4f, 0}},
                                         {{0, 0}, {0, 1e4f}},
                                         {{0, 0}, {field.max.x + 0.1f, 0}},
                                         {{-std::numeric_limits<float>::max(), 0}, {0, 0}}}) {
            CAPTURE(radius);
            CAPTURE(area.min.x);
            CAPTURE(area.max.x);
            auto layout = layout_with({wave(1, area)});
            layout.radius = radius;
            CHECK_THROWS_AS(scene_of(layout), std::invalid_argument);
        }
    auto layout = layout_with({wave(50, field)});
    layout.radius = 0.1f;
    auto scene = scene_of(layout);
    run(scene, 61);
    CHECK(count(scene) == 50);
}

TEST_CASE("an agent whose stop lies deep in a wall plans a route at most once a second (#911)") {
    auto layout = layout_with({wave(1, west, {{4, 0}})});
    layout.walls = {Wall::box({4, 0}, {4, 4})};
    auto scene = scene_of(layout);
    run(scene, 120 * 10);
    REQUIRE(count(scene) == 1);
    REQUIRE(position(scene, 0).x > -2);
    for (int second = 0; second < 5; ++second) {
        CAPTURE(second);
        const auto planned = scene.route_plans();
        run(scene, 120);
        CHECK(scene.route_plans() - planned <= 1);
    }
    CHECK(scene.route_plans() > 5);
    CHECK(count(scene) == 1);
}

TEST_CASE("an entrance of one column or row flush against an edge of the field lets its group in (#911)") {
    const auto field = Simulation::scenario_area;
    for (const float radius : {0.2f, 0.3f, 0.4f, 0.45f, 0.5f, 0.55f, 0.6f, 1.f}) {
        const float wide = 2 * radius;
        for (const kinetra::Aabb area : {kinetra::Aabb{{field.min.x, -4}, {field.min.x + wide, 4}},
                                         {{field.max.x - wide, -4}, {field.max.x, 4}},
                                         {{-4, field.min.y}, {4, field.min.y + wide}},
                                         {{-4, field.max.y - wide}, {4, field.max.y}}}) {
            CAPTURE(radius);
            CAPTURE(area.min.x);
            CAPTURE(area.min.y);
            auto layout = layout_with({wave(3, area, {{0, 0}})});
            layout.radius = radius;
            auto scene = scene_of(layout);
            run(scene, 61);
            REQUIRE(count(scene) == 3);
            for (const auto &agent : scene.population().agents())
                for (const auto &wall : scene.streamer().loaded()) {
                    const auto hit = kinetra::collide(scene.bodies().body(agent.body()), wall);
                    CHECK((!hit || hit->penetration <= 0.001f));
                }
        }
    }
}

TEST_CASE("an entrance that overlaps a wall lets agents in only at its free places (#911)") {
    const kinetra::Aabb column{{-20, -4}, {-19.1f, 4}};
    for (const auto &[top, places] : {std::pair{-0.56f, 4u}, {-0.54f, 3u}, {1.f, 2u}}) {
        CAPTURE(top);
        auto layout = layout_with({wave(7, column)});
        layout.walls = {Wall::box({-19.5f, (top - 5) / 2}, {1, (top + 5) / 2})};
        auto scene = scene_of(layout);
        run(scene, 61);
        CHECK(count(scene) == places);
        for (std::size_t i = 0; i < count(scene); ++i)
            CHECK(position(scene, i).y > top + 0.44f);
    }
}

TEST_CASE("an agent beside a group that has settled at its stop has reached it, whatever its rule (#911)") {
    const Vec2 end{10, 0};
    auto settled = wave(5, west, {end});
    settled.enter.leave = false;
    auto leaves = wave(1, west, {end}), passes = wave(1, west, {end, {-19, 12}});
    auto stays = wave(1, west, {end + Vec2{0.25f, 0}});
    stays.enter.leave = false;
    leaves.at = passes.at = stays.at = 30;
    auto layout = layout_with({});
    layout.walls = {Wall::box({7, 1.5f}, {4, 0.5f}), Wall::box({7, -1.5f}, {4, 0.5f}),
                    Wall::box({11, 0}, {0.4f, 2})};
    for (const auto &rule : {leaves, passes, stays}) {
        CAPTURE(rule.enter.stops.size());
        CAPTURE(rule.enter.leave);
        layout.rules = {settled, rule};
        auto scene = scene_of(layout);
        scene.set_reciprocal_avoidance(false);
        run(scene, 120 * 30 + 1);
        REQUIRE(count(scene) == 6);
        const auto waits = [&] {
            const auto travellers = scene.rules().travellers();
            return travellers.size() == 6 && travellers[5].next == 0 && !travellers[5].arrived;
        };
        float nearest = 100;
        for (int i = 0; i < 120 * 40 && waits(); ++i) {
            nearest = std::min(nearest, kinetra::distance(position(scene, 5), end));
            run(scene, 1);
        }
        CHECK_FALSE(waits());
        CHECK(nearest > 2);
        for (int i = 0; i < 120 * 20 && rule.enter.leave && count(scene) == 6; ++i)
            run(scene, 1);
        CHECK(count(scene) == (rule.enter.leave ? 5 : 6));
    }
}

TEST_CASE("an agent beside a group that has settled at another stop has not reached its own (#911)") {
    auto settled = wave(1, west, {{-1.5f, 0}});
    settled.enter.leave = false;
    auto other = wave(1, west, {{2.5f, 0}});
    other.at = 8;
    auto layout = layout_with({settled, other});
    layout.walls = {Wall::box({4, 0}, {4, 4})};
    auto scene = scene_of(layout);
    run(scene, 120 * 20);
    REQUIRE(count(scene) == 2);
    CHECK(scene.rules().travellers()[0].arrived);
    CHECK_FALSE(scene.rules().travellers()[1].arrived);
    CHECK(kinetra::distance(position(scene, 0), position(scene, 1)) < 3 * 0.45f);
}

TEST_CASE("waves that leave at a stop where another group has settled do not pile up (#911)" *
          doctest::test_suite("long")) {
    constexpr int rate = 60;
    auto settled = wave(20, {{-21, -5}, {-15, 5}}, {{0, 0}}), waves = wave(4, west, {{0, 0}});
    settled.enter.leave = false;
    waves.every = 4;
    auto scene = scene_of(layout_with({settled, waves}));
    std::map<BodyKey, int> entered;
    int longest = 0;
    for (int i = 0; i < rate * 100; ++i) {
        run(scene, 1, 1.f / rate);
        REQUIRE(count(scene) <= 60);
        for (const auto &traveller : scene.rules().travellers())
            if (traveller.rule == 1)
                longest = std::max(longest, i - entered.try_emplace(key(traveller.body), i).first->second);
    }
    CHECK(entered.size() == 100);
    CHECK(longest < rate * 60);
}

TEST_CASE("an agent of a wave plans anew when a script ends the passing plan it was in (#911)") {
    auto layout = layout_with({wave(1, {{-12, 0}, {-12, 0}}, {{12, 0}})});
    layout.homes = {{6, 0}};
    layout.script = ShuttlePlan{.stops = {{{-12, 0}, {6, 0}}}, .turn = Turn::alone};
    auto scene = scene_of(layout);
    scene.set_passing(true);
    for (int i = 0; i < 120 * 10 && scene.passing().plans().empty(); ++i)
        run(scene, 1);
    REQUIRE(scene.passing().plans().size() == 1);
    run(scene, 5);
    REQUIRE(scene.passing().plans().size() == 1);
    REQUIRE(scene.population().agents()[1].replan_in() > 0);
    scene.set_showcase(Showcase::follow({{{{6, 8}, {6, 0}}, 0, 0}}, {{0, {}}}, false));
    CHECK(scene.passing().plans().empty());
    CHECK(scene.population().agents()[0].goal() == Vec2{6, 8});
    CHECK(scene.population().agents()[1].goal() == Vec2{12, 0});
    CHECK(scene.population().agents()[1].replan_in() == 0);
}
