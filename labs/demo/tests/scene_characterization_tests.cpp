#include "demo/debug/menu.h"
#include "demo/testing/scenes.h"

#include <kinetra/simulation/physics.h>

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
using demo::Application;
using demo::FrameCommands;
using demo::PointerAction;
using demo::PointerCommand;
using demo::Scenario;
using kinetra::Camera2D;
using kinetra::Fingerprint;
using kinetra::Vec2;

constexpr std::uint32_t authored_seed = 42;
constexpr int authored_frames = 2400;

struct Recording {
    std::size_t agents{}, bodies{};
    std::size_t renumbered{};
    std::size_t waypoints{}, limited{};
    std::size_t formed{}, ended{}, plans{};
    std::size_t walked{}, teleports{}, selected{}, locked{};
    std::size_t forces{}, aids{};
    Fingerprint state;

    std::string line() const {
        std::ostringstream text;
        text << "agents=" << agents << " bodies=" << bodies << " renumbered=" << renumbered
             << " waypoints=" << waypoints << " limited=" << limited << " formed=" << formed
             << " ended=" << ended << " plans=" << plans << " walked=" << walked << " teleports=" << teleports
             << " selected=" << selected << " locked=" << locked << " forces=" << forces << " aids=" << aids
             << " state=" << std::hex << std::setw(16) << std::setfill('0') << state.value();
        return text.str();
    }
};

void add(Fingerprint &state, std::size_t value) {
    state.add(std::uint64_t{value});
}
void add(Fingerprint &state, const std::optional<Vec2> &point) {
    add(state, point.has_value());
    if (point)
        state.add(*point);
}
void add(Fingerprint &state, const std::optional<float> &value) {
    add(state, value.has_value());
    if (value)
        state.add(*value);
}

void add_mover(Fingerprint &state, const demo::Simulation &scene, std::optional<kinetra::BodyHandle> body,
               std::size_t none) {
    add(state, body ? scene.bodies().mover_index(*body) : none);
}

void add_world(Recording &recording, const demo::Simulation &scene) {
    auto &state = recording.state;
    const auto bodies = scene.bodies().world().bodies();
    add(state, bodies.size());
    add(state, scene.bodies().moving_count());
    add_mover(state, scene, scene.bodies().player(), bodies.size());
    state.add(scene.bodies().world().gravity);
    for (const auto &body : bodies) {
        add(state, std::size_t(body.shape));
        add(state, std::size_t(body.motion));
        state.add(body.position);
        state.add(body.velocity);
        state.add(body.acceleration);
        state.add(body.angle);
        state.add(body.angular_velocity);
        state.add(body.half_extents);
        state.add(body.radius);
    }
    add(state, scene.streamer().terrain().chunks().size());
    add(state, scene.streamer().preview().chunks().size());
    state.add(scene.view().min);
    state.add(scene.view().max);
    add(state, scene.following());
}

void add_population(Recording &recording, const demo::Simulation &scene) {
    auto &state = recording.state;
    add(state, scene.population().agents().size());
    for (const auto &agent : scene.population().agents()) {
        add_mover(state, scene, agent.body(), 0);
        state.add(agent.home());
        state.add(agent.goal());
        add(state, agent.active());
        add(state, agent.wandering());
        add(state, agent.holding());
        add(state, agent.steers_without_route());
        add(state, agent.replan_in());
        add(state, agent.route().size());
        for (const auto waypoint : agent.route())
            state.add(waypoint);
        recording.waypoints += agent.route().size();
    }
    add(state, scene.avoidance_limited());
    recording.limited += scene.avoidance_limited();
    add(state, scene.walker().route().size());
    for (const auto waypoint : scene.walker().route())
        state.add(waypoint);
    add(state, scene.walker().goal());
    recording.walked += !scene.walker().route().empty();
    add(state, scene.selection().home());
    add_mover(state, scene, scene.selected_body(), scene.bodies().world().bodies().size());
    recording.selected += scene.selection().home().has_value();
}

