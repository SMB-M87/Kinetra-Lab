#include "demo/simulation.h"
#include "demo/testing/scenes.h"
#include "demo/world/rule_runner.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace demo;
using demo::testing::player_position;
using demo::testing::position;
using demo::testing::tick;
using kinetra::Vec2;

namespace {

constexpr kinetra::Aabb west{{-21, -3}, {-17, 3}};

RulePlan opens(std::string wall, float at, float seconds) {
    return {.at = at, .open = OpenPlan{std::move(wall), seconds}};
}

RulePlan wave(std::size_t agents, std::vector<Vec2> stops, float at = 0.5f) {
    return {.at = at, .enter = {.agents = agents, .area = west, .stops = std::move(stops)}};
}

Wall named(Wall wall, std::string name) {
    wall.name = std::move(name);
    return wall;
}

SceneLayout split_by_door(std::vector<RulePlan> rules, float half_door = 2, float thin = 0.35f) {
    const float half_wall = (14 - half_door) / 2;
    SceneLayout layout;
    layout.radius = 0.45f;
    layout.walls = {Wall::box({0, half_door + half_wall}, {thin, half_wall}),
                    named(Wall::box({0, 0}, {thin, half_door}), "door"),
                    Wall::box({0, -half_door - half_wall}, {thin, half_wall})};
    layout.rules = std::move(rules);
    return layout;
}

Simulation scene_of(const SceneLayout &layout) {
    return Simulation(layout, 7, "Doors");
}

std::size_t count(const Simulation &scene) {
    return scene.population().agents().size();
}

void run(Simulation &scene, int ticks, float dt = tick, const PlayerControl &control = {}) {
    for (int i = 0; i < ticks; ++i)
        scene.update(dt, control);
}

bool door_open(const Simulation &scene, std::size_t door = 0) {
    return scene.rules().doors()[door].open;
}

float deepest_in_walls(const Simulation &scene) {
    float deepest = 0;
    for (const auto mover : scene.bodies().movers())
        for (const auto &wall : scene.streamer().loaded())
            if (const auto hit = kinetra::collide(scene.bodies().body(mover), wall))
                deepest = std::max(deepest, hit->penetration);
    return deepest;
}

void require_walls_in_order(const Simulation &scene, const SceneLayout &layout) {
    auto expected = scene_walls(layout);
    const auto doors = scene.rules().doors();
    for (std::size_t i = doors.size(); i-- > 0;)
        if (doors[i].open)
            expected.erase(expected.begin() + std::ptrdiff_t(doors[i].wall));
    const auto loaded = scene.streamer().loaded();
    REQUIRE(loaded.size() == expected.size());
    REQUIRE(scene.bodies().world().bodies().size() == expected.size() + scene.bodies().moving_count());
    for (std::size_t i = 0; i < loaded.size(); ++i) {
        REQUIRE(loaded[i].position == expected[i].position);
        REQUIRE(scene.bodies().body(scene.streamer().handles()[i]).position == expected[i].position);
    }
}

}

TEST_CASE("a door is a wall until its rule opens it, for as long as the rule says, at any tick rate (#911)") {
    auto rule = opens("door", 1, 0.5f);
    rule.every = 2;
    rule.times = 2;
    const auto layout = split_by_door({rule});
    for (const int rate : {60, 120, 240}) {
        CAPTURE(rate);
        auto scene = scene_of(layout);
        CHECK(scene.streamer().navigation().path({-3, 0}, {3, 0}).empty());
        for (int i = 0; i < rate * 6; ++i) {
            CAPTURE(i);
            run(scene, 1, 1.f / float(rate));
            const bool open = (i >= rate && i < rate * 3 / 2) || (i >= rate * 3 && i < rate * 7 / 2);
            REQUIRE(door_open(scene) == open);
            require_walls_in_order(scene, layout);
            REQUIRE(scene.streamer().navigation().path({-3, 0}, {3, 0}).empty() != open);
        }
    }
}

