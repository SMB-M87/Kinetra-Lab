// Headless tests for the Demo application layer: input commands, pause, time scale and
// single steps, camera, pointer actions, avoidance mode, tuning, player intent, drawn
// poses and their snapshots, the trails of the AIDS layer, and agents that stay around the
// player and clear of terrain, without a window.
#include "demo/application.h"
#include "demo/debug/trails.h"
#include "demo/frame/snapshots.h"
#include "demo/input/mapping.h"
#include "demo/testing/scenes.h"
#include "demo/world/inspector.h"
#include "demo/zoom.h"
#include "kinetra_lab/inspector_trace.h"

#include <kinetra/simulation/avoidance.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/simulation/steering.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

using namespace demo;
using namespace kinetra;

namespace {
using demo::testing::frame_seconds;
using demo::testing::session_camera;

Vec2 player_position(const Application &application) {
    return demo::testing::player_position(application.simulation());
}

/// Summed path length in world units that the active agents cover in `frames` frames.
float distance_covered(Application &application, Camera2D &camera, int frames) {
    float covered = 0;
    for (int frame = 0; frame < frames; ++frame) {
        std::vector<Vec2> before;
        for (const auto &agent : application.simulation().population().agents())
            before.push_back(application.simulation().bodies().world().body(agent.body()).position);
        application.advance(frame_seconds, {}, camera);
        // A standing player streams nothing in or out, so the agents keep their order.
        const auto agents = application.simulation().population().agents();
        REQUIRE(agents.size() == before.size());
        for (std::size_t i = 0; i < agents.size(); ++i)
            covered += distance(application.simulation().bodies().world().body(agents[i].body()).position,
                                before[i]);
    }
    return covered;
}

/// The loaded terrain body of `shape` that lies nearest to the player of `scene`.
Body nearest_terrain(const Simulation &scene, Shape shape) {
    const Vec2 player = scene.bodies().body(scene.bodies().player()).position;
    std::optional<Body> nearest;
    for (const auto &body : scene.streamer().loaded())
        if (body.shape == shape &&
            (!nearest || distance(body.position, player) < distance(nearest->position, player)))
            nearest = body;
    REQUIRE_MESSAGE(nearest.has_value(), "The scene loaded no terrain of the wanted shape");
    return *nearest;
}
} // namespace

TEST_CASE("a steering wanderer heading for terrain gets away from it without touching it") {
    // Distance in world units between the agent and the obstacle's bounding circle at the start.
    constexpr float start_gap = 3;
    // Six simulated seconds: the agent reaches the obstacle in under one. Reciprocal
    // avoidance then slows it down in front of a wide box for up to three before it
    // finds the way around.
    constexpr int ticks = 720;
    for (const bool reciprocal : {true, false})
        for (const Shape shape : {Shape::circle, Shape::box}) {
            CAPTURE(reciprocal);
            CAPTURE(static_cast<int>(shape));
            Simulation scene(1, 42);
            scene.set_reciprocal_avoidance(reciprocal);
            // The agent walks a straight line unless avoidance turns it, and its home
            // range does not pull it away from the obstacle.
            scene.tuning().wander.jitter = 0;
            scene.tuning().wander.range = 1e6f;
            const Camera2D camera = session_camera();
            scene.stream(camera);
            const Body obstacle = nearest_terrain(scene, shape);
            // Approach a box across its long side, which is the widest face it has.
            const Vec2 approach =
                rotated(obstacle.shape == Shape::box && obstacle.half_extents.x > obstacle.half_extents.y
                            ? Vec2{0, -1}
                            : Vec2{-1, 0},
                        obstacle.angle);
            const auto id = scene.population().agents().front().body();
            const float start_distance = bounding_radius(obstacle) + start_gap;
            scene.moving_body(id).position = obstacle.position - approach * start_distance;
            scene.moving_body(id).velocity = approach * scene.tuning().motion.max_speed;
            REQUIRE_MESSAGE(!scene.streamer().terrain().blocked(scene.bodies().world().body(id)),
                            "The agent starts inside terrain");
            float covered = 0;
            for (int tick = 0; tick < ticks; ++tick) {
                INFO("tick " << tick);
                const Vec2 before = scene.bodies().world().body(id).position;
                scene.stream(camera);
                scene.update(float(frame_seconds), {});
                const Body &agent = scene.bodies().world().body(id);
                REQUIRE_MESSAGE(scene.population().agents().front().steers_without_route(),
                                "The agent stopped wandering by steering");
                covered += distance(agent.position, before);
                // Without avoidance of terrain the agent runs into the obstacle and physics
                // has to push it out again. Avoidance keeps its clearance, so the shapes
                // never even touch, which also rules out any deeper overlap.
                const auto terrain = scene.streamer().loaded();
                const bool touching = std::any_of(terrain.begin(), terrain.end(), [&](const Body &body) {
                    return collide(agent, body).has_value();
                });
                REQUIRE_MESSAGE(!touching, "A steering wanderer touched terrain");
            }
            const Vec2 end = scene.bodies().world().body(id).position;
            INFO("covered " << covered << ", ended " << distance(end, obstacle.position)
                            << " from the obstacle, started " << start_distance);
            // Stopped in front of the obstacle it would have covered the start gap only.
            CHECK_MESSAGE(covered > scene.tuning().motion.max_speed * float(ticks * frame_seconds) / 3,
                          "A steering wanderer did not keep moving at terrain");
            CHECK_MESSAGE(distance(end, obstacle.position) > start_distance,
                          "A steering wanderer stayed at the obstacle it headed for");
        }
}

TEST_CASE("the default tuning equals the former literals of the scene and is valid") {
    const Tuning tuning;
    CHECK(tuning.motion.max_speed == 4);
    CHECK(tuning.motion.max_acceleration == 12);
    CHECK(tuning.motion.response_time == 0.25f);
    CHECK(tuning.motion.lookahead == 0.8f);
    CHECK(tuning.motion.clearance == 0.05f);
    CHECK(tuning.motion.separation_radius == 1.6f);
    CHECK(tuning.motion.separation_weight == 0.65f);
    CHECK(tuning.motion.horizon == 1.5f);
    CHECK(tuning.motion.passing_bias == 0.05f);
    CHECK(slow_radius == 1);
    CHECK(stop_radius == 0.08f);
    CHECK(tuning.wander.mode == WanderMode::steering);
    CHECK(tuning.wander.range == 12);
    CHECK(tuning.wander.reach == 3);
    CHECK(tuning.wander.jitter == 4);
    CHECK_NOTHROW(validate(tuning));
    // The engine's own defaults are where the scene's literals for acceleration, response
    // time, horizon and passing bias came from.
    CHECK(tuning.motion.max_acceleration == Steering{}.max_acceleration);
    CHECK(tuning.motion.response_time == Steering{}.response_time);
    CHECK(tuning.motion.horizon == AvoidanceSettings{}.horizon);
    CHECK(tuning.motion.passing_bias == AvoidanceSettings{}.passing_bias);
    const Application application(0, 42);
    CHECK_MESSAGE((application.tuning().motion.max_speed == 4 &&
                   application.tuning().wander.mode == WanderMode::steering),
                  "A new application does not start from the default tuning");
}