void add_passing(Recording &recording, const demo::Simulation &scene) {
    auto &state = recording.state;
    add(state, scene.passing().on());
    const auto plans = scene.passing().plans();
    add(state, plans.size());
    recording.plans += plans.size();
    for (const auto &plan : plans) {
        state.add(plan.id);
        for (std::size_t side = 0; side < 2; ++side) {
            add(state, plan.movers[side]);
            add(state, plan.waiting[side]);
        }
        add(state, plan.crossing);
    }
    add(state, scene.passing().events().size());
    for (const auto &event : scene.passing().events()) {
        add(state, std::size_t(event.kind));
        state.add(event.plan);
        add(state, event.movers[0]);
        add(state, event.movers[1]);
        add(state, event.outcome ? std::size_t(*event.outcome) + 1 : 0);
        recording.formed += event.kind == kinetra::PassingEventKind::formed;
        recording.ended += event.kind == kinetra::PassingEventKind::ended;
    }
}

void add_showcase(Recording &recording, const demo::Simulation &scene) {
    auto &state = recording.state;
    const auto &showcase = scene.showcase().showcase();
    add(state, showcase.has_value());
    if (!showcase)
        return;
    add(state, showcase->agent_count());
    const bool follows = scene.scenario() == Scenario::fleet || scene.scenario() == Scenario::swarm;
    for (std::size_t agent = 0; agent < showcase->agent_count(); ++agent) {
        add(state, showcase->stop(agent));
        if (follows)
            state.add(showcase->slot_target(agent));
    }
    if (follows)
        state.add(showcase->lure_position(0));
}

void add_recorded(Recording &recording, const demo::Simulation &scene) {
    auto &state = recording.state;
    add(state, scene.record().records_forces());
    add(state, std::size_t(scene.record().aided_bodies()));
    for (const auto id : scene.bodies().movers()) {
        const auto *forces = scene.record().forces(id);
        add(state, forces != nullptr);
        if (forces) {
            ++recording.forces;
            state.add(forces->seek);
            state.add(forces->separation);
            state.add(forces->avoidance);
            state.add(forces->acceleration);
            state.add(forces->desired);
        }
        const auto *aids = scene.record().aids(id);
        add(state, aids != nullptr);
        if (!aids)
            continue;
        ++recording.aids;
        state.add(aids->position);
        state.add(aids->wanted);
        state.add(aids->range);
        state.add(aids->terrain_range);
        add(state, aids->encounter.has_value());
        if (aids->encounter) {
            state.add(aids->encounter->time);
            state.add(aids->encounter->agent);
            state.add(aids->encounter->neighbor);
        }
        add(state, aids->sensed.size());
        for (const auto &sensed : aids->sensed) {
            state.add(sensed.center);
            state.add(sensed.radius);
        }
    }
}

struct Run {
    Scenario scenario{Scenario::terrain};
    int agent_count{};
    std::uint32_t seed{authored_seed};
    int frames{authored_frames};
    std::function<void(int frame, const Application &, const Camera2D &, FrameCommands &)> script{};
    std::function<void(Application &)> prepare{};
};

Recording record(const Run &run) {
    Application application(run.agent_count, run.seed, run.scenario);
    if (run.prepare)
        run.prepare(application);
    auto camera = demo::testing::session_camera();
    Recording recording;
    std::size_t bodies = application.simulation().bodies().world().bodies().size();
    for (int frame = 0; frame < run.frames; ++frame) {
        FrameCommands commands;
        if (run.script)
            run.script(frame, application, camera, commands);
        const bool teleports = commands.pointer && commands.debug && commands.ghost &&
                               commands.pointer->action != PointerAction::clear_selection;
        application.advance(demo::testing::frame_seconds, commands, camera);
        const auto &scene = application.simulation();
        INFO("frame " << frame);
        demo::testing::require_crowd_invariants(scene, frame);
        add_world(recording, scene);
        add_population(recording, scene);
        add_passing(recording, scene);
        add_showcase(recording, scene);
        add_recorded(recording, scene);
        auto &state = recording.state;
        state.add(camera.position);
        state.add(camera.pixels_per_unit);
        add(state, std::size_t(application.last_action()));
        add(state, std::size_t(application.ticks_run()));
        add_mover(state, scene, application.camera_target(), scene.bodies().world().bodies().size());
        recording.teleports += teleports && application.last_action() == demo::ActionResult::teleported;
        recording.locked += application.camera_target().has_value();
        recording.renumbered += scene.bodies().world().bodies().size() != bodies;
        bodies = scene.bodies().world().bodies().size();
    }
    recording.agents = application.simulation().population().agents().size();
    recording.bodies = bodies;
    return recording;
}

