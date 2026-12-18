// Demo's snapshot (SMB-M87/Kinetra#426): a simulation stored at any tick and restored goes on
// tick for tick as the run does, and a snapshot that is not one is refused.
#include "demo/snapshot.h"
#include "demo/testing/scenes.h"

#include <kinetra/simulation/snapshot.h>

#include <doctest/doctest.h>

#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace demo;
using demo::testing::session_camera;
using demo::testing::tick;

namespace {

std::string state_of(const Simulation &simulation) {
    std::ostringstream out;
    simulation.store(out);
    return out.str();
}

std::string snapshot_of(const Simulation &simulation, std::uint64_t at = 0) {
    std::ostringstream out;
    store_snapshot(out, simulation, at);
    return out.str();
}

Simulation restored(const std::string &snapshot) {
    std::istringstream in(snapshot);
    return restored_snapshot(in);
}

/// One frame as the application runs it: stream around the camera that follows the player,
/// then one tick with the player walking along `direction`.
void frame(Simulation &simulation, kinetra::Vec2 direction, float dt = tick) {
    auto camera = session_camera();
    simulation.follow(camera);
    simulation.stream(camera);
    simulation.update(dt, PlayerControl{direction, false, false});
}

/// The player's walk at frame `at`: a slow turn, so the terrain streams new chunks.
kinetra::Vec2 walk(int at) {
    return at % 400 < 200 ? kinetra::Vec2{1, 0.25f} : kinetra::Vec2{0.25f, 1};
}

/// A simulation and the tick it runs at.
struct Scene {
    Simulation simulation;
    float dt = tick;
};

/// Terrain with every aid on: passing, flow fields, pursuit and smoothing; terrain at half the
/// reference tick, where a wandering agent's drift is due between ticks; and the built-in
/// scenes with their showcases.
std::vector<Scene> scenes() {
    std::vector<Scene> all;
    all.push_back({Simulation(120, 7, Scenario::terrain)});
    auto &terrain = all.back().simulation;
    terrain.set_passing(true);
    terrain.tuning().paths.flow_fields = true;
    terrain.tuning().paths.pursuit = true;
    terrain.tuning().paths.smoothing = kinetra::PathSmoothing::funnel;
    for (const auto scenario :
         {Scenario::maze, Scenario::doorway, Scenario::corridor, Scenario::crossing, Scenario::circle,
          Scenario::bottleneck, Scenario::chaos, Scenario::fleet, Scenario::swarm, Scenario::rally}) {
        all.push_back({Simulation(0, 11, scenario)});
        all.back().simulation.set_passing(true);
    }
    all.push_back({Simulation(40, 9, Scenario::terrain), tick * 0.75f});
    return all;
}

} // namespace

TEST_CASE("a demo snapshot taken at any tick goes on as the run does") {
    // A snapshot every 60 ticks catches each part in its passing states: chunks streaming in
    // and out, agents wandering, travelling and holding, passing plans, flow fields kept for
    // a group, and each showcase script on its way.
    for (auto &[simulation, dt] : scenes()) {
        CAPTURE(simulation.name());
        CAPTURE(dt);
        for (int at = 0; at < 720; ++at) {
            frame(simulation, walk(at), dt);
            if (at % 60 != 59)
                continue;
            CAPTURE(at);
            auto again = restored(snapshot_of(simulation, std::uint64_t(at)));
            REQUIRE(state_of(again) == state_of(simulation));
            auto ran_on = simulation;
            for (int i = 1; i <= 60; ++i) {
                frame(ran_on, walk(at + i), dt);
                frame(again, walk(at + i), dt);
            }
            REQUIRE(again.fingerprint() == ran_on.fingerprint());
            REQUIRE(state_of(again) == state_of(ran_on));
        }
    }
}

TEST_CASE("a new demo simulation stores and restores before its first tick") {
    for (const auto &[simulation, dt] : scenes()) {
        CAPTURE(simulation.name());
        const auto again = restored(snapshot_of(simulation));
        CHECK(again.fingerprint() == simulation.fingerprint());
        CHECK(state_of(again) == state_of(simulation));
        CHECK(again.name() == simulation.name());
    }
}

TEST_CASE("the demo fingerprint changes with what decides how the simulation goes on") {
    Simulation simulation(20, 3, Scenario::terrain);
    frame(simulation, {1, 0});
    const auto before = simulation.fingerprint();
    auto moved = simulation;
    frame(moved, {1, 0});
    CHECK(moved.fingerprint() != before);
    auto commanded = simulation;
    commanded.target_agents({5, 5});
    CHECK(commanded.fingerprint() != before);
}