TEST_CASE("tuning validation rejects values that are not finite or out of range") {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float infinity = std::numeric_limits<float>::infinity();
    const auto rejected = [](const Tuning &tuning) {
        try {
            validate(tuning);
        } catch (const std::invalid_argument &) {
            return true;
        }
        return false;
    };
    // Values that must be positive.
    for (const auto member : {&MotionTuning::max_speed, &MotionTuning::max_acceleration,
                              &MotionTuning::response_time, &MotionTuning::horizon})
        for (const float bad : {0.f, -1.f, nan, infinity}) {
            Tuning tuning;
            tuning.motion.*member = bad;
            CHECK_MESSAGE(rejected(tuning), "A motion value that must be positive was accepted");
        }
    for (const auto member : {&WanderTuning::range, &WanderTuning::reach})
        for (const float bad : {0.f, -1.f, nan, infinity}) {
            Tuning tuning;
            tuning.wander.*member = bad;
            CHECK_MESSAGE(rejected(tuning), "A wander value that must be positive was accepted");
        }
    // Values that may be zero, which switches their effect off.
    for (const auto member :
         {&MotionTuning::lookahead, &MotionTuning::clearance, &MotionTuning::separation_radius,
          &MotionTuning::separation_weight, &MotionTuning::passing_bias}) {
        for (const float bad : {-1.f, nan, infinity}) {
            Tuning tuning;
            tuning.motion.*member = bad;
            CHECK_MESSAGE(rejected(tuning), "A negative or non-finite motion value was accepted");
        }
        Tuning tuning;
        tuning.motion.*member = 0;
        CHECK_MESSAGE(!rejected(tuning), "A motion value that may be zero was rejected");
    }
    for (const float bad : {-1.f, nan, infinity}) {
        Tuning tuning;
        tuning.wander.jitter = bad;
        CHECK_MESSAGE(rejected(tuning), "A negative or non-finite wander jitter was accepted");
    }
    Tuning steady;
    steady.wander.jitter = 0;
    CHECK_MESSAGE(!rejected(steady), "A wander without jitter was rejected");
    Tuning unknown_mode;
    unknown_mode.wander.mode = static_cast<WanderMode>(7);
    CHECK_MESSAGE(rejected(unknown_mode), "An unknown wander mode was accepted");

    // The scene refuses to run a tick on invalid values and leaves its bodies alone.
    Application application(4, 42);
    Camera2D camera = session_camera();
    application.advance(frame_seconds, {}, camera);
    const Vec2 before = player_position(application);
    application.tuning().motion.max_speed = nan;
    FrameCommands commands;
    commands.player.direction = {1, 0};
    CHECK_THROWS_AS(application.advance(frame_seconds, commands, camera), std::invalid_argument);
    CHECK_MESSAGE(length(player_position(application) - before) == 0, "A rejected tick moved the player");
    application.tuning() = Tuning{};
    CHECK_NOTHROW(application.advance(frame_seconds, commands, camera));
}

TEST_CASE("a larger top speed makes agents cover more distance in the same time") {
    // Three simulated seconds.
    constexpr int frames = 360;
    Application slow(12, 42), fast(12, 42);
    fast.tuning().motion.max_speed = 8;
    Camera2D slow_camera = session_camera(), fast_camera = session_camera();
    // The first frame streams the population in; measure from the second one.
    slow.advance(frame_seconds, {}, slow_camera);
    fast.advance(frame_seconds, {}, fast_camera);
    const float slow_distance = distance_covered(slow, slow_camera, frames);
    const float fast_distance = distance_covered(fast, fast_camera, frames);
    INFO("covered at 4 units per second: " << slow_distance << ", at 8: " << fast_distance);
    CHECK(slow_distance > 0);
    // Well short of double: with the same acceleration a faster agent takes longer to
    // reach its speed and to turn.
    CHECK(fast_distance > slow_distance * 1.25f);
}

TEST_CASE("half the time scale runs half as many fixed ticks") {
    // Sixteen ticks of elapsed time are the most one frame may run.
    constexpr double elapsed = 16.0 / 120;
    FrameCommands commands;
    commands.player.direction = {1, 0};
    Application half_speed(0, 42), half_time(0, 42), full(0, 42);
    Camera2D camera;
    const Vec2 start = player_position(full);
    full.advance(elapsed, commands, camera);
    half_time.advance(elapsed / 2, commands, camera);
    commands.ups = demo::real_time_ups / 2;
    half_speed.advance(elapsed, commands, camera);
    CHECK_MESSAGE(player_position(half_time).x > start.x, "The player did not move");
    CHECK_MESSAGE(length(player_position(half_speed) - player_position(half_time)) == 0,
                  "Half the UPS did not run the ticks of half the time");
    CHECK_MESSAGE(player_position(full).x > player_position(half_speed).x,
                  "Half the UPS ran as far as full speed");
    // Ticks accumulate across frames: two half ticks make one.
    Application slow(0, 42), reference(0, 42);
    slow.advance(1.0 / 120, commands, camera);
    CHECK_MESSAGE(length(player_position(slow) - start) == 0, "Half a tick at half the UPS ran a tick");
    slow.advance(1.0 / 120, commands, camera);
    commands.ups = demo::real_time_ups;
    reference.advance(1.0 / 120, commands, camera);
    CHECK_MESSAGE(length(player_position(slow) - player_position(reference)) == 0,
                  "Two half ticks at half the UPS did not run exactly one tick");
}

TEST_CASE("the tick limit drops the backlog, and a high UPS runs the same ticks as real time") {
    FrameCommands commands;
    commands.player.direction = {1, 0};
    Camera2D camera;
    Application limited(0, 42), stepped(0, 42), fast(0, 42), slow(0, 42);
    commands.tick_limit = 3;
    limited.advance(1, commands, camera);
    CHECK(limited.ticks_run() == 3);
    commands.tick_limit = demo::default_tick_limit;
    for (int i = 0; i < 3; ++i)
        stepped.advance(demo::tick_seconds, commands, camera);
    CHECK_MESSAGE(length(player_position(limited) - player_position(stepped)) == 0,
                  "The limit did not run exactly its ticks");
    limited.advance(demo::tick_seconds, commands, camera);
    CHECK_MESSAGE(limited.ticks_run() == 1, "The dropped backlog came back");
    // The tick length is fixed: 12,000 UPS for 1/100 s runs the 120 ticks that a second at
    // real time runs, and moves every body alike.
    commands.ups = 12000;
    commands.tick_limit = 1000;
    fast.advance(0.01, commands, camera);
    commands.ups = demo::real_time_ups;
    commands.tick_limit = 120;
    slow.advance(1, commands, camera);
    CHECK(fast.ticks_run() == 120);
    CHECK(slow.ticks_run() == 120);
    CHECK(length(player_position(fast) - player_position(slow)) == 0);
}