Recording check(std::string_view name, const Run &run, const std::string &expected) {
    auto recording = record(run);
    demo::testing::check_recorded(name, recording.line(), expected);
    return recording;
}

Recording check_authored(Scenario scenario, const std::string &expected) {
    return check(demo::scenario_label(scenario), {.scenario = scenario}, expected);
}

void legacy(int, const Application &, const Camera2D &, FrameCommands &commands) {
    commands.reciprocal_avoidance = false;
    commands.forces = true;
    commands.aids = kinetra::AidedBodies::all;
}

Recording check_legacy(Scenario scenario, const std::string &expected) {
    const auto recording = check(std::string(demo::scenario_label(scenario)) + ", legacy steering",
                                 {.scenario = scenario, .script = legacy}, expected);
    CHECK_MESSAGE((recording.forces > 0 && recording.aids > 0),
                  "The run must record the forces and aids its line mixes");
    return recording;
}

void legacy_terrain(int frame, const Application &application, const Camera2D &camera,
                    FrameCommands &commands) {
    legacy(frame, application, camera, commands);
    commands.player.direction = frame < 900 ? Vec2{1, 0} : Vec2{0, 1};
    if (frame == 240 || frame == 1200)
        commands.pointer = PointerCommand{PointerAction::target_agents, {900, 300}};
}

void passing(int, const Application &, const Camera2D &, FrameCommands &commands) {
    commands.passing = true;
    commands.forces = true;
    commands.aids = kinetra::AidedBodies::all;
}

void check_passing(Scenario scenario, bool also_legacy, const std::string &expected,
                   const std::function<void(Application &)> &prepare = {}) {
    const auto recording = check(std::string(demo::scenario_label(scenario)) + ", passing" +
                                     (also_legacy ? ", legacy steering" : ""),
                                 {.scenario = scenario,
                                  .script =
                                      [also_legacy](int frame, const Application &application,
                                                    const Camera2D &camera, FrameCommands &commands) {
                                          passing(frame, application, camera, commands);
                                          commands.reciprocal_avoidance = !also_legacy;
                                      },
                                  .prepare = prepare},
                                 expected);
    CHECK_MESSAGE((recording.formed > 0 && recording.ended > 0 && recording.plans > 0),
                  "The run must form and end the passing plans its line mixes");
}

void ghost(FrameCommands &commands) {
    commands.debug = commands.ghost = true;
}

PointerCommand click(PointerAction action, const Camera2D &camera, Vec2 point) {
    return {action, camera.world_to_screen(point)};
}

std::vector<std::size_t> awake_agents(const demo::Simulation &scene) {
    std::vector<std::size_t> awake;
    for (std::size_t agent = 0; agent < scene.population().agents().size(); ++agent)
        if (scene.population().agents()[agent].active())
            awake.push_back(agent);
    return awake;
}

