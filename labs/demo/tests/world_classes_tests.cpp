#include "demo/input/commands.h"
#include "demo/simulation.h"
#include "demo/testing/smoothed_paths.h"
#include "demo/world/agent.h"
#include "demo/world/body_store.h"
#include "demo/world/flow_fields.h"
#include "demo/world/motion_aids.h"
#include "demo/world/passing_adapter.h"
#include "demo/world/player_walker.h"
#include "demo/world/population.h"
#include "demo/world/route.h"
#include "demo/world/selection.h"
#include "demo/world/showcase.h"
#include "demo/world/showcase_runner.h"
#include "demo/world/terrain_streamer.h"
#include "demo/world/tick.h"
#include "demo/world/tuning.h"

#include <kinetra/simulation/path_smoothing.h>
#include <kinetra/simulation/state_text.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <limits>
#include <new>
#include <numbers>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
std::atomic<std::size_t> allocations{};
}

[[gnu::noinline]] void *operator new(std::size_t size, const std::nothrow_t &) noexcept {
    ++allocations;
    return std::malloc(size > 0 ? size : 1);
}
[[gnu::noinline]] void *operator new(std::size_t size) {
    if (void *memory = operator new(size, std::nothrow))
        return memory;
    throw std::bad_alloc{};
}
[[gnu::noinline]] void *operator new[](std::size_t size, const std::nothrow_t &) noexcept {
    return operator new(size, std::nothrow);
}
[[gnu::noinline]] void *operator new[](std::size_t size) {
    return operator new(size);
}
[[gnu::noinline]] void operator delete(void *memory) noexcept {
    std::free(memory);
}
[[gnu::noinline]] void operator delete(void *memory, std::size_t) noexcept {
    std::free(memory);
}
[[gnu::noinline]] void operator delete(void *memory, const std::nothrow_t &) noexcept {
    std::free(memory);
}
[[gnu::noinline]] void operator delete[](void *memory) noexcept {
    std::free(memory);
}
[[gnu::noinline]] void operator delete[](void *memory, std::size_t) noexcept {
    std::free(memory);
}
[[gnu::noinline]] void operator delete[](void *memory, const std::nothrow_t &) noexcept {
    std::free(memory);
}

namespace {
using demo::BodyStore;
using demo::PlayerControl;
using demo::PlayerWalker;
using demo::Population;
using demo::Selection;
using demo::SteeringRecord;
using demo::TerrainStreamer;
using kinetra::Body;
using kinetra::Vec2;

Body at(float x) {
    Body body;
    body.position = {x, 0};
    return body;
}

std::vector<float> xs(const BodyStore &store) {
    std::vector<float> result;
    for (const auto &body : store.world().bodies())
        result.push_back(body.position.x);
    return result;
}

std::vector<float> mover_xs(const BodyStore &store) {
    std::vector<float> result;
    for (const auto mover : store.movers())
        result.push_back(store.body(mover).position.x);
    return result;
}

Vec2 direction_of(const demo::FlowGuide &guide, Vec2 position) {
    return guide.field->marched(*guide.raster, guide.origin).direction(position - guide.origin);
}
}

TEST_CASE("a body store names its movers and its terrain by handles and keeps the movers' order") {
    BodyStore store;
    const auto first = store.add_mover(at(0));
    const auto player = store.add_mover(at(1));
    store.set_player(player);
    const auto wall = store.insert_terrain(at(10));
    const auto later = store.add_mover(at(2));
    CHECK(store.moving_count() == 3);
    CHECK(store.player() == player);
    CHECK(xs(store) == std::vector<float>{0, 1, 10, 2});
    CHECK(mover_xs(store) == std::vector<float>{0, 1, 2});
    CHECK(store.mover_index(first) == 0);
    CHECK(store.mover_index(later) == 2);
    CHECK(store.moves(later));
    CHECK_FALSE(store.moves(wall));
    CHECK_FALSE(store.moves(kinetra::BodyHandle{}));
    CHECK(store.moving_body(player).position.x == 1);
    CHECK_THROWS_AS(store.moving_body(wall), std::out_of_range);
    CHECK_THROWS_AS(store.mover_index(wall), std::out_of_range);
    CHECK(store.body(wall).position.x == 10);
    CHECK_THROWS_AS(store.set_player(wall), std::invalid_argument);
    CHECK_THROWS_AS(store.remove_terrain(first), std::invalid_argument);
    CHECK(store.player() == player);
}

TEST_CASE("a body store evicts movers by swap-remove and keeps every other handle and the movers' order") {
    BodyStore store;
    std::vector<kinetra::BodyHandle> movers;
    for (float x : {0.f, 1.f, 2.f, 3.f})
        movers.push_back(store.add_mover(at(x)));
    store.set_player(movers[2]);
    const auto wall = store.insert_terrain(at(10));
    store.set_gravity({0, -2});

    store.evict(std::vector{movers[0], movers[3]});
    CHECK(store.moving_count() == 2);
    CHECK(mover_xs(store) == std::vector<float>{1, 2});
    CHECK(store.mover_index(movers[1]) == 0);
    CHECK(store.mover_index(movers[2]) == 1);
    CHECK(store.player() == movers[2]);
    CHECK_FALSE(store.world().contains(movers[0]));
    CHECK_FALSE(store.world().contains(movers[3]));
    CHECK(store.body(wall).position.x == 10);
    CHECK(xs(store) == std::vector<float>{10, 1, 2});
    CHECK(store.world().gravity == Vec2{0, -2});

    CHECK_THROWS_AS(store.evict(std::vector{movers[2]}), std::invalid_argument);
    CHECK_THROWS_AS(store.evict(std::vector{wall}), std::invalid_argument);
    CHECK_THROWS_AS(store.evict(std::vector{movers[0]}), std::invalid_argument);
    CHECK_THROWS_AS(store.evict(std::vector{movers[1], movers[1]}), std::invalid_argument);
    CHECK(xs(store) == std::vector<float>{10, 1, 2});

    const auto added = store.add_mover(at(5));
    CHECK(store.mover_index(added) == 2);
    store.remove_terrain(wall);
    CHECK(xs(store) == std::vector<float>{5, 1, 2});
    CHECK(mover_xs(store) == std::vector<float>{1, 2, 5});
}

TEST_CASE("a body store's arrange replaces every body, and every earlier handle names none") {
    BodyStore store;
    const auto old = store.add_mover(at(0));
    store.insert_terrain(at(9));
    const std::vector movers{at(1), at(2), at(3)};
    CHECK_THROWS_AS(store.arrange(movers, 3), std::invalid_argument);
    CHECK(xs(store) == std::vector<float>{0, 9});
    store.arrange(movers, 2);
    CHECK(store.moving_count() == 3);
    CHECK(store.player() == store.movers()[2]);
    CHECK(xs(store) == std::vector<float>{1, 2, 3});
    CHECK_FALSE(store.world().contains(old));
}

TEST_CASE("a trip's planner smooths its route as the path settings ask, clear of obstacles (#247)") {
    const kinetra::Aabb area{{-10, -10}, {10, 10}};
    kinetra::Navigation navigation;
    navigation.rebuild(area, {kinetra::box_body({0, -2}, {1, 6}, kinetra::Motion::fixed)});
    const kinetra::CorridorGrid grid{area.min - Vec2{0.5f, 0.5f}, {1, 1}};
    const Vec2 from{-6, 0}, to{6, 0};
    const auto route = navigation.path(from, to);
    REQUIRE(route.size() > 1);
    int fallbacks = 0, expected_fallbacks = 0;
    const auto off =
        demo::route_planning(navigation, grid, demo::PathSettings{}, demo::MotionTuning{}, 1, &fallbacks);
    CHECK(demo::route_planner(off)(from, to) == route);
    CHECK(demo::route_planner(navigation)(from, to) == route);
    for (const auto method : {kinetra::PathSmoothing::shortcut, kinetra::PathSmoothing::funnel,
                              kinetra::PathSmoothing::catmull_rom, kinetra::PathSmoothing::funnel_catmull_rom,
                              kinetra::PathSmoothing::chaikin, kinetra::PathSmoothing::fillet}) {
        CAPTURE(int(method));
        const auto planning = demo::route_planning(navigation, grid, demo::PathSettings{.smoothing = method},
                                                   demo::MotionTuning{}, 1, &fallbacks);
        const auto smoothed = demo::route_planner(planning)(from, to);
        const auto path = kinetra::smooth_path(
            from, route, [&](Vec2 a, Vec2 b) { return navigation.clear(a, b); }, planning.smoothing);
        expected_fallbacks += path.fallbacks;
        REQUIRE_FALSE(smoothed.empty());
        CHECK(smoothed.back() == route.back());
        Vec2 previous = from;
        for (const Vec2 point : smoothed) {
            CHECK(navigation.clear(previous, point));
            previous = point;
        }
    }
    REQUIRE(expected_fallbacks > 0);
    CHECK(fallbacks == expected_fallbacks);
    const Vec2 pressed{-1.5f, 0};
    REQUIRE_FALSE(navigation.clear(pressed, pressed));
    const auto departing = navigation.path(pressed, to);
    REQUIRE(departing.size() > 1);
    const auto smooth = demo::route_planning(
        navigation, grid, demo::PathSettings{.smoothing = kinetra::PathSmoothing::funnel_catmull_rom},
        demo::MotionTuning{}, 1, &fallbacks);
    const auto from_departure = demo::route_planner(smooth)(pressed, to);
    REQUIRE(from_departure.size() > 1);
    CHECK(from_departure.front() == departing.front());
    CHECK(from_departure.back() == departing.back());
    PlayerWalker walker;
    const auto pursuit = demo::route_planning(
        navigation, grid,
        demo::PathSettings{.smoothing = kinetra::PathSmoothing::funnel_catmull_rom, .pursuit = true},
        demo::MotionTuning{}, 1, &fallbacks);
    REQUIRE(walker.walk_to(from, to, pursuit));
    CHECK(walker.route().back() == route.back());
    const Vec2 target = walker.advance(from, 0.1f, pursuit);
    CHECK(kinetra::length(target - from) <= 2.0001f);
}

TEST_CASE("an agent's steering point is where its next tick steers to, on smoothed and on cell-by-cell "
          "routes (#1587)") {
    for (const auto &paths : {demo::testing::smoothed_paths, demo::PathSettings{}}) {
        CAPTURE(paths.pursuit);
        demo::Simulation scene(0, 1, demo::Scenario::maze);
        scene.tuning().paths = paths;
        scene.record_aids(kinetra::AidedBodies::all);
        const auto agents = scene.population().agents();
        std::size_t compared = 0, bends = 0;
        for (int tick = 0; tick < 1200; ++tick) {
            std::vector<std::optional<Vec2>> headings(agents.size());
            std::vector<std::optional<float>> plans(agents.size());
            for (std::size_t i = 0; i < agents.size(); ++i) {
                if (agents[i].route().empty())
                    continue;
                const Vec2 from = scene.bodies().body(agents[i].body()).position;
                headings[i] = kinetra::normalized(scene.steering_point(agents[i]) - from);
                plans[i] = agents[i].replan_in();
                bends += dot(*headings[i], kinetra::normalized(agents[i].route().front() - from)) < 0.8f;
            }
            scene.update(1.f / 120, PlayerControl{});
            for (std::size_t i = 0; i < agents.size(); ++i) {
                const auto *aids = scene.record().aids(agents[i].body());
                const bool same_plan =
                    headings[i] && agents[i].replan_in() && plans[i] && *agents[i].replan_in() < *plans[i];
                if (!same_plan || !aids || length(aids->wanted) < 0.1f)
                    continue;
                ++compared;
                CHECK(distance(kinetra::normalized(aids->wanted), *headings[i]) < 1e-3f);
            }
        }
        CHECK(compared > 2000);
        if (paths.pursuit)
            CHECK(bends > 200);
    }
}