TEST_CASE("a single step while paused runs exactly one fixed tick") {
    Application stepped(6, 42), reference(6, 42);
    Camera2D camera = session_camera(), reference_camera = session_camera();
    FrameCommands commands;
    commands.player.direction = {1, 0};
    reference.advance(1.0 / 120, commands, reference_camera);
    const auto positions = [](const Application &application) {
        std::vector<Vec2> result;
        for (const auto &body : application.simulation().bodies().world().bodies())
            result.push_back(body.position);
        return result;
    };
    const auto same = [](const std::vector<Vec2> &a, const std::vector<Vec2> &b) {
        return a.size() == b.size() &&
               std::equal(a.begin(), a.end(), b.begin(), [](Vec2 p, Vec2 q) { return length(p - q) == 0; });
    };
    stepped.time().toggle_pause();
    stepped.advance(0.1, commands, camera);
    const auto paused = positions(stepped);
    REQUIRE_MESSAGE((stepped.paused() && !same(paused, positions(reference))), "Pausing ran a tick");
    stepped.time().request_step();
    // A tenth of a second is worth twelve ticks, but a step is one.
    stepped.advance(0.1, commands, camera);
    CHECK_MESSAGE(stepped.paused(), "A single step ended the pause");
    CHECK_MESSAGE(same(positions(stepped), positions(reference)),
                  "A single step did not move every body by exactly one tick");
    const auto player = stepped.simulation().bodies().player();
    CHECK_MESSAGE(length(stepped.presented_pose(player).position - player_position(stepped)) == 0,
                  "A stepped scene is not drawn at its exact state");
    stepped.advance(0.1, commands, camera);
    CHECK_MESSAGE(same(positions(stepped), positions(reference)), "The scene ran on after a single step");
    // A single step asked of a running scene pauses it and runs one tick, however long the frame.
    stepped.time().toggle_pause();
    stepped.advance(0, commands, camera);
    stepped.time().request_step();
    stepped.advance(0.1, commands, camera);
    reference.advance(1.0 / 120, commands, reference_camera);
    CHECK(stepped.paused());
    CHECK_MESSAGE(same(positions(stepped), positions(reference)),
                  "A single step of a running scene ran other than one tick");
}

TEST_CASE("slow motion shows the same ticks in more frames: a quarter speed for four times the frames") {
    // A fixed scene: Terrain streams its chunks once per frame, so its state depends on how the
    // ticks fall into frames at any speed, slow motion or not.
    Application slowed(8, 42, Scenario::crossing), reference(8, 42, Scenario::crossing);
    Camera2D slowed_camera = session_camera(), reference_camera = session_camera();
    FrameCommands commands;
    commands.player.direction = {1, 0};
    slowed.time().cycle_speed();
    slowed.time().cycle_speed();
    REQUIRE(slowed.time().speed() == 0.25);
    // An eighth of a second is exact in binary: 15 ticks a frame at full speed, 3.75 at a quarter.
    constexpr double frame = 0.125;
    std::uint64_t slowed_ticks = 0, reference_ticks = 0;
    for (int i = 0; i < 10; ++i) {
        reference.advance(frame, commands, reference_camera);
        reference_ticks += reference.ticks_run();
    }
    for (int i = 0; i < 40; ++i) {
        slowed.advance(frame, commands, slowed_camera);
        slowed_ticks += slowed.ticks_run();
    }
    CHECK(reference_ticks == 150);
    CHECK(slowed_ticks == reference_ticks);
    const auto &slowed_bodies = slowed.simulation().bodies().world().bodies();
    const auto &reference_bodies = reference.simulation().bodies().world().bodies();
    REQUIRE(slowed_bodies.size() == reference_bodies.size());
    for (std::size_t i = 0; i < slowed_bodies.size(); ++i)
        CHECK_MESSAGE(length(slowed_bodies[i].position - reference_bodies[i].position) == 0,
                      "a slowed run reached another state");
    // The tick's length stays: a slowed tick moves the player as far as a tick at full speed.
    CHECK(player_position(slowed).x == player_position(reference).x);
}

TEST_CASE("a UPS of zero is rejected before the frame changes anything") {
    Application application(0, 42);
    Camera2D camera;
    application.advance(1.0 / 120, {}, camera);
    const Vec2 before = player_position(application);
    FrameCommands commands;
    commands.ups = 0;
    commands.toggle_lock = true;
    commands.player.direction = {1, 0};
    application.time().request_step();
    CHECK_THROWS_AS(application.advance(1.0 / 120, commands, camera), std::invalid_argument);
    CHECK_MESSAGE((application.time().step_pending() && !application.camera_locked() &&
                   length(player_position(application) - before) == 0),
                  "A rejected frame changed the application");
}

TEST_CASE("switching avoidance mode neither resets nor advances the scene") {
    Application application(10, 42);
    Camera2D camera;
    FrameCommands commands;
    application.advance(1.0 / 120, commands, camera);
    CHECK_MESSAGE(application.simulation().reciprocal_avoidance(),
                  "Reciprocal avoidance did not start enabled");
    const auto count = application.simulation().population().agents().size();
    const auto before = player_position(application);
    commands.reciprocal_avoidance = false;
    application.advance(0, commands, camera);
    CHECK_MESSAGE((!application.simulation().reciprocal_avoidance() &&
                   application.simulation().population().agents().size() == count &&
                   length(before - player_position(application)) == 0),
                  "Switching avoidance mode reset or advanced the scene");
    commands.reciprocal_avoidance = true;
    application.advance(0, commands, camera);
    CHECK_MESSAGE(application.simulation().reciprocal_avoidance(), "Could not restore reciprocal avoidance");
}

TEST_CASE("pause stops fixed updates without replaying paused time") {
    Application application(0, 42);
    Camera2D camera;
    FrameCommands commands;
    application.time().toggle_pause();
    commands.player.direction = {1, 0};
    const Vec2 start = player_position(application);
    application.advance(0.1, commands, camera);
    CHECK_MESSAGE((application.paused() && length(player_position(application) - start) == 0),
                  "Pausing must precede fixed updates");
    application.advance(0.1, commands, camera);
    application.time().toggle_pause();
    application.advance(0, commands, camera);
    CHECK_MESSAGE((!application.paused() && length(player_position(application) - start) == 0),
                  "Resuming replayed paused time");
    application.advance(1.0 / 120, commands, camera);
    CHECK_MESSAGE(player_position(application).x > start.x, "Player movement did not resume");
}

TEST_CASE("ghost input pans the camera and the zoom limit depends on debug mode") {
    Application application(0, 42);
    Camera2D camera;
    FrameCommands commands;
    application.advance(0, commands, camera);
    CHECK_MESSAGE(length(camera.position - player_position(application)) == 0,
                  "Default camera must follow player");
    commands.debug = commands.ghost = true;
    commands.camera_pan = {1, 0};
    commands.player.direction = {1, 0};
    const auto start = player_position(application);
    application.advance(0.1, commands, camera);
    CHECK_MESSAGE((camera.position.x > start.x && length(player_position(application) - start) == 0),
                  "Ghost input moved player or failed to pan camera");
    commands = {};
    commands.zoom_steps = -100;
    application.advance(0, commands, camera);
    CHECK_MESSAGE(camera.pixels_per_unit == 17, "Normal zoom must be limited");
    commands.debug = true;
    application.advance(0, commands, camera);
    CHECK_MESSAGE(camera.pixels_per_unit == 5.f, "Debug zoom must extend visibility");
    commands = {};
    application.advance(0, commands, camera);
    CHECK_MESSAGE(length(camera.position - player_position(application)) == 0,
                  "Leaving ghost failed to follow");
}

