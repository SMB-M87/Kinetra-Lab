#include "demo/snapshot.h"
#include "demo/testing/scenes.h"
#include "demo/testing/smoothed_paths.h"
#include "demo/world/flow_fields.h"
#include "demo/world/scene_layout.h"

#include <kinetra/simulation/navigation.h>
#include <kinetra/simulation/snapshot.h>
#include <kinetra/simulation/state_text.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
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
    for (const auto scenario : {Scenario::maze, Scenario::doorway, Scenario::corridor, Scenario::crossing,
                                Scenario::circle, Scenario::bottleneck, Scenario::chaos, Scenario::fleet,
                                Scenario::swarm, Scenario::rally, Scenario::rush_hour}) {
        all.push_back({Simulation(0, 11, scenario)});
        all.back().simulation.set_passing(true);
    }
    all.push_back({Simulation(40, 9, Scenario::terrain), tick * 0.75f});
    return all;
}

Simulation waves() {
    SceneLayout layout;
    layout.radius = 0.45f;
    layout.homes = {{-4, 8}, {4, 9}};
    layout.script = ShuttlePlan{.stops = {{{4, 8}, {-4, 8}}, {{-4, 9}, {4, 9}}}, .turn = Turn::alone};
    layout.rules = {
        {.at = 0.5f,
         .every = 2,
         .enter = {.agents = 5, .area = {{-21, -2}, {-19, 1}}, .stops = {{-8, 0}, {-8, 6}}}},
        {.at = 0.75f,
         .every = 3,
         .times = 2,
         .enter = {.agents = 3, .area = {{4, -6}, {8, -2}}, .stops = {{-12, -1}}, .leave = false}}};
    Simulation simulation(layout, 11, "Waves");
    simulation.set_passing(true);
    return simulation;
}