TEST_CASE("pursuit drops a passed waypoint only when the body has a clear way to the next one (#247)") {
    kinetra::Navigation navigation;
    navigation.rebuild({{-10, -10}, {10, 10}},
                       {kinetra::box_body({0, -8.5f}, {0.7f, 5.5f}, kinetra::Motion::fixed)});
    const Vec2 pressed{-1.25f, -3.6f}, escape{-1.25f, -1.6f}, goal{9, -1.8f};
    bool clear = false;
    demo::RoutePlanning planning{.navigation = navigation, .pursuit = true};
    planning.body_clear = [&](Vec2, Vec2) { return clear; };
    std::vector<Vec2> route{escape, goal};
    CHECK(kinetra::distance(demo::route_target(planning)(pressed, route), escape) < 1e-5f);
    CHECK(route == std::vector<Vec2>{escape, goal});
    clear = true;
    CHECK(demo::route_target(planning)(pressed, route).x > pressed.x + 1.9f);
    CHECK(route == std::vector<Vec2>{goal});
}

TEST_CASE("a body that touches a wall is clear along and off it, and not through it (#247)") {
    BodyStore bodies;
    TerrainStreamer terrain(1);
    terrain.arrange({kinetra::box_body({0, 0}, {1, 6}, kinetra::Motion::fixed)}, {{-20, -20}, {20, 20}});
    auto body = at(-1.5f);
    body.shape = kinetra::Shape::circle;
    body.radius = 0.5f;
    const auto clear = terrain.body_clear(body, bodies.world().contact_settings);
    CHECK(clear(body.position, body.position + Vec2{0, 3}));
    CHECK(clear(body.position, body.position + Vec2{-3, 1}));
    CHECK_FALSE(clear(body.position, body.position + Vec2{4, 0}));

    for (const float angle : {0.f, 0.6f})
        for (const float gap : {0.f, 0.2f, 0.35f}) {
            CAPTURE(angle);
            CAPTURE(gap);
            auto wall = kinetra::box_body({0, 0}, {1, 6}, kinetra::Motion::fixed);
            wall.angle = angle;
            terrain.arrange({wall}, {{-20, -20}, {20, 20}});
            auto box = at(0);
            box.shape = kinetra::Shape::box;
            box.half_extents = {0.4f, 0.65f};
            box.position = kinetra::rotated(Vec2{-1.4f - gap, 0}, angle);
            box.angle = angle;
            const auto box_clear = terrain.body_clear(box, bodies.world().contact_settings);
            const auto way = [&](Vec2 travel) {
                return box_clear(box.position, box.position + kinetra::rotated(travel, angle));
            };
            CHECK(way({0, 3}));
            CHECK(way({0, -3}));
            CHECK(way({-3, 0}));
            CHECK(way({-3, 1}));
            CHECK_FALSE(way({4, 0}));
            CHECK_FALSE(way({4, 3}));
            CHECK_FALSE(way({0.5f, 3}));
        }

    terrain.arrange({kinetra::box_body({0, 0}, {1, 6}, kinetra::Motion::fixed)}, {{-20, -20}, {20, 20}});
    auto triangle = kinetra::regular_polygon(3, 0.8f);
    triangle.position = {-1.5f, 0};
    triangle.angle = std::numbers::pi_v<float>;
    const auto triangle_clear = terrain.body_clear(triangle, bodies.world().contact_settings);
    CHECK(triangle_clear(triangle.position, triangle.position + Vec2{0, 3}));
    CHECK(triangle_clear(triangle.position, triangle.position + Vec2{-3, 0}));
    CHECK_FALSE(triangle_clear(triangle.position, triangle.position + Vec2{4, 0}));
}

TEST_CASE("a box beside a wall is not clear into a wall ahead that its corner or its turn reaches (#247)") {
    BodyStore bodies;
    const auto beside = kinetra::box_body({0, 0}, {1, 6}, kinetra::Motion::fixed);
    auto box = at(-1.6f);
    box.shape = kinetra::Shape::box;
    box.half_extents = {0.4f, 0.65f};
    const auto clear = [&](const Body &other, Vec2 travel) {
        TerrainStreamer terrain(1);
        terrain.arrange({beside, other}, {{-20, -20}, {20, 20}});
        return terrain.body_clear(box, bodies.world().contact_settings)(box.position, box.position + travel);
    };
    const auto in_corner_way = kinetra::box_body({-2.9f, 3}, {1, 1}, kinetra::Motion::fixed);
    const auto in_turning_way = kinetra::box_body({-3.2f, 3}, {1, 1}, kinetra::Motion::fixed);
    const auto out_of_the_way = kinetra::box_body({-3.4f, 3}, {1, 1}, kinetra::Motion::fixed);
    CHECK_FALSE(clear(in_corner_way, {0, 3}));
    CHECK_FALSE(clear(in_turning_way, {0, 3}));
    CHECK(clear(out_of_the_way, {0, 3}));
    CHECK(clear(in_corner_way, {0, -3}));

    const auto touched_ahead = kinetra::box_body({-2, 1.85f}, {3, 1}, kinetra::Motion::fixed);
    CHECK_FALSE(clear(touched_ahead, {0, 3}));
    CHECK_FALSE(clear(touched_ahead, {-1, 3}));
    CHECK(clear(touched_ahead, {-3, 0}));
    CHECK(clear(touched_ahead, {0, -3}));
}

TEST_CASE("a circle pressed deeper than the slop into a wall has no clear way (#247)") {
    BodyStore bodies;
    TerrainStreamer terrain(1);
    terrain.arrange({kinetra::box_body({0, 0}, {1, 6}, kinetra::Motion::fixed)}, {{-20, -20}, {20, 20}});
    auto body = at(-1.45f);
    body.shape = kinetra::Shape::circle;
    body.radius = 0.5f;
    const auto clear = terrain.body_clear(body, bodies.world().contact_settings);
    CHECK_FALSE(clear(body.position, body.position + Vec2{0, 3}));
    CHECK_FALSE(clear(body.position, body.position + Vec2{-3, 0}));
    CHECK_FALSE(clear(body.position, body.position + Vec2{4, 0}));
}

TEST_CASE("a clear way is as wide as the body, for every wall along it (#247)") {
    BodyStore bodies;
    TerrainStreamer terrain(1);
    terrain.arrange({kinetra::box_body({-6, 5}, {1, 4}, kinetra::Motion::fixed),
                     kinetra::box_body({-6, -5}, {1, 4}, kinetra::Motion::fixed),
                     kinetra::box_body({6, 4.75f}, {1, 4}, kinetra::Motion::fixed),
                     kinetra::box_body({6, -4.75f}, {1, 4}, kinetra::Motion::fixed)},
                    {{-20, -20}, {20, 20}});
    const auto &contact = bodies.world().contact_settings;
    const Vec2 west{-10, 0}, between{0, 0}, east{10, 0};
    CHECK(terrain.way_clear(0.95f, west, between, contact));
    CHECK_FALSE(terrain.way_clear(1.05f, west, between, contact));
    CHECK(terrain.way_clear(0.7f, west, east, contact));
    CHECK(terrain.way_clear(0.7f, east, west, contact));
    CHECK_FALSE(terrain.way_clear(0.8f, west, east, contact));
    CHECK_FALSE(terrain.way_clear(0.8f, east, west, contact));
    auto box = at(0);
    box.shape = kinetra::Shape::box;
    box.half_extents = {0.6f, 0.3f};
    CHECK(terrain.body_clear(box, contact)(west, east));
    box.half_extents = {0.6f, 0.6f};
    CHECK(terrain.body_clear(box, contact)(west, between));
    CHECK_FALSE(terrain.body_clear(box, contact)(west, east));
}

TEST_CASE(
    "a diagonal way is blocked by the wall on it and not by the wall beside it, in either order (#247)") {
    BodyStore bodies;
    const auto beside = kinetra::box_body({8, 2}, {1, 1}, kinetra::Motion::fixed);
    const auto across = kinetra::box_body({5, 5}, {1, 1}, kinetra::Motion::fixed);
    const auto clear = [&](std::vector<Body> walls) {
        TerrainStreamer terrain(1);
        terrain.arrange(std::move(walls), {{-20, -20}, {20, 20}});
        return terrain.way_clear(0.5f, {0, 0}, {10, 10}, bodies.world().contact_settings);
    };
    CHECK(clear({beside}));
    CHECK_FALSE(clear({beside, across}));
    CHECK_FALSE(clear({across, beside}));
}

TEST_CASE("a body pressed into a wall within the slop is clear along and off it at every scale (#247)") {
    for (const float scale : {1.f, 1024.f}) {
        CAPTURE(scale);
        BodyStore bodies(scale);
        TerrainStreamer terrain(1, scale);
        terrain.arrange({kinetra::box_body({0, 0}, Vec2{1, 6} * scale, kinetra::Motion::fixed)},
                        {Vec2{-20, -20} * scale, Vec2{20, 20} * scale});
        const auto &contact = bodies.world().contact_settings;
        auto body = at(-1.5f * scale + 0.5f * contact.penetration_slop);
        body.shape = kinetra::Shape::circle;
        body.radius = 0.5f * scale;
        const auto clear = terrain.body_clear(body, contact);
        CHECK(clear(body.position, body.position + Vec2{0, 3} * scale));
        CHECK(clear(body.position, body.position + Vec2{-3, 1} * scale));
        CHECK_FALSE(clear(body.position, body.position + Vec2{1, 1} * scale));
    }
}

TEST_CASE("a player pressed against a doorway's wall walks off it and arrives at every tick rate (#247)") {
    const Vec2 pressed{-1.25f, -3.8f}, goal{9, -1.8f};
    for (const int rate : {60, 120, 240}) {
        CAPTURE(rate);
        auto player = at(0);
        player.shape = kinetra::Shape::circle;
        player.radius = 0.55f;
        player.motion = kinetra::Motion::controlled;
        player.friction = 0;
        player.position = pressed;
        demo::Simulation scene(0, 1);
        scene.tuning().paths = demo::testing::smoothed_paths;
        scene.arrange({player}, 0,
                      {kinetra::box_body({0, -8.5f}, {0.7f, 5.5f}, kinetra::Motion::fixed),
                       kinetra::box_body({0, 8.5f}, {0.7f, 5.5f}, kinetra::Motion::fixed)},
                      {{-22, -14}, {22, 14}});
        REQUIRE(scene.walk_to(goal));
        int ticks = 0;
        for (; ticks < 10 * rate && scene.walker().walking(); ++ticks)
            scene.update(1.f / float(rate), PlayerControl{});
        CHECK(kinetra::distance(scene.bodies().body(scene.bodies().player()).position, goal) < 0.5f);
        CHECK(double(ticks) / rate < 4);
    }
}

TEST_CASE("an agent on a flow field has its steering point where the field sends it (#247)") {
    demo::Simulation scene(0, 1, demo::Scenario::bottleneck);
    scene.tuning().paths.flow_fields = true;
    scene.record_aids(kinetra::AidedBodies::all);
    const auto agents = scene.population().agents();
    std::size_t compared = 0, astray = 0;
    for (int tick = 0; tick < 1200; ++tick) {
        std::vector<std::optional<Vec2>> headings(agents.size());
        for (std::size_t i = 0; i < agents.size(); ++i)
            if (agents[i].on_field())
                headings[i] = kinetra::normalized(scene.steering_point(agents[i]) -
                                                  scene.bodies().body(agents[i].body()).position);
        scene.update(1.f / 120, PlayerControl{});
        for (std::size_t i = 0; i < agents.size(); ++i) {
            const auto *aids = scene.record().aids(agents[i].body());
            if (!headings[i] || !agents[i].on_field() || !aids || length(aids->wanted) < 0.1f)
                continue;
            ++compared;
            astray += dot(kinetra::normalized(aids->wanted), *headings[i]) < 0.9f;
        }
    }
    REQUIRE(compared > 1000);
    CAPTURE(compared);
    CHECK(double(astray) / double(compared) < 0.05);
}