TEST_CASE("pointer commands report walking teleport route and agent results") {
    Application application(6, 42);
    Camera2D camera;
    application.advance(0, {}, camera);
    FrameCommands commands;
    application.time().toggle_pause();
    commands.pointer = PointerCommand{PointerAction::walk, camera.world_to_screen({12, 0})};
    application.advance(0, commands, camera);
    CHECK_MESSAGE(
        (application.last_action() == ActionResult::walking && application.simulation().walker().goal()),
        "Walk command lost its route");
    const auto original_path = application.simulation().walker().route();
    std::vector<Vec2> original_homes;
    for (const auto &agent : application.simulation().population().agents())
        original_homes.push_back(agent.home());
    const Vec2 original_position = player_position(application);
    commands = {};
    commands.debug = commands.ghost = true;
    commands.pointer = PointerCommand{PointerAction::teleport, camera.world_to_screen({9999, 9999})};
    application.advance(0, commands, camera);
    CHECK_MESSAGE((application.last_action() == ActionResult::teleport_blocked &&
                   length(player_position(application) - original_position) == 0 &&
                   application.simulation().walker().route().size() == original_path.size() &&
                   application.simulation().walker().goal()),
                  "Rejected teleport changed the player or route");
    commands.debug = commands.ghost = false;
    commands.pointer->action = PointerAction::walk;
    application.advance(0, commands, camera);
    CHECK_MESSAGE((application.last_action() == ActionResult::no_route &&
                   !application.simulation().walker().goal() &&
                   application.simulation().walker().route().empty()),
                  "Failed walk retained the previous route");
    commands.pointer = PointerCommand{PointerAction::target_agents, camera.world_to_screen({3, 4})};
    application.advance(0, commands, camera);
    CHECK_MESSAGE(application.last_action() == ActionResult::agent_goals_set, "Agent command result lost");
    CHECK_MESSAGE(!application.simulation().population().agents().empty(), "Missing agents for command test");
    for (const auto &agent : application.simulation().population().agents())
        CHECK_MESSAGE((!agent.active() || length(agent.goal() - Vec2{3, 4}) == 0),
                      "Active agent missed command");

    commands.debug = commands.ghost = true;
    commands.pointer = PointerCommand{PointerAction::walk, camera.world_to_screen({0, 0})};
    application.advance(0, commands, camera);
    CHECK_MESSAGE(
        (application.last_action() == ActionResult::teleported && length(player_position(application)) == 0),
        "Teleport before reset failed");
}

TEST_CASE("clicking the same agent keeps it selected and closing clears the selection in Ghost") {
    Application application(6, 42);
    Camera2D camera;
    application.advance(0, {}, camera);
    const auto &scene = application.simulation();
    const auto agent = std::find_if(scene.population().agents().begin(), scene.population().agents().end(),
                                    [](const auto &candidate) { return candidate.active(); });
    REQUIRE_MESSAGE(agent != scene.population().agents().end(), "Missing active agent for selection test");
    SyntheticInput input;
    input.move_to(camera.world_to_screen(scene.bodies().world().body(agent->body()).position));
    application.advance(0, read_commands(input.click().next_frame()), camera);
    CHECK_MESSAGE(scene.selection().home().has_value(), "Left click did not select an agent");
    application.advance(0, read_commands(input.click().next_frame()), camera);
    CHECK(scene.selection().home().has_value());
    const auto wandering = inspect_agent(scene);
    REQUIRE(wandering);
    CHECK(wandering->groups.front().rows.front().value == "WANDERING");
    application.advance(
        0, read_commands(input.move_to(camera.world_to_screen({10000, 10000})).click().next_frame()), camera);
    const auto commanded = inspect_agent(scene);
    REQUIRE(commanded);
    CHECK(commanded->title == wandering->title);
    CHECK(commanded->groups.front().rows.front().value == "COMMANDED");

    const auto start = player_position(application);
    const Vec2 ground = camera.world_to_screen({12, 0});
    auto commands = read_commands(input.move_to(ground).click(MouseButton::right).next_frame());
    commands.debug = commands.ghost = true;
    application.advance(0, commands, camera);
    CHECK(scene.selection().home().has_value());
    commands.pointer = PointerCommand{PointerAction::clear_selection, ground};
    application.advance(0, commands, camera);
    CHECK_MESSAGE((!scene.selection().home() && length(player_position(application) - start) == 0 &&
                   application.last_action() == ActionResult::none),
                  "Closing the inspector must clear the selection without teleporting the player");
}

namespace {
void print_trace_oracle(demo::Scenario scenario) {
    Application application(48, 42, scenario);
    Camera2D camera;
    camera.pixels_per_unit = initial_zoom;
    application.advance(0, {}, camera);
    REQUIRE_FALSE(application.simulation().population().agents().empty());
    const auto home = application.simulation().population().agents().front().home();
    const auto initial = inspect_agent(application.simulation(), home);
    REQUIRE(initial);
    const auto &selector = initial->groups.front().rows.back().value;
    CHECK(initial->title == "AGENT " + selector);
    std::cout << "TRACE_SELECTOR " << selector << '\n';
    for (std::uint64_t tick = 1; tick <= 3; ++tick) {
        application.advance(demo::tick_seconds, {}, camera);
        const auto snapshot = inspect_agent(application.simulation(), home);
        REQUIRE(snapshot);
        std::cout << "TRACE_RECORD ";
        kinetra_lab::write_inspector_tick(std::cout, tick, snapshot->title, &*snapshot);
    }
}
} // namespace

TEST_CASE("seeded resident Demo snapshots for the inspector trace") {
    print_trace_oracle(demo::Scenario::terrain);
}

TEST_CASE("seeded Doorway snapshots for the inspector trace") {
    print_trace_oracle(demo::Scenario::doorway);
}

TEST_CASE("the Demo inspector shows a dormant agent until it is evicted") {
    Simulation scene(1, 42);
    Camera2D camera;
    scene.stream(camera);
    const auto &agent = scene.population().agents().front();
    const auto home = agent.home();
    const auto body = agent.body();
    const auto player = scene.bodies().world().body(scene.bodies().player()).position;
    scene.moving_body(body).position = player + Vec2{100, 0};
    scene.stream(camera);
    const auto dormant = inspect_agent(scene, home);
    REQUIRE(dormant);
    CHECK(dormant->groups.front().rows.front().value == "DORMANT");
    scene.moving_body(body).position = player + Vec2{200, 0};
    scene.stream(camera);
    CHECK_FALSE(inspect_agent(scene, home));
}

TEST_CASE("opposing held rotation cancels navigation without rotating") {
    Simulation scene(0, 42);
    scene.stream(Camera2D{});
    CHECK_MESSAGE(scene.walk_to({12, 0}), "Missing initial route");
    PlayerControl control;
    control.turn_left = control.turn_right = true;
    scene.update(1.f / 120, control);
    CHECK_MESSAGE((!scene.walker().goal() && scene.walker().route().empty() &&
                   scene.bodies().world().body(scene.bodies().player()).angular_velocity == 0),
                  "Opposing held rotation controls must cancel navigation without rotating");
}