void terrain_passing(int frame, const Application &application, const Camera2D &camera,
                     FrameCommands &commands) {
    passing(frame, application, camera, commands);
    if (frame >= 600)
        commands.player.direction = {0, 1};
    const auto &scene = application.simulation();
    const auto awake = awake_agents(scene);
    const int step = frame % 240;
    if (awake.size() < 2 || step > 6 || step % 2 != 0)
        return;
    const std::size_t round = std::size_t(frame / 240) % (awake.size() / 2);
    const Vec2 first = demo::testing::position(scene, awake[round]);
    const Vec2 second = demo::testing::position(scene, awake[awake.size() - 1 - round]);
    const Vec2 beside{1.5f, 0};
    const Vec2 points[]{first, second + beside, second, first + beside};
    commands.pointer = click(PointerAction::walk, camera, points[step / 2]);
}

Vec2 first_awake_agent(const demo::Simulation &scene) {
    const auto awake = awake_agents(scene);
    return awake.empty() ? demo::testing::player_position(scene)
                         : demo::testing::position(scene, awake.front());
}

void terrain_route(int frame, const Application &application, const Camera2D &camera,
                   FrameCommands &commands) {
    const auto &scene = application.simulation();
    const Vec2 player = demo::testing::player_position(scene);
    if (frame >= 60 && frame < 140) {
        ghost(commands);
        commands.camera_pan = {1, 0};
        if (frame == 120 || frame == 126 || frame == 132)
            commands.pointer = PointerCommand{PointerAction::walk, {640.f + float(frame - 126) * 40, 400}};
    } else if (frame == 150) {
        commands.pointer = click(PointerAction::walk_player, camera, player + Vec2{26, 16});
    } else if (frame == 700) {
        commands.pointer = click(PointerAction::walk_player, camera, player + Vec2{-30, 18});
    } else if (frame >= 1000 && frame < 1012) {
        ghost(commands);
        if (frame == 1004 || frame == 1008)
            commands.pointer = PointerCommand{PointerAction::walk, {float(frame - 1004) * 30 + 500, 300}};
    } else if (frame == 1020) {
        commands.pointer = click(PointerAction::walk_player, camera, player + Vec2{12, -20});
    } else if (frame >= 1500 && frame < 1530) {
        commands.player.direction = {0, 1};
        commands.player.turn_left = true;
    } else if (frame == 1560) {
        commands.pointer = click(PointerAction::walk, camera, first_awake_agent(scene));
    } else if (frame == 1570) {
        commands.toggle_lock = true;
    } else if (frame == 1600) {
        commands.pointer = click(PointerAction::walk, camera, camera.position + Vec2{9, 6});
    } else if (frame == 1900) {
        commands.pointer = PointerCommand{PointerAction::clear_selection, {}};
    } else if (frame == 1960) {
        commands.pointer = click(PointerAction::target_agents, camera, player + Vec2{6, 0});
    }
}

void maze_route(int frame, const Application &, const Camera2D &camera, FrameCommands &commands) {
    const Vec2 goal{16, 8};
    if (frame == 30 || frame == 700)
        commands.pointer = click(PointerAction::walk_player, camera, goal);
    if (frame >= 600 && frame < 660) {
        ghost(commands);
        if (frame % 6 == 0)
            commands.pointer =
                click(PointerAction::walk, camera, Vec2{-16.f + float(frame - 600) * 0.5f, -8});
    }
}

const std::string corridor_passing =
    "agents=12 bodies=19 renumbered=0 waypoints=25534 limited=974 formed=11 ended=11 plans=32 walked=0 "
    "teleports=0 selected=0 locked=0 forces=28800 aids=28800 state=d2f50f8a92f97bf1";

void click_system_rows_twice(Application &application) {
    demo::DebugChoices choices;
    const auto click = [&application, &choices](std::string_view label) {
        for (const auto &row : demo::debug_menu(application, choices))
            if (row.label == label) {
                row.action();
                return;
            }
        FAIL("The debug menu has no row " << label);
    };
    click(kinetra::systems_section);
    for (const auto &system : demo::tick_systems)
        if (system.row) {
            click(system.label);
            click(system.label);
        }
}
}