TEST_CASE("a demo snapshot refuses what is not one, and a state that does not fit") {
    Simulation simulation(0, 5, Scenario::corridor);
    for (int at = 0; at < 30; ++at)
        frame(simulation, {});
    const auto text = snapshot_of(simulation, 30);
    CHECK_NOTHROW(restored(text));
    // `text` with the first line that starts with `tag` replaced by `with`.
    const auto changed = [&](const std::string &tag, const std::string &with) {
        std::istringstream lines(text);
        std::string result;
        bool done = false;
        for (std::string line; std::getline(lines, line);) {
            const bool match = !done && line.rfind(tag + ' ', 0) == 0;
            result += (match ? with : line) + '\n';
            done = done || match;
        }
        REQUIRE(done);
        return result;
    };
    // Another kind, another version of the state, a state cut short, a fingerprint that does not
    // match, a mover that names no body, a player that is no mover and an unknown activity.
    CHECK_THROWS_AS(restored(changed("kinetra-snapshot", "kinetra-snapshot 1 i4sim 1 tick 30 fingerprint "
                                                         "0000000000000000")),
                    std::runtime_error);
    CHECK_THROWS_AS(restored(changed("demo-state", "demo-state 2")), std::runtime_error);
    CHECK_THROWS_AS(restored(text.substr(0, text.size() / 2)), std::runtime_error);
    CHECK_THROWS_AS(restored(changed("kinetra-snapshot", "kinetra-snapshot 1 demo 1 tick 30 fingerprint "
                                                         "0123456789abcdef")),
                    std::runtime_error);
    CHECK_THROWS_AS(restored(changed("movers", "movers 1 999 1")), std::runtime_error);
    CHECK_THROWS_AS(restored(changed("player", "player 999 1")), std::runtime_error);
    std::istringstream lines(text);
    std::string agent;
    for (std::string line; std::getline(lines, line) && agent.empty();)
        if (line.rfind("agent ", 0) == 0)
            agent = line;
    REQUIRE_FALSE(agent.empty());
    // The activity's index follows the eleven words of scale, handle, home, goal and flags.
    std::istringstream words(agent);
    std::vector<std::string> word;
    for (std::string w; words >> w;)
        word.push_back(w);
    REQUIRE(word.size() > 15);
    word[15] = "7";
    std::string unknown = word[0];
    for (std::size_t i = 1; i < word.size(); ++i)
        unknown += ' ' + word[i];
    CHECK_THROWS_AS(restored(changed("agent", unknown)), std::runtime_error);
}

// The tester's cases (SMB-M87/Kinetra-Lab#1065): edges the run above, which stores every 60th
// tick only, does not reach.

namespace {

/// Terrain with every aid on, as the first of scenes().
Simulation busy_terrain(std::uint32_t seed) {
    Simulation simulation(120, seed, Scenario::terrain);
    simulation.set_passing(true);
    simulation.tuning().paths.flow_fields = true;
    simulation.tuning().paths.pursuit = true;
    simulation.tuning().paths.smoothing = kinetra::PathSmoothing::funnel;
    return simulation;
}

/// Runs `simulation` and `again` on `frames` frames beside each other from frame `from` and
/// checks that they end in the same state.
void run_on_beside(Simulation simulation, Simulation again, int from, int frames, float dt = tick) {
    for (int i = 1; i <= frames; ++i) {
        frame(simulation, walk(from + i), dt);
        frame(again, walk(from + i), dt);
    }
    REQUIRE(again.fingerprint() == simulation.fingerprint());
    REQUIRE(state_of(again) == state_of(simulation));
}

} // namespace

TEST_CASE("a demo snapshot goes on as the run does on each of a stretch of ticks") {
    // Every tick of a stretch: what is due every few ticks (a wandering agent's drift, the
    // showcases' commands) is caught at each phase, not at the 60th tick's only.
    for (auto &[simulation, dt] : scenes()) {
        CAPTURE(simulation.name());
        for (int at = 0; at < 100; ++at)
            frame(simulation, walk(at), dt);
        for (int at = 100; at < 108; ++at) {
            frame(simulation, walk(at), dt);
            CAPTURE(at);
            run_on_beside(simulation, restored(snapshot_of(simulation, std::uint64_t(at))), at, 30, dt);
        }
    }
}

TEST_CASE("a demo snapshot keeps a command given since the last tick") {
    // The agents are sent to a point and the snapshot taken before the next tick runs it.
    auto simulation = busy_terrain(4);
    for (int at = 0; at < 90; ++at)
        frame(simulation, walk(at));
    const auto before = simulation.fingerprint();
    simulation.target_agents({8, -6});
    REQUIRE(simulation.fingerprint() != before);
    auto again = restored(snapshot_of(simulation, 90));
    CHECK(again.fingerprint() == simulation.fingerprint());
    run_on_beside(simulation, again, 90, 120);
}

TEST_CASE("storing a demo simulation changes nothing in it") {
    // A simulation stored and fingerprinted on every frame goes on as one that is never stored.
    auto stored = busy_terrain(6);
    auto plain = busy_terrain(6);
    for (int at = 0; at < 300; ++at) {
        frame(stored, walk(at));
        frame(plain, walk(at));
        (void)snapshot_of(stored, std::uint64_t(at));
    }
    CHECK(stored.fingerprint() == plain.fingerprint());
    CHECK(state_of(stored) == state_of(plain));
}

TEST_CASE("a demo snapshot restored twice gives the same text and the same run") {
    // Restoring is a fixed point: the snapshot of a restored simulation is the snapshot it came
    // from, and two simulations restored from it are independent of each other.
    auto simulation = busy_terrain(8);
    for (int at = 0; at < 150; ++at)
        frame(simulation, walk(at));
    const auto text = snapshot_of(simulation, 150);
    auto first = restored(text);
    CHECK(snapshot_of(first, 150) == text);
    auto second = restored(text);
    for (int at = 150; at < 200; ++at)
        frame(first, walk(at));
    CHECK(snapshot_of(second, 150) == text);
    run_on_beside(simulation, second, 150, 50);
    for (int at = 150; at < 200; ++at)
        frame(simulation, walk(at));
    CHECK(first.fingerprint() == simulation.fingerprint());
}
