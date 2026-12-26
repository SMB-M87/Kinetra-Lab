#include "demo/simulation.h"
#include "demo/testing/smoothed_paths.h"

#include <kinetra/simulation/avoidance.h>
#include <kinetra/simulation/steering.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace kinetra;

namespace {
bool same(const Body &a, const Body &b) {
    if (a.vertices.size() != b.vertices.size())
        return false;
    for (std::size_t i = 0; i < a.vertices.size(); ++i)
        if (length(a.vertices[i] - b.vertices[i]) != 0)
            return false;
    return a.shape == b.shape && a.motion == b.motion && a.position == b.position &&
           a.half_extents == b.half_extents && a.radius == b.radius && a.angle == b.angle &&
           a.friction == b.friction && a.restitution == b.restitution && a.velocity == b.velocity &&
           a.acceleration == b.acceleration && a.angular_velocity == b.angular_velocity && a.mass == b.mass;
}
bool same(const demo::Terrain::Chunks &a, const demo::Terrain::Chunks &b) {
    if (a.size() != b.size())
        return false;
    for (const auto &[coordinate, bodies] : a) {
        const auto it = b.find(coordinate);
        if (it == b.end() || bodies.size() != it->second.size())
            return false;
        for (std::size_t i = 0; i < bodies.size(); ++i)
            if (!same(bodies[i], it->second[i]))
                return false;
    }
    return true;
}
void rejects(demo::Terrain &terrain, Aabb view) {
    const auto before = terrain.chunks();
    bool rejected = false;
    try {
        terrain.update(view);
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    CHECK_MESSAGE((rejected && same(before, terrain.chunks())),
                  "Invalid view changed terrain or was accepted");
}

Body wall_box(float angle) {
    Body obstacle;
    obstacle.motion = Motion::fixed;
    obstacle.shape = Shape::box;
    obstacle.half_extents = {1, 7};
    obstacle.angle = angle;
    return obstacle;
}

demo::Tuning route_wander() {
    demo::Tuning tuning;
    tuning.wander.mode = demo::WanderMode::route;
    return tuning;
}

demo::Tuning free_route_wander() {
    demo::Tuning tuning = route_wander();
    tuning.wander.range = 1e6f;
    return tuning;
}

constexpr float tick_seconds = 1.f / 120;

constexpr Aabb everywhere{{-1000, -1000}, {1000, 1000}};

void follow(Body &body, Vec2 target, const demo::Tuning &tuning) {
    Steering settings;
    settings.max_speed = tuning.motion.max_speed;
    settings.max_acceleration = tuning.motion.max_acceleration;
    settings.response_time = tuning.motion.response_time;
    settings.slow_radius = demo::slow_radius;
    settings.stop_radius = demo::stop_radius;
    body.acceleration = steer(body, target, {}, settings);
    integrate(body, tick_seconds);
}

Body follower_player(Vec2 position) {
    Body player;
    player.motion = Motion::controlled;
    player.shape = Shape::box;
    player.half_extents = {0.65f, 0.4f};
    player.position = position;
    player.friction = 0;
    return player;
}
}

TEST_CASE("the demo population includes triangle pentagon and hexagon agents") {
    demo::Simulation shape_scene(10, 42);
    std::set<std::size_t> polygon_sides;
    for (const auto &agent : shape_scene.population().agents()) {
        const auto &body = shape_scene.bodies().world().body(agent.body());
        validate(body);
        if (body.shape == Shape::polygon)
            polygon_sides.insert(body.vertices.size());
    }
    CHECK_MESSAGE((polygon_sides == std::set<std::size_t>{3, 5, 6}),
                  "Demo population lacks polygon variants");
}

TEST_CASE("seeded terrain unloads distant chunks reloads unchanged and rejects invalid views") {
    demo::Terrain terrain(42), repeat(42), different(43);
    const Aabb origin{{-40, -30}, {40, 30}};
    CHECK_MESSAGE(terrain.update(origin), "Initial terrain not loaded");
    const auto original = terrain.chunks();
    CHECK_MESSAGE(!terrain.update(origin), "Unchanged view rebuilt terrain");
    repeat.update(origin);
    different.update(origin);
    CHECK_MESSAGE(same(original, repeat.chunks()), "Same seed produced different terrain");
    CHECK_MESSAGE(!same(original, different.chunks()), "Different seeds produced identical terrain");
    for (int i = 1; i <= 100; ++i) {
        const float x = float(i * 1000);
        terrain.update({{x - 40, -30}, {x + 40, 30}});
        CHECK_MESSAGE(terrain.chunks().size() <= 30, "Terrain accumulated visited chunks");
        CHECK_MESSAGE(!terrain.chunks().contains({0, 0}), "Distant origin chunk retained");
    }
    terrain.update(origin);
    CHECK_MESSAGE(same(original, terrain.chunks()), "Reloading changed terrain");
    terrain.update({{-32.1f, -0.1f}, {-32.1f, -0.1f}});
    CHECK_MESSAGE((terrain.chunks().size() == 9 && terrain.chunks().contains({-3, -2}) &&
                   terrain.chunks().contains({-1, 0})),
                  "Negative chunk boundary incorrect");
    terrain.update({{-32, 0}, {-32, 0}});
    CHECK_MESSAGE((terrain.chunks().contains({0, 1}) && !terrain.chunks().contains({-3, -2})),
                  "Exact chunk boundary incorrect");
    rejects(terrain, {{1, 0}, {-1, 0}});
    rejects(terrain, {{0, 0}, {std::numeric_limits<float>::infinity(), 1}});
    rejects(terrain, {{std::numeric_limits<float>::quiet_NaN(), 0}, {1, 1}});
    rejects(terrain, {{-200001, 0}, {0, 0}});
    rejects(terrain, {{-2000, -2000}, {2000, 2000}});
}

TEST_CASE("generated obstacles are static and disjoint inside their chunk and outside the spawn clearing") {
    demo::Terrain terrain(736);
    terrain.update({{-160, -160}, {160, 160}});
    std::size_t count = 0;
    for (const auto &[coordinate, bodies] : terrain.chunks()) {
        for (std::size_t i = 0; i < bodies.size(); ++i) {
            const auto &body = bodies[i];
            validate(body);
            CHECK_MESSAGE(body.motion == Motion::fixed, "Terrain must be static");
            const auto area = bounds(body);
            CHECK_MESSAGE(
                (area.min.x >= float(coordinate.x * 32) && area.max.x <= float((coordinate.x + 1) * 32) &&
                 area.min.y >= float(coordinate.y * 32) && area.max.y <= float((coordinate.y + 1) * 32)),
                "Obstacle crosses chunk boundary");
            CHECK_MESSAGE((area.max.x < -32 || area.min.x > 32 || area.max.y < -19 || area.min.y > 19),
                          "Obstacle inside spawn clearing");
            for (std::size_t j = 0; j < i; ++j)
                CHECK_MESSAGE(!collide(body, bodies[j]), "Generated obstacles overlap");
            ++count;
        }
    }
    CHECK_MESSAGE(count > 200, "World generated too few obstacles");
}

TEST_CASE("scene streaming keeps the player and gravity and loads physics only near the view") {
    demo::Simulation scene(12, 42);
    Camera2D camera;
    scene.stream(camera);
    const auto movers = scene.bodies().moving_count();
    CHECK_MESSAGE(movers == scene.population().agents().size() + 7, "Mover population accounting changed");
    auto &player = scene.moving_body(scene.bodies().player());
    player.position = {2, -3};
    player.velocity = {1, 2};
    player.angle = 0.7f;
    scene.set_gravity({0, -9.81f});
    scene.target_agents({100, 120});
    scene.update(1.f / 120, {});
    const std::vector<Body> before(scene.bodies().world().bodies().begin(),
                                   scene.bodies().world().bodies().begin() +
                                       static_cast<std::ptrdiff_t>(movers));
    const auto original = scene.streamer().terrain().chunks();
    const Body player_before_stream = scene.bodies().world().body(scene.bodies().player());
    camera.position = {500, -500};
    scene.stream(camera);
    CHECK_MESSAGE(same(player_before_stream, scene.bodies().world().body(scene.bodies().player())),
                  "Streaming changed player state");
    CHECK_MESSAGE(scene.bodies().world().gravity.y == -9.81f, "Streaming reset gravity");
    std::size_t expected = scene.bodies().moving_count();
    for (const auto &[coordinate, bodies] : scene.streamer().terrain().chunks())
        for (const auto &body : bodies) {
            const auto center = scene.bodies().world().body(scene.bodies().player()).position;
            const auto half = camera.viewport * (1.25f / 10.f);
            expected += Aabb{center - half, center + half}.overlaps(bounds(body));
        }
    CHECK_MESSAGE(scene.bodies().world().bodies().size() == expected, "Physics retained unloaded obstacles");
    camera.position = {};
    scene.stream(camera);
    for (const auto &[coordinate, bodies] : original)
        if (scene.streamer().terrain().chunks().contains(coordinate))
            for (std::size_t i = 0; i < bodies.size(); ++i)
                CHECK_MESSAGE(same(bodies[i], scene.streamer().terrain().chunks().at(coordinate)[i]),
                              "Simulation return changed obstacles");
    camera.viewport = {1920, 1080};
    camera.pixels_per_unit = 5;
    scene.stream(camera);
    CHECK_MESSAGE(scene.streamer().terrain().chunks().size() > original.size(),
                  "Zoom/resize did not load a larger area");
    for (const auto &[coordinate, bodies] : scene.streamer().terrain().chunks())
        if (!bodies.empty()) {
            scene.moving_body(scene.bodies().player()).position = bodies.front().position;
            scene.moving_body(scene.bodies().player()).velocity = {};
            scene.set_gravity({});
            const float depth =
                collide(scene.bodies().world().body(scene.bodies().player()), bodies.front())->penetration;
            scene.update(1.f / 120, {});
            const auto contact =
                collide(scene.bodies().world().body(scene.bodies().player()), bodies.front());
            CHECK_MESSAGE((!contact || contact->penetration < depth),
                          "Generated obstacle did not resolve collision");
            break;
        }
}
TEST_CASE("agents wander on from reached goals and distant patrols are evicted") {
    demo::Simulation scene(12, 42);
    scene.tuning() = route_wander();
    const auto id = scene.population().agents().front().body();
    const Vec2 home = scene.population().agents().front().home();
    CHECK_MESSAGE((length(scene.population().agents().front().goal() - home) == 0 &&
                   scene.population().agents().front().wandering() &&
                   scene.population().agents().front().route().empty() &&
                   !scene.population().agents().front().replan_in() &&
                   !scene.population().agents().front().active()),
                  "Initial patrol state changed");
    Camera2D camera;
    camera.position = home;
    scene.moving_body(scene.bodies().player()).position = home + Vec2{2, 0};
    scene.stream(camera);
    CHECK_MESSAGE(scene.population().agents().front().active(), "Home-centered agent should be visible");
    scene.target_agents(home);
    scene.update(1.f / 120, {});
    CHECK_MESSAGE((length(scene.population().agents().front().goal() - home) >= 2 &&
                   scene.population().agents().front().wandering() &&
                   scene.population().agents().front().replan_in() == 2),
                  "Reaching an assigned goal must start a reachable wander route");
    const auto previous_path_size = scene.population().agents().front().route().size();
    scene.target_agents(home + Vec2{8, 8});
    CHECK_MESSAGE((scene.population().agents().front().replan_in() == 0 &&
                   scene.population().agents().front().route().size() == previous_path_size),
                  "Retargeting must invalidate the timer without consuming the displayed route");
    scene.moving_body(id).position = home + Vec2{8, 8};
    scene.update(1.f / 120, {});
    CHECK_MESSAGE((scene.population().agents().front().wandering() &&
                   length(scene.population().agents().front().goal() - home) > 1),
                  "Reaching an assigned goal must wander from the arrival location");
    scene.moving_body(scene.bodies().player()).position = {2000, 2000};
    camera.position = {2000, 2000};
    scene.stream(camera);
    for (const auto &agent : scene.population().agents())
        CHECK_MESSAGE(length(agent.home() + scene.origin() - home) > 100, "Distant patrol was not evicted");
}

TEST_CASE("agent navigation stays frozen while dormant and holds position for unreachable goals") {
    kinetra::Navigation navigation;
    navigation.rebuild({{-20, -20}, {20, 20}}, {});
    Body body;
    const kinetra::BodyHandle handle{3, 2};
    demo::Agent agent(handle, 7, body.position);
    CHECK_MESSAGE((agent.body() == handle && !agent.active()),
                  "Agent identity or initial visibility changed");
    const auto tuning = route_wander();
    CHECK_MESSAGE((length(agent.advance_navigation(0.1f, body, navigation, tuning) - body.position) == 0 &&
                   !agent.replan_in() && agent.route().empty()),
                  "Dormant navigation changed initial state");
    agent.update_visibility({{-20, -20}, {20, 20}}, body);
    agent.retarget({12, 0});
    const Vec2 target = agent.advance_navigation(1.f / 120, body, navigation, tuning);
    CHECK_MESSAGE((target.x > 0 && target.y == 0 && !agent.route().empty() &&
                   length(agent.route().back() - Vec2{12, 0}) == 0),
                  "Active navigation did not consume the reached start waypoint");
    const auto previous_path_size = agent.route().size();
    agent.retarget({100, 100});
    CHECK_MESSAGE((agent.replan_in() == 0 && agent.route().size() == previous_path_size),
                  "Retarget consumed the previous displayed route before replanning");
    CHECK_MESSAGE(
        (length(agent.advance_navigation(1.f / 120, body, navigation, tuning) - body.position) == 0 &&
         agent.route().empty() && agent.replan_in() == 2),
        "An unreachable goal must hold position and retain the retry interval");
    agent.update_visibility({{100, 100}, {120, 120}}, body);
    agent.advance_navigation(0.1f, body, navigation, tuning);
    CHECK_MESSAGE((agent.replan_in() == 2 && length(agent.goal() - Vec2{100, 100}) == 0 &&
                   length(agent.home() - body.position) == 0),
                  "Dormant navigation advanced a timer or changed goal/home");
}

TEST_CASE("a dormant agent keeps its goal and replan time and plans its trip again on waking") {
    kinetra::Navigation navigation;
    navigation.rebuild({{-20, -20}, {20, 20}}, {});
    const Body body;
    const auto tuning = route_wander();
    demo::Agent agent({}, 0, body.position);
    agent.update_visibility(everywhere, body);
    agent.retarget({12, 0});
    agent.advance_navigation(tick_seconds, body, navigation, tuning);
    agent.advance_navigation(tick_seconds, body, navigation, tuning);
    REQUIRE((!agent.route().empty() && agent.replan_in() == 2.f - tick_seconds));
    agent.update_visibility({{100, 100}, {120, 120}}, body);
    CHECK_MESSAGE((agent.route().empty() && agent.replan_in() == 2.f - tick_seconds &&
                   agent.goal() == Vec2{12, 0} && !agent.wandering()),
                  "Falling asleep must drop only the route");
    agent.update_visibility(everywhere, body);
    CHECK_MESSAGE(agent.replan_in() == 0, "Waking up must plan the route at the next tick");
    agent.advance_navigation(tick_seconds, body, navigation, tuning);
    CHECK_MESSAGE((!agent.route().empty() && agent.route().back() == Vec2{12, 0} && agent.replan_in() == 2 &&
                   agent.goal() == Vec2{12, 0}),
                  "A woken agent did not plan its trip again");
}

TEST_CASE("an agent ignores a command to a point that is not finite") {
    kinetra::Navigation navigation;
    navigation.rebuild({{-20, -20}, {20, 20}}, {});
    const Body body;
    const auto tuning = route_wander();
    demo::Agent agent({}, 0, body.position);
    agent.update_visibility(everywhere, body);
    agent.retarget({12, 0});
    agent.advance_navigation(tick_seconds, body, navigation, tuning);
    const auto route = std::vector<Vec2>(agent.route().begin(), agent.route().end());
    const auto replan_in = agent.replan_in();
    for (const float bad :
         {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
        agent.retarget({bad, 0});
        CHECK_MESSAGE((!agent.wandering() && agent.goal() == Vec2{12, 0} && agent.replan_in() == replan_in &&
                       std::ranges::equal(agent.route(), route)),
                      "A command to no point changed the agent");
    }
}

TEST_CASE("an agent that found no wander leg takes one once the way opens: after the wait, or at once "
          "when invalidated") {
    kinetra::Navigation navigation;
    navigation.rebuild({{-1, -1}, {1, 1}}, {});
    const Body body;
    const auto tuning = free_route_wander();
    demo::Agent waits({}, 1, {}), invalidated({}, 2, {});
    for (auto *agent : {&waits, &invalidated}) {
        agent->update_visibility(everywhere, body);
        agent->advance_navigation(tick_seconds, body, navigation, tuning);
        REQUIRE((agent->wandering() && agent->route().empty()));
    }
    navigation.rebuild({{-100, -100}, {100, 100}}, {});
    invalidated.invalidate_route();
    invalidated.advance_navigation(tick_seconds, body, navigation, tuning);
    CHECK_MESSAGE(!invalidated.route().empty(), "An invalidated agent must try again at the next tick");
    for (int tick = 0; tick < 228; ++tick)
        waits.advance_navigation(tick_seconds, body, navigation, tuning);
    CHECK_MESSAGE(waits.route().empty(), "An agent tried again before its wait was over");
    for (int tick = 0; tick < 24; ++tick)
        waits.advance_navigation(tick_seconds, body, navigation, tuning);
    CHECK_MESSAGE(!waits.route().empty(), "An agent did not try again after its wait");
}

TEST_CASE("an agent's activity outlives sleep: commanded travel goes on with its time left, and a "
          "dormant wanderer told to hold holds at once") {
    kinetra::Navigation navigation;
    navigation.rebuild({{-100, -100}, {100, 100}}, {});
    const Body body;
    const auto tuning = route_wander();
    demo::Agent agent({}, 0, body.position);
    agent.update_visibility(everywhere, body);
    agent.retarget({50, 0});
    for (int tick = 0; tick < 1200; ++tick)
        agent.advance_navigation(tick_seconds, body, navigation, tuning);
    agent.update_visibility({{100, 100}, {120, 120}}, body);
    for (int tick = 0; tick < 2400; ++tick)
        agent.advance_navigation(tick_seconds, body, navigation, tuning);
    CHECK_MESSAGE((!agent.wandering() && agent.goal() == Vec2{50, 0}), "A dormant agent ended its travel");
    agent.update_visibility(everywhere, body);
    for (int tick = 0; tick < 1140; ++tick)
        agent.advance_navigation(tick_seconds, body, navigation, tuning);
    CHECK_MESSAGE(!agent.wandering(), "Travel ended before its time was up");
    for (int tick = 0; tick < 120; ++tick)
        agent.advance_navigation(tick_seconds, body, navigation, tuning);
    CHECK_MESSAGE(agent.wandering(), "Travel outlived its time limit");

    demo::Agent dormant({}, 1, {3, 4});
    dormant.hold_on_arrival();
    CHECK_MESSAGE(
        (!dormant.active() && dormant.holding() && dormant.wandering() && dormant.goal() == Vec2{3, 4}),
        "A dormant wanderer told to hold must hold at its home");
}

TEST_CASE("an agent told to hold during commanded travel holds on arrival, and so after every later "
          "command") {
    kinetra::Navigation navigation;
    navigation.rebuild({{-100, -100}, {100, 100}}, {});
    Body body;
    const auto tuning = route_wander();
    demo::Agent agent({}, 0, body.position);
    agent.update_visibility(everywhere, body);
    agent.retarget({10, 0});
    agent.hold_on_arrival();
    CHECK_MESSAGE((!agent.wandering() && !agent.holding()), "A hold ended commanded travel");
    agent.advance_navigation(tick_seconds, body, navigation, tuning);
    body.position = {10, 0};
    agent.advance_navigation(tick_seconds, body, navigation, tuning);
    CHECK_MESSAGE((agent.holding() && agent.goal() == Vec2{10, 0} && agent.route().empty()),
                  "Travel told to hold did not hold on arrival");
    for (const Vec2 next : {Vec2{-10, 0}, Vec2{0, 10}}) {
        agent.retarget(next);
        CHECK_MESSAGE((!agent.holding() && !agent.wandering()), "A command did not end the hold");
        agent.advance_navigation(tick_seconds, body, navigation, tuning);
        body.position = next;
        agent.advance_navigation(tick_seconds, body, navigation, tuning);
        CHECK_MESSAGE((agent.holding() && agent.goal() == next), "A later command did not end in a hold");
    }
}

TEST_CASE("a steering wanderer reports steering until its next active tick, also after a command or a "
          "hold, and not once asleep") {
    const Navigation navigation;
    const demo::Tuning tuning;
    REQUIRE(tuning.wander.mode == demo::WanderMode::steering);
    const Body body;
    demo::Agent commanded({}, 0, {}, 1), held({}, 1, {}, 2), asleep({}, 2, {}, 3);
    for (auto *agent : {&commanded, &held, &asleep}) {
        agent->update_visibility(everywhere, body);
        agent->advance_navigation(tick_seconds, body, navigation, tuning);
        REQUIRE(agent->steers_without_route());
    }
    commanded.retarget({5, 0});
    held.hold_on_arrival();
    CHECK_MESSAGE((commanded.steers_without_route() && !commanded.wandering()),
                  "A command changed the record of the last tick");
    CHECK_MESSAGE((held.steers_without_route() && held.holding()),
                  "A hold changed the record of the last tick");
    for (auto *agent : {&commanded, &held}) {
        agent->advance_navigation(tick_seconds, body, navigation, tuning);
        CHECK_MESSAGE(!agent->steers_without_route(), "A commanded or holding agent still reports steering");
    }
    asleep.update_visibility({{100, 100}, {120, 120}}, body);
    CHECK_MESSAGE(!asleep.steers_without_route(), "A dormant agent still reports steering");
}

TEST_CASE("seeded wandering picks new reachable destinations and yields to explicit travel") {
    kinetra::Navigation nav;
    nav.rebuild({{-100, -100}, {100, 100}}, {});
    Body body;
    demo::Agent a({}, 0, {}, 123), repeat({}, 0, {}, 123), other({}, 0, {}, 456);
    for (auto *agent : {&a, &repeat, &other})
        agent->update_visibility({{-100, -100}, {100, 100}}, body);
    const auto tuning = free_route_wander();
    a.advance_navigation(1.f / 120, body, nav, tuning);
    repeat.advance_navigation(1.f / 120, body, nav, tuning);
    other.advance_navigation(1.f / 120, body, nav, tuning);
    CHECK_MESSAGE((length(a.goal() - repeat.goal()) == 0 && length(a.goal() - other.goal()) > 0.1f),
                  "Wander must be seeded and vary across seeds");
    Vec2 previous{};
    for (int leg = 0; leg < 12; ++leg) {
        body.position = a.goal();
        const auto arrived = body.position;
        a.advance_navigation(1.f / 120, body, nav, tuning);
        CHECK_MESSAGE((a.wandering() && !a.route().empty() && length(a.goal() - arrived) >= 2 &&
                       length(a.goal() - previous) > 0.1f),
                      "Wander stopped or ping-ponged instead of selecting a new reachable destination");
        previous = arrived;
    }
    a.retarget({50, 50});
    a.advance_navigation(1.f / 120, body, nav, tuning);
    CHECK_MESSAGE((!a.wandering() && length(a.goal() - Vec2{50, 50}) == 0),
                  "Explicit travel must take priority over wandering");
    body.position = {50, 50};
    a.advance_navigation(1.f / 120, body, nav, tuning);
    CHECK_MESSAGE((a.wandering() && length(a.goal() - body.position) >= 2),
                  "Arrival must resume wandering around the new location");
    nav.rebuild({{-1, -1}, {1, 1}}, {});
    body.position = {};
    demo::Agent enclosed({}, 1, {});
    enclosed.update_visibility({{-1, -1}, {1, 1}}, body);
    enclosed.advance_navigation(1.f / 120, body, nav, tuning);
    CHECK_MESSAGE((enclosed.wandering() && enclosed.route().empty() && !enclosed.replan_in()),
                  "Enclosed wander must end the trip of a leg it could not choose");
}

TEST_CASE("wandering curves before arrival and short timers do not interrupt commanded travel") {
    Navigation navigation;
    navigation.rebuild({{-100, -100}, {100, 100}}, {});
    demo::Agent agent({}, 0, {}, 123);
    Body body;
    body.motion = Motion::controlled;
    agent.update_visibility({{-100, -100}, {100, 100}}, body);
    const auto tuning = free_route_wander();
    Vec2 previous_direction{}, previous_goal{};
    float total_turn = 0;
    int early_goal_changes = 0;
    Steering settings;
    settings.max_speed = 4;
    for (int tick = 0; tick < 960; ++tick) {
        const float previous_distance = length(agent.goal() - body.position);
        const auto target = agent.advance_navigation(1.f / 120, body, navigation, tuning);
        if (tick > 0 && length(agent.goal() - previous_goal) > 0.1f && previous_distance > 2)
            ++early_goal_changes;
        previous_goal = agent.goal();
        body.acceleration = steer(body, target, {}, settings);
        integrate(body, 1.f / 120);
        const auto direction = normalized(body.velocity);
        if (length(body.velocity) > 1 && length(previous_direction) > 0)
            total_turn += std::abs(
                std::atan2(cross(previous_direction, direction), dot(previous_direction, direction)));
        previous_direction = direction;
    }
    CHECK_MESSAGE((early_goal_changes >= 3 && total_turn > 0.5f),
                  "Wander stayed on long straight legs instead of curving before arrival");
    agent.retarget({80, 80});
    for (int tick = 0; tick < 360; ++tick)
        agent.advance_navigation(1.f / 120, body, navigation, tuning);
    CHECK_MESSAGE((!agent.wandering() && length(agent.goal() - Vec2{80, 80}) < 0.001f),
                  "Short wander timers interrupted commanded travel");
}

TEST_CASE("steering wander moves an agent on a curved course without planning a route") {
    const Navigation navigation;
    const demo::Tuning tuning;
    REQUIRE_MESSAGE(tuning.wander.mode == demo::WanderMode::steering, "Steering is not the default");
    demo::Agent agent({}, 0, {}, 123);
    Body body;
    body.motion = Motion::controlled;
    agent.update_visibility(everywhere, body);
    Vec2 previous_direction{};
    float travelled = 0, total_turn = 0;
    for (int tick = 0; tick < 600; ++tick) {
        const Vec2 before = body.position;
        const Vec2 target = agent.advance_navigation(tick_seconds, body, navigation, tuning);
        REQUIRE_MESSAGE((agent.wandering() && agent.steers_without_route() && agent.route().empty()),
                        "Steering wander planned a route");
        REQUIRE_MESSAGE(length(target - agent.goal()) == 0, "The steering target is not reported as goal");
        const float ahead = length(target - body.position);
        REQUIRE_MESSAGE((ahead >= tuning.wander.reach * 0.499f && ahead <= tuning.wander.reach * 1.501f),
                        "The steering target left the wander circle");
        follow(body, target, tuning);
        travelled += length(body.position - before);
        const Vec2 direction = normalized(body.velocity);
        if (length(body.velocity) > 1 && length(previous_direction) > 0)
            total_turn += std::abs(signed_angle(previous_direction, direction));
        previous_direction = direction;
    }
    CHECK_MESSAGE(travelled > 15, "A steering wanderer did not keep moving");
    CHECK_MESSAGE(total_turn > 0.5f, "A steering wanderer walked a straight line");
}

TEST_CASE("steering wander is repeatable for a seed and differs between seeds") {
    const Navigation navigation;
    const demo::Tuning tuning;
    demo::Agent agent({}, 0, {}, 123), repeat({}, 0, {}, 123), other({}, 0, {}, 456);
    Body body;
    body.motion = Motion::controlled;
    for (auto *each : {&agent, &repeat, &other})
        each->update_visibility(everywhere, body);
    bool differs = false;
    for (int tick = 0; tick < 600; ++tick) {
        const Vec2 target = agent.advance_navigation(tick_seconds, body, navigation, tuning);
        REQUIRE_MESSAGE(length(target - repeat.advance_navigation(tick_seconds, body, navigation, tuning)) ==
                            0,
                        "Two agents with one seed chose different steering targets");
        differs = differs ||
                  length(target - other.advance_navigation(tick_seconds, body, navigation, tuning)) > 0.01f;
        follow(body, target, tuning);
    }
    CHECK_MESSAGE(differs, "Steering wander ignores its seed");
}

TEST_CASE("steering wander returns an agent to its home range and keeps it there") {
    const Navigation navigation;
    const demo::Tuning tuning;
    const Vec2 home{3, -2};
    demo::Agent agent({}, 0, home, 123);
    Body body;
    body.motion = Motion::controlled;
    body.position = home + Vec2{30, 0};
    agent.update_visibility(everywhere, body);
    for (int tick = 0; tick < 1200; ++tick)
        follow(body, agent.advance_navigation(tick_seconds, body, navigation, tuning), tuning);
    CHECK_MESSAGE(distance(body.position, home) < tuning.wander.range,
                  "A steering wanderer did not return to its home range");
    float farthest = 0;
    for (int tick = 0; tick < 7200; ++tick) {
        follow(body, agent.advance_navigation(tick_seconds, body, navigation, tuning), tuning);
        farthest = std::max(farthest, distance(body.position, home));
    }
    INFO("farthest from home in 60 seconds: " << farthest);
    CHECK_MESSAGE(farthest <= tuning.wander.range, "A steering wanderer left its home range in open space");
    CHECK_MESSAGE(farthest > tuning.wander.range / 2, "A steering wanderer stayed at home");
}

TEST_CASE("commanded travel plans a route for a steering wanderer and steering resumes on arrival") {
    Navigation navigation;
    navigation.rebuild({{-20, -20}, {20, 20}}, {});
    const demo::Tuning tuning;
    demo::Agent agent({}, 0, {}, 123);
    Body body;
    agent.update_visibility(everywhere, body);
    agent.advance_navigation(tick_seconds, body, navigation, tuning);
    REQUIRE_MESSAGE(agent.steers_without_route(), "A new agent does not wander by steering");
    agent.retarget({10, 0});
    agent.advance_navigation(tick_seconds, body, navigation, tuning);
    CHECK_MESSAGE((!agent.wandering() && !agent.steers_without_route() && !agent.route().empty() &&
                   length(agent.goal() - Vec2{10, 0}) == 0),
                  "A commanded steering wanderer did not plan a route to its goal");
    body.position = {10, 0};
    agent.advance_navigation(tick_seconds, body, navigation, tuning);
    CHECK_MESSAGE((agent.wandering() && agent.steers_without_route() && agent.route().empty()),
                  "Arrival did not resume steering wander without a route");
    agent.update_visibility({{100, 100}, {120, 120}}, body);
    CHECK_MESSAGE(!agent.steers_without_route(), "A dormant agent still reports steering");
}

TEST_CASE("route wander starts its legs toward home beyond the home range") {
    Navigation navigation;
    navigation.rebuild({{-100, -100}, {100, 100}}, {});
    const auto tuning = route_wander();
    const Vec2 home{};
    demo::Agent agent({}, 0, home, 123);
    Body body;
    body.position = {40, 0};
    agent.update_visibility(everywhere, body);
    int legs = 0;
    while (distance(body.position, home) > tuning.wander.range && legs < 14) {
        const float before = distance(body.position, home);
        agent.advance_navigation(tick_seconds, body, navigation, tuning);
        REQUIRE_MESSAGE((agent.wandering() && !agent.route().empty() && !agent.steers_without_route()),
                        "Route wander did not plan a leg");
        REQUIRE_MESSAGE(distance(agent.goal(), home) < before - 2,
                        "A leg beyond the home range did not lead toward home");
        body.position = agent.goal();
        ++legs;
    }
    CHECK_MESSAGE(distance(body.position, home) <= tuning.wander.range,
                  "Route wander did not return to its home range");
}

TEST_CASE("a crowded population spawns visible near the initial camera without overlapping the player") {
    demo::Simulation scene(240, 42);
    CHECK_MESSAGE(scene.population().agents().size() == 240, "Crowded initial population was not created");
    Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = 17;
    camera.position = scene.bodies().world().body(scene.bodies().player()).position;
    scene.stream(camera);
    std::size_t visible = 0;
    for (const auto &agent : scene.population().agents()) {
        const auto &body = scene.bodies().world().body(agent.body());
        if (scene.view().overlaps(bounds(body)))
            ++visible;
        CHECK_MESSAGE(!collide(body, scene.bodies().world().body(scene.bodies().player())),
                      "Crowded spawn overlaps player");
    }
    CHECK_MESSAGE(visible >= 200, "Crowded population is not visible near the initial camera");
}

TEST_CASE("navigation rejects invalid areas and routes around walls to reachable endpoints") {
    kinetra::Navigation nav;
    for (const Aabb area : {Aabb{{1, 1}, {-1, -1}}, Aabb{{-1000, -1000}, {1000, 1000}},
                            Aabb{{0, 0}, {std::numeric_limits<float>::infinity(), 1}}}) {
        bool rejected = false;
        try {
            nav.rebuild(area, {});
        } catch (const std::invalid_argument &) {
            rejected = true;
        }
        CHECK_MESSAGE(rejected, "Invalid navigation area accepted");
    }
    Body wall;
    wall.motion = Motion::fixed;
    wall.shape = Shape::box;
    wall.position = {0, 0};
    wall.half_extents = {1, 7};
    nav.rebuild({{-20, -20}, {20, 20}}, {wall});
    const auto route = nav.path({-12, 0}, {12, 0});
    CHECK_MESSAGE(!route.empty(), "A* did not find a route around wall");
    Vec2 previous{-12, 0};
    bool detour = false;
    for (auto point : route) {
        detour = detour || std::abs(point.y) >= 7.85f;
        for (int sample = 0; sample <= 20; ++sample) {
            Body probe;
            probe.radius = 0.8f;
            probe.position = previous + (point - previous) * (float(sample) / 20.f);
            CHECK_MESSAGE(!collide(probe, wall), "Route crossed inflated obstacle");
        }
        previous = point;
    }
    CHECK_MESSAGE((detour && length(route.back() - Vec2{12, 0}) < 0.01f), "Wrong route endpoint or detour");
    const auto projected = nav.path({-12, 0}, {0, 0});
    CHECK_MESSAGE((!projected.empty() && nav.clear(projected.back(), projected.back()) &&
                   length(projected.back()) <= 2.01f),
                  "Blocked target did not resolve to closest reachable free space");
    CHECK_MESSAGE(nav.path({-12, 0}, {100, 0}).empty(), "Unloaded target accepted");
    wall.half_extents.y = 30;
    nav.rebuild({{-20, -20}, {20, 20}}, {wall});
    CHECK_MESSAGE(nav.path({-12, 0}, {12, 0}).empty(), "Unreachable target accepted");
    const auto reachable_side = nav.path({-12, 0}, {1.2f, 0});
    CHECK_MESSAGE((!reachable_side.empty() && reachable_side.back().x < -1.85f),
                  "Occupied goal resolved across a disconnected wall");
}

TEST_CASE("teleport walking and camera follow respect free space and manual input" *
          doctest::test_suite("long")) {
    demo::Simulation scene(0, 42);
    Camera2D camera;
    scene.stream(camera);
    CHECK_MESSAGE(scene.teleport({0, 0}), "Free teleport rejected");
    CHECK_MESSAGE(!scene.teleport({999, 999}), "Offscreen teleport accepted");
    const auto saved_player = scene.bodies().world().body(scene.bodies().player());
    const auto prop = scene.bodies().movers()[scene.bodies().mover_index(scene.bodies().player()) + 1];
    CHECK_MESSAGE((!scene.teleport(scene.bodies().world().body(prop).position) &&
                   same(saved_player, scene.bodies().world().body(scene.bodies().player()))),
                  "Teleport overlap accepted or rejection mutated player");
    CHECK_MESSAGE(scene.walk_to({12, 0}), "Player walk route missing");
    for (int i = 0; i < 1500; ++i)
        scene.update(1.f / 120, {});
    CHECK_MESSAGE(length(scene.bodies().world().body(scene.bodies().player()).position - Vec2{12, 0}) < 0.6f,
                  "Player failed to follow route to destination");
    CHECK_MESSAGE(scene.walk_to({-12, 0}), "Second walk route missing");
    demo::PlayerControl input;
    input.direction = {0, 1};
    scene.update(1.f / 120, input);
    CHECK_MESSAGE((!scene.walker().goal() && scene.walker().route().empty()),
                  "Manual input failed to cancel navigation");
    scene.set_following(true);
    scene.follow(camera);
    CHECK_MESSAGE(length(camera.position - scene.bodies().world().body(scene.bodies().player()).position) ==
                      0,
                  "Camera not centered");
    CHECK_MESSAGE(
        length(camera.world_to_screen(scene.bodies().world().body(scene.bodies().player()).position) -
               camera.viewport / 2) < 0.01f,
        "Player is not in screen center");
    scene.moving_body(scene.bodies().player()).velocity = {2, 3};
    CHECK_MESSAGE((scene.teleport({0, 0}) &&
                   length(scene.bodies().world().body(scene.bodies().player()).velocity) == 0),
                  "Teleport did not reset momentum");
}

TEST_CASE("the player and agents depart from static geometry they touch") {
    for (bool circle : {false, true}) {
        for (float angle : {0.f, 0.6f}) {
            Body obstacle;
            obstacle.motion = Motion::fixed;
            obstacle.shape = circle ? Shape::circle : Shape::box;
            obstacle.radius = 1;
            obstacle.half_extents = {1, 4};
            obstacle.angle = angle;
            demo::Simulation scene(0, 42);
            Body player;
            player.motion = Motion::controlled;
            player.shape = Shape::box;
            player.half_extents = {0.65f, 0.4f};
            player.angle = angle;
            player.position = rotated({-1.77f, 0}, angle);
            player.friction = 0;
            scene.arrange({player}, 0, {obstacle}, {{-20, -20}, {20, 20}});
            const auto goal = rotated({8, 0}, angle);
            CHECK_MESSAGE(!scene.streamer().navigation().clear(player.position, player.position),
                          "Recovery fixture is outside the planning margin");
            CHECK_MESSAGE(scene.walk_to(goal), "Player touching static geometry cannot plan departure");
            for (int tick = 0; tick < 2000; ++tick)
                scene.update(1.f / 120, {});
            CHECK_MESSAGE(length(scene.bodies().world().body(scene.bodies().player()).position - goal) <
                              0.45f,
                          "Player stayed stuck at static geometry");
            demo::Agent agent({}, 0, player.position, 42);
            Body walker = player;
            walker.shape = Shape::circle;
            walker.radius = 0.32f;
            walker.position = rotated({-1.34f, 0}, angle);
            agent.update_visibility({{-20, -20}, {20, 20}}, walker);
            agent.retarget(goal);
            agent.advance_navigation(1.f / 120, walker, scene.streamer().navigation(), route_wander());
            CHECK_MESSAGE(!agent.route().empty(), "Agent beside static geometry cannot plan departure");
            CHECK_MESSAGE(scene.streamer().navigation().path(obstacle.position, goal).empty(),
                          "Recovery allowed departure from inside solid geometry");
            World simulation;
            const auto walker_id = simulation.add(walker);
            simulation.add(obstacle);
            bool arrived = false;
            Steering settings;
            settings.max_speed = 4;
            settings.slow_radius = 1;
            settings.stop_radius = 0.08f;
            for (int tick = 0; tick < 2000 && !arrived; ++tick) {
                auto &body = simulation.body(walker_id);
                const auto target =
                    agent.advance_navigation(1.f / 120, body, scene.streamer().navigation(), route_wander());
                body.acceleration = steer(body, target, {}, settings);
                simulation.step(1.f / 120);
                arrived = length(body.position - goal) < 0.6f;
            }
            CHECK_MESSAGE(arrived, "Agent remained stuck after planning outward departure");
        }
    }
}

TEST_CASE("open-space routes go straight and rotated boxes block only their own shape") {
    kinetra::Navigation nav;
    nav.rebuild({{-20, -20}, {20, 20}}, {});
    const auto direct = nav.path({-10.3f, -8.2f}, {11.2f, 9.1f});
    CHECK_MESSAGE((direct.size() == 1 && length(direct.back() - Vec2{11.2f, 9.1f}) < 0.001f),
                  "Open-space diagonal should go directly to the exact click");
    const Body obstacle = wall_box(0.4f);
    nav.rebuild({{-20, -20}, {20, 20}}, {obstacle});
    CHECK_MESSAGE(nav.clear({3, 6}, {3, 6}), "Rotated box still uses oversized world AABB");
    CHECK_MESSAGE(!nav.clear({-12, 0}, {12, 0}), "Swept shortcut crossed rotated obstacle");
    CHECK_MESSAGE(nav.path({-12, 0}, {3, 6}).size() > 0, "Free click beside rotated obstacle was rejected");
}

TEST_CASE("the player follower detours around a wall and keeps a projected click endpoint") {
    const Body obstacle = wall_box(0);
    demo::Simulation scene(0, 42);
    scene.arrange({follower_player({-12, 0})}, 0, {obstacle}, {{-20, -20}, {20, 20}});
    CHECK_MESSAGE((scene.walk_to({12, 0}) && scene.walker().route().size() < 8),
                  "Wall detour retained grid staircase");
    for (int tick = 0; tick < 2400; ++tick) {
        scene.update(1.f / 120, {});
        const auto contact = collide(scene.bodies().world().body(scene.bodies().player()), obstacle);
        CHECK_MESSAGE((!contact || contact->penetration < 0.01f), "Follower cut into wall");
    }
    CHECK_MESSAGE(length(scene.bodies().world().body(scene.bodies().player()).position - Vec2{12, 0}) < 0.45f,
                  "Follower did not arrive around wall");
    REQUIRE_MESSAGE(
        (scene.walk_to({0, 0}) && scene.walker().goal() && length(*scene.walker().goal()) < 2.01f),
        "Player did not retain resolved click endpoint");
    const auto endpoint = *scene.walker().goal();
    for (int tick = 0; tick < 2400; ++tick)
        scene.update(1.f / 120, {});
    CHECK_MESSAGE(length(scene.bodies().world().body(scene.bodies().player()).position - endpoint) < 0.45f,
                  "Player did not arrive at projected endpoint");
}

TEST_CASE("the player's smoothed detour turns no sharp corner, is hardly longer and arrives (#247)") {
    const Body obstacle = wall_box(0);
    const Vec2 from{-12, 0}, to{12, 0};
    const auto detour = [&](demo::Simulation &scene, const demo::PathSettings &paths) {
        scene.tuning().paths = paths;
        scene.arrange({follower_player(from)}, 0, {obstacle}, {{-20, -20}, {20, 20}});
        REQUIRE(scene.walk_to(to));
        std::vector<Vec2> points{from};
        points.insert(points.end(), scene.walker().route().begin(), scene.walker().route().end());
        return points;
    };
    const auto length_of = [](const std::vector<Vec2> &points) {
        float whole = 0;
        for (std::size_t i = 1; i < points.size(); ++i)
            whole += length(points[i] - points[i - 1]);
        return whole;
    };
    demo::Simulation corners(0, 42), scene(0, 42);
    const auto direct = detour(corners, {}), smooth = detour(scene, demo::testing::smoothed_paths);
    REQUIRE(smooth.size() > 3);
    CHECK(length_of(smooth) < 1.02f * length_of(direct));
    for (std::size_t i = 2; i < smooth.size(); ++i)
        CHECK(dot(normalized(smooth[i - 1] - smooth[i - 2]), normalized(smooth[i] - smooth[i - 1])) > 0.95f);
    for (int tick = 0; tick < 2400; ++tick) {
        scene.update(1.f / 120, {});
        const auto contact = collide(scene.bodies().world().body(scene.bodies().player()), obstacle);
        CHECK_MESSAGE((!contact || contact->penetration < 0.01f), "Follower cut into wall");
    }
    CHECK(length(scene.bodies().world().body(scene.bodies().player()).position - to) < 0.45f);
}

TEST_CASE("the player's walk keeps its goal through a replan and a click on no point ends it") {
    demo::Simulation scene(0, 42);
    scene.arrange({follower_player({-12, 0})}, 0, {wall_box(0)}, {{-20, -20}, {20, 20}});
    REQUIRE(scene.walk_to({12, 0}));
    for (int tick = 0; tick < 300; ++tick) {
        scene.update(tick_seconds, {});
        REQUIRE_MESSAGE((scene.walker().goal() && *scene.walker().goal() == Vec2{12, 0}),
                        "The walk ended early or its goal moved");
    }
    CHECK_MESSAGE((!scene.walker().route().empty() && scene.walker().route().back() == Vec2{12, 0}),
                  "The replanned route must still end at the goal");
    CHECK_FALSE(scene.walk_to({std::numeric_limits<float>::quiet_NaN(), 0}));
    CHECK_MESSAGE((!scene.walker().goal() && scene.walker().route().empty()),
                  "A walk to no point must end the walk the player had");
}

TEST_CASE("an agent follower arrives around a wall and physically resumes wandering") {
    const Body obstacle = wall_box(0);
    demo::Simulation crowd(1, 42);
    crowd.tuning() = route_wander();
    Camera2D camera;
    camera.viewport = {8, 8};
    camera.position = crowd.population().agents().front().home();
    crowd.moving_body(crowd.bodies().player()).position = camera.position;
    crowd.stream(camera);
    Body walker;
    walker.position = {-12, 0};
    walker.motion = Motion::controlled;
    walker.radius = 0.32f;
    walker.friction = 0;
    crowd.arrange({walker, follower_player({-12, -15})}, 1, {obstacle}, {{-20, -20}, {20, 20}});
    crowd.target_agents({12, 0});
    bool arrived = false;
    for (int tick = 0; tick < 2400 && !arrived; ++tick) {
        crowd.update(1.f / 120, {});
        const auto &moving = crowd.bodies().world().body(0);
        const auto contact = collide(moving, obstacle);
        CHECK_MESSAGE((!contact || contact->penetration < 0.01f), "Agent follower cut into wall");
        arrived = length(moving.position - Vec2{12, 0}) < 0.6f;
    }
    CHECK_MESSAGE(arrived, "Autonomous agent did not arrive around wall");
    bool resumed_wander = false;
    for (int tick = 0; tick < 1200 && !resumed_wander; ++tick) {
        crowd.update(1.f / 120, {});
        const auto &moving = crowd.bodies().world().body(0);
        const auto contact = collide(moving, obstacle);
        CHECK_MESSAGE((!contact || contact->penetration < 0.01f), "Resumed wander cut through the wall");
        resumed_wander =
            crowd.population().agents().front().wandering() && length(moving.position - Vec2{12, 0}) > 2;
    }
    CHECK_MESSAGE(resumed_wander, "Agent reached its order but did not physically resume wandering");
}

TEST_CASE("circle obstacles keep swept route clearance and occupied goals resolve to reachable endpoints") {
    Body obstacle = wall_box(0);
    obstacle.shape = Shape::circle;
    obstacle.radius = 2;
    kinetra::Navigation nav;
    nav.rebuild({{-20, -20}, {20, 20}}, {obstacle});
    CHECK_MESSAGE(nav.clear({2.2f, 2.2f}, {2.2f, 2.2f}), "Circle clearance used square bounds");
    const auto round_route = nav.path({-8, 0}, {8, 0});
    CHECK_MESSAGE(!round_route.empty(), "Circle detour missing");
    Vec2 previous{-8, 0};
    for (const auto point : round_route) {
        CHECK_MESSAGE(nav.clear(previous, point), "Smoothed circle route lacks swept clearance");
        previous = point;
    }
    demo::Agent agent({}, 0, {-8, 0});
    Body body;
    body.position = {-8, 0};
    agent.update_visibility({{-20, -20}, {20, 20}}, body);
    agent.retarget({0, 0});
    agent.advance_navigation(1.f / 120, body, nav, route_wander());
    CHECK_MESSAGE(
        (!agent.route().empty() && nav.clear(agent.goal(), agent.goal()) && length(agent.goal()) <= 3.01f),
        "Agent did not adopt reachable endpoint for occupied goal");
}

TEST_CASE("a ghost camera neither activates agents nor rejects free teleports") {
    demo::Simulation scene(12, 42);
    Camera2D camera;
    scene.stream(camera);
    std::vector<bool> active;
    std::vector<Vec2> goals;
    for (const auto &agent : scene.population().agents()) {
        active.push_back(agent.active());
        goals.push_back(agent.goal());
    }
    camera.position = {1000, 1000};
    camera.pixels_per_unit = 5;
    scene.stream(camera);
    CHECK_MESSAGE(active.size() == scene.population().agents().size(),
                  "Ghost camera changed resident population");
    scene.target_agents({1, 2});
    for (std::size_t i = 0; i < active.size(); ++i) {
        const auto &agent = scene.population().agents()[i];
        CHECK_MESSAGE(agent.active() == active[i], "Ghost camera changed agent activation");
        if (!active[i])
            CHECK_MESSAGE((agent.route().empty() && length(agent.goal() - goals[i]) == 0),
                          "Dormant agent received a path or group goal");
    }
    auto candidate = scene.bodies().world().body(scene.bodies().player());
    bool free_destination = false;
    for (int x = 0; x < 20 && !free_destination; ++x) {
        candidate.position = camera.position + Vec2{float(x), 0};
        free_destination = !scene.streamer().terrain().blocked(candidate);
    }
    CHECK_MESSAGE(
        (free_destination && scene.teleport(candidate.position) &&
         length(scene.bodies().world().body(scene.bodies().player()).position - candidate.position) == 0),
        "Ghost teleport rejected a free nonresident destination");
}

TEST_CASE("the population is seeded and dispersed and streams without duplicates or invalid handles") {
    demo::Simulation scene(100, 42), repeat(100, 42), different(100, 43);
    bool spread = false, changed = false;
    for (std::size_t i = 0; i < scene.population().agents().size(); ++i) {
        const auto &body = scene.bodies().world().body(scene.population().agents()[i].body());
        CHECK_MESSAGE(same(body, repeat.bodies().world().body(repeat.population().agents()[i].body())),
                      "Population seed not repeatable");
        changed = changed ||
                  !same(body, different.bodies().world().body(different.population().agents()[i].body()));
        spread = spread || length(body.position - Vec2{0, -18}) > 25;
        for (std::size_t j = 0; j < i; ++j)
            CHECK_MESSAGE(!collide(body, scene.bodies().world().body(scene.population().agents()[j].body())),
                          "Spawned agents overlap");
    }
    CHECK_MESSAGE((spread && changed), "Population not dispersed or seed independent");
    Camera2D camera;
    scene.stream(camera);
    scene.moving_body(scene.bodies().player()).position = {500, 500};
    camera.position = {500, 500};
    scene.stream(camera);
    CHECK_MESSAGE(!scene.population().agents().empty(), "Exploration did not generate agents");
    const auto generated_count = scene.population().agents().size();
    scene.stream(camera);
    CHECK_MESSAGE(scene.population().agents().size() == generated_count,
                  "Stationary camera duplicated agents");
    for (const auto &agent : scene.population().agents()) {
        CHECK_MESSAGE(agent.home().x > 400, "Distant agent was retained");
        CHECK_MESSAGE((scene.bodies().moves(agent.body()) && agent.body() != scene.bodies().player()),
                      "Eviction left an agent without its body");
    }
    const auto player_before = scene.bodies().world().body(scene.bodies().player());
    camera.position = {};
    scene.stream(camera);
    CHECK_MESSAGE(same(player_before, scene.bodies().world().body(scene.bodies().player())),
                  "Eviction mutated player");
    CHECK_MESSAGE(scene.population().agents().size() <= demo::Population::maximum_agents,
                  "Population cap exceeded");
}
TEST_CASE("orders reach only their agents and stalled commands resume wandering" *
          doctest::test_suite("long")) {
    demo::Simulation scene(2, 42);
    Camera2D selection_camera;
    selection_camera.viewport = {4000, 4000};
    scene.stream(selection_camera);
    const auto first = scene.population().agents()[0].home(), second = scene.population().agents()[1].home();
    CHECK_MESSAGE(scene.select_or_target(first), "Agent click did not select");
    CHECK_MESSAGE(scene.select_or_target({400, 400}), "Selected agent did not accept goal");
    CHECK_MESSAGE((length(scene.population().agents()[0].goal() - Vec2{400, 400}) == 0 &&
                   length(scene.population().agents()[1].goal() - second) == 0),
                  "Individual order affected another agent");
    scene.target_agents({500, 500});
    for (const auto &agent : scene.population().agents())
        CHECK_MESSAGE((!agent.active() || length(agent.goal() - Vec2{500, 500}) == 0),
                      "Group order skipped active agent");
    kinetra::Navigation navigation;
    navigation.rebuild({{-30, -30}, {30, 30}}, {});
    Body body;
    demo::Agent agent({}, 0, {});
    agent.update_visibility({{-30, -30}, {30, 30}}, body);
    agent.retarget({500, 500});
    for (int elapsed = 0; elapsed < 21; ++elapsed)
        agent.advance_navigation(1, body, navigation, route_wander());
    CHECK_MESSAGE((agent.wandering() && !agent.route().empty()), "Stalled command never resumed wandering");
}

TEST_CASE("an arranged scene holds the movers, then the obstacles, and plans around them") {
    demo::Simulation scene(1, 42);
    scene.set_gravity({0, -1});
    const Body obstacle = wall_box(0);
    Body walker;
    walker.motion = Motion::controlled;
    walker.radius = 0.32f;
    walker.position = {-12, 0};
    scene.arrange({walker, follower_player({-12, -15})}, 1, {obstacle}, {{-20, -20}, {20, 20}});
    REQUIRE(scene.bodies().world().bodies().size() == 3);
    REQUIRE(scene.bodies().moving_count() == 2);
    CHECK(scene.bodies().player() == scene.bodies().movers()[1]);
    CHECK(same(scene.bodies().world().body(0), walker));
    CHECK(same(scene.bodies().world().body(2), obstacle));
    CHECK(scene.bodies().world().handle(0) == scene.bodies().movers()[0]);
    CHECK(scene.streamer().handles().size() == 1);
    CHECK(scene.bodies().world().handle(2) == scene.streamer().handles()[0]);
    CHECK(scene.bodies().world().gravity.y == -1);
    REQUIRE(scene.population().agents().size() == 1);
    CHECK(scene.population().agents()[0].body() == scene.bodies().movers()[0]);
    CHECK_FALSE(scene.walker().goal());
    CHECK_FALSE(scene.streamer().navigation().clear({-12, 0}, {12, 0}));
    CHECK_FALSE(scene.streamer().navigation().path({-12, 0}, {12, 0}).empty());
}

TEST_CASE("an arranged scene lies relative to the chunk that holds its center") {
    demo::Simulation scene(1, 42);
    CHECK(scene.origin() == Vec2{});
    const auto &agent = scene.population().agents()[0];
    const Vec2 home = agent.home(), goal = agent.goal();
    const Vec2 far{32768, -64};
    Body walker;
    walker.motion = Motion::controlled;
    walker.radius = 0.32f;
    walker.position = far + Vec2{-12, 0};
    Body obstacle = wall_box(0);
    obstacle.position = far;
    scene.arrange({walker, follower_player(far + Vec2{-12, -15})}, 1, {obstacle},
                  {far + Vec2{-15, -15}, far + Vec2{25, 25}});
    CHECK(scene.origin() == far);
    CHECK(scene.bodies().world().body(scene.bodies().movers()[0]).position == Vec2{-12, 0});
    CHECK(scene.bodies().world().body(scene.bodies().player()).position == Vec2{-12, -15});
    CHECK(scene.streamer().loaded()[0].position == Vec2{});
    CHECK_FALSE(scene.streamer().navigation().clear({-12, 0}, {12, 0}));
    CHECK_FALSE(scene.streamer().navigation().path({-12, 0}, {12, 0}).empty());
    CHECK(agent.home() == home - far);
    CHECK(agent.goal() == goal - far);
    walker.position -= far;
    obstacle.position = {};
    scene.arrange({walker, follower_player({-12, -15})}, 1, {obstacle}, {{-15, -15}, {25, 25}});
    CHECK(scene.origin() == Vec2{});
    CHECK(scene.bodies().world().body(scene.bodies().movers()[0]).position == walker.position);
    CHECK(distance(agent.home(), home) <= 1.f / 512);
    CHECK(distance(agent.goal(), goal) <= 1.f / 512);
}

TEST_CASE("a local origin that moves removes the showcase, whose points stay in the world") {
    for (const bool far : {false, true}) {
        CAPTURE(far);
        demo::Simulation scene(0, 7, demo::Scenario::doorway);
        REQUIRE(scene.showcase().showcase());
        const Vec2 offset = far ? Vec2{1024 * demo::Terrain::chunk_size, 0} : Vec2{};
        std::vector<Body> movers;
        for (const auto mover : scene.bodies().movers()) {
            movers.push_back(scene.bodies().world().body(mover));
            movers.back().position += offset;
        }
        scene.arrange(movers, scene.bodies().mover_index(scene.bodies().player()), {},
                      {Vec2{-22, -14} + offset, Vec2{22, 14} + offset});
        CHECK(scene.origin() == offset);
        CHECK(scene.showcase().showcase().has_value() == !far);
    }
}

TEST_CASE(
    "an agent pushed off its route plans again once terrain blocks its way, at most every quarter second") {
    demo::Simulation scene(0, 7, demo::Scenario::gravity);
    Body wall = wall_box(0);
    Body agent;
    agent.motion = Motion::controlled;
    agent.radius = 0.32f;
    agent.position = {-4, 0};
    scene.arrange({agent, follower_player({-12, -12})}, 1, {wall}, {{-20, -20}, {20, 20}});
    scene.place_agents(scene.bodies().movers().subspan(0, 1), 7);
    scene.command_agent(0, {4, 0});
    constexpr float dt = 1.f / 120;
    scene.update(dt, {});
    const auto &trip = scene.population().agents()[0];
    REQUIRE_FALSE(trip.route().empty());
    REQUIRE(trip.replan_in() == 2.f);
    const auto push = [&](Vec2 to) {
        auto &body = scene.moving_body(trip.body());
        body.position = to;
        body.velocity = {};
    };
    const int quarter = int(demo::Agent::off_route_replan_seconds / dt) + 3;
    for (int t = 0; t < quarter; ++t)
        scene.update(dt, {});
    push({1.6f, 0});
    scene.update(dt, {});
    CHECK(trip.replan_in() == 2.f);
    int planned_at = 0;
    for (int t = 1; t <= 40 && planned_at == 0; ++t) {
        push({-1.6f, 3});
        scene.update(dt, {});
        if (trip.replan_in() == 2.f)
            planned_at = t;
    }
    CHECK(planned_at >= int(demo::Agent::off_route_replan_seconds / dt));
    CHECK(planned_at <= int(demo::Agent::off_route_replan_seconds / dt) + 3);
}

namespace {
std::pair<double, double> in_world(const demo::Simulation &scene, Vec2 point) {
    return {double(scene.origin().x) + point.x, double(scene.origin().y) + point.y};
}

bool rounded_once(const demo::Simulation &scene, Vec2 point, std::pair<double, double> world) {
    const auto [x, y] = in_world(scene, point);
    const auto half_step = [](float value) {
        return 0.5 * double(std::nextafter(std::abs(value), std::numeric_limits<float>::infinity()) -
                            std::abs(value));
    };
    return std::abs(x - world.first) <= half_step(point.x) &&
           std::abs(y - world.second) <= half_step(point.y);
}

void take_player(demo::Simulation &scene, Camera2D &camera, Vec2 to) {
    scene.set_following(false);
    camera.position = to;
    scene.stream(camera);
    bool moved = false;
    for (int k = 0; k < 40 && !moved; ++k)
        moved = scene.teleport(to + Vec2{0, float(k % 2 ? k : -k) * 0.5f});
    REQUIRE(moved);
    scene.set_following(true);
    scene.follow(camera);
}
}

TEST_CASE("a floating origin moves to the player's chunk and keeps the world where it was") {
    demo::Simulation scene(8, 42);
    scene.set_passing(true);
    Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = 17;
    const float limit = float(demo::Simulation::rebase_chunks) * demo::Terrain::chunk_size;
    take_player(scene, camera, {limit - 12, -18});
    for (int t = 0; t < 120; ++t) {
        scene.follow(camera);
        scene.stream(camera);
        scene.update(1.f / 120, {});
    }
    CHECK(scene.origin() == Vec2{});
    REQUIRE(scene.population().agents().size() > 8);
    const auto player = scene.bodies().player();
    take_player(scene, camera, {limit + 4, -18});
    REQUIRE(scene.walk_to(scene.bodies().body(player).position + Vec2{-6, 0}));
    using Key = std::pair<std::uint32_t, std::uint32_t>;
    const auto key = [](BodyHandle handle) { return Key{handle.slot, handle.generation}; };
    std::map<Key, std::pair<double, double>> before;
    for (const auto handle : scene.bodies().world().handles())
        before[key(handle)] = in_world(scene, scene.bodies().body(handle).position);
    std::map<Key, std::array<std::pair<double, double>, 2>> points;
    for (const auto &agent : scene.population().agents())
        points[key(agent.body())] = {in_world(scene, agent.home()), in_world(scene, agent.goal())};
    const auto walk_goal = in_world(scene, *scene.walker().goal());
    const auto view = scene.view();
    const auto origin = scene.origin();
    scene.stream(camera);
    CHECK(scene.origin() == Vec2{limit, -demo::Terrain::chunk_size});
    const auto offset = origin - scene.origin();
    std::size_t kept = 0;
    for (const auto handle : scene.bodies().world().handles())
        if (const auto it = before.find(key(handle)); it != before.end() && handle != player) {
            CHECK(rounded_once(scene, scene.bodies().body(handle).position, it->second));
            ++kept;
        }
    CHECK(kept > 100);
    for (const auto &agent : scene.population().agents())
        if (const auto it = points.find(key(agent.body())); it != points.end()) {
            CHECK(rounded_once(scene, agent.home(), it->second[0]));
            CHECK(rounded_once(scene, agent.goal(), it->second[1]));
        }
    REQUIRE(scene.walker().goal());
    CHECK(rounded_once(scene, *scene.walker().goal(), walk_goal));
    CHECK(scene.view().min == view.min + offset);
    CHECK(scene.view().max == view.max + offset);
    for (std::size_t i = 0; i < scene.streamer().loaded().size(); ++i)
        CHECK(std::abs(scene.streamer().loaded()[i].position.x) < 2 * limit);
}

TEST_CASE("arranging a player or agent outside the movers is rejected before anything changes") {
    demo::Simulation scene(1, 42);
    const std::vector<Body> before(scene.bodies().world().bodies().begin(),
                                   scene.bodies().world().bodies().end());
    const auto player = scene.bodies().player();
    CHECK_THROWS_AS(scene.arrange({follower_player({0, 0})}, 0, {}, {{-20, -20}, {20, 20}}),
                    std::invalid_argument);
    CHECK_THROWS_AS(scene.arrange({Body{}, follower_player({0, 0})}, 2, {}, {{-20, -20}, {20, 20}}),
                    std::invalid_argument);
    CHECK_THROWS_AS(scene.arrange({follower_player({0, 0}), Body{}}, 0, {}, {{-20, -20}, {20, 20}}),
                    std::invalid_argument);
    REQUIRE(scene.bodies().world().bodies().size() == before.size());
    for (std::size_t i = 0; i < before.size(); ++i)
        CHECK(same(scene.bodies().world().body(i), before[i]));
    CHECK(scene.bodies().player() == player);
}

TEST_CASE("only moving bodies can be placed through the scene") {
    demo::Simulation scene(2, 42);
    Camera2D camera;
    scene.stream(camera);
    REQUIRE(scene.bodies().world().bodies().size() > scene.bodies().moving_count());
    scene.moving_body(scene.bodies().player()).position = {1, 2};
    CHECK(scene.bodies().world().body(scene.bodies().player()).position.y == 2);
    CHECK_THROWS_AS(
        scene.moving_body(scene.bodies().world().handle(scene.bodies().world().bodies().size() - 1)),
        std::out_of_range);
    CHECK_THROWS_AS(scene.moving_body(kinetra::BodyHandle{}), std::out_of_range);
}

namespace {
using WallKey = std::array<float, 6>;
using WallCounts = std::map<WallKey, int>;

WallKey wall_key(const Body &wall) {
    return {wall.position.x,     wall.position.y,     wall.radius,
            wall.half_extents.x, wall.half_extents.y, wall.angle};
}

WallCounts walls_of_floor(const demo::Simulation &scene, std::uint32_t seed) {
    const Vec2 origin = scene.origin();
    demo::Terrain terrain(seed);
    terrain.update({scene.view().min + origin, scene.view().max + origin});
    WallCounts walls;
    for (const auto &[coordinate, chunk] : terrain.chunks())
        for (Body wall : chunk) {
            wall.position -= origin;
            if (scene.view().overlaps(bounds(wall)))
                ++walls[wall_key(wall)];
        }
    return walls;
}

WallCounts walls_shown(const demo::Simulation &scene) {
    WallCounts walls;
    for (const auto &wall : scene.streamer().loaded())
        if (scene.view().overlaps(bounds(wall)))
            ++walls[wall_key(wall)];
    for (const auto &wall : scene.unloaded_terrain())
        ++walls[wall_key(wall)];
    return walls;
}

void place_player(demo::Simulation &scene, Vec2 at) {
    scene.moving_body(scene.bodies().player()).position = at;
}
}

TEST_CASE("loaded and unloaded walls are every wall of a free camera's floor exactly once, wherever the "
          "player goes (#1355)") {
    constexpr std::uint32_t seed = 7;
    for (const Vec2 step : {Vec2{3, 0}, Vec2{-3, 0}, Vec2{0, 3}, Vec2{0, -3}, Vec2{-2, 1.5f}}) {
        CAPTURE(step.x);
        CAPTURE(step.y);
        demo::Simulation scene(0, seed);
        scene.set_following(false);
        Camera2D camera;
        camera.viewport = {1280, 800};
        camera.pixels_per_unit = 5;
        camera.position = step * 40.f;
        std::size_t unloaded = 0;
        for (int i = 0; i <= 16; ++i) {
            place_player(scene, step * float(i));
            scene.stream(camera);
            const auto expected = walls_of_floor(scene, seed);
            REQUIRE(expected.size() > 50);
            CHECK(walls_shown(scene) == expected);
            unloaded += scene.unloaded_terrain().size();
        }
        CHECK(unloaded > 0);
    }
}

TEST_CASE("the unloaded walls lie in the frame of a floating origin that moved (#1355)") {
    constexpr std::uint32_t seed = 42;
    const float limit = float(demo::Simulation::rebase_chunks) * demo::Terrain::chunk_size;
    demo::Simulation scene(0, seed);
    scene.set_following(false);
    Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = 5;
    int moves = 0;
    for (float x = limit - 20; x < limit + 20; x += 4) {
        const Vec2 before = scene.origin();
        const Vec2 at = Vec2{x, -40} - before;
        place_player(scene, at);
        camera.position = at + Vec2{90, 0};
        scene.stream(camera);
        moves += scene.origin() != before;
        CHECK_FALSE(scene.unloaded_terrain().empty());
        CHECK(walls_shown(scene) == walls_of_floor(scene, seed));
    }
    CHECK(moves == 1);
}

TEST_CASE("a floor far from the player is all unloaded, and what a free camera sees loads nothing (#1355)") {
    demo::Simulation watched(0, 42);
    demo::Simulation alone(0, 42);
    watched.set_following(false);
    Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = 17;
    alone.stream(camera);
    camera.position = {-3000, 2000};
    camera.pixels_per_unit = 5;
    watched.stream(camera);
    const auto expected = walls_of_floor(watched, 42);
    REQUIRE(expected.size() > 50);
    WallCounts unloaded;
    for (const auto &wall : watched.unloaded_terrain())
        ++unloaded[wall_key(wall)];
    CHECK(unloaded == expected);
    CHECK(watched.streamer().loaded().size() == alone.streamer().loaded().size());
    CHECK(watched.streamer().terrain().chunks().size() == alone.streamer().terrain().chunks().size());
    CHECK(watched.bodies().world().bodies().size() == alone.bodies().world().bodies().size());
}

TEST_CASE("a restored scene has the unloaded walls of the scene that was stored (#1355)") {
    demo::Simulation scene(0, 42);
    scene.set_following(false);
    Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = 5;
    camera.position = {100, 0};
    scene.stream(camera);
    place_player(scene, {14, 0});
    scene.stream(camera);
    std::stringstream stored;
    scene.store(stored);
    const auto restored = demo::Simulation::restored(stored);
    CHECK_FALSE(restored.unloaded_terrain().empty());
    CHECK(walls_shown(restored) == walls_of_floor(scene, 42));
}