TEST_CASE("Gravity reproduces its recorded characterization") {
    const auto recording = check_authored(
        Scenario::gravity, "agents=0 bodies=13 renumbered=0 waypoints=0 limited=0 formed=0 ended=0 plans=0 "
                           "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=3060f3a87204cfe3");
    CHECK(recording.agents == 0);
}

TEST_CASE("Maze reproduces its recorded characterization") {
    check_authored(Scenario::maze,
                   "agents=6 bodies=54 renumbered=0 waypoints=96755 limited=135 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=1192081d010aa204");
}

TEST_CASE("Doorway reproduces its recorded characterization") {
    check_authored(Scenario::doorway,
                   "agents=6 bodies=13 renumbered=0 waypoints=10977 limited=154 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=5a31f0e9a51015e3");
}

TEST_CASE("Corridor reproduces its recorded characterization") {
    check_authored(Scenario::corridor,
                   "agents=12 bodies=19 renumbered=0 waypoints=25037 limited=580 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=0895a6a1201b02bf");
}

TEST_CASE("Crossing reproduces its recorded characterization") {
    check_authored(Scenario::crossing,
                   "agents=12 bodies=21 renumbered=0 waypoints=20278 limited=127 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=a60ef8073a0e1127");
}

TEST_CASE("Circle reproduces its recorded characterization") {
    check_authored(Scenario::circle,
                   "agents=16 bodies=21 renumbered=0 waypoints=30688 limited=20 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=22a10e38749d6efd");
}

TEST_CASE("Bottleneck reproduces its recorded characterization") {
    check_authored(Scenario::bottleneck,
                   "agents=16 bodies=23 renumbered=0 waypoints=51527 limited=2888 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=f9d0fee686e12a0b");
}

TEST_CASE("Chaos reproduces its recorded characterization" * doctest::test_suite("long")) {
    check_authored(Scenario::chaos,
                   "agents=40 bodies=50 renumbered=0 waypoints=118614 limited=2104 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=aaa514e864e4bb8d");
}

TEST_CASE("Fleet reproduces its recorded characterization") {
    check_authored(Scenario::fleet,
                   "agents=12 bodies=19 renumbered=0 waypoints=23403 limited=208 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=8e4dcb4530cdf6bd");
}

TEST_CASE("Swarm reproduces its recorded characterization" * doctest::test_suite("long")) {
    check_authored(Scenario::swarm,
                   "agents=30 bodies=36 renumbered=0 waypoints=61800 limited=7607 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=49754b5481ec4fd0");
}

TEST_CASE("Rush Hour reproduces its recorded characterization (#911)") {
    check_authored(Scenario::rush_hour,
                   "agents=16 bodies=24 renumbered=39 waypoints=62103 limited=5044 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=fe14bec5c04c44e4");
}

TEST_CASE("Terrain under legacy steering reproduces its recorded characterization" *
          doctest::test_suite("long")) {
    const auto recording =
        check("Terrain, legacy steering", {.agent_count = 48, .script = legacy_terrain},
              "agents=339 bodies=712 renumbered=39 waypoints=139936 limited=0 formed=0 ended=0 plans=0 "
              "walked=0 teleports=0 selected=0 locked=0 forces=212665 aids=212665 state=83ab0cff57c2a2df");
    CHECK_MESSAGE(
        (recording.forces > 0 && recording.aids > 0 && recording.waypoints > 0 && recording.renumbered > 1),
        "The run must record forces and aids, follow routes and stream terrain");
}

TEST_CASE("Maze under legacy steering reproduces its recorded characterization") {
    check_legacy(Scenario::maze,
                 "agents=6 bodies=54 renumbered=0 waypoints=94731 limited=0 formed=0 ended=0 plans=0 "
                 "walked=0 teleports=0 selected=0 locked=0 forces=14400 aids=14400 state=6d219a513c8606f6");
}

TEST_CASE("Doorway under legacy steering reproduces its recorded characterization") {
    check_legacy(Scenario::doorway,
                 "agents=6 bodies=13 renumbered=0 waypoints=11185 limited=0 formed=0 ended=0 plans=0 "
                 "walked=0 teleports=0 selected=0 locked=0 forces=14400 aids=14400 state=426f5f5b32efd2c6");
}