TEST_CASE("two rules on one door keep it open while either runs (#911)") {
    auto scene = scene_of(split_by_door({opens("door", 1, 2), opens("door", 2, 3), opens("door", 5, 1)}));
    run(scene, 120);
    CHECK_FALSE(door_open(scene));
    const auto before = scene.streamer().navigation_revision();
    for (int i = 0; i < 120 * 5; ++i) {
        run(scene, 1);
        REQUIRE(door_open(scene));
    }
    CHECK(scene.streamer().navigation_revision() == before + 1);
    run(scene, 1);
    CHECK_FALSE(door_open(scene));
}

TEST_CASE("the walls keep their order whichever doors are open (#911)") {
    SceneLayout layout;
    layout.radius = 0.45f;
    for (int i = 0; i < 6; ++i)
        layout.walls.push_back(named(Wall::box({-10 + 4 * float(i), 0}, {0.5f, 3}), std::to_string(i)));
    layout.rules = {opens("4", 1, 4), opens("0", 2, 4), opens("3", 2, 1), opens("1", 2.5f, 1)};
    auto scene = scene_of(layout);
    REQUIRE(scene.rules().doors().size() == 4);
    std::size_t most = 0;
    for (int i = 0; i < 120 * 7; ++i) {
        run(scene, 1);
        require_walls_in_order(scene, layout);
        most = std::max(most, std::size_t(std::ranges::count(scene.rules().doors(), true, &Door::open)));
    }
    CHECK(most == 4);
    CHECK(std::ranges::none_of(scene.rules().doors(), &Door::open));
}

TEST_CASE("a named wall that no rule opens is a wall as any other (#911)") {
    auto plain = split_by_door({wave(6, {{-10, 0}, {-10, 6}})});
    auto with_names = plain;
    plain.walls[1].name.clear();
    auto first = scene_of(plain), second = scene_of(with_names);
    CHECK(second.rules().doors().empty());
    for (int i = 0; i < 120 * 8; ++i) {
        run(first, 1);
        run(second, 1);
        REQUIRE(first.fingerprint() == second.fingerprint());
    }
}

TEST_CASE("agents wait at a closed door without pressing against it and pass once it opens (#911)") {
    for (const bool flow_fields : {false, true})
        for (const bool passing : {false, true}) {
            CAPTURE(flow_fields);
            CAPTURE(passing);
            auto scene = scene_of(split_by_door({wave(8, {{-4, 0}, {12, 0}}), opens("door", 40, 20)}));
            scene.tuning().paths.flow_fields = flow_fields;
            scene.set_passing(passing);
            run(scene, 120 * 25);
            REQUIRE(count(scene) == 8);
            std::vector<Vec2> waiting;
            for (std::size_t i = 0; i < 8; ++i)
                waiting.push_back(position(scene, i));
            for (int i = 0; i < 120 * 15; ++i) {
                run(scene, 1);
                REQUIRE(deepest_in_walls(scene) <= 0);
            }
            REQUIRE(count(scene) == 8);
            for (std::size_t i = 0; i < 8; ++i) {
                CHECK(position(scene, i).x < -0.8f);
                CHECK(kinetra::distance(position(scene, i), waiting[i]) < 0.5f);
            }
            run(scene, 120 * 18);
            CHECK(count(scene) == 0);
        }
}

TEST_CASE("a stop right behind a closed door is reached only once the door is open (#911)") {
    for (const bool leave : {true, false})
        for (const Vec2 stop : {Vec2{0.9f, 0}, {1.3f, 0}, {0.9f, 1.5f}, {0.9f, -2.5f}}) {
            CAPTURE(leave);
            CAPTURE(stop.x);
            CAPTURE(stop.y);
            auto group = wave(3, {stop});
            group.enter.leave = leave;
            auto scene = scene_of(split_by_door({group, opens("door", 40, 40)}, 1.5f));
            for (int i = 0; i < 120 * 40; ++i) {
                run(scene, 1);
                for (const auto &traveller : scene.rules().travellers())
                    REQUIRE_FALSE(traveller.arrived);
            }
            CHECK(count(scene) == 3);
            run(scene, 120 * 38);
            if (leave)
                CHECK(count(scene) == 0);
            else
                CHECK(std::ranges::count(scene.rules().travellers(), true, &Traveller::arrived) >= 2);
        }
}