TEST_CASE("an agent pressed against a doorway's wall steers off it and arrives at every tick rate (#247)") {
    for (const int rate : {60, 120, 240}) {
        CAPTURE(rate);
        demo::SceneLayout layout;
        layout.player = {-17, 9};
        layout.radius = 0.55f;
        layout.walls = {demo::Wall::box({0, -8.5f}, {0.7f, 5.5f}), demo::Wall::box({0, 8.5f}, {0.7f, 5.5f})};
        layout.homes = {{-1.25f, -3.6f}};
        layout.script = demo::ShuttlePlan{{{{-1.25f, -3.6f}, {9, -1.8f}}}, demo::Turn::alone, 0};
        demo::Simulation scene(layout, 1, "Pressed");
        scene.tuning().paths = demo::testing::smoothed_paths;
        const auto &agent = scene.population().agents()[0];
        int ticks = 0;
        const auto position = [&] { return scene.bodies().body(agent.body()).position; };
        for (; ticks < 10 * rate && kinetra::distance(position(), {9, -1.8f}) > 0.7f; ++ticks)
            scene.update(1.f / float(rate), PlayerControl{});
        CHECK(double(ticks) / rate < 3.5);
    }
}

TEST_CASE("pursuit's clear test costs an agent no allocation per tick (#247)") {
    constexpr std::size_t agent_count = 4, ticks = 240;
    const auto allocations_with = [&](bool pursuit) {
        demo::SceneLayout layout;
        layout.player = {-17, 12};
        layout.radius = 0.55f;
        demo::ShuttlePlan plan;
        for (std::size_t i = 0; i < agent_count; ++i) {
            const float y = -10 + 6 * float(i);
            layout.homes.push_back({-9, y});
            plan.stops.push_back({{-9, y}, {9, y}});
        }
        plan.turn = demo::Turn::alone;
        layout.script = plan;
        demo::Simulation scene(layout, 1, "Open");
        scene.tuning().paths.pursuit = pursuit;
        const std::size_t before = allocations;
        for (std::size_t tick = 0; tick < ticks; ++tick)
            scene.update(1.f / 120, PlayerControl{});
        const std::size_t during = allocations - before;
        for (const auto &agent : scene.population().agents()) {
            CHECK(agent.active());
            CHECK_FALSE(agent.route().empty());
        }
        return during;
    };
    const std::size_t without = allocations_with(false), with = allocations_with(true);
    CAPTURE(without);
    CAPTURE(with);
    CHECK(with <= without);
}

TEST_CASE("the allocation counter counts every form of new that its delete frees (#1766)") {
    constexpr std::size_t size = 24;
    const std::size_t before = allocations;
    operator delete(operator new(size), size);
    operator delete(operator new(size, std::nothrow), size);
    operator delete[](operator new[](size), size);
    operator delete[](operator new[](size, std::nothrow), size);
    CHECK(allocations - before == 4);
}

TEST_CASE("each form of new counts once, and each form of delete takes its memory back uncounted (#1766)") {
    constexpr std::size_t size = 24;
    const auto counted = [](const auto &act) {
        const std::size_t before = allocations;
        act();
        return allocations - before;
    };
    void *memory = nullptr;
    const auto plain = [&] { memory = operator new(size); };
    const auto quiet = [&] { memory = operator new(size, std::nothrow); };
    const auto array = [&] { memory = operator new[](size); };
    const auto quiet_array = [&] { memory = operator new[](size, std::nothrow); };

    CHECK(counted(plain) == 1);
    CHECK(counted([&] { operator delete(memory); }) == 0);
    CHECK(counted(quiet) == 1);
    CHECK(counted([&] { operator delete(memory, std::nothrow); }) == 0);
    CHECK(counted(quiet) == 1);
    CHECK(counted([&] { operator delete(memory); }) == 0);
    CHECK(counted(array) == 1);
    CHECK(counted([&] { operator delete[](memory); }) == 0);
    CHECK(counted(quiet_array) == 1);
    CHECK(counted([&] { operator delete[](memory, std::nothrow); }) == 0);
    CHECK(counted(quiet_array) == 1);
    CHECK(counted([&] { operator delete[](memory); }) == 0);
}

TEST_CASE("the buffer of a stable algorithm is counted and goes back whole (#1766)") {
    std::vector<int> numbers(1000);
    for (std::size_t i = 0; i < numbers.size(); ++i)
        numbers[i] = int(i);
    const std::size_t before = allocations;
    const auto odd = std::stable_partition(numbers.begin(), numbers.end(), [](int n) { return n % 2 == 0; });
    const std::size_t during = allocations - before;
    CHECK(during > 0);
    CHECK(odd - numbers.begin() == 500);
    CHECK(std::is_sorted(numbers.begin(), odd));
    CHECK(std::is_sorted(odd, numbers.end()));
}

TEST_CASE("pursuit past a corner in the open calls the clear test and allocates nothing (#247)") {
    demo::SceneLayout layout;
    layout.player = {-17, 12};
    layout.homes = {{0.5f, 0.3f}};
    demo::Simulation scene(layout, 1, "Open");
    const auto &contact = scene.bodies().world().contact_settings;
    const auto &body = scene.bodies().body(scene.population().agents()[0].body());
    const auto sweep = scene.streamer().body_clear(body, contact);
    std::size_t calls = 0;
    const auto counted = [&](Vec2 from, Vec2 to) {
        ++calls;
        return sweep(from, to);
    };
    auto planning = demo::route_planning(scene.streamer().navigation(), scene.streamer().corridor_grid(),
                                         demo::testing::smoothed_paths, scene.tuning().motion, 1, nullptr);
    planning.body_clear = std::cref(counted);
    const Vec2 end{6, 0};
    std::vector<Vec2> route{{0, 0}, end};
    const std::size_t before = allocations;
    demo::route_target(planning)(body.position, route);
    const std::size_t during = allocations - before;
    CHECK(calls > 0);
    CHECK(during == 0);
    CHECK(route == std::vector<Vec2>{end});
}

TEST_CASE("a route counts as searched unless its goal is in sight of its start (#247)") {
    const kinetra::Aabb area{{-10, -10}, {10, 10}};
    kinetra::Navigation navigation;
    navigation.rebuild(area, {kinetra::box_body({0, -2}, {1, 6}, kinetra::Motion::fixed)});
    const kinetra::CorridorGrid grid{area.min - Vec2{0.5f, 0.5f}, {1, 1}};
    const Vec2 open{-6, 0}, pressed{-1.5f, 0};
    REQUIRE(navigation.clear(open, open));
    REQUIRE_FALSE(navigation.clear(pressed, pressed));
    struct Case {
        Vec2 from, to;
        int searches;
    };
    for (const auto method : {kinetra::PathSmoothing::none, kinetra::PathSmoothing::funnel_catmull_rom}) {
        CAPTURE(int(method));
        int plans = 0, searches = 0, expected_plans = 0, expected_searches = 0;
        const auto planner = demo::route_planner(
            demo::route_planning(navigation, grid, demo::PathSettings{.smoothing = method},
                                 demo::MotionTuning{}, 1, nullptr, &plans, &searches));
        for (const Case &c :
             {Case{open, {-6, 6}, 0}, Case{open, {6, 0}, 1}, Case{open, {0, 0}, 1}, Case{pressed, {6, 0}, 1},
              Case{pressed, {-8, 0}, 1}, Case{open, {-8, 0}, 0}, Case{open, {1e9f, 0}, 1}}) {
            CAPTURE(c.from.x);
            CAPTURE(c.to.x);
            planner(c.from, c.to);
            CHECK(plans == ++expected_plans);
            CHECK(searches == (expected_searches += c.searches));
        }
    }
    const auto uncounted =
        demo::route_planning(navigation, grid, demo::PathSettings{}, demo::MotionTuning{}, 1, nullptr);
    CHECK(demo::route_planner(uncounted)(open, {6, 0}) == navigation.path(open, {6, 0}));
}

TEST_CASE("a trip that starts against an obstacle counts the fallbacks of its route after the departure") {
    const kinetra::Aabb area{{-10, -10}, {10, 10}};
    kinetra::Navigation navigation;
    navigation.rebuild(area, {kinetra::box_body({0, -2}, {1, 6}, kinetra::Motion::fixed)});
    const kinetra::CorridorGrid grid{area.min - Vec2{0.5f, 0.5f}, {1, 1}};
    const Vec2 pressed{-1.5f, 0}, to{6, 0};
    REQUIRE_FALSE(navigation.clear(pressed, pressed));
    const auto route = navigation.path(pressed, to);
    REQUIRE(route.size() > 1);
    int expected_total = 0;
    for (const auto method : {kinetra::PathSmoothing::shortcut, kinetra::PathSmoothing::funnel,
                              kinetra::PathSmoothing::catmull_rom, kinetra::PathSmoothing::funnel_catmull_rom,
                              kinetra::PathSmoothing::chaikin, kinetra::PathSmoothing::fillet}) {
        CAPTURE(int(method));
        int fallbacks = 0;
        const auto planning = demo::route_planning(navigation, grid, demo::PathSettings{.smoothing = method},
                                                   demo::MotionTuning{}, 1, &fallbacks);
        const auto planned = demo::route_planner(planning)(pressed, to);
        const auto after_departure = kinetra::smooth_path(
            route.front(), std::span(route).subspan(1),
            [&](Vec2 a, Vec2 b) { return navigation.clear(a, b); }, planning.smoothing);
        CHECK(fallbacks == after_departure.fallbacks);
        CHECK(planned.size() == after_departure.waypoints.size() + 1);
        expected_total += after_departure.fallbacks;
    }
    CHECK(expected_total > 0);
}

TEST_CASE("flow fields group goals around anchors, march from every goal and last while their crowd arrives "
          "(#247)") {
    const kinetra::Aabb area{{-10, -10}, {10, 10}};
    kinetra::Navigation navigation;
    navigation.rebuild(area, {kinetra::box_body({0, -2}, {1, 6}, kinetra::Motion::fixed)});
    const kinetra::CorridorGrid grid{area.min - Vec2{0.5f, 0.5f}, {1, 1}};
    demo::FlowFields fields;
    std::vector<std::optional<demo::FlowGuide>> guides;
    const std::vector<demo::FlowTraveller> travellers{
        {{-6, 0}, {6, 0}}, {{-6, 2}, {7, 1}}, {{-6, -2}, {8.5f, 2.5f}}};
    CHECK(fields.update(navigation, grid, area, 1, travellers, 2, 2, guides) == 1);
    CHECK(fields.size() == 1);
    REQUIRE(guides.size() == 3);
    REQUIRE(guides[0]);
    REQUIRE(guides[1]);
    CHECK_FALSE(guides[2]);
    CHECK(guides[0]->field == guides[1]->field);
    CHECK(guides[0]->anchor == Vec2{6, 0});
    CHECK(guides[0]->reach == doctest::Approx(2 + std::sqrt(2.f)));
    CHECK(guides[0]->reached({6, 3}));
    CHECK_FALSE(guides[0]->reached({-6, 0}));
    const Vec2 direction = direction_of(*guides[0], {-3, 0});
    CHECK(kinetra::length(direction) == doctest::Approx(1));
    CHECK(std::abs(direction.y) > 0.1f);
    CHECK(guides[0]->bottom({7.2f, 1.1f}));
    CHECK_FALSE(guides[0]->bottom({3, 1}));
    const std::vector<demo::FlowTraveller> one_left{{{-4, 2}, {7, 1}}};
    CHECK(fields.update(navigation, grid, area, 1, one_left, 2, 2, guides) == 0);
    CHECK(fields.size() == 1);
    REQUIRE(guides[0]);
    CHECK(fields.update(navigation, grid, area, 1, {}, 2, 2, guides) == 0);
    CHECK(fields.size() == 0);
    CHECK(fields.update(navigation, grid, area, 1, travellers, 2, 2, guides) == 1);
    CHECK(fields.update(navigation, grid, area, 2, travellers, 2, 2, guides) == 1);
    demo::FlowFields exact;
    CHECK(exact.update(navigation, grid, area, 1, travellers, 2, 0, guides) == 0);
    const std::vector<demo::FlowTraveller> same{{{-6, 0}, {6, 0}}, {{-6, 2}, {6, 0}}};
    CHECK(exact.update(navigation, grid, area, 1, same, 2, 0, guides) == 1);
    CHECK_THROWS_AS(exact.update(navigation, grid, area, 1, same, 1, 0, guides), std::invalid_argument);
    CHECK_THROWS_AS(exact.update(navigation, grid, area, 1, same, 2, -1, guides), std::invalid_argument);
}