TEST_CASE("the command adapter keeps held controls and maps clicks to walking") {
    SyntheticInput input;
    // The frame the keys go down in; the adapter reads the one after, in which they are held.
    input.press(Key::w).press(Key::q).press(Key::e).press(Key::right).press(Key::space).next_frame();
    auto commands = demo::read_commands(input.scroll(-2).next_frame());
    CHECK_MESSAGE((commands.player.direction.y == 1 && commands.player.turn_left &&
                   commands.player.turn_right && commands.camera_pan.x == 1 && commands.zoom_steps == -2),
                  "Held controls lost in command adapter");
    CHECK_MESSAGE(!commands.pointer, "An unclicked pointer became a command");
    commands = demo::read_commands(input.press(Key::shift).next_frame());
    CHECK_MESSAGE((commands.player.turn_right && commands.player.direction.x == 0),
                  "Shift+arrow rotation also translated the player");
    const Vec2 pointer{12, 34};
    commands = demo::read_commands(input.move_to(pointer).click().next_frame());
    CHECK_MESSAGE((commands.pointer->action == demo::PointerAction::walk_player &&
                   commands.pointer->screen_position == pointer),
                  "Shift with a click did not walk the player at logical mouse coordinates");
    commands = demo::read_commands(input.release(Key::shift).click().next_frame());
    CHECK_MESSAGE((commands.pointer->action == demo::PointerAction::walk &&
                   commands.pointer->screen_position == pointer),
                  "Plain click was not mapped to walking at logical mouse coordinates");
    CHECK_MESSAGE(demo::read_commands(input.press(Key::c).click().next_frame()).pointer->action ==
                      demo::PointerAction::walk,
                  "Agent click mapping changed");
    CHECK_MESSAGE(demo::read_commands(input.press(Key::t).click().next_frame()).pointer->action ==
                      demo::PointerAction::walk,
                  "T must not change click behavior");
}

TEST_CASE("a tap walks where a click does, and the turn actions turn as their keys") {
    const Vec2 pointer{120, 340};
    SyntheticInput mouse, finger;
    const auto clicked = demo::read_commands(mouse.move_to(pointer).click().next_frame());
    const auto tapped = demo::read_commands(finger.touch_tap(1, pointer).next_frame());
    REQUIRE(clicked.pointer);
    REQUIRE(tapped.pointer);
    CHECK(tapped.pointer->action == clicked.pointer->action);
    CHECK(tapped.pointer->screen_position == clicked.pointer->screen_position);

    // The actions a touch button holds give what the keys give.
    // turn_left is Demo's first action.
    static_assert(demo::Action::turn_left == demo::Action{});
    const demo::Actions held{.app = {kinetra::ButtonState{.held = true}}, .move = {0, 1}};
    const auto touched = demo::read_commands(held);
    SyntheticInput keys;
    keys.press(Key::q).press(Key::w).next_frame();
    const auto pressed = demo::read_commands(keys.next_frame());
    CHECK(touched.player.turn_left == pressed.player.turn_left);
    CHECK(touched.player.turn_right == pressed.player.turn_right);
    CHECK(touched.player.direction == pressed.player.direction);
    CHECK_FALSE(touched.pointer);
}

TEST_CASE("drawn poses lie between the last two ticks and snap after a teleport or pause") {
    Application application(0, 42);
    Camera2D camera;
    FrameCommands commands;
    commands.player.direction = {1, 0};
    // Ten whole ticks and half of the next one.
    application.advance(10.5 / 120, commands, camera);
    const auto player = application.simulation().bodies().player();
    const auto exact = player_position(application);
    const auto drawn = application.presented_pose(player).position;
    CHECK_MESSAGE(length(exact - drawn) > 0, "A moving player was drawn at its simulated position");
    // The player moves at most 4 units per second, so half a tick is under 4 / 240 units.
    CHECK_MESSAGE(length(exact - drawn) < 4.f / 240, "The drawn player is not within the last tick");
    commands = {};
    commands.debug = commands.ghost = true;
    commands.pointer = PointerCommand{PointerAction::walk, camera.world_to_screen({0, 0})};
    application.advance(0, commands, camera);
    REQUIRE(application.last_action() == ActionResult::teleported);
    CHECK_MESSAGE(length(application.presented_pose(player).position - player_position(application)) == 0,
                  "A teleported player was drawn between its old and new place");
    commands = {};
    commands.player.direction = {1, 0};
    application.advance(10.5 / 120, commands, camera);
    application.time().toggle_pause();
    application.advance(0, commands, camera);
    CHECK_MESSAGE(length(application.presented_pose(player).position - player_position(application)) == 0,
                  "A paused scene must show its exact state");
}

TEST_CASE("a floating origin moves the ghost camera with the world it looks at") {
    Application application(0, 42);
    auto camera = session_camera();
    application.advance(frame_seconds, {}, camera);
    // The ghost camera pans 600 units east in a frame of 0.1 s, past rebase_chunks chunks.
    FrameCommands commands;
    commands.debug = commands.ghost = true;
    commands.camera_pan = {300, 0};
    application.advance(0.1, commands, camera);
    REQUIRE(application.simulation().origin() == Vec2{});
    const Vec2 looked_at = camera.position;
    REQUIRE(looked_at.x > float(Simulation::rebase_chunks) * Terrain::chunk_size);
    // A click there teleports the player, and the frame's stream moves the origin to its chunk.
    commands.camera_pan = {};
    for (int k = 0; k < 40 && application.last_action() != ActionResult::teleported; ++k) {
        commands.pointer =
            PointerCommand{PointerAction::walk, camera.world_to_screen(looked_at + Vec2{0, float(k) * 0.5f})};
        application.advance(0, commands, camera);
    }
    REQUIRE(application.last_action() == ActionResult::teleported);
    const auto &scene = application.simulation();
    const Vec2 origin = scene.origin();
    CHECK(origin.x > 0);
    // The camera moved with the world: it looks at the same world point, which the difference
    // of two chunk corners keeps exactly.
    CHECK(camera.position + origin == looked_at);
    // The drawn poses start afresh in the new frame.
    const auto player = scene.bodies().player();
    CHECK(application.presented_pose(player).position == player_position(application));
    CHECK(std::abs(player_position(application).x) < Terrain::chunk_size);
}

TEST_CASE("a change of UPS draws the movers where they are, not a tick back") {
    Application application(0, 42);
    Camera2D camera;
    FrameCommands commands;
    commands.player.direction = {1, 0};
    application.advance(10.5 / 120, commands, camera);
    const auto player = application.simulation().bodies().player();
    REQUIRE(length(application.presented_pose(player).position - player_position(application)) > 0);
    // The new rate starts from the last tick and this frame runs none, so the blend is zero:
    // the snapshots of the tick before would draw the player a whole tick behind.
    commands.ups = demo::real_time_ups / 2;
    application.advance(0, commands, camera);
    CHECK_MESSAGE(length(application.presented_pose(player).position - player_position(application)) == 0,
                  "After a change of UPS the player was drawn behind its simulated position");
}

