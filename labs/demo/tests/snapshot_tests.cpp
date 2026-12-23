#include "demo/snapshot.h"
#include "demo/testing/scenes.h"

#include <kinetra/simulation/snapshot.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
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

void frame(Simulation &simulation, kinetra::Vec2 direction, float dt = tick) {
    auto camera = session_camera();
    simulation.follow(camera);
    simulation.stream(camera);
    simulation.update(dt, PlayerControl{direction, false, false});
}

kinetra::Vec2 walk(int at) {
    return at % 400 < 200 ? kinetra::Vec2{1, 0.25f} : kinetra::Vec2{0.25f, 1};
}

struct Scene {
    Simulation simulation;
    float dt = tick;
};

std::vector<Scene> scenes() {
    std::vector<Scene> all;
    all.push_back({Simulation(120, 7, Scenario::terrain)});
    auto &terrain = all.back().simulation;
    terrain.set_passing(true);
    terrain.tuning().paths.flow_fields = true;
    terrain.tuning().paths.flow_field_walk = 1.5f;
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

}

TEST_CASE("a demo snapshot taken at any tick goes on as the run does") {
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

TEST_CASE("a demo snapshot restores with every path smoothing the tuning accepts") {
    for (int value = int(kinetra::PathSmoothing::none); value <= int(kinetra::PathSmoothing::fillet);
         ++value) {
        CAPTURE(value);
        Simulation simulation(40, 7, Scenario::terrain);
        simulation.set_passing(true);
        simulation.tuning().paths.smoothing = kinetra::PathSmoothing(value);
        for (int at = 0; at < 60; ++at)
            frame(simulation, walk(at));
        auto again = restored(snapshot_of(simulation, 59));
        CHECK(again.tuning().paths.smoothing == kinetra::PathSmoothing(value));
        REQUIRE(state_of(again) == state_of(simulation));
        for (int at = 60; at < 120; ++at) {
            frame(simulation, walk(at));
            frame(again, walk(at));
        }
        CHECK(again.fingerprint() == simulation.fingerprint());
        CHECK(state_of(again) == state_of(simulation));
    }
}

namespace {

bool bends_between_cells(std::span<const kinetra::Vec2> route) {
    for (std::size_t i = 2; i + 1 < route.size(); ++i)
        if (kinetra::length(route[i] - route[i - 1]) < 0.5f)
            return true;
    return false;
}

}

TEST_CASE("demo agents on a rounded route go on along it after a restore (#1273)") {
    for (const auto smoothing : {kinetra::PathSmoothing::chaikin, kinetra::PathSmoothing::fillet}) {
        CAPTURE(int(smoothing));
        Simulation simulation(40, 7, Scenario::terrain);
        simulation.set_passing(true);
        simulation.tuning().wander.mode = WanderMode::route;
        simulation.tuning().paths.pursuit = true;
        simulation.tuning().paths.smoothing = smoothing;
        for (int at = 0; at < 120; ++at)
            frame(simulation, walk(at));
        const auto &agents = simulation.population().agents();
        REQUIRE(std::any_of(agents.begin(), agents.end(),
                            [](const auto &agent) { return bends_between_cells(agent.route()); }));
        auto again = restored(snapshot_of(simulation, 120));
        const auto &restored_agents = again.population().agents();
        REQUIRE(restored_agents.size() == agents.size());
        for (std::size_t i = 0; i < agents.size(); ++i)
            CHECK(std::ranges::equal(restored_agents[i].route(), agents[i].route()));
        for (int at = 120; at < 200; ++at) {
            frame(simulation, walk(at));
            frame(again, walk(at));
        }
        CHECK(again.fingerprint() == simulation.fingerprint());
        CHECK(state_of(again) == state_of(simulation));
    }
}

TEST_CASE("a demo snapshot refuses a path smoothing that does not exist (#1273)") {
    Simulation simulation(0, 5, Scenario::corridor);
    for (const int value : {-1, int(kinetra::PathSmoothing::fillet) + 1}) {
        CAPTURE(value);
        simulation.tuning().paths.smoothing = kinetra::PathSmoothing(value);
        const auto text = snapshot_of(simulation);
        const auto reason = "Unknown choice " + std::to_string(value) + " on state line 'tuning.paths'";
        CHECK_THROWS_WITH_AS(restored(text), doctest::Contains(reason.c_str()), std::runtime_error);
    }
}

TEST_CASE("a demo snapshot keeps every setting of the flow fields (#247)") {
    Simulation simulation(0, 5, Scenario::rally);
    auto &paths = simulation.tuning().paths;
    paths.flow_fields = true;
    paths.flow_field_agents = 4;
    paths.flow_field_radius = 2.5f;
    paths.flow_field_walk = 1.5f;
    paths.slot_assignment = true;
    for (int at = 0; at < 60; ++at)
        frame(simulation, {});
    auto again = restored(snapshot_of(simulation, 60));
    const auto &kept = again.tuning().paths;
    CHECK(kept.flow_fields);
    CHECK(kept.flow_field_agents == 4);
    CHECK(kept.flow_field_radius == 2.5f);
    CHECK(kept.flow_field_walk == 1.5f);
    CHECK(kept.slot_assignment);
    for (int at = 60; at < 180; ++at) {
        frame(simulation, {});
        frame(again, {});
    }
    CHECK(again.fingerprint() == simulation.fingerprint());
    CHECK(state_of(again) == state_of(simulation));
}

TEST_CASE("a demo snapshot refuses flow field lines of the old length and a walk of zero (#247)") {
    Simulation simulation(0, 5, Scenario::rally);
    simulation.tuning().paths.flow_fields = true;
    for (int at = 0; at < 30; ++at)
        frame(simulation, {});
    const auto text = snapshot_of(simulation, 30);
    REQUIRE_NOTHROW(restored(text));
    for (const std::string name : {"tuning.paths", "counts"}) {
        CAPTURE(name);
        const auto line = text.find("\n" + name + " ");
        REQUIRE(line != std::string::npos);
        const auto end = text.find('\n', line + 1);
        const auto last = text.rfind(' ', end);
        REQUIRE(last > line + name.size() + 1);
        auto shorter = text;
        shorter.erase(last, end - last);
        CHECK_THROWS_WITH_AS(restored(shorter), doctest::Contains(name.c_str()), std::runtime_error);
    }
    simulation.tuning().paths.flow_field_walk = 0;
    CHECK_THROWS_WITH_AS(restored(snapshot_of(simulation, 30)), doctest::Contains("a finite walk above zero"),
                         std::runtime_error);
}

TEST_CASE("a demo snapshot taken while agents steer by a flow field goes on as the run did (#247)") {
    Simulation simulation(0, 5, Scenario::rally);
    simulation.tuning().paths.flow_fields = true;
    const auto on_field = [](const Simulation &run) {
        const auto &agents = run.population().agents();
        return std::ranges::count_if(agents, [](const auto &agent) { return agent.on_field(); });
    };
    int at = 0;
    for (; at < 3600 && (on_field(simulation) == 0 || simulation.route_searches() == 0); ++at)
        frame(simulation, {});
    REQUIRE(on_field(simulation) > 0);
    REQUIRE(simulation.route_searches() > 0);
    auto again = restored(snapshot_of(simulation, std::uint64_t(at)));
    CHECK(on_field(again) == on_field(simulation));
    CHECK(again.route_searches() == simulation.route_searches());
    CHECK(simulation.route_searches() <= simulation.route_plans());
    const auto before = simulation.route_searches();
    for (int i = 0; i < 1200; ++i) {
        frame(simulation, {});
        frame(again, {});
    }
    CHECK(simulation.route_searches() > before);
    CHECK(again.route_searches() == simulation.route_searches());
    CHECK(again.fingerprint() == simulation.fingerprint());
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

namespace {

Simulation busy_terrain(std::uint32_t seed) {
    Simulation simulation(120, seed, Scenario::terrain);
    simulation.set_passing(true);
    simulation.tuning().paths.flow_fields = true;
    simulation.tuning().paths.pursuit = true;
    simulation.tuning().paths.smoothing = kinetra::PathSmoothing::funnel;
    return simulation;
}

void run_on_beside(Simulation simulation, Simulation again, int from, int frames, float dt = tick) {
    for (int i = 1; i <= frames; ++i) {
        frame(simulation, walk(from + i), dt);
        frame(again, walk(from + i), dt);
    }
    REQUIRE(again.fingerprint() == simulation.fingerprint());
    REQUIRE(state_of(again) == state_of(simulation));
}

}

TEST_CASE("a demo snapshot goes on as the run does on each of a stretch of ticks") {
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