namespace {

demo::Agent agent_for(Vec2 position, Vec2 goal) {
    Body body;
    body.position = position;
    demo::Agent agent({}, 0, position);
    agent.update_visibility({{-20, -20}, {20, 20}}, body);
    agent.retarget(goal);
    return agent;
}

Vec2 aim_of(demo::Agent &agent, Vec2 position, const kinetra::Navigation &navigation,
            const demo::Tuning &tuning, const demo::FlowGuide &guide) {
    Body body;
    body.position = position;
    const demo::RoutePlanning planning{.navigation = navigation};
    return agent.advance_navigation(1.f / 120, body, planning, tuning, &guide) - position;
}

}

TEST_CASE(
    "a flow field is marched once an agent steers by it, and the groups last while the goals do (#247)") {
    const kinetra::Aabb area{{-10, -10}, {10, 10}};
    kinetra::Navigation navigation;
    navigation.rebuild(area, {kinetra::box_body({0, -2}, {1, 6}, kinetra::Motion::fixed)});
    const kinetra::CorridorGrid grid{area.min - Vec2{0.5f, 0.5f}, {1, 1}};
    demo::FlowFields fields;
    std::vector<std::optional<demo::FlowGuide>> guides;
    std::vector<demo::FlowTraveller> travellers{
        {{-6, 0}, {6, 0}}, {{-6, 2}, {7, 1}}, {{-6, -2}, {8.5f, 2.5f}}};
    REQUIRE(fields.update(navigation, grid, area, 1, travellers, 2, 2, guides) == 1);
    REQUIRE(guides[0]);
    CHECK_FALSE(guides[0]->reached({-3, 0}));
    CHECK_FALSE(guides[0]->bottom({-3, 0}));
    CHECK_FALSE(guides[0]->field->distances);
    const Vec2 direction = direction_of(*guides[0], {-3, 0});
    CHECK(kinetra::length(direction) == doctest::Approx(1));
    REQUIRE(guides[1]->field->distances);
    for (int tick = 0; tick < 3; ++tick) {
        for (auto &traveller : travellers)
            traveller.position.x += 0.1f;
        CHECK(fields.update(navigation, grid, area, 1, travellers, 2, 2, guides) == 0);
        REQUIRE(guides.size() == 3);
        REQUIRE(guides[0]);
        REQUIRE(guides[1]);
        CHECK_FALSE(guides[2]);
        CHECK(guides[0]->field == guides[1]->field);
        CHECK(guides[0]->field->distances);
        CHECK(direction_of(*guides[0], {-3, 0}) == direction);
    }
    CHECK(fields.update(navigation, grid, area, 1, travellers, 2, 1, guides) == 0);
    CHECK(guides[0]);
    CHECK_FALSE(guides[1]);
    CHECK(fields.update(navigation, grid, area, 1, travellers, 2, 2, guides) == 0);
    CHECK(guides[1]);
    travellers[2].goal = {6, 1};
    CHECK(fields.update(navigation, grid, area, 1, travellers, 2, 2, guides) == 0);
    REQUIRE(guides[2]);
    CHECK(guides[2]->field == guides[0]->field);
    travellers.pop_back();
    CHECK(fields.update(navigation, grid, area, 1, travellers, 2, 2, guides) == 0);
    CHECK(guides.size() == 2);
    CHECK(fields.update(navigation, grid, area, 2, travellers, 2, 2, guides) == 1);
    CHECK_FALSE(guides[0]->field->distances);
}

TEST_CASE("an agent on a flow field aims at the farthest point it sees of a walk down the field (#247)") {
    const kinetra::Aabb area{{-10, -10}, {10, 10}};
    kinetra::Navigation navigation;
    navigation.rebuild(area, {kinetra::box_body({0, -2}, {1, 6}, kinetra::Motion::fixed)});
    const kinetra::CorridorGrid grid{area.min - Vec2{0.5f, 0.5f}, {1, 1}};
    demo::FlowFields fields;
    std::vector<std::optional<demo::FlowGuide>> guides;
    const Vec2 goal{6, 0};
    const std::vector<demo::FlowTraveller> travellers{{{-6, 0}, goal}, {{-6, 2}, {7, 1}}};
    REQUIRE(fields.update(navigation, grid, area, 1, travellers, 2, 2, guides) == 1);
    REQUIRE(guides[0]);
    int whole = 0, cut = 0, bent = 0;
    for (const Vec2 from : {Vec2{-6, 0}, Vec2{-5, 2}, Vec2{-3, 0}, Vec2{-2.5f, 3}, Vec2{-2.2f, 4}}) {
        CAPTURE(from.x);
        CAPTURE(from.y);
        REQUIRE(navigation.clear(from, from));
        REQUIRE_FALSE(navigation.clear(from, goal));
        for (const float length : {1.f, 3.f, 6.f}) {
            CAPTURE(length);
            demo::Tuning tuning;
            tuning.paths.flow_field_walk = length;
            std::vector<Vec2> ahead;
            guides[0]->walk(from, length, ahead);
            REQUIRE_FALSE(ahead.empty());
            std::size_t seen = 0;
            while (seen + 1 < ahead.size() && navigation.clear(from, ahead[seen + 1]))
                ++seen;
            (seen + 1 == ahead.size() ? whole : cut) += 1;
            auto agent = agent_for(from, goal);
            const Vec2 aim = aim_of(agent, from, navigation, tuning, *guides[0]);
            CHECK(agent.on_field());
            CHECK(agent.steers_without_route());
            CHECK(agent.route().empty());
            CHECK(kinetra::length(aim) == doctest::Approx(2));
            const Vec2 expected = kinetra::normalized(ahead[seen] - from);
            CHECK(kinetra::length(aim / 2 - expected) < 1e-4f);
            bent += kinetra::length(expected - direction_of(*guides[0], from)) > 0.05f;
        }
    }
    CHECK(whole > 0);
    CHECK(cut > 0);
    CHECK(bent > 0);
}

TEST_CASE("an agent leaves its flow field for a route once it sees its own goal, not another's (#247)") {
    const kinetra::Aabb area{{-10, -10}, {10, 10}};
    kinetra::Navigation navigation;
    navigation.rebuild(area, {kinetra::box_body({3.5f, 2}, {0.3f, 0.3f}, kinetra::Motion::fixed)});
    const kinetra::CorridorGrid grid{area.min - Vec2{0.5f, 0.5f}, {1, 1}};
    demo::FlowFields fields;
    std::vector<std::optional<demo::FlowGuide>> guides;
    const Vec2 from{-8, 0}, open{6, 0}, hidden{6, 1.9f};
    const std::vector<demo::FlowTraveller> travellers{{from, open}, {from, hidden}};
    REQUIRE(fields.update(navigation, grid, area, 1, travellers, 2, 2, guides) == 1);
    REQUIRE(guides[0]);
    REQUIRE(guides[1]);
    REQUIRE(guides[0]->field == guides[1]->field);
    REQUIRE(navigation.clear(from, open));
    REQUIRE_FALSE(navigation.clear(from, hidden));
    const demo::Tuning tuning;

    auto sees = agent_for(from, open);
    const Vec2 straight = aim_of(sees, from, navigation, tuning, *guides[0]);
    CHECK_FALSE(sees.on_field());
    CHECK_FALSE(sees.steers_without_route());
    REQUIRE_FALSE(sees.route().empty());
    CHECK(sees.route().back() == open);
    CHECK(straight.y == doctest::Approx(0));
    CHECK(straight.x > 0);

    auto waits = agent_for(from, hidden);
    aim_of(waits, from, navigation, tuning, *guides[1]);
    CHECK(waits.on_field());
    CHECK(waits.route().empty());
    const Vec2 past{-8, -8};
    REQUIRE(navigation.clear(past, hidden));
    REQUIRE_FALSE(guides[1]->reached(past));
    aim_of(waits, past, navigation, tuning, *guides[1]);
    CHECK_FALSE(waits.on_field());
    REQUIRE_FALSE(waits.route().empty());
    CHECK(waits.route().back() == hidden);
}

TEST_CASE(
    "an agent whose goal lies far outside the grid stands still on a flow field as without one (#247)") {
    const kinetra::Aabb area{{-10, -10}, {10, 10}};
    kinetra::Navigation navigation;
    navigation.rebuild(area, {kinetra::box_body({0, -2}, {1, 6}, kinetra::Motion::fixed)});
    const kinetra::CorridorGrid grid{area.min - Vec2{0.5f, 0.5f}, {1, 1}};
    const Vec2 from{-6, 0};
    for (const Vec2 goal : {Vec2{30, 0}, Vec2{1e5f, 1e5f}, Vec2{1e9f, 0}}) {
        CAPTURE(goal.x);
        demo::FlowFields fields;
        std::vector<std::optional<demo::FlowGuide>> guides;
        const std::vector<demo::FlowTraveller> travellers{{from, goal}, {{-6, 2}, goal}};
        REQUIRE(fields.update(navigation, grid, area, 1, travellers, 2, 2, guides) == 1);
        REQUIRE(guides[0]);
        auto agent = agent_for(from, goal);
        Vec2 aim{1, 1};
        CHECK_NOTHROW(aim = aim_of(agent, from, navigation, demo::Tuning{}, *guides[0]));
        CHECK(aim == Vec2{});
        CHECK_FALSE(agent.on_field());
        CHECK(agent.route().empty());
    }
}

TEST_CASE("a crowd sent far outside the grid keeps ticking with flow fields as without them (#247)") {
    for (const bool flow_fields : {false, true}) {
        CAPTURE(flow_fields);
        demo::Simulation scene(0, 5, demo::Scenario::rally);
        scene.tuning().paths.flow_fields = flow_fields;
        kinetra::Camera2D camera;
        camera.viewport = {1280, 800};
        scene.stream(camera);
        scene.target_agents({1e5f, 1e5f});
        for (int tick = 0; tick < 3; ++tick)
            CHECK_NOTHROW(scene.update(1.f / 120, {}));
    }
}

TEST_CASE("the walk down a flow field grows with the scene's length scale (#247)") {
    const float scale = 4;
    const auto aim_at = [](float size) {
        const kinetra::Aabb area{{-10 * size, -10 * size}, {10 * size, 10 * size}};
        kinetra::Navigation navigation(size, 0.85f * size);
        navigation.rebuild(area,
                           {kinetra::box_body({0, -2 * size}, {size, 6 * size}, kinetra::Motion::fixed)});
        const kinetra::CorridorGrid grid{area.min - Vec2{size, size} / 2, {size, size}};
        demo::FlowFields fields;
        std::vector<std::optional<demo::FlowGuide>> guides;
        const Vec2 goal = Vec2{6, 0} * size, from = Vec2{-2.5f, 3} * size;
        const std::vector<demo::FlowTraveller> travellers{{from, goal}, {from, goal}};
        REQUIRE(fields.update(navigation, grid, area, 1, travellers, 2, 2 * size, guides) == 1);
        Body body;
        body.position = from;
        demo::Agent agent({}, 0, from, 0, size);
        agent.update_visibility({area.min * 2, area.max * 2}, body);
        agent.retarget(goal);
        const Vec2 aim = aim_of(agent, from, navigation, demo::Tuning{}, *guides[0]);
        REQUIRE(agent.on_field());
        return aim;
    };
    const Vec2 one = aim_at(1), scaled = aim_at(scale);
    CHECK(kinetra::length(one) == doctest::Approx(2));
    CHECK(kinetra::length(scaled) == doctest::Approx(2 * scale));
    CHECK(kinetra::length(scaled / scale - one) < 1e-3f);
}

