#include "demo/simulation.h"
#include "demo/testing/scenes.h"
#include "demo/world/rule_runner.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <numeric>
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

float depth_in(const Simulation &scene, kinetra::BodyHandle mover, const kinetra::Body &wall) {
    const auto hit = kinetra::collide(scene.bodies().body(mover), wall);
    return hit ? hit->penetration : 0;
}

float resting_depth(const Simulation &scene) {
    return 2 * scene.bodies().world().contact_settings.penetration_slop;
}

float deepest_in_walls(const Simulation &scene) {
    float deepest = 0;
    for (const auto mover : scene.bodies().movers())
        for (const auto &wall : scene.streamer().loaded())
            if (const auto hit = kinetra::collide(scene.bodies().body(mover), wall))
                deepest = std::max(deepest, hit->penetration);
    return deepest;
}

std::vector<bool> settled_after_close(SceneLayout layout, const std::vector<Vec2> &places) {
    layout.rules = {
        {.at = 0,
         .enter = {.agents = places.size(), .area = {{3, -1}, {6, 1}}, .stops = {{0.9f, 0}}, .leave = false}},
        opens("door", 0, 4)};
    auto settled = scene_of(layout);
    run(settled, 120 * 4);
    REQUIRE(door_open(settled));
    REQUIRE(count(settled) == places.size());
    std::vector<std::size_t> order(places.size());
    std::iota(order.begin(), order.end(), std::size_t{});
    std::vector<bool> first;
    do {
        auto scene = settled;
        for (std::size_t i = 0; i < places.size(); ++i) {
            const auto traveller = scene.rules().travellers()[order[i]];
            REQUIRE(traveller.arrived);
            scene.moving_body(traveller.body).position = places[i];
            scene.moving_body(traveller.body).velocity = {};
        }
        run(scene, 1);
        REQUIRE_FALSE(door_open(scene));
        std::vector<bool> arrived;
        for (const auto traveller : order)
            arrived.push_back(scene.rules().travellers()[traveller].arrived);
        if (first.empty())
            first = arrived;
        REQUIRE(arrived == first);
    } while (std::ranges::next_permutation(order).found);
    return first;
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

void require_agents_wait_for_the_door(bool flow_fields) {
    for (const bool passing : {false, true}) {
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

void require_stop_behind_a_door_waits_for_it(bool leave) {
    for (const Vec2 stop : {Vec2{0.9f, 0}, {1.3f, 0}, {0.9f, 1.5f}, {0.9f, -2.5f}}) {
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

void require_no_arrival_before_the_door(int rate, int seconds) {
    const Vec2 stop{2.4f, 0};
    auto settled = wave(12, {stop});
    settled.enter.leave = false;
    auto scene = scene_of(split_by_door({settled, opens("door", 1, 25), wave(8, {stop}, 24)}, 2, 0.05f));
    run(scene, rate * 27, 1.f / float(rate));
    REQUIRE_FALSE(door_open(scene));
    REQUIRE(count(scene) == 20);
    for (int i = 0; i < rate * seconds; ++i) {
        run(scene, 1, 1.f / float(rate));
        const auto travellers = scene.rules().travellers();
        REQUIRE(travellers.size() == 20);
        for (const auto &traveller : travellers)
            REQUIRE_FALSE((traveller.arrived && scene.bodies().body(traveller.body).position.x < 0));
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
    require_agents_wait_for_the_door(false);
}

TEST_CASE("agents on flow fields wait at a closed door and pass once it opens (#911)") {
    require_agents_wait_for_the_door(true);
}

TEST_CASE("a stop right behind a closed door is reached only once the door is open (#911)") {
    require_stop_behind_a_door_waits_for_it(true);
}

TEST_CASE("a group that stays settles right behind a closed door only once the door is open (#911)") {
    require_stop_behind_a_door_waits_for_it(false);
}

TEST_CASE("a group that settled behind a door does not take in the one that waits before it (#911)") {
    require_no_arrival_before_the_door(120, 20);
}

TEST_CASE("a group behind a door keeps out who waits before it for long, at 60 ticks a second (#911)") {
    require_no_arrival_before_the_door(60, 40);
}

TEST_CASE("a group behind a door keeps out who waits before it for long, at 120 ticks a second (#911)") {
    require_no_arrival_before_the_door(120, 40);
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

TEST_CASE("a door elsewhere unsettles nobody, whatever holds an agent at its stop (#911)") {
    SceneLayout layout;
    layout.radius = 0.45f;
    layout.walls = {Wall::box({0, 0}, {0.1f, 1.5f}), named(Wall::box({20, 12}, {0.5f, 0.5f}), "door")};
    const Vec2 sees_the_stop{0.6f, 1.9f}, beside_it{-0.6f, 1.7f}, beside_that{-0.7f, 0.6f},
        beside_nobody{-1.2f, -2.5f};
    CHECK(settled_after_close(layout, {sees_the_stop, beside_it, beside_that, beside_nobody}) ==
          std::vector{true, true, true, true});
    layout.walls[0].half_size.y = 14;
    const Vec2 without_a_way{-3, 6};
    CHECK(settled_after_close(layout, {{0.6f, 0}, without_a_way}) == std::vector{true, true});
}

TEST_CASE("a door that cuts settled agents off from their stop sends those again, and only those (#911)") {
    auto layout = split_by_door({}, 2, 0.1f);
    const Vec2 behind_the_door{0.6f, 2.4f}, sees_the_stop{-0.6f, 2.4f}, beside_it{-0.6f, 3.5f},
        beside_that{-0.6f, 4.6f}, beside_nobody{-3, 10};
    const std::vector places{behind_the_door, sees_the_stop, beside_it, beside_that, beside_nobody};
    CHECK(settled_after_close(layout, places) == std::vector{true, false, false, false, false});
    layout.walls.pop_back();
    CHECK(settled_after_close(layout, places) == std::vector{true, false, false, false, true});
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
                return depth_in(scene, mover, door.body) > resting_depth(scene);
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

TEST_CASE("a door closes on its tick behind whoever only leans on its face (#911)") {
    auto rule = opens("door", 6, 1);
    rule.every = 4;
    auto layout = split_by_door({rule});
    const auto closes_on_its_tick = [](Simulation &scene, kinetra::BodyHandle leaning) {
        const auto door = scene.rules().doors()[0].body;
        for (int i = 120 * 6; i < 120 * 16; ++i) {
            CAPTURE(i);
            REQUIRE(depth_in(scene, leaning, door) > 0);
            REQUIRE(depth_in(scene, leaning, door) <= resting_depth(scene));
            run(scene, 1);
            REQUIRE(door_open(scene) == (i % 480 >= 240 && i % 480 < 360));
        }
    };
    SUBCASE("the player") {
        layout.player = {-5, 0};
        auto scene = scene_of(layout);
        run(scene, 120 * 4, tick, {.direction = {1, 0}});
        run(scene, 120 * 2);
        closes_on_its_tick(scene, scene.bodies().player());
    }
    SUBCASE("a prop that fell against it") {
        layout.props = true;
        layout.walls[0] = Wall::box({0, 5}, {0.35f, 0.5f});
        auto scene = scene_of(layout);
        const auto prop = scene.bodies().movers()[1];
        scene.moving_body(prop).position = {-3, 0};
        scene.moving_body(prop).velocity = {};
        scene.moving_body(prop).angular_velocity = 0;
        scene.moving_body(prop).restitution = 0;
        scene.set_gravity({9.81f, 0});
        run(scene, 120 * 4);
        scene.set_gravity({});
        run(scene, 120 * 2);
        closes_on_its_tick(scene, prop);
    }
}

TEST_CASE("a door waits for a body that is deeper in it than bodies rest against a wall (#911)") {
    auto scene = scene_of(split_by_door({opens("door", 1, 1)}));
    run(scene, 180);
    REQUIRE(door_open(scene));
    const auto player = scene.bodies().player();
    const auto door = scene.rules().doors()[0].body;
    const float slop = scene.bodies().world().contact_settings.penetration_slop;
    const auto stands = [&](float depth) {
        scene.moving_body(player).position = {-0.35f - 0.65f + depth, 0};
        REQUIRE(depth_in(scene, player, door) == doctest::Approx(depth).epsilon(0.01));
        run(scene, 1);
        return door_open(scene);
    };
    run(scene, 60);
    for (const float slops : {20.f, 5.f, 3.f, 2.1f}) {
        CAPTURE(slops);
        CHECK(stands(slops * slop));
    }
    CHECK_FALSE(stands(1.5f * slop));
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

TEST_CASE("doors that open and close on one tick each keep their own place among the walls (#911)") {
    SceneLayout layout;
    layout.radius = 0.45f;
    layout.props = true;
    for (int i = 0; i < 5; ++i)
        layout.walls.push_back(named(Wall::box({-18 + 4 * float(i), -10}, {0.5f, 3}), std::to_string(i)));
    layout.walls[2] = named(Wall::circle({-10, -10}, 1.5f), "2");
    const auto alternating = [](std::string wall, float at) {
        auto rule = opens(std::move(wall), at, 1);
        rule.every = 2;
        return rule;
    };
    layout.rules = {alternating("3", 0), alternating("0", 1), alternating("2", 1), alternating("4", 0)};
    auto scene = scene_of(layout);
    for (int i = 0; i < 120 * 6; ++i) {
        CAPTURE(i);
        run(scene, 1);
        const bool even = i / 120 % 2 == 0;
        const auto doors = scene.rules().doors();
        REQUIRE(doors.size() == 4);
        for (const auto &door : doors)
            REQUIRE(door.open == ((door.name == "3" || door.name == "4") == even));
        require_walls_in_order(scene, layout);
    }
}

TEST_CASE("a door whose openings follow each other without a pause stays open (#911)") {
    auto whole = opens("door", 1, 1.1f);
    whole.every = 1.1f;
    whole.times = 3;
    const auto first = opens("door", 1, 1.5f), second = opens("door", 2.5f, 1.8f);
    for (const auto &rules : {std::vector{whole}, std::vector{first, second}}) {
        CAPTURE(rules.size());
        auto scene = scene_of(split_by_door(rules));
        run(scene, 120);
        REQUIRE_FALSE(door_open(scene));
        const auto before = scene.streamer().navigation_revision();
        for (int i = 120; i < 516; ++i) {
            CAPTURE(i);
            run(scene, 1);
            REQUIRE(door_open(scene));
        }
        CHECK(scene.streamer().navigation_revision() == before + 1);
        run(scene, 1);
        CHECK_FALSE(door_open(scene));
    }
}

TEST_CASE("a door keeps its seconds when the tick rate changes while it is open or closed (#911)") {
    auto rule = opens("door", 1, 1.5f);
    rule.every = 3;
    auto scene = scene_of(split_by_door({rule}));
    constexpr int rates[]{120, 50, 240, 33, 90};
    double elapsed = 0;
    int moves = 0;
    for (int i = 0; i < 1600; ++i) {
        const int rate = rates[std::size_t(i / 37) % std::size(rates)];
        CAPTURE(i);
        CAPTURE(elapsed);
        const bool before = door_open(scene);
        run(scene, 1, 1.f / float(rate));
        moves += before != door_open(scene);
        const double phase = std::fmod(elapsed - 1 + 3, 3);
        const double nearest = std::min({phase, std::abs(phase - 1.5), 3 - phase});
        if (nearest > 0.51 / rate)
            REQUIRE(door_open(scene) == (elapsed > 1 && phase < 1.5));
        elapsed += 1.0 / rate;
    }
    CHECK(moves >= 10);
}

TEST_CASE("a door that opens at the start is open from the first tick, for one tick at the least (#911)") {
    auto scene = scene_of(split_by_door({opens("door", 0, 1), opens("door", 2, 0.0001f)}));
    CHECK_FALSE(door_open(scene));
    for (int i = 0; i < 360; ++i) {
        CAPTURE(i);
        run(scene, 1);
        REQUIRE(door_open(scene) == (i < 120 || i == 240));
    }
}

TEST_CASE("a prop that rests on a door falls once it opens (#911)") {
    SceneLayout layout;
    layout.props = true;
    layout.walls = {named(Wall::box({-12, 3}, {2, 0.35f}), "floor")};
    layout.rules = {opens("floor", 6, 2)};
    auto scene = scene_of(layout);
    scene.set_gravity({0, -9.81f});
    const auto prop = scene.bodies().movers()[1];
    scene.moving_body(prop).restitution = 0;
    scene.moving_body(prop).angular_velocity = 0;
    run(scene, 120 * 6);
    REQUIRE_FALSE(door_open(scene));
    const float rests = scene.bodies().body(prop).position.y;
    REQUIRE(rests == doctest::Approx(4.2f).epsilon(0.02));
    run(scene, 40);
    REQUIRE(door_open(scene));
    CHECK(rests - scene.bodies().body(prop).position.y == doctest::Approx(9.81f / 18).epsilon(0.04));
}

TEST_CASE("agents under way take the way that is open from the moment a door moves (#911)") {
    const auto after_move = [](float opens_at, float seconds) {
        auto layout = split_by_door({wave(4, {{12, 0}}), opens("door", opens_at, seconds)});
        layout.walls.pop_back();
        layout.walls.push_back(Wall::box({0, -6}, {0.35f, 4}));
        auto scene = scene_of(layout);
        run(scene, 120 * 3);
        REQUIRE(count(scene) == 4);
        const auto planned_length = [&] {
            float length = 0;
            Vec2 from = position(scene, 0);
            for (const auto point : scene.population().agents()[0].route()) {
                length += kinetra::distance(from, point);
                from = point;
            }
            return length;
        };
        const bool open = door_open(scene);
        const float before = planned_length();
        run(scene, 2);
        REQUIRE(door_open(scene) != open);
        const float change = planned_length() - before;
        for (int i = 0; i < 120 * 10; ++i) {
            run(scene, 1);
            REQUIRE(deepest_in_walls(scene) <= demo::testing::max_penetration);
        }
        CHECK(count(scene) == 0);
        return change;
    };
    CHECK(after_move(0, 3) > 3);
    CHECK(after_move(3, 20) < -3);
}

TEST_CASE("a passing plan ends when a door moves, and both agents still arrive (#911)") {
    auto layout = split_by_door({opens("door", 3000, 1)});
    layout.walls.erase(layout.walls.begin());
    layout.homes = {{-10, 9}, {10, 9}};
    const auto two = [&] {
        auto scene = scene_of(layout);
        scene.set_passing(true);
        run(scene, 1);
        scene.command_agent(0, {10, 9});
        scene.command_agent(1, {-10, 9});
        return scene;
    };
    auto undisturbed = two();
    int formed = 0;
    while (undisturbed.passing().plans().empty()) {
        REQUIRE(++formed < 120 * 20);
        run(undisturbed, 1);
    }
    run(undisturbed, 21);
    REQUIRE(undisturbed.passing().plans().size() == 1);
    const auto plan = undisturbed.passing().plans()[0].id;

    layout.rules[0].at = float(formed + 21) / 120;
    auto scene = two();
    run(scene, formed + 20);
    REQUIRE_FALSE(door_open(scene));
    REQUIRE(scene.passing().plans().size() == 1);
    REQUIRE(scene.passing().plans()[0].id == plan);
    run(scene, 1);
    REQUIRE(door_open(scene));
    for (const auto &now : scene.passing().plans())
        CHECK(now.id != plan);
    std::vector<float> nearest(2, 20);
    for (int i = 0; i < 120 * 10; ++i) {
        run(scene, 1);
        nearest[0] = std::min(nearest[0], kinetra::distance(position(scene, 0), {10, 9}));
        nearest[1] = std::min(nearest[1], kinetra::distance(position(scene, 1), {-10, 9}));
    }
    CHECK(nearest[0] < 0.5f);
    CHECK(nearest[1] < 0.5f);
}

TEST_CASE("a group whose entrance lies in a doorway enters while the door is open and holds it (#911)") {
    auto group = wave(2, {{12, 0}}, 0);
    group.enter.area = {{-0.2f, -1.5f}, {0.2f, 1.5f}};
    auto scene = scene_of(split_by_door({group, opens("door", 2, 0.25f)}));
    run(scene, 240);
    REQUIRE(count(scene) == 0);
    run(scene, 1);
    REQUIRE(door_open(scene));
    REQUIRE(count(scene) == 2);
    bool closed = false;
    for (int i = 0; i < 120 * 10; ++i) {
        run(scene, 1);
        REQUIRE(deepest_in_walls(scene) <= demo::testing::max_penetration);
        closed = closed || !door_open(scene);
    }
    CHECK(closed);
    CHECK(count(scene) == 0);
}

TEST_CASE("placing the agents by code leaves a door as it is and ends its rule (#911)") {
    for (const bool open : {false, true}) {
        CAPTURE(open);
        auto layout = split_by_door({opens("door", 1, 1)});
        layout.homes = {{-5, 0}};
        auto scene = scene_of(layout);
        run(scene, open ? 150 : 60);
        REQUIRE(door_open(scene) == open);
        const auto walls = scene.streamer().loaded().size();
        scene.place_agents(scene.bodies().movers().subspan(1), 7);
        run(scene, 120 * 3);
        CHECK(scene.rules().doors().empty());
        CHECK(scene.streamer().loaded().size() == walls);
        CHECK(scene.streamer().navigation().path({-3, 0}, {3, 0}).empty() != open);
    }
}

TEST_CASE("a stop on this side of a door is reached whether the door is open or closed (#911)") {
    for (const float at : {0.f, 100.f}) {
        CAPTURE(at);
        auto scene = scene_of(split_by_door({wave(3, {{-3, 0}, {-3, 6}, {-12, 6}}), opens("door", at, 100)}));
        run(scene, 120 * 25);
        CHECK(count(scene) == 0);
    }
}

TEST_CASE("an agent beside a wall has not reached the stop behind it, be it a door or not (#911)") {
    for (const float height : {0.f, 9.f}) {
        CAPTURE(height);
        auto scene = scene_of(
            split_by_door({wave(1, {{-4, height}, {0.9f, height}, {-12, 6}}), opens("door", 40, 30)}));
        run(scene, 120 * 20);
        REQUIRE(count(scene) == 1);
        const auto body = scene.rules().travellers()[0].body;
        scene.moving_body(body).position = {-0.9f, height};
        for (int i = 0; i < 10; ++i) {
            run(scene, 1);
            REQUIRE(kinetra::distance(position(scene, 0), {0.9f, height}) < 1.9f);
            REQUIRE(scene.rules().travellers()[0].next == 1);
        }
        run(scene, 120 * 18);
        REQUIRE(scene.rules().travellers()[0].next == 1);
        run(scene, 120 * 25);
        CHECK(count(scene) == 0);
    }
}

TEST_CASE("agents that a script or the player sends through a door wait for it and go on (#911)") {
    auto layout = split_by_door({opens("door", 12, 12)});
    layout.homes = {{-5, 0}};
    SUBCASE("the script") {
        layout.script = ShuttlePlan{.stops = {{{5, 0}, {5, 3}}}, .turn = Turn::alone, .pause = 1};
        auto scene = scene_of(layout);
        run(scene, 120 * 12);
        REQUIRE(position(scene, 0).x < -0.8f);
        run(scene, 120 * 11);
        CHECK(position(scene, 0).x > 0.8f);
    }
    SUBCASE("the player") {
        auto scene = scene_of(layout);
        run(scene, 1);
        scene.command_agent(0, {5, 0});
        run(scene, 120 * 12 - 1);
        REQUIRE(position(scene, 0).x < -0.8f);
        float nearest = 10;
        for (int i = 0; i < 120 * 6; ++i) {
            run(scene, 1);
            nearest = std::min(nearest, kinetra::distance(position(scene, 0), {5, 0}));
        }
        CHECK(nearest < 0.5f);
    }
}

TEST_CASE("waves both ways through doors lose nobody, stay out of the walls and repeat bit for bit (#911)" *
          doctest::test_suite("long")) {
    auto layout = split_by_door({});
    layout.walls.push_back(named(Wall::circle({6, 0}, 1.5f), "round"));
    auto east = wave(8, {{-6, 0}, {18, 2}}), back = wave(6, {{6, -4}, {-18, -4}}, 2);
    back.enter.area = {{17, -3}, {21, 3}};
    auto door = opens("door", 3, 4), round = opens("round", 2, 3);
    east.every = 9;
    east.times = back.times = 4;
    back.every = 8;
    door.every = 7;
    round.every = 5;
    layout.rules = {east, door, back, round};
    for (const bool flow_fields : {false, true}) {
        CAPTURE(flow_fields);
        auto first = scene_of(layout), second = scene_of(layout);
        for (auto *scene : {&first, &second}) {
            scene->set_passing(true);
            scene->tuning().paths.flow_fields = flow_fields;
        }
        std::size_t most = 0;
        for (int i = 0; i < 120 * 90; ++i) {
            CAPTURE(i);
            run(first, 1);
            run(second, 1);
            demo::testing::require_crowd_invariants(first, i);
            REQUIRE(deepest_in_walls(first) <= demo::testing::max_penetration);
            if (i % 60 == 0)
                REQUIRE(first.fingerprint() == second.fingerprint());
            const int since = i % 840;
            if (since >= 360)
                REQUIRE(door_open(first));
            most = std::max(most, count(first));
        }
        CHECK(first.fingerprint() == second.fingerprint());
        CHECK(most > 8);
        CHECK(count(first) == 0);
    }
}

TEST_CASE("the time until the next group is the same at every tick rate and ends with the last one (#911)") {
    auto rule = wave(4, {{20, 0}}, 0);
    rule.every = 2.5f;
    rule.times = 2;
    auto once = wave(2, {{20, 0}}, 1);
    auto scene = scene_of(split_by_door({rule, once}));
    for (const double rate : {30.0, 120.0, 1000.0}) {
        REQUIRE(scene.rules().next_group(0, rate));
        CHECK(scene.rules().next_group(0, rate)->seconds == 0);
        CHECK(scene.rules().next_group(0, rate)->agents == 4);
        CHECK(scene.rules().next_group(1, rate)->seconds == doctest::Approx(1));
        CHECK(scene.rules().next_group(1, rate)->agents == 2);
    }
    run(scene, 90);
    for (const double rate : {60.0, 120.0, 1000.0}) {
        CHECK(scene.rules().next_group(0, rate)->seconds == doctest::Approx(1.75));
        CHECK(scene.rules().next_group(1, rate)->seconds == doctest::Approx(0.25));
    }
    run(scene, 60);
    CHECK_FALSE(scene.rules().next_group(1, 120));
    REQUIRE(scene.rules().next_group(0, 120));
    run(scene, 160);
    CHECK_FALSE(scene.rules().next_group(0, 120));
    CHECK_THROWS_AS(scene.rules().next_group(2, 120), std::out_of_range);
}
