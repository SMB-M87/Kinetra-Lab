// Characterization of the Demo's scene before its classes are split
// (https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#demo).
//
// The crowd characterization pins the motion of Terrain's crowd. This suite pins what it
// leaves out: all ten authored scenarios, legacy steering, PASSING on, and the player's
// route with teleports, a selection and the camera lock. Each case drives a seeded
// Application frame by frame, one tick per frame, checks the crowd invariants after every
// frame and must reproduce a recorded line. The line ends in a 64-bit fingerprint of the
// whole state after every frame: every body of the world, every agent with its route, the
// player's route and goal, the selection, the passing plans and events, the showcase's
// stops and slots, the recorded forces and aids, and the camera. Before it stand counts of
// what the run exercised, and every case requires the counts it is about, so a line
// cannot pin a run in which its subject never occurred.
//
// A behavior-preserving refactor leaves every line unchanged; a deliberate change updates
// the line and says why in the commit message. Set KINETRA_PRINT_GOLDEN=1 to print the
// current lines; the run still compares. The lines hold on every platform CI tests, as
// the crowd characterization's do.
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
using kinetra::Vec2;
using kinetra_lab::testing::Fingerprint;

/// Seed of every authored run; Chaos takes its roaming points from it.
constexpr std::uint32_t authored_seed = 42;
/// Frames of an authored run: 20 simulated seconds, enough for every shuttle to turn.
constexpr int authored_frames = 2400;