TEST_CASE("the default flow field joins goals 3 units apart and not those of rooms 4 apart (#247)") {
    const kinetra::Aabb area{{-10, -10}, {10, 10}};
    kinetra::Navigation navigation;
    navigation.rebuild(area, {});
    const kinetra::CorridorGrid grid{area.min - Vec2{0.5f, 0.5f}, {1, 1}};
    const demo::PathSettings paths;
    CHECK_FALSE(paths.flow_fields);
    for (const auto &[apart, joined] : {std::pair{3.f, 1u}, std::pair{4.f, 0u}}) {
        CAPTURE(apart);
        demo::FlowFields fields;
        std::vector<std::optional<demo::FlowGuide>> guides;
        const std::vector<demo::FlowTraveller> travellers{{{-6, 0}, {2, 0}}, {{-6, 2}, {2 + apart, 0}}};
        CHECK(fields.update(navigation, grid, area, 1, travellers, paths.flow_field_agents,
                            paths.flow_field_radius, guides) == joined);
    }
}

TEST_CASE("flow fields kept between ticks guide as those restored and grouped anew each tick (#247)") {
    const kinetra::Aabb area{{-10, -10}, {10, 10}};
    kinetra::Navigation navigation;
    navigation.rebuild(area, {kinetra::box_body({0, -2}, {1, 6}, kinetra::Motion::fixed)});
    const kinetra::CorridorGrid grid{area.min - Vec2{0.5f, 0.5f}, {1, 1}};
    std::mt19937 random(247);
    const auto below = [&](std::uint32_t count) { return int(random() % count); };
    const auto place = [&] { return Vec2{float(below(17) - 8), float(below(17) - 8)}; };
    const auto goal = [&] { return Vec2{float(below(9)), float(below(9) - 4)}; };
    demo::FlowFields kept, anew;
    std::vector<std::optional<demo::FlowGuide>> kept_guides, anew_guides;
    std::vector<demo::FlowTraveller> travellers;
    for (int i = 0; i < 12; ++i)
        travellers.push_back({place(), goal()});
    int agents = 3, guided = 0, built = 0, unchanged = 0;
    float radius = 3;
    std::uint64_t revision = 1;
    for (int tick = 0; tick < 1200; ++tick) {
        CAPTURE(tick);
        const int event = below(16);
        if (event < 4)
            travellers[std::size_t(below(std::uint32_t(travellers.size())))].goal = goal();
        else if (event == 4)
            std::swap(travellers.front().goal, travellers.back().goal);
        else if (event == 5 && travellers.size() > 2)
            travellers.pop_back();
        else if (event == 6 && travellers.size() < 16)
            travellers.push_back({place(), goal()});
        else if (event == 7)
            radius = float(1 + below(4));
        else if (event == 8)
            agents = 2 + below(3);
        else if (event == 9 && below(8) == 0)
            ++revision;
        else
            ++unchanged;
        std::stringstream text;
        {
            kinetra::StateWriter out(text);
            anew.store_state(out);
        }
        kinetra::StateReader in(text);
        anew.restore_state(in);
        const auto kept_built =
            kept.update(navigation, grid, area, revision, travellers, agents, radius, kept_guides);
        REQUIRE(kept_built ==
                anew.update(navigation, grid, area, revision, travellers, agents, radius, anew_guides));
        REQUIRE(kept.size() == anew.size());
        REQUIRE(kept_guides.size() == travellers.size());
        REQUIRE(anew_guides.size() == travellers.size());
        built += int(kept_built);
        for (std::size_t i = 0; i < travellers.size(); ++i) {
            REQUIRE(kept_guides[i].has_value() == anew_guides[i].has_value());
            if (!kept_guides[i])
                continue;
            ++guided;
            REQUIRE(kept_guides[i]->anchor == anew_guides[i]->anchor);
            REQUIRE(kept_guides[i]->reach == anew_guides[i]->reach);
            REQUIRE(kinetra::length(travellers[i].goal - kept_guides[i]->anchor) <= radius);
            REQUIRE(direction_of(*kept_guides[i], travellers[i].position) ==
                    direction_of(*anew_guides[i], travellers[i].position));
        }
    }
    CHECK(guided > 0);
    CHECK(built > 0);
    CHECK(unchanged > 0);
}

TEST_CASE("a traveller beside a group too small joins the next group's field a tick later (#247)") {
    const kinetra::Aabb area{{-10, -10}, {10, 10}};
    kinetra::Navigation navigation;
    navigation.rebuild(area, {});
    const kinetra::CorridorGrid grid{area.min - Vec2{0.5f, 0.5f}, {1, 1}};
    demo::FlowFields fields;
    std::vector<std::optional<demo::FlowGuide>> guides;
    const Vec2 from{-6, 0};
    const std::vector<demo::FlowTraveller> travellers{
        {from, {0, 0}}, {from, {2, 0}}, {from, {3.5f, 0}}, {from, {4, 0}}, {from, {4.5f, 0}}};
    REQUIRE(fields.update(navigation, grid, area, 1, travellers, 3, 2, guides) == 1);
    CHECK_FALSE(guides[1]);
    REQUIRE(guides[2]);
    CHECK(guides[2]->anchor == Vec2{3.5f, 0});
    for (int tick = 0; tick < 2; ++tick) {
        CHECK(fields.update(navigation, grid, area, 1, travellers, 3, 2, guides) == 0);
        CHECK_FALSE(guides[0]);
        REQUIRE(guides[1]);
        CHECK(guides[1]->field == guides[2]->field);
    }
}

TEST_CASE("the player's walk counts as searched only when its goal is out of sight (#247)") {
    demo::Simulation scene(0, 42, demo::Scenario::maze);
    const Vec2 from = scene.bodies().body(scene.bodies().player()).position;
    const auto &navigation = scene.streamer().navigation();
    const Vec2 hidden{16, 8}, seen = from + Vec2{0.5f, 0};
    REQUIRE_FALSE(navigation.clear(from, hidden));
    REQUIRE(navigation.clear(from, seen));
    const auto plans = scene.route_plans(), searches = scene.route_searches();
    scene.walk_to(seen);
    CHECK(scene.route_plans() == plans + 1);
    CHECK(scene.route_searches() == searches);
    REQUIRE(scene.walk_to(hidden));
    CHECK(scene.route_plans() == plans + 2);
    CHECK(scene.route_searches() == searches + 1);
}