TEST_CASE("Crossing under legacy steering reproduces its recorded characterization") {
    check_legacy(Scenario::crossing,
                 "agents=12 bodies=21 renumbered=0 waypoints=19316 limited=0 formed=0 ended=0 plans=0 "
                 "walked=0 teleports=0 selected=0 locked=0 forces=28800 aids=28800 state=0748838692de96bc");
}

TEST_CASE("Chaos under legacy steering reproduces its recorded characterization" *
          doctest::test_suite("long")) {
    check_legacy(Scenario::chaos,
                 "agents=40 bodies=50 renumbered=0 waypoints=119088 limited=0 formed=0 ended=0 plans=0 "
                 "walked=0 teleports=0 selected=0 locked=0 forces=96000 aids=96000 state=f62d3fd7c14f45ef");
}

TEST_CASE("Fleet under legacy steering reproduces its recorded characterization") {
    check_legacy(Scenario::fleet,
                 "agents=12 bodies=19 renumbered=0 waypoints=24943 limited=0 formed=0 ended=0 plans=0 "
                 "walked=0 teleports=0 selected=0 locked=0 forces=28800 aids=28800 state=20e53cb29382d51d");
}

TEST_CASE("Corridor with passing reproduces its recorded characterization") {
    check_passing(Scenario::corridor, false, corridor_passing);
}

TEST_CASE("Doorway with passing reproduces its recorded characterization") {
    check_passing(Scenario::doorway, false,
                  "agents=6 bodies=13 renumbered=0 waypoints=10920 limited=92 formed=9 ended=9 plans=126 "
                  "walked=0 teleports=0 selected=0 locked=0 forces=14400 aids=14400 state=8cfed1e78265ea1c");
}

TEST_CASE("Circle with passing reproduces its recorded characterization" * doctest::test_suite("long")) {
    check_passing(Scenario::circle, false,
                  "agents=16 bodies=21 renumbered=0 waypoints=28110 limited=1981 formed=21 ended=21 plans=44 "
                  "walked=0 teleports=0 selected=0 locked=0 forces=38400 aids=38400 state=e8d4dc10228d5462");
}

TEST_CASE("Terrain with passing reproduces its recorded characterization" * doctest::test_suite("long")) {
    const auto recording = check(
        "Terrain, passing", {.agent_count = 48, .script = terrain_passing},
        "agents=333 bodies=706 renumbered=67 waypoints=17515 limited=1531 formed=2 ended=1 plans=141 "
        "walked=598 teleports=0 selected=2396 locked=0 forces=187590 aids=187590 state=522b3980f3f46ca7");
    CHECK_MESSAGE((recording.formed > 0 && recording.ended > 0 && recording.plans > 0),
                  "The run must form and end the passing plans its line mixes");
    CHECK_MESSAGE(recording.renumbered > 1, "The run must stream terrain");
}

TEST_CASE("Corridor with passing under legacy steering reproduces its recorded characterization") {
    check_passing(Scenario::corridor, true,
                  "agents=12 bodies=19 renumbered=0 waypoints=24027 limited=0 formed=14 ended=14 plans=128 "
                  "walked=0 teleports=0 selected=0 locked=0 forces=28800 aids=28800 state=1174dcad1225f1fe");
}

TEST_CASE("the player's route through streamed Terrain with teleports reproduces its recorded "
          "characterization" *
          doctest::test_suite("long")) {
    const auto recording =
        check("Terrain, the player's route", {.agent_count = 48, .frames = 2400, .script = terrain_route},
              "agents=228 bodies=601 renumbered=11 waypoints=67891 limited=856 formed=0 ended=0 plans=0 "
              "walked=1334 teleports=5 selected=340 locked=330 forces=0 aids=0 state=bc5e7b83e1b43694");
    CHECK_MESSAGE((recording.walked > 0 && recording.teleports >= 2 && recording.renumbered > 0),
                  "The player must walk a route, teleport twice and stream terrain");
    CHECK_MESSAGE((recording.selected > 0 && recording.locked > 0),
                  "A click must select an agent and the camera must lock on it");
}