TEST_CASE("a group that settled behind a door does not take in the one that waits before it (#911)") {
    const Vec2 stop{2.4f, 0};
    auto settled = wave(12, {stop});
    settled.enter.leave = false;
    auto scene = scene_of(split_by_door({settled, opens("door", 1, 25), wave(8, {stop}, 24)}, 2, 0.05f));
    run(scene, 120 * 27);
    REQUIRE_FALSE(door_open(scene));
    REQUIRE(count(scene) == 20);
    for (int i = 0; i < 120 * 40; ++i) {
        run(scene, 1);
        const auto travellers = scene.rules().travellers();
        REQUIRE(travellers.size() == 20);
        for (const auto &traveller : travellers)
            REQUIRE_FALSE((traveller.arrived && scene.bodies().body(traveller.body).position.x < 0));
    }
}

TEST_CASE("who settled before a door that closes behind its stop waits there for the door (#911)") {
    auto group = wave(1, {{0.9f, 0}});
    group.enter.leave = false;
    auto scene = scene_of(split_by_door({group, opens("door", 1, 9), opens("door", 14, 9)}));
    run(scene, 120 * 9);
    REQUIRE(scene.rules().travellers()[0].arrived);
    run(scene, 120);
    REQUIRE(scene.rules().travellers()[0].arrived);
    scene.moving_body(scene.rules().travellers()[0].body).position = {-0.9f, 0};
    run(scene, 1);
    REQUIRE_FALSE(door_open(scene));
    CHECK_FALSE(scene.rules().travellers()[0].arrived);
    run(scene, 120 * 3);
    CHECK_FALSE(scene.rules().travellers()[0].arrived);
    run(scene, 120 * 7);
    CHECK(scene.rules().travellers()[0].arrived);
    CHECK(position(scene, 0).x > 0);
}

TEST_CASE("an agent takes another way round a closed door when there is one (#911)") {
    auto layout = split_by_door({wave(3, {{12, 0}}), opens("door", 100, 1)});
    layout.walls.pop_back();
    auto scene = scene_of(layout);
    run(scene, 120 * 25);
    CHECK(count(scene) == 0);
}

TEST_CASE(
    "a door that should close waits for whoever stands in it and closes on the first free tick (#911)") {
    const auto closes_after = [](Simulation &scene, auto leave_door) {
        run(scene, 120 * 4);
        REQUIRE(door_open(scene));
        REQUIRE(scene.streamer().loaded().size() == 6);
        bool open = true;
        for (int i = 0; i < 120 * 20 && open; ++i) {
            leave_door(scene);
            const auto &door = scene.rules().doors()[0];
            const bool stands = std::ranges::any_of(scene.bodies().movers(), [&](kinetra::BodyHandle mover) {
                const auto hit = kinetra::collide(scene.bodies().body(mover), door.body);
                return hit && hit->penetration > 0;
            });
            run(scene, 1);
            open = door_open(scene);
            REQUIRE(open == stands);
            REQUIRE(deepest_in_walls(scene) <= demo::testing::max_penetration);
        }
        CHECK_FALSE(open);
    };
    SUBCASE("the player") {
        auto scene = scene_of(split_by_door({opens("door", 1, 1)}));
        run(scene, 180);
        scene.see(Simulation::scenario_area);
        REQUIRE(scene.teleport({0, 0}));
        closes_after(scene, [](Simulation &at) { run(at, 1, tick, {.direction = {1, 0}}); });
    }
    SUBCASE("an agent") {
        auto layout = split_by_door({opens("door", 1, 5)});
        layout.homes = {{-5, 0}};
        layout.script = ShuttlePlan{.stops = {{{0, 0}, {-5, 0}}}, .turn = Turn::alone, .pause = 3};
        auto scene = scene_of(layout);
        run(scene, 121);
        closes_after(scene, [](Simulation &) {});
    }
    SUBCASE("a prop") {
        auto layout = split_by_door({opens("door", 1, 1)});
        layout.walls[1].center.y = 12;
        layout.walls[1].half_size.y = 1.9f;
        layout.walls[0] = Wall::box({0, 5}, {0.35f, 0.5f});
        layout.props = true;
        auto propped = scene_of(layout);
        run(propped, 180);
        REQUIRE(door_open(propped));
        const auto prop = propped.bodies().movers()[1];
        propped.moving_body(prop).position = {0, 12};
        propped.moving_body(prop).velocity = {};
        run(propped, 120 * 2);
        CHECK(door_open(propped));
        propped.moving_body(prop).position = {6, 12};
        run(propped, 1);
        CHECK_FALSE(door_open(propped));
    }
}