/// What a run exercised, summed over its frames, and the fingerprint of its states.
struct Recording {
    /// Agents and world bodies at the end.
    std::size_t agents{}, bodies{};
    /// Frames after which the world held another number of bodies: streaming renumbered them.
    std::size_t renumbered{};
    /// Waypoints ahead of the agents, and agents whose avoidance met its limit.
    std::size_t waypoints{}, limited{};
    /// Passing plans formed and ended, and plans active.
    std::size_t formed{}, ended{}, plans{};
    /// Frames in which the player had a route, teleports that succeeded, and frames with a
    /// selected agent and with the camera on it.
    std::size_t walked{}, teleports{}, selected{}, locked{};
    /// Recorded steering forces and motion aids.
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

/// Adds a count, an index or a flag.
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

/// Adds the mover index of body `body`, or `none` for no body: how the recording names a
/// body, the same number for as long as no mover is evicted.
void add_mover(Fingerprint &state, const demo::Simulation &scene, std::optional<kinetra::BodyHandle> body,
               std::size_t none) {
    add(state, body ? scene.bodies().mover_index(*body) : none);
}

/// Adds every body of the world, the terrain included, so a change of the content of the
/// bodies shows: the movers in mover order, then the terrain in loaded order.
void add_world(Recording &recording, const demo::Simulation &scene) {
    auto &state = recording.state;
    const auto size = scene.bodies().world().bodies().size();
    add(state, size);
    add(state, scene.bodies().moving_count());
    add_mover(state, scene, scene.bodies().player(), size);
    state.add(scene.bodies().world().gravity);
    std::vector<kinetra::Body> bodies;
    for (const auto mover : scene.bodies().movers())
        bodies.push_back(scene.bodies().body(mover));
    for (const auto terrain : scene.streamer().handles())
        bodies.push_back(scene.bodies().body(terrain));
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

/// Adds every agent with its route, the player's route and the selection.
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
    add(state, scene.record().avoidance_limited());
    recording.limited += scene.record().avoidance_limited();
    add(state, scene.walker().route().size());
    for (const auto waypoint : scene.walker().route())
        state.add(waypoint);
    add(state, scene.walker().goal());
    recording.walked += !scene.walker().route().empty();
    add(state, scene.selection().home());
    add_mover(state, scene, scene.selected_body(), scene.bodies().world().bodies().size());
    recording.selected += scene.selection().home().has_value();
}

/// Adds the passing plans and the events of the last tick.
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

/// Adds where the showcase sends its agents: the stops of a shuttle, and the slots and
/// lures of Fleet and Swarm, the two scenarios whose agents follow lures.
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

/// Adds the steering forces and motion aids that the last tick recorded.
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

/// One seeded run.
struct Run {
    Scenario scenario{Scenario::terrain};
    /// Initial agents of Terrain; an authored scenario has its own.
    int agent_count{};
    std::uint32_t seed{authored_seed};
    int frames{authored_frames};
    /// Fills the intent of one frame, seeing the state before it; none is an idle player.
    std::function<void(int frame, const Application &, const Camera2D &, FrameCommands &)> script{};
};

/// Runs `run` with the invariant checks and adds the state after every frame.
Recording record(const Run &run) {
    Application application(run.agent_count, run.seed, run.scenario);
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

/// Records `run` and compares its line with `expected`.
Recording check(std::string_view name, const Run &run, const std::string &expected) {
    auto recording = record(run);
    demo::testing::check_recorded(name, recording.line(), expected);
    return recording;
}

/// The authored scenario `scenario` with an idle player and the default settings.
Recording check_authored(Scenario scenario, const std::string &expected) {
    return check(demo::scenario_label(scenario), {.scenario = scenario}, expected);
}

/// Legacy steering for the whole run, with every force and aid recorded: the path that
/// kinetra::steer_forces() takes, which the default runs leave out.
void legacy(int, const Application &, const Camera2D &, FrameCommands &commands) {
    commands.reciprocal_avoidance = false;
    commands.forces = true;
    commands.aids = demo::AidedBodies::all;
}

/// `scenario` under legacy steering; requires that forces and aids were recorded.
Recording check_legacy(Scenario scenario, const std::string &expected) {
    const auto recording = check(std::string(demo::scenario_label(scenario)) + ", legacy steering",
                                 {.scenario = scenario, .script = legacy}, expected);
    CHECK_MESSAGE((recording.forces > 0 && recording.aids > 0),
                  "The run must record the forces and aids its line mixes");
    return recording;
}

/// Terrain under legacy steering: the player walks east and then north, so chunks stream in
/// and the bodies are renumbered, and twice every awake agent is commanded to a point, so
/// agents travel along routes as well as wander.
void legacy_terrain(int frame, const Application &application, const Camera2D &camera,
                    FrameCommands &commands) {
    legacy(frame, application, camera, commands);
    commands.player.direction = frame < 900 ? Vec2{1, 0} : Vec2{0, 1};
    if (frame == 240 || frame == 1200)
        commands.pointer = PointerCommand{PointerAction::target_agents, {900, 300}};
}

/// PASSING on for the whole run, with the forces and aids of reciprocal avoidance recorded.
void passing(int, const Application &, const Camera2D &, FrameCommands &commands) {
    commands.passing = true;
    commands.forces = true;
    commands.aids = demo::AidedBodies::all;
}

/// `scenario` with PASSING on, under legacy steering too with `also_legacy`; requires that
/// plans formed and ended.
void check_passing(Scenario scenario, bool also_legacy, const std::string &expected) {
    const auto recording = check(std::string(demo::scenario_label(scenario)) + ", passing" +
                                     (also_legacy ? ", legacy steering" : ""),
                                 {.scenario = scenario,
                                  .script =
                                      [also_legacy](int frame, const Application &application,
                                                    const Camera2D &camera, FrameCommands &commands) {
                                          passing(frame, application, camera, commands);
                                          commands.reciprocal_avoidance = !also_legacy;
                                      }},
                                 expected);
    CHECK_MESSAGE((recording.formed > 0 && recording.ended > 0 && recording.plans > 0),
                  "The run must form and end the passing plans its line mixes");
}

/// The ghost camera of Debug Mode, in which a click teleports the player.
void ghost(FrameCommands &commands) {
    commands.debug = commands.ghost = true;
}

/// A click of `action` on the world point `point`, as the camera shows it before the frame.
PointerCommand click(PointerAction action, const Camera2D &camera, Vec2 point) {
    return {action, camera.world_to_screen(point)};
}

/// The agents of the scene that are awake, as indices into the population's agents.
std::vector<std::size_t> awake_agents(const demo::Simulation &scene) {
    std::vector<std::size_t> awake;
    for (std::size_t agent = 0; agent < scene.population().agents().size(); ++agent)
        if (scene.population().agents()[agent].active())
            awake.push_back(agent);
    return awake;
}

/// Passing in streamed Terrain. Every two seconds a pair of awake agents is sent to each
/// other's place with four clicks, as a user would: select the one, command it beside the
/// other, select the other, command it beside the first. They meet head-on on commanded
/// travel. The player walks north meanwhile, so terrain streams and the bodies are
/// renumbered while plans are active.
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
    // Each round takes the next pair from the two ends of the awake agents.
    const std::size_t round = std::size_t(frame / 240) % (awake.size() / 2);
    const Vec2 first = demo::testing::position(scene, awake[round]);
    const Vec2 second = demo::testing::position(scene, awake[awake.size() - 1 - round]);
    // A click within one unit of an agent selects it, so a command lands beside it.
    const Vec2 beside{1.5f, 0};
    const Vec2 points[]{first, second + beside, second, first + beside};
    commands.pointer = click(PointerAction::walk, camera, points[step / 2]);
}

/// Where the first awake agent of the scene is; the player's place when none is awake.
Vec2 first_awake_agent(const demo::Simulation &scene) {
    const auto awake = awake_agents(scene);
    return awake.empty() ? demo::testing::player_position(scene)
                         : demo::testing::position(scene, awake.front());
}

/// The player's route through streamed Terrain. The ghost camera drifts east and three
/// clicks try a teleport there; the player then walks to two far points, so chunks stream
/// in and out and the route is planned again, teleports from the middle of a walk, walks
/// on, and a held direction cancels the route. Then a click selects an agent, the camera
/// locks on it, a second click commands it, and the selection is cleared.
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

/// The player's route through the labyrinth: a walk to the far corner, a teleport from the
/// middle of it into another corridor, and the walk again from there.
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
} // namespace