TEST_CASE("recorded steering forces explain the acceleration and change no motion") {
    // Two scenes from one seed, one of them recording: every body stays bit for bit where
    // the other is, and each steered agent's parts add up to its acceleration.
    for (const bool reciprocal : {true, false}) {
        CAPTURE(reciprocal);
        Simulation plain(24, 42), recording(24, 42);
        for (Simulation *scene : {&plain, &recording}) {
            scene->set_reciprocal_avoidance(reciprocal);
            scene->stream(session_camera());
        }
        recording.record_forces(true);
        bool avoided = false;
        for (int tick = 0; tick < 240; ++tick) {
            INFO("tick " << tick);
            plain.update(1.f / 60, {});
            recording.update(1.f / 60, {});
            REQUIRE(plain.bodies().world().bodies().size() == recording.bodies().world().bodies().size());
            for (std::size_t id = 0; id < plain.bodies().world().bodies().size(); ++id)
                REQUIRE(plain.bodies().world().body(id).position ==
                        recording.bodies().world().body(id).position);
            for (const auto id : plain.bodies().movers())
                CHECK(plain.record().forces(id) == nullptr);
            // The player walks under manual control, which is no steering.
            CHECK(recording.record().forces(recording.bodies().player()) == nullptr);
            for (const auto &agent : recording.population().agents()) {
                const auto *forces = recording.record().forces(agent.body());
                if (!agent.active()) {
                    CHECK(forces == nullptr);
                    continue;
                }
                REQUIRE(forces != nullptr);
                CHECK(length(forces->acceleration) <= recording.tuning().motion.max_acceleration + 1e-3f);
                if (reciprocal) {
                    CHECK(forces->separation == Vec2{});
                    CHECK(length(forces->seek + forces->avoidance - forces->acceleration) < 1e-4f);
                } else if (forces->avoidance != Vec2{}) {
                    CHECK(forces->acceleration == forces->avoidance);
                } else {
                    CHECK(forces->acceleration == limited(forces->seek + forces->separation,
                                                          recording.tuning().motion.max_acceleration));
                }
                avoided = avoided || length(forces->avoidance) > 0.1f;
            }
        }
        CHECK_MESSAGE(avoided, "no agent avoided anything, so the test proves little");
    }
    // Turned off, nothing is left to draw.
    Simulation scene(4, 42);
    scene.stream(session_camera());
    scene.record_forces(true);
    scene.update(1.f / 60, {});
    scene.record_forces(false);
    for (const auto id : scene.bodies().world().handles())
        CHECK(scene.record().forces(id) == nullptr);
}

TEST_CASE("recorded motion aids change no motion and name what each body's steering answers") {
    // Two scenes from one seed, one of them aiding every body and recording the forces: every
    // body stays bit for bit where the other is. Each aided agent wants a velocity within the
    // top speed, the one its forces name; its encounter's neighbor is one it took; and under
    // legacy steering an encounter is named exactly when avoidance replaced seek.
    for (const bool reciprocal : {true, false}) {
        CAPTURE(reciprocal);
        Simulation plain(24, 42), aided(24, 42);
        for (Simulation *scene : {&plain, &aided}) {
            scene->set_reciprocal_avoidance(reciprocal);
            scene->stream(session_camera());
        }
        aided.record_aids(AidedBodies::all);
        aided.record_forces(true);
        int encounters = 0;
        for (int tick = 0; tick < 240; ++tick) {
            INFO("tick " << tick);
            plain.update(1.f / 60, {});
            aided.update(1.f / 60, {});
            REQUIRE(plain.bodies().world().bodies().size() == aided.bodies().world().bodies().size());
            for (std::size_t id = 0; id < plain.bodies().world().bodies().size(); ++id)
                REQUIRE(plain.bodies().world().body(id).position == aided.bodies().world().body(id).position);
            for (const auto id : plain.bodies().movers())
                CHECK(plain.record().aids(id) == nullptr);
            for (const auto &agent : aided.population().agents()) {
                const auto *aids = aided.record().aids(agent.body());
                if (!agent.active()) {
                    CHECK(aids == nullptr);
                    continue;
                }
                REQUIRE(aids != nullptr);
                const auto *forces = aided.record().forces(agent.body());
                REQUIRE(forces != nullptr);
                CHECK(aids->wanted == forces->desired);
                CHECK(length(aids->wanted) <= aided.tuning().motion.max_speed + 1e-3f);
                CHECK(aids->range > 0);
                if (!reciprocal)
                    CHECK(aids->encounter.has_value() == (forces->avoidance != Vec2{}));
                if (!aids->encounter)
                    continue;
                ++encounters;
                const auto &encounter = *aids->encounter;
                CHECK(encounter.time >= 0);
                CHECK(encounter.time <=
                      (reciprocal ? aided.tuning().motion.horizon : aided.tuning().motion.lookahead));
                // The neighbor is one the steering took.
                CHECK(std::ranges::any_of(aids->sensed, [&](const SensedBody &sensed) {
                    return sensed.center == encounter.neighbor;
                }));
            }
        }
        CHECK_MESSAGE(encounters > 0, "no agent met another, so the test proves little");
    }
}

TEST_CASE("motion aids are recorded for the selected agent alone unless every body is aided") {
    Application application(24, 42);
    Camera2D camera = session_camera();
    application.advance(0, {}, camera);
    const auto &scene = application.simulation();
    const auto agents = scene.population().agents();
    const auto awake = std::ranges::find_if(agents, [](const auto &agent) { return agent.active(); });
    REQUIRE(awake != agents.end());
    FrameCommands commands;
    commands.pointer = PointerCommand{
        PointerAction::walk, camera.world_to_screen(scene.bodies().world().body(awake->body()).position)};
    application.advance(0, commands, camera);
    const auto selected = scene.selected_body();
    REQUIRE(selected);
    const auto aided_count = [&] {
        std::size_t count = 0;
        for (const auto id : scene.bodies().world().handles())
            count += scene.record().aids(id) != nullptr;
        return count;
    };
    commands = {};
    commands.aids = AidedBodies::selected;
    application.advance(frame_seconds, commands, camera);
    CHECK(scene.record().aided_bodies() == AidedBodies::selected);
    CHECK(aided_count() == 1);
    CHECK(scene.record().aids(*scene.selected_body()) != nullptr);
    commands.aids = AidedBodies::all;
    application.advance(frame_seconds, commands, camera);
    const auto awake_count = std::size_t(
        std::ranges::count_if(scene.population().agents(), [](const auto &agent) { return agent.active(); }));
    CHECK(aided_count() >= awake_count);
    commands.aids = AidedBodies::none;
    application.advance(frame_seconds, commands, camera);
    CHECK(aided_count() == 0);
}

namespace {
/// Whether `a` and `b` are the same recorded motion aids.
bool same_aids(const MotionAids &a, const MotionAids &b) {
    if (a.position != b.position || a.wanted != b.wanted || a.range != b.range ||
        a.terrain_range != b.terrain_range || a.sensed.size() != b.sensed.size() ||
        a.encounter.has_value() != b.encounter.has_value())
        return false;
    for (std::size_t i = 0; i < a.sensed.size(); ++i)
        if (a.sensed[i].center != b.sensed[i].center || a.sensed[i].radius != b.sensed[i].radius)
            return false;
    return !a.encounter ||
           (a.encounter->time == b.encounter->time && a.encounter->agent == b.encounter->agent &&
            a.encounter->neighbor == b.encounter->neighbor);
}

/// Whether `a` and `b` are the same recorded steering forces.
bool same_forces(const SteerForces &a, const SteerForces &b) {
    return a.seek == b.seek && a.separation == b.separation && a.avoidance == b.avoidance &&
           a.acceleration == b.acceleration && a.desired == b.desired;
}
} // namespace