TEST_CASE("the player's walk is planned anew when a door closes or opens (#911)") {
    auto layout = split_by_door({opens("door", 1, 1), opens("door", 8, 4)});
    layout.player = {-12, 0};
    auto scene = scene_of(layout);
    run(scene, 121);
    REQUIRE(scene.walk_to({12, 0}));
    REQUIRE_FALSE(scene.walker().route().empty());
    run(scene, 121);
    REQUIRE_FALSE(door_open(scene));
    CHECK(scene.walker().walking());
    CHECK(scene.walker().route().empty());
    run(scene, 120 * 2);
    const auto waits = player_position(scene);
    run(scene, 120 * 3);
    CHECK(kinetra::distance(player_position(scene), waits) < 0.1f);
    run(scene, 120 * 10);
    CHECK(kinetra::distance(player_position(scene), {12, 0}) < 0.5f);
}

TEST_CASE("a layout refuses doors that cannot work (#911)") {
    const auto refused = [](auto change) {
        auto layout = split_by_door({opens("door", 1, 2)});
        CHECK_NOTHROW(scene_of(layout));
        change(layout);
        CHECK_THROWS_AS(scene_of(layout), std::invalid_argument);
    };
    refused([](SceneLayout &layout) { layout.rules[0].open->wall = "gate"; });
    refused([](SceneLayout &layout) { layout.rules[0].open->wall = ""; });
    refused([](SceneLayout &layout) { layout.walls[0].name = "door"; });
    refused([](SceneLayout &layout) { layout.rules[0].open->seconds = 0; });
    refused([](SceneLayout &layout) { layout.rules[0].open->seconds = -1; });
    refused(
        [](SceneLayout &layout) { layout.rules[0].open->seconds = std::numeric_limits<float>::infinity(); });
    refused([](SceneLayout &layout) { layout.rules[0].every = 1.5f; });
    refused([](SceneLayout &layout) { layout.rules[0].enter = wave(1, {{0, 0}}).enter; });
    refused([](SceneLayout &layout) { layout.rules[0].open.reset(); });
}

TEST_CASE("the rules tell how long until the next group enters and how large it is (#911)") {
    auto rule = wave(3, {{20, 0}}, 1);
    rule.every = 2;
    rule.times = 2;
    auto scene = scene_of(split_by_door({rule, opens("door", 1, 2)}));
    const auto next = [&](double rate) { return scene.rules().next_group(0, rate); };
    for (const double seconds : {1.0, 3.0}) {
        CAPTURE(seconds);
        for (double at = seconds - 1; at < seconds; at += 0.25) {
            REQUIRE(next(120));
            CHECK(next(120)->seconds == doctest::Approx(seconds - at).epsilon(0.001));
            CHECK(next(120)->agents == 3);
            run(scene, 30);
        }
        REQUIRE(next(120));
        CHECK(next(120)->seconds == doctest::Approx(0).epsilon(0.001));
        run(scene, 1);
        if (seconds < 3)
            CHECK(next(120)->seconds == doctest::Approx(2).epsilon(0.01));
        run(scene, 119);
    }
    CHECK_FALSE(next(120));
    CHECK_FALSE(scene.rules().next_group(1, 120));
}