Simulation doors() {
    SceneLayout layout;
    layout.radius = 0.45f;
    layout.walls = {Wall::box({0, 5}, {0.35f, 9}), Wall::box({0, -6}, {0.35f, 2}),
                    Wall::box({0, -11}, {0.35f, 3}), Wall::circle({8, 6}, 1)};
    layout.walls[1].name = "south";
    layout.walls[3].name = "round";
    layout.rules = {
        {.at = 0.5f, .every = 4, .enter = {.agents = 5, .area = {{-21, -8}, {-17, 0}}, .stops = {{12, -6}}}},
        {.at = 3, .every = 5, .open = OpenPlan{"south", 2.5f}},
        {.at = 1, .every = 3, .times = 4, .open = OpenPlan{"round", 1}}};
    Simulation simulation(layout, 11, "Doors");
    simulation.set_passing(true);
    simulation.tuning().paths.flow_fields = true;
    return simulation;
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

TEST_CASE("a demo snapshot keeps slot assignment off, not at its default, and plays on without it (#247)") {
    Simulation simulation(0, 5, Scenario::fleet);
    simulation.tuning().paths.slot_assignment = false;
    for (int at = 0; at < 120; ++at)
        frame(simulation, {});
    auto again = restored(snapshot_of(simulation, 120));
    CHECK_FALSE(again.tuning().paths.slot_assignment);
    for (int at = 120; at < 360; ++at) {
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

TEST_CASE("a demo snapshot saved before the walk of the flow fields or before the doors is refused by its "
          "version (#247, #911)") {
    Simulation simulation(0, 5, Scenario::rally);
    for (int at = 0; at < 30; ++at)
        frame(simulation, {});
    const auto text = snapshot_of(simulation, 30);
    REQUIRE_NOTHROW(restored(text));
    const auto shortened = [](std::string layout, const std::vector<std::string> &names) {
        for (const auto &name : names) {
            CAPTURE(name);
            const auto line = layout.find("\n" + name + " ");
            REQUIRE(line != std::string::npos);
            const auto end = layout.find('\n', line + 1);
            const auto last = layout.rfind(' ', end);
            REQUIRE(last > line + name.size() + 1);
            layout.erase(last, end - last);
        }
        return layout;
    };
    const std::vector<std::string> of_the_walk{"tuning.paths", "counts"};
    const auto without_walk = shortened(text, of_the_walk);
    auto without_doors = shortened(text, {"rules"});
    const std::string no_doors = "\ndoors 0";
    const auto doors_line = without_doors.find(no_doors + '\n');
    REQUIRE(doors_line != std::string::npos);
    without_doors.erase(doors_line, no_doors.size());
    const auto without_both = shortened(without_doors, of_the_walk);
    const auto as_version = [](const std::string &from, std::uint32_t older, const std::string &tag) {
        const auto at = from.find(tag);
        REQUIRE(at != std::string::npos);
        const auto number = at + tag.size();
        return from.substr(0, number) + std::to_string(older) + from.substr(from.find(' ', number));
    };
    REQUIRE(snapshot_version == 4);
    for (const auto &[older, layout] : {std::pair{1u, without_both}, std::pair{2u, without_both},
                                        std::pair{3u, without_doors}, std::pair{3u, without_walk}}) {
        CAPTURE(older);
        CAPTURE((layout == without_doors));
        CHECK_THROWS_AS(restored(layout), std::runtime_error);
        const auto refusal = "version " + std::to_string(older) + " is not supported, only 4";
        const auto state = as_version(layout, older, "demo-state ");
        CHECK_THROWS_WITH_AS(restored(state), doctest::Contains(("Invalid demo state: " + refusal).c_str()),
                             std::runtime_error);
        CHECK_THROWS_WITH_AS(restored(as_version(state, older, "kinetra-snapshot 1 demo ")),
                             doctest::Contains(("Demo snapshot " + refusal).c_str()), std::runtime_error);
    }
}

TEST_CASE("a demo snapshot refuses a version before and after its own whatever follows it (#247)") {
    Simulation simulation(0, 5, Scenario::gravity);
    const auto state = state_of(simulation);
    const auto refusal = [](const auto &read, const std::string &text) -> std::string {
        std::istringstream in(text);
        try {
            read(in);
        } catch (const std::runtime_error &error) {
            return error.what();
        }
        return "read";
    };
    const auto file = [](std::istream &in) { restored_snapshot(in); };
    const auto bare = [](std::istream &in) { Simulation::restored(in); };
    const auto own = "demo-state " + std::to_string(snapshot_version);
    REQUIRE(state.rfind(own + ' ', 0) == 0);
    REQUIRE(refusal(bare, state) == "read");
    for (const auto other :
         {0u, snapshot_version - 1, snapshot_version + 1, std::numeric_limits<std::uint32_t>::max()}) {
        const auto version = std::to_string(other);
        CAPTURE(version);
        const auto message =
            "version " + version + " is not supported, only " + std::to_string(snapshot_version);
        const auto header = "kinetra-snapshot 1 demo " + version + " tick 0 fingerprint 0000000000000000\n";
        for (const std::string &rest : {std::string{}, std::string("another layout\n"), state})
            CHECK(refusal(file, header + rest) == "Demo snapshot " + message);
        for (const std::string &rest :
             {std::string("\n"), std::string(" another layout\n"), state.substr(own.size())})
            CHECK(refusal(bare, "demo-state " + version + rest) == "Invalid demo state: " + message);
    }
}

namespace {

using Counts = std::vector<std::size_t>;

std::map<std::string, Counts> values_per_line(const Simulation &simulation) {
    std::istringstream lines(state_of(simulation));
    std::map<std::string, Counts> values;
    for (std::string line; std::getline(lines, line);) {
        std::istringstream words(line);
        std::string tag;
        words >> tag;
        values[tag].push_back(std::size_t(
            std::distance(std::istream_iterator<std::string>(words), std::istream_iterator<std::string>())));
    }
    return values;
}

}

TEST_CASE("a demo snapshot of version 4 keeps the number of values on its lines (#247)") {
    REQUIRE(snapshot_version == 4);
    Simulation simulation(0, 5, Scenario::rally);
    simulation.tuning().paths.flow_fields = true;
    const auto on_and_off_field = [&] {
        const auto &all = simulation.population().agents();
        return std::ranges::any_of(all, &Agent::on_field) && !std::ranges::all_of(all, &Agent::on_field);
    };
    for (int at = 0; at < 3600 && !on_and_off_field(); ++at)
        frame(simulation, {});
    REQUIRE(on_and_off_field());
    auto values = values_per_line(simulation);
    CHECK(values["demo-state"] == Counts{5});
    CHECK(values["tuning.motion"] == Counts{13});
    CHECK(values["tuning.wander"] == Counts{4});
    CHECK(values["tuning.paths"] == Counts{7});
    CHECK(values["settings"] == Counts{6});
    CHECK(values["counts"] == Counts{5});
    const auto agents = simulation.population().agents();
    REQUIRE(values["agent"].size() == agents.size());
    for (std::size_t i = 0; i < agents.size(); ++i) {
        CAPTURE(i);
        const std::size_t activity = !agents[i].wandering() ? 2 : agents[i].holding() ? 0 : 1;
        const std::size_t field_heading = agents[i].on_field() ? 2 : 0;
        CHECK(values["agent"][i] == 15 + activity + field_heading);
    }
    CHECK(values["rules"] == Counts{5});
    CHECK(values["doors"] == Counts{1});
    CHECK(values["door"].empty());
    CHECK(values["travellers"] == Counts{1});
}

TEST_CASE("a demo snapshot of version 4 keeps the number of values on the lines of its doors (#911)") {
    REQUIRE(snapshot_version == 4);
    auto simulation = doors();
    for (int at = 0; at < 200; ++at)
        frame(simulation, {});
    const auto travellers = simulation.rules().travellers().size();
    REQUIRE(travellers > 0);
    REQUIRE(simulation.rules().doors().size() == 2);
    auto values = values_per_line(simulation);
    CHECK(values["rules"] == Counts{5});
    CHECK(values["rule"] == Counts{10, 10, 10});
    CHECK(values["rule.stops"] == Counts{3, 1, 1});
    CHECK(values["rule.opens"] == Counts{1, 2, 2});
    CHECK(values["rule.wall"] == Counts{1 + std::string("south").size(), 1 + std::string("round").size()});
    CHECK(values["doors"] == Counts{1});
    CHECK(values["door"] == Counts{2, 2});
    CHECK(values["door.name"] == Counts{1 + std::string("south").size(), 1 + std::string("round").size()});
    CHECK(values["travellers"] == Counts{1});
    CHECK(values["traveller"] == Counts(travellers, 6));
    const auto bodies = simulation.bodies().world().bodies().size();
    const auto walls = simulation.streamer().loaded().size();
    CHECK(values["body"].size() == bodies + walls + simulation.rules().doors().size());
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
    for (std::size_t i = 0; i < simulation.population().agents().size(); ++i)
        CHECK(again.steering_point(again.population().agents()[i]) ==
              simulation.steering_point(simulation.population().agents()[i]));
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

TEST_CASE("a demo run with smoothed routes, assigned slots and flow fields at once goes on from a snapshot "
          "as the run does (#247)") {
    for (const auto &[scenario, has_fields] :
         {std::pair{Scenario::fleet, false}, std::pair{Scenario::rally, true},
          std::pair{Scenario::bottleneck, true}}) {
        Simulation simulation(0, 11, scenario);
        CAPTURE(simulation.name());
        simulation.set_passing(true);
        auto &paths = simulation.tuning().paths;
        paths = demo::testing::smoothed_paths;
        paths.flow_fields = true;
        std::ptrdiff_t steered = 0;
        for (int at = 0; at < 900; ++at) {
            frame(simulation, {});
            const auto &agents = simulation.population().agents();
            steered += std::ranges::count_if(agents, &Agent::on_field);
            if (at % 150 != 149)
                continue;
            CAPTURE(at);
            auto again = restored(snapshot_of(simulation, std::uint64_t(at)));
            REQUIRE(state_of(again) == state_of(simulation));
            auto ran_on = simulation;
            for (int i = 1; i <= 150; ++i) {
                frame(ran_on, {});
                frame(again, {});
                CAPTURE(i);
                REQUIRE(again.fingerprint() == ran_on.fingerprint());
            }
            REQUIRE(state_of(again) == state_of(ran_on));
        }
        CHECK((steered > 0) == has_fields);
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
    CHECK_THROWS_WITH_AS(restored(changed("demo-state", "demo-state 1")),
                         doctest::Contains("is not supported"), std::runtime_error);
    CHECK_THROWS_AS(restored(text.substr(0, text.size() / 2)), std::runtime_error);
    const auto version = std::to_string(demo::snapshot_version);
    CHECK_THROWS_WITH_AS(restored(changed("kinetra-snapshot", "kinetra-snapshot 1 demo 1 tick 30 fingerprint "
                                                              "0123456789abcdef")),
                         doctest::Contains("is not supported"), std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(changed("kinetra-snapshot", "kinetra-snapshot 1 demo " + version +
                                                                  " tick 30 fingerprint 0123456789abcdef")),
                         doctest::Contains("does not match its stored fingerprint"), std::runtime_error);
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

TEST_CASE("a demo snapshot taken in the middle of a wave goes on as the run does on each tick (#911)") {
    auto simulation = waves();
    for (int at = 0; at < 1500; ++at) {
        frame(simulation, walk(at));
        if (at % 250 != 125)
            continue;
        CAPTURE(at);
        REQUIRE_FALSE(simulation.rules().travellers().empty());
        auto again = restored(snapshot_of(simulation, std::uint64_t(at)));
        REQUIRE(state_of(again) == state_of(simulation));
        auto ran_on = simulation;
        for (int i = 1; i <= 600; ++i) {
            CAPTURE(i);
            frame(ran_on, walk(at + i));
            frame(again, walk(at + i));
            REQUIRE(again.fingerprint() == ran_on.fingerprint());
        }
        REQUIRE(state_of(again) == state_of(ran_on));
        REQUIRE(ran_on.population().agents().size() != simulation.population().agents().size());
    }
}

TEST_CASE("a demo snapshot keeps the doors that are open and when they close (#911)") {
    auto simulation = doors();
    std::size_t open = 0;
    for (int at = 0; at < 1500; ++at) {
        frame(simulation, walk(at));
        if (at % 150 != 75)
            continue;
        CAPTURE(at);
        open += std::size_t(std::ranges::count(simulation.rules().doors(), true, &Door::open));
        auto again = restored(snapshot_of(simulation, std::uint64_t(at)));
        REQUIRE(state_of(again) == state_of(simulation));
        auto ran_on = simulation;
        for (int i = 1; i <= 400; ++i) {
            CAPTURE(i);
            frame(ran_on, walk(at + i));
            frame(again, walk(at + i));
            REQUIRE(again.fingerprint() == ran_on.fingerprint());
        }
        REQUIRE(state_of(again) == state_of(ran_on));
    }
    CHECK(open >= 5);
}

namespace {

struct CrowdPastADoor {
    using Key = std::pair<std::uint32_t, std::uint32_t>;

    static constexpr kinetra::Vec2 stop{12, -3};

    SceneLayout layout;
    Simulation run;
    kinetra::Navigation walls;
    FlowFields fields;
    std::size_t steered{}, turned{}, routed{}, moves{};

    explicit CrowdPastADoor(const PathSettings &paths)
        : layout(plan()), run(layout, 11, "Crowd past a door") {
        run.tuning().paths = paths;
        run.set_passing(true);
        rebuild();
    }

    static SceneLayout plan() {
        SceneLayout layout;
        layout.radius = 0.45f;
        layout.walls = {Wall::box({0, 5}, {0.35f, 4}), Wall::box({0, -1}, {0.35f, 2}),
                        Wall::box({0, -8.5f}, {0.35f, 5.5f})};
        layout.walls[1].name = "door";
        layout.rules = {
            {.at = 0.5f, .every = 4, .enter = {.agents = 6, .area = {{-21, -5}, {-17, 3}}, .stops = {stop}}},
            {.at = 5, .every = 4, .open = OpenPlan{"door", 2}}};
        return layout;
    }

    static float length_of(kinetra::Vec2 from, std::span<const kinetra::Vec2> route) {
        float whole = 0;
        for (const auto point : route)
            whole += kinetra::distance(std::exchange(from, point), point);
        return whole;
    }

    static Key key_of(const Agent &agent) { return {agent.body().slot, agent.body().generation}; }

    bool open() const { return run.rules().doors()[0].open; }

    void rebuild() {
        auto expected = scene_walls(layout);
        if (open())
            expected.erase(expected.begin() + std::ptrdiff_t(run.rules().doors()[0].wall));
        walls.rebuild(run.streamer().navigation_area(), expected);
        fields.clear();
    }

    void step() {
        const bool was_open = open();
        std::map<Key, kinetra::Vec2> before, after;
        const auto positions = [&](auto &of) {
            for (const auto &agent : run.population().agents())
                of[key_of(agent)] = run.bodies().body(agent.body()).position;
        };
        positions(before);
        frame(run, {});
        positions(after);
        const bool moved = open() != was_open;
        if (moved)
            rebuild();
        moves += moved;

        const auto &contact = run.bodies().world().contact_settings;
        const kinetra::Vec2 west{-2, -1}, east{2, -1};
        REQUIRE(run.streamer().way_clear(0.45f, west, east, contact) == open());
        const kinetra::Body walker = agent_body(west, 0.45f);
        REQUIRE(run.streamer().body_clear(walker, contact)(west, east) == open());

        std::vector<std::optional<FlowGuide>> guides;
        const std::vector<FlowTraveller> to_the_stop(2, {west, stop});
        const auto &paths = run.tuning().paths;
        fields.update(walls, run.streamer().corridor_grid(), run.streamer().navigation_area(), 1, to_the_stop,
                      2, paths.flow_field_radius, guides);
        REQUIRE(guides[0]);
        for (const auto &agent : run.population().agents()) {
            const auto key = key_of(agent);
            if (!before.contains(key))
                continue;
            if (agent.on_field()) {
                std::vector<kinetra::Vec2> ahead;
                guides[0]->walk(before[key], paths.flow_field_walk, ahead);
                REQUIRE_FALSE(ahead.empty());
                const auto seen = kinetra::route_target(before[key], ahead, walls, 0);
                const auto expected = kinetra::normalized(seen - before[key]);
                const auto heading = kinetra::normalized(run.steering_point(agent) - after[key]);
                REQUIRE(kinetra::distance(heading, expected) < 1e-3f);
                ++steered;
                turned += moved;
            } else if (moved && !agent.holding()) {
                const auto route = agent.route();
                REQUIRE_FALSE(route.empty());
                for (std::size_t i = 1; i < route.size(); ++i)
                    REQUIRE(walls.clear(route[i - 1], route[i]));
                REQUIRE(length_of(after[key], route) <
                        1.1f * length_of(before[key], walls.path(before[key], stop)) + 0.1f);
                ++routed;
            }
        }
    }
};

}

TEST_CASE("agents with pursuit, on flow fields and on routes, follow the walls on the tick that a door "
          "moves and after it, also from a snapshot (#247, #911)") {
    auto on_fields = demo::testing::smoothed_paths;
    on_fields.flow_fields = true;
    for (const auto &paths : {on_fields, PathSettings{.pursuit = true, .flow_fields = true},
                              demo::testing::smoothed_paths, PathSettings{.pursuit = true}}) {
        CAPTURE(paths.flow_fields);
        CAPTURE((paths.smoothing != kinetra::PathSmoothing::none));
        CrowdPastADoor scene(paths);
        std::vector<CrowdPastADoor> again;
        std::size_t restored_moves = 0;
        const auto compare = [&](CrowdPastADoor &other) {
            REQUIRE(state_of(other.run) == state_of(scene.run));
        };
        const auto step_all = [&] {
            scene.step();
            for (auto &other : again) {
                other.step();
                REQUIRE(other.run.fingerprint() == scene.run.fingerprint());
            }
        };
        const auto take = [&] {
            again.push_back(scene);
            again.back().run = restored(snapshot_of(scene.run));
            again.back().moves = 0;
            compare(again.back());
        };
        for (int at = 0; at < 120 * 14; ++at) {
            CAPTURE(at);
            const auto moves = scene.moves;
            step_all();
            if (scene.moves != moves)
                take();
            if (at % 120 == 119)
                take();
            if (at % 240 == 239) {
                for (auto &other : again) {
                    compare(other);
                    restored_moves += other.moves;
                }
                again.clear();
                take();
            }
        }
        CAPTURE(scene.steered);
        CAPTURE(scene.turned);
        CAPTURE(scene.routed);
        CAPTURE(restored_moves);
        CHECK(scene.moves == 5);
        CHECK(restored_moves >= 4);
        CHECK((scene.steered > 1000) == paths.flow_fields);
        CHECK((scene.turned >= 10) == paths.flow_fields);
        CHECK(scene.routed >= (paths.flow_fields ? 1 : 10));
    }
}

TEST_CASE("a demo snapshot of a door that waits for somebody closes it on the tick of the run (#911)") {
    SceneLayout layout;
    layout.walls = {Wall::box({0, 8}, {0.35f, 6}), Wall::box({0, 0}, {0.35f, 2}),
                    Wall::box({0, -8}, {0.35f, 6})};
    layout.walls[1].name = "a door \"with\" spaces\n";
    layout.rules = {{.at = 0.5f, .open = OpenPlan{layout.walls[1].name, 0.5f}}};
    Simulation simulation(layout, 11, "Waits");
    for (int at = 0; at < 90; ++at)
        frame(simulation, {});
    REQUIRE(simulation.teleport({0, 0}));
    for (int at = 0; at < 120; ++at)
        frame(simulation, {});
    REQUIRE(simulation.rules().doors()[0].open);
    auto again = restored(snapshot_of(simulation));
    REQUIRE(state_of(again) == state_of(simulation));
    CHECK(again.rules().doors()[0].name == layout.walls[1].name);
    int closed = 0;
    for (int at = 1; at <= 240; ++at) {
        CAPTURE(at);
        frame(simulation, {1, 0});
        frame(again, {1, 0});
        REQUIRE(state_of(again) == state_of(simulation));
        if (!closed && !again.rules().doors()[0].open)
            closed = at;
    }
    CHECK(closed > 1);
}

TEST_CASE("a demo snapshot refuses doors that do not fit its walls and rules (#911)") {
    auto simulation = doors();
    for (int at = 0; at < 200; ++at)
        frame(simulation, {});
    const auto snapshot = snapshot_of(simulation);
    const auto refused = [&](std::string_view from, std::string_view to, std::string_view words) {
        CAPTURE(from);
        const auto start = snapshot.find(from);
        REQUIRE(start != std::string::npos);
        auto changed = snapshot;
        changed.replace(start, from.size(), to);
        try {
            restored(changed);
            FAIL("the snapshot was restored");
        } catch (const std::runtime_error &error) {
            CHECK(std::string(error.what()).find(words) != std::string::npos);
        }
    };
    REQUIRE_FALSE(simulation.rules().doors()[0].open);
    REQUIRE(simulation.rules().doors()[1].open);
    refused("\ndoor 5 ", "\ndoor 4 ", "a door is not in its place");
    refused("\ndoor 5 ", "\ndoor 9 ", "Doors come in the order of their walls");
    refused("\ndoor 7 ", "\ndoor 700 ", "a door is not in its place");
    refused("\ndoor 5 0\n", "\ndoor 5 1\n", "a door is not in its place");
    refused("\ndoor 7 1\n", "\ndoor 7 0\n", "a door is not in its place");
    refused("\ndoors 2", "\ndoors 1", "");
}

TEST_CASE("a demo snapshot refuses rules that do not fit its agents (#911)") {
    auto simulation = waves();
    for (int at = 0; at < 200; ++at)
        frame(simulation, {});
    const auto snapshot = snapshot_of(simulation);
    const auto refused = [&](std::string_view tag, std::size_t word, std::string_view value) {
        CAPTURE(tag);
        CAPTURE(word);
        auto start = snapshot.find('\n' + std::string(tag) + ' ');
        REQUIRE(start != std::string::npos);
        for (std::size_t i = 0; i < word; ++i)
            start = snapshot.find(' ', start + 1);
        const auto end = snapshot.find_first_of(" \n", start + 1);
        auto changed = snapshot;
        changed.replace(start + 1, end - start - 1, value);
        CHECK_THROWS_AS(restored(changed), std::runtime_error);
    };
    refused("rules", 3, "-1");
    refused("rules", 4, "5000");
    refused("rule", 5, "0");
    refused("traveller", 1, "9999");
    refused("traveller", 3, "7");
    refused("traveller", 4, "9");
    refused("travellers", 1, "0");
}

TEST_CASE("a demo snapshot refuses an entrance outside the field at once (#911)") {
    auto simulation = waves();
    for (int at = 0; at < 200; ++at)
        frame(simulation, {});
    const auto snapshot = snapshot_of(simulation);
    const auto words_of = [](const std::string &line) {
        std::istringstream in(line);
        return std::vector<std::string>{std::istream_iterator<std::string>(in), {}};
    };
    const auto rule = snapshot.find("\nrule ");
    REQUIRE(rule != std::string::npos);
    const auto end = snapshot.find('\n', rule + 1);
    const auto with_area = [&](kinetra::Aabb area) {
        std::ostringstream written;
        kinetra::StateWriter(written).line("area") << area.min << area.max;
        const auto numbers = words_of(written.str());
        auto words = words_of(snapshot.substr(rule, end - rule));
        REQUIRE(words.size() == 11);
        std::copy(numbers.begin() + 1, numbers.end(), words.begin() + 6);
        std::string text;
        for (const auto &word : words)
            text += (text.empty() ? "\n" : " ") + word;
        return snapshot.substr(0, rule) + text + snapshot.substr(end);
    };
    CHECK_NOTHROW(restored(with_area(Simulation::scenario_area)));
    for (const kinetra::Aabb area : {kinetra::Aabb{{1e8f, 1e8f}, {2e8f, 2e8f}},
                                     {{-1e8f, -1e8f}, {1e8f, 1e8f}},
                                     {{-22, -14}, {22, 1e4f}}}) {
        CAPTURE(area.max.y);
        CHECK_THROWS_WITH_AS(restored(with_area(area)),
                             "Invalid demo state: rules: A rule's entrance must lie inside the scene's field",
                             std::runtime_error);
    }
}

namespace {

std::string snapshot_placed_in(const Simulation &simulation, Scenario scenario) {
    const auto line_of = [](const Simulation &scene) {
        const auto state = state_of(scene);
        return state.substr(0, state.find('\n'));
    };
    auto snapshot = snapshot_of(simulation);
    const auto own = line_of(simulation);
    const auto start = snapshot.find(own);
    REQUIRE(start != std::string::npos);
    return snapshot.replace(start, own.size(), line_of(Simulation(0, 11, scenario)));
}

}

TEST_CASE(
    "a demo snapshot of Terrain refuses rules, whose agents its streaming would mix with its own (#911)") {
    auto simulation = waves();
    for (int at = 0; at < 200; ++at)
        frame(simulation, {});
    CHECK_NOTHROW(restored(snapshot_placed_in(simulation, Scenario::maze)));
    CHECK_THROWS_WITH_AS(restored(snapshot_placed_in(simulation, Scenario::terrain)),
                         "Invalid demo state: Terrain's streaming changes its agents, so it cannot run rules",
                         std::runtime_error);
}

TEST_CASE("a demo snapshot of Terrain refuses a script, as Terrain itself does (#911)") {
    Simulation simulation(0, 11, Scenario::crossing);
    for (int at = 0; at < 30; ++at)
        frame(simulation, {});
    REQUIRE(simulation.rules().rules().empty());
    CHECK_NOTHROW(restored(snapshot_placed_in(simulation, Scenario::maze)));
    CHECK_THROWS_WITH_AS(
        restored(snapshot_placed_in(simulation, Scenario::terrain)),
        "Invalid demo state: Terrain's streaming changes its agents, so it cannot run a showcase",
        std::runtime_error);
}