TEST_CASE("the tuning refuses a walk down a flow field that is not finite or not above zero (#247)") {
    demo::Tuning tuning;
    CHECK_NOTHROW(demo::validate(tuning));
    tuning.paths.flow_field_walk = 0.5f;
    CHECK_NOTHROW(demo::validate(tuning));
    for (const float walk :
         {0.f, -1.f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
        CAPTURE(walk);
        tuning.paths.flow_field_walk = walk;
        CHECK_THROWS_WITH_AS(demo::validate(tuning), doctest::Contains("a finite walk above zero"),
                             std::invalid_argument);
    }
}

TEST_CASE("the player's walk ends on input and at its goal, and refuses a point that is not finite") {
    kinetra::Navigation navigation;
    navigation.rebuild({{-10, -10}, {10, 10}}, {});
    PlayerWalker walker;
    CHECK_FALSE(walker.walking());
    REQUIRE(walker.walk_to({-5, 0}, {5, 0}, navigation));
    CHECK(walker.walking());
    CHECK(walker.goal() == Vec2{5, 0});
    CHECK_FALSE(walker.route().empty());

    walker.yield_to(PlayerControl{});
    CHECK(walker.walking());
    walker.yield_to(PlayerControl{.turn_left = true});
    CHECK_FALSE(walker.walking());
    CHECK_FALSE(walker.goal());

    REQUIRE(walker.walk_to({-5, 0}, {5, 0}, navigation));
    const Vec2 target = walker.advance({-5, 0}, 0.1f, navigation);
    CHECK(target.x > -5);
    walker.arrive({4.8f, 0});
    CHECK_FALSE(walker.walking());

    REQUIRE(walker.walk_to({-5, 0}, {5, 0}, navigation));
    CHECK_FALSE(walker.walk_to({-5, 0}, {std::numeric_limits<float>::quiet_NaN(), 0}, navigation));
    CHECK_FALSE(walker.walking());
}

TEST_CASE("a selection picks an awake agent near a click and finds it again by its home") {
    BodyStore bodies;
    for (float x : {0.f, 3.f, 6.f})
        bodies.add_mover(at(x));
    const auto movers = bodies.movers();
    std::vector<demo::Agent> agents{{movers[0], 0, {0, 0}}, {movers[1], 1, {3, 0}}, {movers[2], 2, {6, 0}}};
    for (std::size_t i = 1; i < agents.size(); ++i)
        agents[i].update_visibility(kinetra::bounds(bodies.body(movers[i])), bodies.body(movers[i]));

    Selection selection;
    CHECK_FALSE(selection.index(agents));
    CHECK_FALSE(selection.pick(agents, bodies, {0.5f, 0}));
    CHECK_FALSE(selection.pick(agents, bodies, {4.5f, 0}));
    CHECK_FALSE(selection.home());
    REQUIRE(selection.pick(agents, bodies, {6.5f, 0.5f}));
    CHECK(selection.home() == Vec2{6, 0});
    CHECK(selection.index(agents) == 2);
    CHECK(selection.holds(agents[2]));
    CHECK_FALSE(selection.holds(agents[1]));

    agents.erase(agents.begin() + 2);
    agents.emplace_back(movers[2], 2, Vec2{6.0005f, 0});
    CHECK(selection.index(agents) == 2);
    CHECK_FALSE(selection.holds(agents[2]));

    agents.pop_back();
    CHECK_FALSE(selection.index(agents));
    selection.clear();
    CHECK_FALSE(selection.home());
}

TEST_CASE("a terrain streamer loads the terrain within the retained area behind the movers") {
    TerrainStreamer streamer(42);
    const kinetra::Aabb retained{{-40, -40}, {40, 40}};
    REQUIRE(streamer.update(retained));
    CHECK_FALSE(streamer.update(retained));
    BodyStore bodies;
    bodies.add_mover(at(0));
    streamer.load(retained, {{-10, -10}, {10, 10}}, bodies);
    REQUIRE_FALSE(streamer.loaded().empty());
    REQUIRE(streamer.handles().size() == streamer.loaded().size());
    CHECK(bodies.moving_count() == 1);
    CHECK(bodies.world().bodies().size() == 1 + streamer.loaded().size());
    for (std::size_t i = 0; i < streamer.loaded().size(); ++i) {
        CHECK(retained.overlaps(kinetra::bounds(streamer.loaded()[i])));
        CHECK(bodies.world().handle(1 + i) == streamer.handles()[i]);
        CHECK(bodies.body(streamer.handles()[i]).position == streamer.loaded()[i].position);
    }
    const auto near = streamer.loaded_near(kinetra::bounds(streamer.loaded()[0]));
    CHECK(std::find(near.begin(), near.end(), std::size_t{0}) != near.end());
}

TEST_CASE("a terrain streamer keeps the handles of the bodies it loads again and swaps the rest") {
    TerrainStreamer streamer(42);
    BodyStore bodies;
    const auto mover = bodies.add_mover(at(0));
    const kinetra::Aabb first{{-40, -40}, {40, 40}}, second{{0, -40}, {80, 40}};
    const kinetra::Aabb view{{-10, -10}, {10, 10}};
    REQUIRE(streamer.update(first));
    streamer.load(first, view, bodies);
    const std::vector before(streamer.loaded().begin(), streamer.loaded().end());
    const std::vector before_handles(streamer.handles().begin(), streamer.handles().end());
    REQUIRE(streamer.update(second));
    streamer.load(second, view, bodies);

    REQUIRE(streamer.handles().size() == streamer.loaded().size());
    CHECK(bodies.world().bodies().size() == 1 + streamer.loaded().size());
    std::size_t kept = 0;
    for (std::size_t i = 0; i < streamer.loaded().size(); ++i) {
        const auto &body = streamer.loaded()[i];
        CHECK(bodies.body(streamer.handles()[i]).position == body.position);
        CHECK_FALSE(bodies.moves(streamer.handles()[i]));
        for (std::size_t j = 0; j < before.size(); ++j)
            if (before[j].position == body.position) {
                CHECK(streamer.handles()[i] == before_handles[j]);
                ++kept;
            }
    }
    CHECK(kept > 0);
    CHECK(kept < before.size());
    for (std::size_t j = 0; j < before.size(); ++j)
        if (!second.overlaps(kinetra::bounds(before[j])))
            CHECK_FALSE(bodies.world().contains(before_handles[j]));
    CHECK(bodies.body(mover).position.x == 0);
}

TEST_CASE("a terrain streamer's arrange rejects an invalid area before it changes anything") {
    TerrainStreamer streamer(1);
    BodyStore bodies;
    const std::vector walls{at(3), at(4)};
    streamer.arrange(walls, {{-10, -10}, {10, 10}});
    REQUIRE(streamer.loaded().size() == 2);
    CHECK(streamer.handles()[0] == kinetra::BodyHandle{});
    streamer.place(bodies);
    CHECK(xs(bodies) == std::vector<float>{3, 4});
    const auto placed = streamer.handles()[1];
    CHECK_THROWS(streamer.arrange({at(5)}, {{1, 1}, {-1, -1}}));
    CHECK(streamer.loaded().size() == 2);
    CHECK(streamer.loaded()[1].position.x == 4);
    CHECK(streamer.handles()[1] == placed);
    CHECK(streamer.loaded_near({{2.5f, -0.5f}, {3.5f, 0.5f}}).size() >= 1);
    streamer.arrange({at(5)}, {{-10, -10}, {10, 10}});
    streamer.place(bodies);
    CHECK(xs(bodies) == std::vector<float>{5});
}

TEST_CASE("a tick counts the agents its avoidance limits, and a replay of its kept inputs records another "
          "choice as the tick would have, moving nothing") {
    const auto build = [](BodyStore &bodies, std::vector<demo::Agent> &agents) {
        for (const Vec2 position : {Vec2{0, -1}, Vec2{0, 1}, Vec2{1.5f, 0}}) {
            Body body;
            body.motion = kinetra::Motion::controlled;
            body.shape = kinetra::Shape::circle;
            body.position = position;
            body.radius = 0.4f;
            body.friction = 0;
            bodies.add_mover(body);
        }
        const auto movers = bodies.movers();
        bodies.set_player(movers[0]);
        bodies.body(movers[1]).velocity = {0, -2};
        agents = {{movers[1], 1, {0, 1}, 3}, {movers[2], 2, {1.5f, 0}, 3}};
        for (auto &agent : agents) {
            const auto &body = bodies.body(agent.body());
            agent.update_visibility(kinetra::bounds(body), body);
        }
        agents[0].retarget({0, -6});
        agents[1].retarget({-4, 0});
    };
    BodyStore kept_bodies, recorded_bodies;
    std::vector<demo::Agent> kept_agents, recorded_agents;
    build(kept_bodies, kept_agents);
    build(recorded_bodies, recorded_agents);
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    PlayerWalker kept_walker, recorded_walker;
    demo::PassingAdapter kept_passing, recorded_passing;
    SteeringRecord kept, recorded;
    recorded.record_forces(true);
    recorded.record_aids(kinetra::AidedBodies::all);
    const demo::Tuning tuning;
    const PlayerControl control;
    const auto context = [&](BodyStore &bodies, std::vector<demo::Agent> &agents, PlayerWalker &walker,
                             SteeringRecord &record, demo::PassingAdapter &passing) {
        return demo::TickContext{.dt = 1.f / 120,
                                 .control = control,
                                 .tuning = tuning,
                                 .reciprocal_avoidance = true,
                                 .bodies = bodies,
                                 .terrain = terrain,
                                 .agents = agents,
                                 .walker = walker,
                                 .record = record,
                                 .passing = passing};
    };
    auto kept_tick = context(kept_bodies, kept_agents, kept_walker, kept, kept_passing);
    auto recorded_tick =
        context(recorded_bodies, recorded_agents, recorded_walker, recorded, recorded_passing);
    REQUIRE(
        kept_walker.walk_to(kept_bodies.body(kept_bodies.player()).position, {0, 6}, terrain.navigation()));
    REQUIRE(recorded_walker.walk_to(recorded_bodies.body(recorded_bodies.player()).position, {0, 6},
                                    terrain.navigation()));
    kept.begin(kept_bodies.movers(), kinetra::DiagnosticInputs::kept);
    recorded.begin(recorded_bodies.movers(), kinetra::DiagnosticInputs::dropped);
    for (auto *tick : {&kept_tick, &recorded_tick}) {
        demo::PrepareTick{}.run(*tick);
        demo::NavigateAgents{}.run(*tick);
        demo::SteerAgents{}.run(*tick);
        demo::SteerPlayer{}.run(*tick);
    }
    REQUIRE(kept_tick.steered.size() == 3);
    CHECK(kept_tick.avoidance_limited == recorded_tick.avoidance_limited);
    CHECK(kept_tick.avoidance_limited <= kept_agents.size());
    CHECK(kept.current());
    CHECK(kept.aids(kept_bodies.movers()[1]) == nullptr);

    std::vector<Vec2> accelerations;
    for (const auto mover : kept_bodies.movers())
        accelerations.push_back(kept_bodies.body(mover).acceleration);
    const auto limited = kept_tick.avoidance_limited;
    kept.record_forces(true);
    kept.record_aids(kinetra::AidedBodies::all);
    REQUIRE(kept.needs_refill());
    kinetra::RefillDiagnostics<demo::ReplaySteering> refill;
    refill.run(kept_tick);
    CHECK(refill.refilled());
    CHECK(kept.current());
    for (std::size_t i = 0; i < 3; ++i) {
        const auto body = kept_bodies.movers()[i];
        const auto other = recorded_bodies.movers()[i];
        REQUIRE(kept.forces(body) != nullptr);
        REQUIRE(recorded.forces(other) != nullptr);
        CHECK(kept.forces(body)->acceleration == recorded.forces(other)->acceleration);
        CHECK(kept.forces(body)->seek == recorded.forces(other)->seek);
        CHECK(kept.forces(body)->avoidance == recorded.forces(other)->avoidance);
        REQUIRE(kept.aids(body) != nullptr);
        REQUIRE(recorded.aids(other) != nullptr);
        CHECK(kept.aids(body)->wanted == recorded.aids(other)->wanted);
        CHECK(kept.aids(body)->sensed.size() == recorded.aids(other)->sensed.size());
        CHECK(kept.aids(body)->encounter.has_value() == recorded.aids(other)->encounter.has_value());
        CHECK(kept_bodies.body(body).acceleration == accelerations[i]);
    }
    CHECK(kept_tick.avoidance_limited == limited);
    refill.run(kept_tick);
    CHECK_FALSE(refill.refilled());
}

TEST_CASE("the tick's systems hold the sleeping agents still through physics and steer the awake ones") {
    BodyStore bodies;
    for (float x : {-6.f, 0.f, 6.f}) {
        Body body = at(x);
        body.motion = kinetra::Motion::controlled;
        body.radius = 0.4f;
        body.friction = 0;
        bodies.add_mover(body);
    }
    const auto movers = bodies.movers();
    bodies.body(movers[1]).motion = kinetra::Motion::dynamic;
    bodies.body(movers[1]).velocity = {0, -1};
    bodies.body(movers[1]).angular_velocity = 0.5f;
    bodies.set_player(movers[0]);
    bodies.set_gravity({0, -9.81f});
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    std::vector<demo::Agent> agents{{movers[1], 1, {0, 0}, 3}, {movers[2], 2, {6, 0}, 3}};
    agents[1].update_visibility(kinetra::bounds(bodies.body(movers[2])), bodies.body(movers[2]));
    REQUIRE_FALSE(agents[0].active());
    REQUIRE(agents[1].active());
    PlayerWalker walker;
    SteeringRecord record;
    demo::PassingAdapter passing;
    record.record_forces(true);
    record.begin(bodies.movers(), kinetra::DiagnosticInputs::dropped);
    const demo::Tuning tuning;
    const PlayerControl control{.direction = {1, 0}};
    demo::TickContext tick{.dt = 1.f / 120,
                           .control = control,
                           .tuning = tuning,
                           .reciprocal_avoidance = true,
                           .bodies = bodies,
                           .terrain = terrain,
                           .agents = agents,
                           .walker = walker,
                           .record = record,
                           .passing = passing};
    const Body asleep = bodies.body(movers[1]);

    demo::PrepareTick{}.run(tick);
    REQUIRE(tick.snapshot.bodies.size() == 3);
    CHECK(tick.snapshot.bodies[1].motion == kinetra::Motion::fixed);
    CHECK(tick.snapshot.bodies[1].velocity == Vec2{});
    CHECK(tick.snapshot.cooperative == std::vector<bool>{false, false, true});
    CHECK(tick.snapshot.largest_speed >= tuning.motion.max_speed);

    demo::NavigateAgents{}.run(tick);
    CHECK(tick.targets.size() == 2);
    CHECK(bodies.world().asleep(movers[1]));
    CHECK_FALSE(bodies.world().asleep(movers[2]));
    CHECK_FALSE(bodies.world().asleep(movers[0]));
    CHECK(bodies.body(movers[1]).motion == kinetra::Motion::dynamic);

    demo::SteerAgents{}.run(tick);
    demo::SteerPlayer{}.run(tick);
    CHECK(record.forces(movers[2]) != nullptr);
    CHECK(record.forces(movers[1]) == nullptr);
    CHECK(record.forces(movers[0]) == nullptr);
    CHECK(bodies.body(movers[0]).acceleration.x > 0);

    demo::StepWorld{}.run(tick);
    const Body &held = bodies.body(movers[1]);
    CHECK(held.position == asleep.position);
    CHECK(held.velocity == asleep.velocity);
    CHECK(held.acceleration == asleep.acceleration);
    CHECK(held.angle == asleep.angle);
    CHECK(held.angular_velocity == asleep.angular_velocity);
    CHECK(held.motion == kinetra::Motion::dynamic);
    CHECK(bodies.body(movers[0]).velocity.x > 0);

    agents[0].update_visibility(kinetra::bounds(bodies.body(movers[1])), bodies.body(movers[1]));
    REQUIRE(agents[0].active());
    demo::NavigateAgents{}.run(tick);
    CHECK_FALSE(bodies.world().asleep(movers[1]));
    bodies.body(movers[1]).acceleration = {};
    demo::StepWorld{}.run(tick);
    CHECK(bodies.body(movers[1]).position.y < asleep.position.y);
    CHECK(bodies.body(movers[1]).velocity.y < asleep.velocity.y);

    agents[0].update_visibility({{100, 100}, {101, 101}}, bodies.body(movers[1]));
    REQUIRE_FALSE(agents[0].active());
    demo::NavigateAgents{}.run(tick);
    CHECK(bodies.world().asleep(movers[1]));
    const Body again = bodies.body(movers[1]);
    demo::StepWorld{}.run(tick);
    CHECK(bodies.body(movers[1]).position == again.position);
    CHECK(bodies.body(movers[1]).velocity == again.velocity);
}

TEST_CASE("passing plans lanes for two agents commanded head-on, and ends the plan on a cancel or "
          "when it is turned off") {
    BodyStore bodies;
    for (const Vec2 position : {Vec2{0, -10}, Vec2{-5, 0}, Vec2{5, 0}}) {
        Body body;
        body.motion = kinetra::Motion::controlled;
        body.shape = kinetra::Shape::circle;
        body.position = position;
        body.radius = 0.32f;
        body.friction = 0;
        bodies.add_mover(body);
    }
    const auto movers = bodies.movers();
    bodies.set_player(movers[0]);
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    std::vector<demo::Agent> agents{{movers[1], 1, {-5, 0}, 3}, {movers[2], 2, {5, 0}, 3}};
    for (auto &agent : agents) {
        const auto &body = bodies.body(agent.body());
        agent.update_visibility(kinetra::bounds(body), body);
    }
    agents[0].retarget({8, 0});
    agents[1].retarget({-8, 0});
    PlayerWalker walker;
    SteeringRecord record;
    const demo::Tuning tuning;
    const PlayerControl control;
    demo::PassingAdapter passing;
    const auto tick_once = [&] {
        record.begin(bodies.movers(), kinetra::DiagnosticInputs::dropped);
        demo::TickContext tick{.dt = 1.f / 120,
                               .control = control,
                               .tuning = tuning,
                               .reciprocal_avoidance = true,
                               .bodies = bodies,
                               .terrain = terrain,
                               .agents = agents,
                               .walker = walker,
                               .record = record,
                               .passing = passing};
        demo::PrepareTick{}.run(tick);
        demo::NavigateAgents{}.run(tick);
        const auto navigated = tick.targets;
        passing.clear_events();
        passing.run(tick);
        const auto passed = tick.targets;
        demo::SteerAgents{}.run(tick);
        demo::StepWorld{}.run(tick);
        return std::pair{navigated, passed};
    };

    CHECK_FALSE(passing.on());
    for (int i = 0; i < 30; ++i) {
        const auto [navigated, passed] = tick_once();
        CHECK(passed == navigated);
    }
    CHECK(passing.plans().empty());
    CHECK(passing.events().empty());

    passing.set(true, agents);
    bool formed = false, replaced = false;
    for (int i = 0; i < 240 && !formed; ++i) {
        const auto [navigated, passed] = tick_once();
        for (const auto &event : passing.events())
            formed = formed || event.kind == kinetra::PassingEventKind::formed;
        replaced = passed != navigated;
    }
    REQUIRE(formed);
    REQUIRE(passing.plans().size() == 1);
    const auto plan = passing.plans().front();
    CHECK(std::min(plan.movers[0], plan.movers[1]) == 1);
    CHECK(std::max(plan.movers[0], plan.movers[1]) == 2);
    CHECK(replaced);
    passing.clear_events();
    CHECK(passing.events().empty());

    for (int i = 0; i < 10; ++i)
        tick_once();
    REQUIRE(passing.plans().size() == 1);
    passing.clear_events();
    passing.cancel(movers[1], agents);
    CHECK(passing.plans().empty());
    CHECK(passing.events().empty());
    CHECK(agents[0].replan_in() == 0);
    CHECK(agents[1].replan_in() == 0);

    for (int i = 0; i < 240 && passing.plans().empty(); ++i)
        tick_once();
    REQUIRE(passing.plans().size() == 1);
    passing.set(false, agents);
    CHECK_FALSE(passing.on());
    CHECK(passing.plans().empty());
    const auto [navigated, passed] = tick_once();
    CHECK(passed == navigated);
    CHECK(passing.events().empty());
}

TEST_CASE("a showcase runner clears the passing events, sends the agents on and ends the passing plans "
          "of the agents it sends") {
    BodyStore bodies;
    for (const Vec2 position : {Vec2{0, -10}, Vec2{-5, 0}, Vec2{5, 0}}) {
        Body body;
        body.motion = kinetra::Motion::controlled;
        body.shape = kinetra::Shape::circle;
        body.position = position;
        body.radius = 0.32f;
        body.friction = 0;
        bodies.add_mover(body);
    }
    const auto movers = bodies.movers();
    bodies.set_player(movers[0]);
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    std::vector<demo::Agent> agents{{movers[1], 1, {-5, 0}, 3}, {movers[2], 2, {5, 0}, 3}};
    for (auto &agent : agents) {
        const auto &body = bodies.body(agent.body());
        agent.update_visibility(kinetra::bounds(body), body);
    }
    agents[0].retarget({8, 0});
    agents[1].retarget({-8, 0});
    PlayerWalker walker;
    SteeringRecord record;
    const demo::Tuning tuning;
    const PlayerControl control;
    demo::PassingAdapter passing;
    passing.set(true, agents);
    demo::ShowcaseRunner runner;
    const auto context = [&] {
        return demo::TickContext{.dt = 1.f / 120,
                                 .control = control,
                                 .tuning = tuning,
                                 .reciprocal_avoidance = true,
                                 .bodies = bodies,
                                 .terrain = terrain,
                                 .agents = agents,
                                 .walker = walker,
                                 .record = record,
                                 .passing = passing};
    };
    const auto tick_once = [&] {
        record.begin(bodies.movers(), kinetra::DiagnosticInputs::dropped);
        auto tick = context();
        runner.run(tick);
        demo::PrepareTick{}.run(tick);
        demo::NavigateAgents{}.run(tick);
        passing.run(tick);
        demo::SteerAgents{}.run(tick);
        demo::StepWorld{}.run(tick);
    };

    CHECK_FALSE(runner.showcase().has_value());
    CHECK_NOTHROW(runner.release(7));
    bool formed = false;
    for (int i = 0; i < 240 && !formed; ++i) {
        tick_once();
        for (const auto &event : passing.events())
            formed = formed || event.kind == kinetra::PassingEventKind::formed;
    }
    REQUIRE(formed);
    REQUIRE(passing.plans().size() == 1);
    auto tick = context();
    runner.run(tick);
    CHECK(passing.events().empty());
    CHECK(passing.plans().size() == 1);

    const auto script = [](std::size_t agent_count) {
        std::vector<demo::Lure> lures{{{{-5, 6}, {5, 6}}, 0, 0}, {{{5, 6}, {-5, 6}}, 0, 0}};
        std::vector<demo::Slot> slots;
        for (std::size_t i = 0; i < agent_count; ++i)
            slots.push_back({i, {}});
        return demo::Showcase::follow(std::move(lures), std::move(slots), false);
    };
    CHECK_THROWS_AS(runner.start(script(1), agents, passing), std::invalid_argument);
    CHECK_FALSE(runner.showcase().has_value());
    CHECK(passing.plans().size() == 1);

    runner.start(script(2), agents, passing);
    REQUIRE(runner.showcase().has_value());
    CHECK(agents[0].goal() == Vec2{-5, 6});
    CHECK(agents[1].goal() == Vec2{5, 6});
    CHECK(passing.plans().empty());
    CHECK(passing.events().empty());
    CHECK(agents[0].replan_in() == 0);
    CHECK(agents[1].replan_in() == 0);
    CHECK_THROWS_AS(runner.release(2), std::out_of_range);

    runner.release(0);
    agents[0].retarget({0, -5});
    agents[1].retarget({0, 5});
    for (int i = 0; i < 40; ++i)
        tick_once();
    CHECK(agents[0].goal() == Vec2{0, -5});
    CHECK(agents[1].goal() == Vec2{5, 6});

    runner.stop();
    CHECK_FALSE(runner.showcase().has_value());
    agents[1].retarget({0, 5});
    for (int i = 0; i < 40; ++i)
        tick_once();
    CHECK(agents[1].goal() == Vec2{0, 5});
}

TEST_CASE("a showcase that directs the first agents ends their passing plans for the other agents too") {
    BodyStore bodies;
    for (const Vec2 position : {Vec2{0, -10}, Vec2{-5, 0}, Vec2{5, 0}}) {
        Body body;
        body.motion = kinetra::Motion::controlled;
        body.shape = kinetra::Shape::circle;
        body.position = position;
        body.radius = 0.32f;
        body.friction = 0;
        bodies.add_mover(body);
    }
    const auto movers = bodies.movers();
    bodies.set_player(movers[0]);
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    std::vector<demo::Agent> agents{{movers[1], 1, {-5, 0}, 3}, {movers[2], 2, {5, 0}, 3}};
    for (auto &agent : agents) {
        const auto &body = bodies.body(agent.body());
        agent.update_visibility(kinetra::bounds(body), body);
    }
    PlayerWalker walker;
    SteeringRecord record;
    const demo::Tuning tuning;
    const PlayerControl control;
    demo::PassingAdapter passing;
    passing.set(true, agents);
    demo::ShowcaseRunner runner;
    runner.start(demo::Showcase::follow({{{{8, 0}, {8, 6}}, 0, 0}}, {{0, {}}}, false),
                 std::span(agents).first(1), passing);
    agents[1].retarget({-8, 0});
    bool ended = false;
    for (int i = 0; i < 480 && !ended; ++i) {
        record.begin(bodies.movers(), kinetra::DiagnosticInputs::dropped);
        demo::TickContext tick{.dt = 1.f / 120,
                               .control = control,
                               .tuning = tuning,
                               .reciprocal_avoidance = true,
                               .bodies = bodies,
                               .terrain = terrain,
                               .agents = agents,
                               .walker = walker,
                               .record = record,
                               .passing = passing};
        const bool planned = !passing.plans().empty();
        runner.run(tick);
        ended = planned && passing.plans().empty();
        if (ended)
            break;
        demo::PrepareTick{}.run(tick);
        demo::NavigateAgents{}.run(tick);
        passing.run(tick);
        demo::SteerAgents{}.run(tick);
        demo::StepWorld{}.run(tick);
    }
    REQUIRE(ended);
    CHECK(agents[0].goal() == Vec2{8, 0});
    CHECK(agents[0].replan_in() == 0);
    CHECK(agents[1].goal() == Vec2{-8, 0});
    CHECK(agents[1].replan_in() == 0);
}

TEST_CASE("an agent on its way to its slot follows where the slot goes, with assigned slots too (#247)") {
    for (const auto &paths : {demo::testing::smoothed_paths, demo::PathSettings{.slot_assignment = true},
                              demo::PathSettings{.slot_assignment = false}}) {
        CAPTURE(paths.pursuit);
        CAPTURE(paths.slot_assignment);
        demo::SceneLayout layout;
        layout.player = {0, 13};
        layout.homes = {{-18, -10}};
        layout.script =
            demo::FollowPlan{{{{{10, -10}, {10, 10}, {-6, 10}, {-6, -10}}, 2, 0}}, {{0, {}}}, false};
        demo::Simulation scene(layout, 42, "Far from its slot");
        scene.tuning().paths = paths;
        const auto &agent = scene.population().agents()[0];
        const auto &showcase = *scene.showcase().showcase();
        float farthest_goal = 0;
        int arrived = 0;
        for (int tick = 0; tick < 120 * 12; ++tick) {
            scene.update(1.f / 120, PlayerControl{});
            const Vec2 slot = showcase.slot_position(0);
            if (!agent.holding())
                farthest_goal = std::max(farthest_goal, kinetra::distance(agent.goal(), slot));
            if (arrived == 0 && kinetra::distance(scene.bodies().body(agent.body()).position, slot) < 0.8f)
                arrived = tick;
        }
        CHECK(farthest_goal < 1.1f);
        CHECK(arrived > 0);
        CHECK(arrived < 120 * 10);
    }
}

TEST_CASE("a population spawns once per chunk, behind the movers, and again in a chunk it forgot") {
    BodyStore bodies;
    bodies.set_player(bodies.add_mover(at(500)));
    const auto wall = bodies.insert_terrain(at(1000));
    demo::Terrain terrain(5);
    terrain.update({{0, 0}, {64, 64}});
    Population population;
    const kinetra::Aabb chunk{{1, 1}, {31, 31}};

    REQUIRE(population.populate_chunks(chunk, terrain, bodies));
    const auto first = population.agents().size();
    REQUIRE(first > 0);
    CHECK(first <= 12);
    CHECK(population.populated() == std::set<demo::Terrain::Coordinate>{{0, 0}});
    CHECK(bodies.world().bodies().size() == 2 + first);
    CHECK(bodies.world().contains(wall));
    for (std::size_t i = 0; i < first; ++i) {
        const auto &agent = population.agents()[i];
        CHECK(bodies.mover_index(agent.body()) == 1 + i);
        CHECK_FALSE(agent.active());
        const auto position = bodies.body(agent.body()).position;
        CHECK(agent.home() == position);
        CHECK((position.x >= 2 && position.x <= 30 && position.y >= 2 && position.y <= 30));
    }

    CHECK_FALSE(population.populate_chunks(chunk, terrain, bodies));
    CHECK(population.agents().size() == first);
    population.forget_chunks({{40, 40}, {60, 60}});
    CHECK(population.populated().empty());
    CHECK(population.populate_chunks(chunk, terrain, bodies));
    CHECK(population.agents().size() > first);
}

TEST_CASE("a population starts around the player's start and marks its chunks populated") {
    BodyStore bodies;
    Population population;
    population.populate_initial(3, 7, bodies);
    CHECK(population.agents().size() == 3);
    CHECK(bodies.world().bodies().size() == 3);
    CHECK(population.populated().size() == 12);
    for (const auto &agent : population.agents())
        CHECK(kinetra::distance(agent.home(), {0, -18}) >= 3);

    Population empty;
    empty.populate_initial(0, 7, bodies);
    CHECK(empty.agents().empty());
    CHECK(empty.populated().empty());
}

TEST_CASE("a population places, commands and evicts its agents") {
    BodyStore bodies;
    for (const float x : {0.f, 2.f, 4.f, 6.f})
        bodies.add_mover(at(x));
    const std::vector movers(bodies.movers().begin(), bodies.movers().end());
    bodies.set_player(movers[0]);
    const auto wall = bodies.insert_terrain(at(9));
    demo::PassingAdapter passing;
    demo::ShowcaseRunner showcase;
    Population population;

    const std::vector on_player{movers[1], movers[0]}, on_terrain{movers[1], wall},
        twice{movers[1], movers[1]}, placed{movers[1], movers[2], movers[3]};
    for (const auto &ids : {on_player, on_terrain, twice})
        CHECK_THROWS_AS(population.place(ids, 3, bodies, passing), std::invalid_argument);
    CHECK(population.agents().empty());
    population.place(placed, 3, bodies, passing);
    REQUIRE(population.agents().size() == 3);
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(population.agents()[i].body() == placed[i]);
        CHECK(population.agents()[i].home() == bodies.body(placed[i]).position);
        CHECK(population.agents()[i].active());
    }

    population.wake({{1, -1}, {3, 1}}, bodies);
    CHECK(population.agents()[0].active());
    CHECK_FALSE(population.agents()[1].active());
    const Vec2 dormant_goal = population.agents()[1].goal();
    population.command_all({10, 10}, passing, showcase);
    CHECK(population.agents()[0].goal() == Vec2{10, 10});
    CHECK_FALSE(population.agents()[0].wandering());
    CHECK(population.agents()[1].goal() == dormant_goal);
    CHECK_THROWS_AS(population.command(3, {0, 0}, passing, showcase), std::out_of_range);

    Selection selection;
    REQUIRE(selection.pick(population.agents(), bodies, {4, 0}) == false);
    population.wake({{-10, -10}, {10, 10}}, bodies);
    REQUIRE(selection.pick(population.agents(), bodies, {4, 0}));
    bodies.evict(std::vector{movers[2]});
    population.evict(bodies, selection);
    REQUIRE(population.agents().size() == 2);
    CHECK(population.agents()[0].body() == movers[1]);
    CHECK(population.agents()[1].body() == movers[3]);
    CHECK(population.agents()[1].home() == Vec2{6, 0});
    CHECK(bodies.body(movers[3]).position == Vec2{6, 0});
    CHECK_FALSE(selection.home().has_value());
}