TEST_CASE("while paused, AIDS and FORCES show the last tick for the agent and the layers chosen now") {
    for (const bool reciprocal : {true, false}) {
        CAPTURE(reciprocal);
        Application application(24, 42);
        Camera2D camera = session_camera();
        FrameCommands commands;
        commands.reciprocal_avoidance = reciprocal;
        commands.aids = AidedBodies::selected;
        application.advance(0, commands, camera);
        application.advance(frame_seconds, commands, camera);
        application.time().toggle_pause();
        application.advance(frame_seconds, commands, camera);
        REQUIRE(application.paused());
        // The same tick, once with nothing selected and once recording every aid and force.
        application.time().request_step();
        Application reference = application;
        application.advance(frame_seconds, commands, camera);
        auto recording = commands;
        recording.aids = AidedBodies::all;
        recording.forces = true;
        Camera2D reference_camera = camera;
        reference.advance(frame_seconds, recording, reference_camera);

        const auto &scene = application.simulation();
        const auto &recorded = reference.simulation().record();
        std::vector<BodyHandle> awake;
        for (const auto &agent : scene.population().agents())
            if (agent.active())
                awake.push_back(agent.body());
        REQUIRE(awake.size() >= 2);
        const auto aided_count = [&] {
            std::size_t count = 0;
            for (const auto id : scene.bodies().world().handles())
                count += scene.record().aids(id) != nullptr;
            return count;
        };
        const auto select = [&](BodyHandle body) {
            auto click = commands;
            click.pointer = PointerCommand{
                PointerAction::walk, camera.world_to_screen(scene.bodies().world().body(body).position)};
            application.advance(frame_seconds, click, camera);
            REQUIRE(scene.selected_body() == body);
        };
        const auto shows_recorded_aids = [&](BodyHandle body) {
            const auto *aids = scene.record().aids(body);
            REQUIRE(aids != nullptr);
            REQUIRE(recorded.aids(body) != nullptr);
            CHECK(same_aids(*aids, *recorded.aids(body)));
        };

        select(awake[0]);
        CHECK(aided_count() == 1);
        shows_recorded_aids(awake[0]);
        select(awake[1]);
        CHECK(aided_count() == 1);
        CHECK(scene.record().aids(awake[0]) == nullptr);
        shows_recorded_aids(awake[1]);

        CHECK(scene.record().forces(awake[1]) == nullptr);
        commands.forces = true;
        application.advance(frame_seconds, commands, camera);
        for (const auto body : awake) {
            REQUIRE(scene.record().forces(body) != nullptr);
            CHECK(same_forces(*scene.record().forces(body), *recorded.forces(body)));
        }

        commands.aids = AidedBodies::all;
        application.advance(frame_seconds, commands, camera);
        for (const auto body : awake)
            shows_recorded_aids(body);
        commands.aids = AidedBodies::selected;
        application.advance(frame_seconds, commands, camera);
        CHECK(aided_count() == 1);

        auto clear = commands;
        clear.pointer = PointerCommand{PointerAction::clear_selection, {}};
        application.advance(frame_seconds, clear, camera);
        CHECK(aided_count() == 0);
        CHECK(application.paused());
    }
}

TEST_CASE("the trail of an aided body holds where it was drawn in the last seconds") {
    Application application(24, 42);
    Camera2D camera = session_camera();
    application.advance(0, {}, camera);
    const auto &scene = application.simulation();
    const auto agents = scene.population().agents();
    const auto awake = std::ranges::find_if(agents, [](const auto &agent) { return agent.active(); });
    REQUIRE(awake != agents.end());
    FrameCommands commands;
    commands.pointer = PointerCommand{
        PointerAction::walk, camera.world_to_screen(scene.bodies().world().body(awake->body()).position)};
    application.advance(0, commands, camera);
    REQUIRE(scene.selected_body());
    commands = {};
    commands.aids = AidedBodies::selected;
    commands.trails = true;
    // Five simulated seconds at 120 frames a second: the trail keeps the last three.
    for (int frame = 0; frame < 600; ++frame)
        application.advance(frame_seconds, commands, camera);
    const auto id = *scene.selected_body();
    const auto *trail = application.trail(id);
    REQUIRE(trail != nullptr);
    CHECK(trail->times().back() - trail->times().front() <= Application::trail_seconds);
    CHECK(trail->times().back() - trail->times().front() >= Application::trail_seconds - 0.05);
    CHECK(trail->points().back() == application.presented_pose(id).position);
    CHECK(application.trail(scene.bodies().player()) == nullptr);
    // A pause neither restarts the trail nor grows it: its time stands still.
    const auto size = trail->points().size();
    application.time().toggle_pause();
    application.advance(frame_seconds, commands, camera);
    for (int frame = 0; frame < 10; ++frame)
        application.advance(frame_seconds, commands, camera);
    REQUIRE(application.paused());
    CHECK(application.trail(id)->points().size() >= size - 1);
    CHECK(application.trail(id)->points().size() <= size + 1);
    CHECK(application.trail(id)->points().back() == scene.bodies().world().body(id).position);
    application.time().toggle_pause();
    application.advance(frame_seconds, commands, camera);
    // With every body aided the player keeps one too; without trails none is kept.
    commands.aids = AidedBodies::all;
    application.advance(frame_seconds, commands, camera);
    CHECK(application.trail(scene.bodies().player()) != nullptr);
    CHECK(application.trail(*scene.selected_body())->points().size() > 1);
    commands.trails = false;
    application.advance(frame_seconds, commands, camera);
    CHECK(application.trail(*scene.selected_body()) == nullptr);
}