// The ten authored scenarios, each for 20 simulated seconds with an idle player and the
// default settings: reciprocal avoidance, PASSING off, nothing recorded.

TEST_CASE("Gravity reproduces its recorded characterization") {
    const auto recording = check_authored(
        Scenario::gravity, "agents=0 bodies=13 renumbered=0 waypoints=0 limited=0 formed=0 ended=0 plans=0 "
                           "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=436d005cfe5fafac");
    CHECK(recording.agents == 0);
}

TEST_CASE("Maze reproduces its recorded characterization") {
    check_authored(Scenario::maze,
                   "agents=6 bodies=54 renumbered=0 waypoints=97339 limited=320 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=9d385681986f913f");
}

TEST_CASE("Doorway reproduces its recorded characterization") {
    check_authored(Scenario::doorway,
                   "agents=6 bodies=13 renumbered=0 waypoints=11463 limited=208 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=b8c3091f7cd092cf");
}

TEST_CASE("Corridor reproduces its recorded characterization") {
    check_authored(Scenario::corridor,
                   "agents=12 bodies=19 renumbered=0 waypoints=25444 limited=724 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=3fcbfbfea31a9bd2");
}

TEST_CASE("Crossing reproduces its recorded characterization") {
    check_authored(Scenario::crossing,
                   "agents=12 bodies=21 renumbered=0 waypoints=20218 limited=1432 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=a03921c64006fffa");
}

TEST_CASE("Circle reproduces its recorded characterization") {
    check_authored(Scenario::circle,
                   "agents=16 bodies=21 renumbered=0 waypoints=30686 limited=228 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=ad05db3a2f722b2d");
}

TEST_CASE("Bottleneck reproduces its recorded characterization") {
    check_authored(Scenario::bottleneck,
                   "agents=16 bodies=23 renumbered=0 waypoints=49786 limited=3300 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=32d4e6da9556804e");
}

TEST_CASE("Chaos reproduces its recorded characterization") {
    check_authored(Scenario::chaos,
                   "agents=40 bodies=50 renumbered=0 waypoints=119758 limited=2096 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=2c8f0518a9ddee97");
}

TEST_CASE("Fleet reproduces its recorded characterization") {
    check_authored(Scenario::fleet,
                   "agents=12 bodies=19 renumbered=0 waypoints=24049 limited=655 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=5177485c9c4db033");
}

TEST_CASE("Swarm reproduces its recorded characterization") {
    check_authored(Scenario::swarm,
                   "agents=30 bodies=36 renumbered=0 waypoints=61673 limited=8014 formed=0 ended=0 plans=0 "
                   "walked=0 teleports=0 selected=0 locked=0 forces=0 aids=0 state=bfa2c47e3e2b750e");
}

// Legacy steering, with every steering force and motion aid recorded and mixed.

TEST_CASE("Terrain under legacy steering reproduces its recorded characterization") {
    const auto recording =
        check("Terrain, legacy steering", {.agent_count = 48, .script = legacy_terrain},
              "agents=339 bodies=712 renumbered=39 waypoints=139870 limited=0 formed=0 ended=0 plans=0 "
              "walked=0 teleports=0 selected=0 locked=0 forces=212731 aids=212731 state=e81b24384c64436c");
    CHECK_MESSAGE(
        (recording.forces > 0 && recording.aids > 0 && recording.waypoints > 0 && recording.renumbered > 1),
        "The run must record forces and aids, follow routes and stream terrain");
}

TEST_CASE("Maze under legacy steering reproduces its recorded characterization") {
    check_legacy(Scenario::maze,
                 "agents=6 bodies=54 renumbered=0 waypoints=95916 limited=0 formed=0 ended=0 plans=0 "
                 "walked=0 teleports=0 selected=0 locked=0 forces=14400 aids=14400 state=a352495df2da5f5b");
}

TEST_CASE("Doorway under legacy steering reproduces its recorded characterization") {
    check_legacy(Scenario::doorway,
                 "agents=6 bodies=13 renumbered=0 waypoints=10434 limited=0 formed=0 ended=0 plans=0 "
                 "walked=0 teleports=0 selected=0 locked=0 forces=14400 aids=14400 state=147e77c07fa80a9c");
}