TEST_CASE("the passing coordinator's tuning keeps its rules in seconds at every tick rate") {
    const demo::MotionTuning motion;
    const auto at = [&](double ticks_per_second) {
        return demo::passing_coordination(motion, float(1.0 / ticks_per_second), 1);
    };
    const auto reference = at(120);
    CHECK(reference.prediction.sample_interval == 4);
    for (const auto &[rate, samples] : {std::pair{60.0, 2}, std::pair{240.0, 8}, std::pair{480.0, 16}}) {
        CAPTURE(rate);
        const auto tuning = at(rate);
        CHECK(tuning.prediction.sample_interval == samples);
        CHECK(tuning.progress_distance == reference.progress_distance);
        CHECK(tuning.timeout_steps == std::uint64_t(4 * rate));
    }
}

TEST_CASE("reciprocal avoidance escapes an overlap within one reference tick at every tick rate") {
    demo::Tuning tuning;
    tuning.motion.max_acceleration = 1000;
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    const PlayerControl control;
    for (const float dt : {1.f / 60, 1.f / 120, 1.f / 240}) {
        CAPTURE(dt);
        BodyStore bodies;
        const float touching = 2 * kinetra::bounding_radius(at(0));
        const auto left = bodies.add_mover(at(0));
        const auto right = bodies.add_mover(at(touching - 0.01f));
        const auto player = bodies.add_mover(at(-15));
        bodies.set_player(player);
        demo::PassingAdapter passing;
        Population population;
        population.place(std::vector{left, right}, 7, bodies, passing);
        PlayerWalker walker;
        SteeringRecord record;
        record.begin(bodies.movers(), kinetra::DiagnosticInputs::dropped);
        demo::TickContext tick{.dt = dt,
                               .control = control,
                               .tuning = tuning,
                               .reciprocal_avoidance = true,
                               .bodies = bodies,
                               .terrain = terrain,
                               .agents = population.agents(),
                               .walker = walker,
                               .record = record,
                               .passing = passing};
        demo::PrepareTick{}.run(tick);
        for (const auto body : {left, right})
            tick.targets.push_back(bodies.body(body).position);
        demo::SteerAgents{}.run(tick);
        const auto after = [&](kinetra::BodyHandle handle) {
            const Body &body = bodies.body(handle);
            return body.position + (body.velocity + body.acceleration * dt) * demo::reference_tick_seconds;
        };
        CHECK(kinetra::distance(after(left), after(right)) ==
              doctest::Approx(touching + tuning.motion.clearance));
    }
    CHECK(demo::reference_tick_seconds == float(demo::tick_seconds));
}