TEST_CASE("LOCKED keeps the camera on the selected agent until the ghost camera or the selection ends it") {
    Application application(24, 42);
    Camera2D camera = session_camera();
    application.advance(0, {}, camera);
    const auto &scene = application.simulation();
    const auto agents = scene.population().agents();
    const auto awake = std::ranges::find_if(agents, [&](const auto &agent) {
        return agent.active() &&
               distance(scene.bodies().world().body(agent.body()).position, player_position(application)) > 2;
    });
    REQUIRE(awake != agents.end());
    FrameCommands commands;
    commands.toggle_lock = true;
    application.advance(0, commands, camera);
    CHECK(application.camera_locked());
    // Locked without a selection, the camera still follows the player.
    CHECK(camera.position == player_position(application));
    commands = {};
    commands.pointer = PointerCommand{
        PointerAction::walk, camera.world_to_screen(scene.bodies().world().body(awake->body()).position)};
    application.advance(0, commands, camera);
    REQUIRE(scene.selected_body());
    for (int frame = 0; frame < 60; ++frame) {
        application.advance(frame_seconds, {}, camera);
        REQUIRE(application.camera_target() == scene.selected_body());
        CHECK(camera.position == scene.bodies().world().body(*scene.selected_body()).position);
        CHECK_FALSE(scene.following());
    }
    // The ghost camera wins: the camera pans from where it is, and the lock stays on.
    FrameCommands ghost;
    ghost.debug = ghost.ghost = true;
    ghost.camera_pan = {1, 0};
    const auto before = camera.position;
    application.advance(frame_seconds, ghost, camera);
    CHECK_FALSE(application.camera_target());
    CHECK(camera.position.x > before.x);
    CHECK(application.camera_locked());
    // Without the ghost the agent is followed again; when the selection ends, the player.
    application.advance(frame_seconds, {}, camera);
    CHECK(camera.position == scene.bodies().world().body(*scene.selected_body()).position);
    commands = {};
    commands.pointer = PointerCommand{PointerAction::clear_selection, {}};
    application.advance(frame_seconds, commands, camera);
    CHECK_FALSE(application.camera_target());
    CHECK(scene.following());
    CHECK(camera.position == player_position(application));
    // Turned off, a new selection is not followed.
    commands = {};
    commands.toggle_lock = true;
    application.advance(0, commands, camera);
    CHECK_FALSE(application.camera_locked());
}

TEST_CASE("Shift with a click walks the player while an agent is selected and selects nothing") {
    Application application(24, 42);
    Camera2D camera = session_camera();
    application.advance(0, {}, camera);
    const auto &scene = application.simulation();
    const auto agents = scene.population().agents();
    const auto awake = std::ranges::find_if(agents, [](const auto &agent) { return agent.active(); });
    REQUIRE(awake != agents.end());
    SyntheticInput input;
    input.move_to(camera.world_to_screen(scene.bodies().world().body(awake->body()).position));
    application.advance(0, read_commands(input.click().next_frame()), camera);
    const auto selected = scene.selection().home();
    REQUIRE(selected);
    const auto before = inspect_agent(scene);
    REQUIRE(before);
    // Shift with a click on open ground walks the player; the agent is not commanded there.
    input.press(Key::shift).move_to(camera.world_to_screen(player_position(application) + Vec2{3, 0}));
    application.advance(0, read_commands(input.click().next_frame()), camera);
    CHECK(application.last_action() == ActionResult::walking);
    CHECK(scene.walker().goal().has_value());
    CHECK(scene.selection().home() == selected);
    const auto after = inspect_agent(scene);
    REQUIRE(after);
    CHECK(after->groups.front().rows.front().value == before->groups.front().rows.front().value);
    // Shift with a click on another agent walks there too and keeps the selection.
    const auto other = std::ranges::find_if(scene.population().agents(), [&](const auto &agent) {
        return agent.active() && agent.home() != *selected;
    });
    REQUIRE(other != scene.population().agents().end());
    input.move_to(camera.world_to_screen(scene.bodies().world().body(other->body()).position));
    application.advance(0, read_commands(input.click().next_frame()), camera);
    CHECK(scene.selection().home() == selected);
}

TEST_CASE("tick snapshots blend a body between the last tick's poses and show a changed one exactly") {
    World world;
    Body body;
    body.position = {0, 0};
    const auto first = world.insert(body);
    TickSnapshots snapshots;
    // Without snapshots every body shows its exact state.
    CHECK(snapshots.presented(world, first, 0.5f).position == Vec2{0, 0});
    snapshots.take_before(world);
    world.body(first).position = {2, 0};
    world.body(first).angle = 1;
    snapshots.take_after(world);
    const auto halfway = snapshots.presented(world, first, 0.5f);
    CHECK(halfway.position == Vec2{1, 0});
    CHECK(halfway.angle == doctest::Approx(0.5f));
    CHECK(snapshots.presented(world, first, 0).position == Vec2{0, 0});
    // A body that moved after the last tick, as a teleport moves it, shows where it is.
    world.body(first).position = {5, 0};
    CHECK(snapshots.presented(world, first, 0.5f).position == Vec2{5, 0});
    // A body the snapshots lack, as after streaming added it, shows where it is.
    body.position = {7, 0};
    const auto second = world.insert(body);
    CHECK(snapshots.presented(world, second, 0.5f).position == Vec2{7, 0});
    CHECK_THROWS_AS(snapshots.presented(world, BodyHandle{}, 0.5f), std::out_of_range);
    // A restart blends from the state as it stands.
    snapshots.restart(world);
    CHECK(snapshots.presented(world, first, 0.25f).position == Vec2{5, 0});
    CHECK(snapshots.presented(world, second, 0.75f).position == Vec2{7, 0});
}

TEST_CASE("tick snapshots show a body exactly once a removal moved it to another index") {
    World world;
    Body body;
    const auto removed = world.insert(body);
    body.position = {4, 0};
    const auto moved = world.insert(body);
    TickSnapshots snapshots;
    snapshots.take_before(world);
    world.body(moved).position = {6, 0};
    snapshots.take_after(world);
    CHECK(snapshots.presented(world, moved, 0.5f).position == Vec2{5, 0});
    // Swap-remove moves the last body into the removed one's index, where the snapshots hold
    // the removed body's pose: the moved body shows where it is.
    world.remove(removed);
    REQUIRE(world.index(moved) == 0);
    CHECK(snapshots.presented(world, moved, 0.5f).position == Vec2{6, 0});
}

TEST_CASE("aid trails follow the aided bodies where they are drawn, by their homes, and forget the rest") {
    auto scene = demo::testing::arena({{-5, 0}, {5, 0}});
    const auto &agents = scene.population().agents();
    const auto player = scene.bodies().player();
    AidTrails trails(1);
    float height = 1;
    const auto drawn = [&](BodyHandle id) { return Vec2{float(id.slot), height}; };
    // AidedBodies::all: every awake agent and the player.
    trails.update(AidedBodies::all, scene, 0.5, drawn);
    for (const auto &agent : agents) {
        const auto *trail = trails.find(agent.body());
        REQUIRE(trail != nullptr);
        CHECK(trail->points().back() == drawn(agent.body()));
    }
    REQUIRE(trails.find(player) != nullptr);
    // The same bodies keep their trails. A time before the last point's adds at the last time,
    // so the new point replaces the last one instead of starting the trail again.
    height = 2;
    trails.update(AidedBodies::all, scene, 0.25, drawn);
    const auto *kept = trails.find(agents[0].body());
    REQUIRE(kept != nullptr);
    CHECK(kept->points().size() == 1);
    CHECK(kept->times().back() == 0.5);
    CHECK(kept->points().back() == drawn(agents[0].body()));
    // AidedBodies::selected: the selected agent alone, which keeps its trail.
    REQUIRE(scene.select_or_target(demo::testing::position(scene, 1)));
    trails.update(AidedBodies::selected, scene, 0.75, drawn);
    CHECK(trails.find(agents[0].body()) == nullptr);
    CHECK(trails.find(player) == nullptr);
    REQUIRE(trails.find(agents[1].body()) != nullptr);
    CHECK(trails.find(agents[1].body())->points().size() == 2);
    // AidedBodies::none forgets every trail.
    trails.update(AidedBodies::none, scene, 1, drawn);
    CHECK(trails.find(agents[1].body()) == nullptr);
}