TEST_CASE("Crossing under legacy steering reproduces its recorded characterization") {
    check_legacy(Scenario::crossing,
                 "agents=12 bodies=21 renumbered=0 waypoints=16021 limited=0 formed=0 ended=0 plans=0 "
                 "walked=0 teleports=0 selected=0 locked=0 forces=28800 aids=28800 state=7b1bc691c1296c5c");
}

TEST_CASE("Chaos under legacy steering reproduces its recorded characterization") {
    check_legacy(Scenario::chaos,
                 "agents=40 bodies=50 renumbered=0 waypoints=117522 limited=0 formed=0 ended=0 plans=0 "
                 "walked=0 teleports=0 selected=0 locked=0 forces=96000 aids=96000 state=81b5d506495d1459");
}

TEST_CASE("Fleet under legacy steering reproduces its recorded characterization") {
    check_legacy(Scenario::fleet,
                 "agents=12 bodies=19 renumbered=0 waypoints=25384 limited=0 formed=0 ended=0 plans=0 "
                 "walked=0 teleports=0 selected=0 locked=0 forces=28800 aids=28800 state=a66abe0ee3b02379");
}

// PASSING on: the showcase's commands are commanded travel, so opposing agents agree on
// lanes. Each run must form and end plans.

TEST_CASE("Corridor with passing reproduces its recorded characterization") {
    check_passing(Scenario::corridor, false,
                  "agents=12 bodies=19 renumbered=0 waypoints=25462 limited=608 formed=10 ended=10 plans=28 "
                  "walked=0 teleports=0 selected=0 locked=0 forces=28800 aids=28800 state=df71f3958e7cd3a9");
}

TEST_CASE("Doorway with passing reproduces its recorded characterization") {
    check_passing(Scenario::doorway, false,
                  "agents=6 bodies=13 renumbered=0 waypoints=11225 limited=110 formed=9 ended=9 plans=126 "
                  "walked=0 teleports=0 selected=0 locked=0 forces=14400 aids=14400 state=5629017761dd1574");
}

TEST_CASE("Circle with passing reproduces its recorded characterization") {
    check_passing(Scenario::circle, false,
                  "agents=16 bodies=21 renumbered=0 waypoints=27455 limited=2094 formed=14 ended=14 plans=30 "
                  "walked=0 teleports=0 selected=0 locked=0 forces=38400 aids=38400 state=edbeb93e6993e593");
}

TEST_CASE("Terrain with passing reproduces its recorded characterization") {
    const auto recording = check(
        "Terrain, passing", {.agent_count = 48, .script = terrain_passing},
        "agents=332 bodies=705 renumbered=69 waypoints=19177 limited=807 formed=5 ended=1 plans=338 "
        "walked=598 teleports=0 selected=2396 locked=0 forces=187313 aids=187313 state=41ff61aba4c1cf2a");
    CHECK_MESSAGE((recording.formed > 0 && recording.ended > 0 && recording.plans > 0),
                  "The run must form and end the passing plans its line mixes");
    CHECK_MESSAGE(recording.renumbered > 1, "The run must stream terrain");
}

TEST_CASE("Corridor with passing under legacy steering reproduces its recorded characterization") {
    check_passing(Scenario::corridor, true,
                  "agents=12 bodies=19 renumbered=0 waypoints=25014 limited=0 formed=14 ended=14 plans=129 "
                  "walked=0 teleports=0 selected=0 locked=0 forces=28800 aids=28800 state=55f50a05fe04e793");
}

// The player's route, with teleports, a selection and the camera lock.

TEST_CASE("the player's route through streamed Terrain with teleports reproduces its recorded "
          "characterization") {
    const auto recording =
        check("Terrain, the player's route", {.agent_count = 48, .frames = 2400, .script = terrain_route},
              "agents=228 bodies=601 renumbered=11 waypoints=67272 limited=564 formed=0 ended=0 plans=0 "
              "walked=1334 teleports=5 selected=340 locked=330 forces=0 aids=0 state=8fa28f666250064f");
    CHECK_MESSAGE((recording.walked > 0 && recording.teleports >= 2 && recording.renumbered > 0),
                  "The player must walk a route, teleport twice and stream terrain");
    CHECK_MESSAGE((recording.selected > 0 && recording.locked > 0),
                  "A click must select an agent and the camera must lock on it");
}

TEST_CASE("the player's route through the Maze with a teleport reproduces its recorded characterization") {
    const auto recording =
        check("Maze, the player's route", {.scenario = Scenario::maze, .script = maze_route},
              "agents=6 bodies=54 renumbered=0 waypoints=97355 limited=334 formed=0 ended=0 plans=0 "
              "walked=2022 teleports=9 selected=0 locked=0 forces=0 aids=0 state=f1239ba692a50206");
    CHECK_MESSAGE((recording.walked > 0 && recording.teleports > 0),
                  "The player must walk a route and teleport");
}