TEST_CASE("two overlapping bodies no longer touch after one reference tick of steering at every tick rate") {
    demo::Tuning tuning;
    tuning.motion.max_acceleration = 1000;
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    const PlayerControl control;
    const float touching = 2 * kinetra::bounding_radius(at(0));
    for (const int steps : {1, 2, 4})
        for (const Vec2 direction : {Vec2{1, 0}, Vec2{0, -1}, Vec2{0.6f, 0.8f}}) {
            CAPTURE(steps);
            CAPTURE(direction.x);
            BodyStore bodies;
            const auto first = bodies.add_mover(at(0));
            Body beside = at(0);
            beside.position = bodies.body(first).position + direction * (touching - 0.03f);
            const auto second = bodies.add_mover(beside);
            bodies.set_player(bodies.add_mover(at(-15)));
            demo::PassingAdapter passing;
            Population population;
            population.place(std::vector{first, second}, 7, bodies, passing);
            PlayerWalker walker;
            const float dt = demo::reference_tick_seconds / float(steps);
            for (int step = 0; step < steps; ++step) {
                SteeringRecord record;
                record.begin(bodies.movers(), kinetra::DiagnosticInputs::dropped);
                demo::TickContext tick{.dt = dt,
                                       .control = control,
                                       .tuning = tuning,
                                       .reciprocal_avoidance = true,
                                       .bodies = bodies,
                                       .terrain = terrain,
                                       .agents = population.agents(),
                                       .walker = walker,
                                       .record = record,
                                       .passing = passing};
                demo::PrepareTick{}.run(tick);
                for (const auto handle : {first, second})
                    tick.targets.push_back(bodies.body(handle).position);
                demo::SteerAgents{}.run(tick);
                for (const auto handle : {first, second}) {
                    Body &body = bodies.body(handle);
                    body.velocity += body.acceleration * dt;
                    body.position += body.velocity * dt;
                }
            }
            CHECK(kinetra::distance(bodies.body(first).position, bodies.body(second).position) > touching);
        }
}

TEST_CASE("a steering wanderer's angle drifts once per reference tick at any tick rate") {
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    Body body = at(1);
    body.velocity = {3, 1};
    const auto goals = [&](double ticks_per_second, int ticks) {
        const demo::Tuning tuning;
        demo::Agent agent({}, 0, {0, 0}, 7);
        agent.update_visibility(kinetra::bounds(body), body);
        REQUIRE(agent.active());
        std::vector<Vec2> result;
        for (int tick = 0; tick < ticks; ++tick)
            result.push_back(
                agent.advance_navigation(float(1.0 / ticks_per_second), body, terrain.navigation(), tuning));
        return result;
    };
    const auto reference = goals(120, 12);
    for (const auto rate : {60, 240, 480}) {
        CAPTURE(rate);
        CHECK(goals(rate, 12 * rate / 120).back() == reference.back());
    }
    const auto fine = goals(240, 4);
    CHECK(fine[1] == reference[0]);
    CHECK(fine[3] == reference[1]);
}

TEST_CASE("an agent arrives in the tick whose step reached its goal") {
    const auto arrives_in_first_tick = [] {
        BodyStore bodies;
        Body player = at(-10);
        player.motion = kinetra::Motion::controlled;
        bodies.add_mover(player);
        bodies.set_player(bodies.movers()[0]);
        Body body = at(0);
        body.motion = kinetra::Motion::controlled;
        body.radius = 0.4f;
        body.friction = 0;
        body.velocity = {4, 0};
        bodies.add_mover(body);
        TerrainStreamer terrain(1);
        terrain.arrange({}, {{-20, -20}, {20, 20}});
        std::vector<demo::Agent> agents{{bodies.movers()[1], 1, {0, 0}, 3}};
        agents[0].update_visibility(kinetra::bounds(bodies.body(bodies.movers()[1])),
                                    bodies.body(bodies.movers()[1]));
        agents[0].hold_on_arrival();
        agents[0].retarget({0.65f, 0});
        REQUIRE_FALSE(agents[0].holding());
        PlayerWalker walker;
        SteeringRecord record;
        demo::PassingAdapter passing;
        record.begin(bodies.movers(), kinetra::DiagnosticInputs::dropped);
        const demo::Tuning tuning;
        const PlayerControl control;
        demo::TickContext tick{.dt = 1.f / 60,
                               .control = control,
                               .tuning = tuning,
                               .reciprocal_avoidance = true,
                               .bodies = bodies,
                               .terrain = terrain,
                               .agents = agents,
                               .walker = walker,
                               .record = record,
                               .passing = passing};
        demo::PrepareTick{}.run(tick);
        demo::NavigateAgents{}.run(tick);
        REQUIRE_FALSE(agents[0].holding());
        demo::StepWorld{}.run(tick);
        REQUIRE(bodies.body(bodies.movers()[1]).position.x > 0.05f);
        return agents[0].holding();
    };
    CHECK(arrives_in_first_tick());
}