TEST_CASE("the player's route through the Maze with a teleport reproduces its recorded characterization") {
    const auto recording =
        check("Maze, the player's route", {.scenario = Scenario::maze, .script = maze_route},
              "agents=6 bodies=54 renumbered=0 waypoints=96771 limited=135 formed=0 ended=0 plans=0 "
              "walked=2022 teleports=9 selected=0 locked=0 forces=0 aids=0 state=4f9c59c91dec30af");
    CHECK_MESSAGE((recording.walked > 0 && recording.teleports > 0),
                  "The player must walk a route and teleport");
}

TEST_CASE("a seeded run keeps the crowd invariants with each system off alone" *
          doctest::test_suite("long")) {
    for (const auto &system : demo::tick_systems) {
        if (!system.row)
            continue;
        CAPTURE(system.label);
        const auto prepare = [&system](Application &application) {
            application.tick_pipeline().disable(system.index);
            REQUIRE(application.systems_off() == std::vector<std::string_view>{system.label});
        };
        CHECK_NOTHROW(
            record({.scenario = Scenario::corridor, .frames = 600, .script = passing, .prepare = prepare}));
        CHECK_NOTHROW(
            record({.agent_count = 48, .frames = 600, .script = terrain_passing, .prepare = prepare}));
    }
}

TEST_CASE("every systems row clicked twice gives the recorded characterization") {
    check_passing(Scenario::corridor, false, corridor_passing, [](Application &application) {
        click_system_rows_twice(application);
        REQUIRE(application.tick_pipeline().all_enabled());
    });
}

TEST_CASE("PASSING off and the passing system off give the same run" * doctest::test_suite("long")) {
    constexpr std::size_t passing_system = 3;
    REQUIRE(demo::tick_systems[passing_system].label == "PASSING ADAPTER");
    const auto run = [](bool setting, bool system) {
        Application application(0, authored_seed, Scenario::corridor);
        if (!system)
            application.tick_pipeline().disable(passing_system);
        auto camera = demo::testing::session_camera();
        Fingerprint motion;
        std::size_t passing = 0;
        for (int frame = 0; frame < authored_frames; ++frame) {
            FrameCommands commands;
            commands.passing = setting;
            application.advance(demo::testing::frame_seconds, commands, camera);
            const auto &scene = application.simulation();
            demo::testing::add_motion(motion, scene);
            passing += scene.passing().plans().size() + scene.passing().events().size();
        }
        return std::pair{motion.value(), passing};
    };
    const auto setting_off = run(false, true);
    CHECK(setting_off.second == 0);
    CHECK(run(true, false) == setting_off);
    CHECK(run(false, false) == setting_off);
    const auto both_on = run(true, true);
    CHECK(both_on.second > 0);
    CHECK(both_on.first != setting_off.first);
}

TEST_CASE("with the showcase system off, PASSING off still forgets the last tick's passing events") {
    constexpr std::size_t showcase_system = 0;
    REQUIRE(demo::tick_systems[showcase_system].label == "SHOWCASE RUNNER");
    Application application(0, authored_seed, Scenario::corridor);
    auto camera = demo::testing::session_camera();
    FrameCommands commands;
    commands.passing = true;
    for (int frame = 0; frame < authored_frames && application.simulation().passing().events().empty();
         ++frame)
        application.advance(demo::testing::frame_seconds, commands, camera);
    REQUIRE_FALSE(application.simulation().passing().events().empty());
    application.tick_pipeline().disable(showcase_system);
    commands.passing = false;
    application.advance(demo::testing::frame_seconds, commands, camera);
    CHECK(application.simulation().passing().events().empty());
}
