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
using kinetra::Fingerprint;

struct Scenario {
    int agent_count;
    std::uint32_t seed;
    int frames;
    std::function<demo::FrameCommands(int frame)> commands;
    demo::WanderMode wander;
};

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
        avoidance_limited += scene.avoidance_limited();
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

demo::FrameCommands walk_through_chunks(int frame) {
    demo::FrameCommands commands;
    commands.player.direction = frame < 600 ? kinetra::Vec2{1, 0} : kinetra::Vec2{0, 1};
    if (frame == 120)
        commands.pointer = demo::PointerCommand{demo::PointerAction::target_agents, {900, 300}};
    return commands;
}

void check_scenario(std::string_view name, const Scenario &scenario, const std::string &expected) {
    demo::testing::check_recorded(name, run(scenario), expected);
}
}

TEST_CASE("a dense idle crowd that wanders by steering reproduces its recorded summary") {
    check_scenario(
        "dense idle crowd, steering wander", {240, 123, 480, idle, demo::WanderMode::steering},
        "agents=312 moving_bodies=319 bodies=681 avoidance_limited=3040 trajectory=4adea59296a8c153");
}

TEST_CASE("a dense idle crowd that wanders by route reproduces its recorded summary") {
    check_scenario(
        "dense idle crowd, route wander", {240, 123, 480, idle, demo::WanderMode::route},
        "agents=312 moving_bodies=319 bodies=681 avoidance_limited=722 trajectory=4839ec4ade155a65");
}

TEST_CASE("a player walking through streamed chunks of steering wanderers reproduces its recorded summary") {
    check_scenario(
        "player walks through streamed chunks, steering wander",
        {40, 456, 1200, walk_through_chunks, demo::WanderMode::steering},
        "agents=208 moving_bodies=215 bodies=591 avoidance_limited=3795 trajectory=cbd8dc3d9d90f852");
}

TEST_CASE("a player walking through streamed chunks of route wanderers reproduces its recorded summary") {
    check_scenario(
        "player walks through streamed chunks, route wander",
        {40, 456, 1200, walk_through_chunks, demo::WanderMode::route},
        "agents=208 moving_bodies=215 bodies=591 avoidance_limited=2798 trajectory=b0cd59f49f5174c0");
}
