#include "demo/snapshot.h"
#include "demo/testing/scenes.h"

#include <kinetra/simulation/snapshot.h>
#include <kinetra/simulation/state_text.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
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

namespace {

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
