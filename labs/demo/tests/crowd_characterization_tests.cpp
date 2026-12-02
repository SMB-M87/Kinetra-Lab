// Characterization of Demo crowds before the Demo code is restructured.
//
// Each scenario drives a seeded Application frame by frame and checks crowd
// invariants after every frame: finite motion, no exhausted sweep budget, a consistent
// agent-to-body mapping and no deep overlap between moving bodies. It also records a
// 64-bit fingerprint of every moving body's motion, so the run as a whole is pinned. A
// behavior-preserving refactor leaves every expected line unchanged; a deliberate
// change updates the line and says why in the commit message.
//
// Every scenario runs in both wander modes: agents that steer without a route, which is
// the default, and agents that plan wander routes. The invariants hold for both.
//
// Set KINETRA_PRINT_GOLDEN=1 to print the current line of every scenario, for a
// deliberate update. The run still compares, so a changed line also fails its case
// and shows expected and actual.
#include "demo/testing/scenes.h"

#include <kinetra/simulation/physics.h>

#include <doctest/doctest.h>

#include <cstdint>
#include <functional>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>

namespace {
using demo::testing::frame_seconds;
using kinetra_lab::testing::Fingerprint;

/// One seeded crowd run and the summary line it must reproduce.
struct Scenario {
    int agent_count;
    std::uint32_t seed;
    int frames;
    /// Intent for one frame; the default is an idle player with a following camera.
    std::function<demo::FrameCommands(int frame)> commands;
    /// How the agents wander for the whole run.
    demo::WanderMode wander;
};

/// Runs `scenario` with the invariant checks after every frame and returns its summary:
/// final population and body counts, the summed avoidance limits and the fingerprint.
std::string run(const Scenario &scenario) {
    demo::Application application(scenario.agent_count, scenario.seed);
    application.tuning().wander.mode = scenario.wander;
    auto camera = demo::testing::session_camera();
    Fingerprint trajectory;
    std::uint64_t avoidance_limited = 0;
    for (int frame = 0; frame < scenario.frames; ++frame) {
        application.advance(frame_seconds, scenario.commands(frame), camera);
        const auto &scene = application.simulation();
        INFO("frame " << frame);
        demo::testing::require_crowd_invariants(scene, frame);
        avoidance_limited += scene.record().avoidance_limited();
        demo::testing::add_motion(trajectory, scene);
        trajectory.add(camera.position);
    }
    const auto &scene = application.simulation();
    std::ostringstream line;
    line << "agents=" << scene.population().agents().size()
         << " moving_bodies=" << scene.bodies().moving_count()
         << " bodies=" << scene.bodies().world().bodies().size() << " avoidance_limited=" << avoidance_limited
         << " trajectory=" << std::hex << std::setw(16) << std::setfill('0') << trajectory.value();
    return line.str();
}

demo::FrameCommands idle(int) {
    return {};
}

/// The player walks east, then north, so new chunks stream in and get populated. Early on,
/// the agents near a screen point get a commanded goal.
demo::FrameCommands walk_through_chunks(int frame) {
    demo::FrameCommands commands;
    commands.player.direction = frame < 600 ? kinetra::Vec2{1, 0} : kinetra::Vec2{0, 1};
    if (frame == 120)
        commands.pointer = demo::PointerCommand{demo::PointerAction::target_agents, {900, 300}};
    return commands;
}

/// Compares the summary of `scenario` with `expected`; a mismatch shows both lines.
void check_scenario(std::string_view name, const Scenario &scenario, const std::string &expected) {
    demo::testing::check_recorded(name, run(scenario), expected);
}
} // namespace

TEST_CASE("a dense idle crowd that wanders by steering reproduces its recorded summary") {
    check_scenario(
        "dense idle crowd, steering wander", {240, 123, 480, idle, demo::WanderMode::steering},
        "agents=312 moving_bodies=319 bodies=681 avoidance_limited=3017 trajectory=28c52d12ebc2cce2");
}

TEST_CASE("a dense idle crowd that wanders by route reproduces its recorded summary") {
    check_scenario(
        "dense idle crowd, route wander", {240, 123, 480, idle, demo::WanderMode::route},
        "agents=312 moving_bodies=319 bodies=681 avoidance_limited=722 trajectory=0a7aac9c2cebb83a");
}

TEST_CASE("a player walking through streamed chunks of steering wanderers reproduces its recorded summary") {
    check_scenario(
        "player walks through streamed chunks, steering wander",
        {40, 456, 1200, walk_through_chunks, demo::WanderMode::steering},
        "agents=208 moving_bodies=215 bodies=591 avoidance_limited=3793 trajectory=ec415f26cf3f06c8");
}

TEST_CASE("a player walking through streamed chunks of route wanderers reproduces its recorded summary") {
    check_scenario(
        "player walks through streamed chunks, route wander",
        {40, 456, 1200, walk_through_chunks, demo::WanderMode::route},
        "agents=208 moving_bodies=215 bodies=591 avoidance_limited=2765 trajectory=2a8136005183850f");
}
