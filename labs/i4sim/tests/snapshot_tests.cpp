// Tests for i4sim's snapshot (i4sim/simulation/snapshot.h): a simulation stored as its whole
// state, restored, goes on as the one that ran on (SMB-M87/Kinetra#426).
#include "i4sim/blueprint/scenario.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/showcase.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/fingerprint.h>
#include <kinetra/simulation/snapshot.h>

#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using i4sim::Simulation;

/// A showcase scene with its scenario applied, as the program starts it.
Simulation showcase(std::string_view name) {
    const auto path = i4sim::test::showcase_blueprint(name);
    Simulation simulation(i4sim::load_blueprint(path), 7);
    if (const auto scenario = i4sim::load_scenario(path))
        i4sim::apply_scenario(*scenario, simulation);
    return simulation;
}

/// "factory": the bundled 1680x960+ floor, the one scene here with producers, with every
/// traffic policy on (right of way, route recovery, the departure check); else a showcase scene.
Simulation scene_named(const std::string &name) {
    if (name != "factory")
        return showcase(name);
    Simulation simulation(i4sim::load_blueprint(i4sim::test::blueprint_directory() / "1680x960+.json"), 7);
    auto motion = simulation.motion_settings();
    motion.right_of_way = true;
    motion.route_recovery = true;
    motion.departure_check = true;
    simulation.configure_motion(motion);
    return simulation;
}

/// Runs `simulation` with every kind of command between its ticks.
void drive(Simulation &simulation) {
    // Products drawn at random before the snapshot, so its random engine is no longer as seeded.
    simulation.set_workload(true);
    simulation.run();
    for (int i = 0; i < 150; ++i)
        simulation.tick();
    auto motion = simulation.motion_settings();
    motion.predictive_passing = !motion.predictive_passing;
    motion.speed *= 0.75;
    simulation.configure_motion(motion);
    try {
        simulation.add_product(i4sim::ProductKind::personalized);
    } catch (const std::runtime_error &error) {
        // The workload already holds as many products as there are movers.
        CHECK(std::string(error.what()).find("capacity") != std::string::npos);
    }
    simulation.advance(0.4);
    const bool producers = !simulation.blueprint().producers.empty();
    if (producers)
        simulation.toggle_producer(0);
    simulation.switch_system(0, false);
    simulation.updates_per_second(400);
    simulation.advance(0.25);
    simulation.switch_system(0, true);
    simulation.pause();
    simulation.single_step();
    simulation.single_step();
    simulation.toggle_mover(0);
    simulation.set_workload(false);
    simulation.run();
    for (int i = 0; i < 40; ++i)
        simulation.tick();
    simulation.toggle_mover(0);
    if (producers)
        simulation.toggle_producer(0);
    const auto &movers = simulation.fleet().movers;
    simulation.move_to(movers.size() - 1, simulation.blueprint().dimension * 0.5f);
    simulation.shuttle(0, simulation.blueprint().dimension * 0.25f);
    for (int i = 0; i < 60; ++i)
        simulation.tick();
}

std::string snapshot_of(const Simulation &simulation) {
    std::ostringstream out;
    i4sim::store_snapshot(out, simulation);
    return out.str();
}

Simulation restored(const std::string &text) {
    std::istringstream in(text);
    return i4sim::restored_snapshot(in);
}

} // namespace

TEST_CASE("an i4sim snapshot restores the simulation, which goes on with the same fingerprints") {
    for (const std::string scene : {"factory", "corridor-passing", "corridor-recovery", "junction-crossing",
                                    "make-way", "predictive-passing"}) {
        CAPTURE(scene);
        auto simulation = scene_named(scene);
        drive(simulation);
        const auto text = snapshot_of(simulation);
        CHECK(
            text.starts_with("kinetra-snapshot 1 i4sim 2 tick " + std::to_string(simulation.ticks()) + " "));
        auto again = restored(text);
        REQUIRE(again.fingerprint() == simulation.fingerprint());
        CHECK(again.ticks() == simulation.ticks());
        CHECK(again.state() == simulation.state());
        CHECK(again.workload() == simulation.workload());
        CHECK(again.updates_per_second() == simulation.updates_per_second());
        CHECK(again.time() == simulation.time());
        // Stored again, it is the same snapshot: every stored part came back.
        CHECK(snapshot_of(again) == text);
        // With the workload on, products are drawn at random: the restored engine draws the same.
        simulation.set_workload(true);
        again.set_workload(true);
        std::vector<std::uint64_t> ran_on, went_on;
        for (int i = 0; i < 600; ++i) {
            simulation.tick();
            again.tick();
            ran_on.push_back(simulation.fingerprint());
            went_on.push_back(again.fingerprint());
            // What the fingerprint leaves out shows in the whole state.
            if (i % 100 == 99)
                REQUIRE(snapshot_of(again) == snapshot_of(simulation));
        }
        CHECK_FALSE(kinetra::first_difference(ran_on, went_on).has_value());
        CHECK(again.motion().collisions() == simulation.motion().collisions());
    }
}

TEST_CASE("an i4sim snapshot taken at any tick goes on as the run does") {
    // A snapshot every 40 ticks catches each part in its passing states: a corridor recovery,
    // a passing plan, a make-way trip, a right-of-way grant, a stall episode, and in the
    // factory products queued, carried and processed.
    for (const std::string scene : {"factory", "corridor-recovery", "corridor-passing", "junction-crossing",
                                    "make-way", "predictive-passing"}) {
        CAPTURE(scene);
        auto simulation = scene_named(scene);
        simulation.set_workload(true);
        simulation.run();
        for (int tick = 0; tick < 1200; ++tick) {
            simulation.tick();
            if (tick % 40 != 39)
                continue;
            CAPTURE(tick);
            auto again = restored(snapshot_of(simulation));
            auto ran_on = simulation;
            for (int i = 0; i < 40; ++i) {
                ran_on.tick();
                again.tick();
            }
            REQUIRE(snapshot_of(again) == snapshot_of(ran_on));
        }
    }
}

TEST_CASE("an i4sim snapshot restores without running again: it costs no ticks") {
    auto simulation = showcase("corridor-passing");
    simulation.run();
    for (int i = 0; i < 300; ++i)
        simulation.tick();
    const auto text = snapshot_of(simulation);
    // A journal would hold its ticks; the state holds where the run stands.
    CHECK(text.find("\nticks ") == std::string::npos);
    CHECK(text.find("\nmover ") != std::string::npos);
    CHECK(text.find("\nrandom ") != std::string::npos);
}

TEST_CASE("a new i4sim simulation stores and restores before its first tick") {
    const auto simulation = showcase("h-crossing");
    const auto again = restored(snapshot_of(simulation));
    CHECK(again.fingerprint() == simulation.fingerprint());
    CHECK(again.ticks() == 0);
}

TEST_CASE("the i4sim fingerprint changes with what decides how the simulation goes on") {
    auto one = showcase("corridor-passing"), other = showcase("corridor-passing");
    CHECK(one.fingerprint() == other.fingerprint());
    one.run();
    CHECK(one.fingerprint() != other.fingerprint());
    other.run();
    one.tick();
    CHECK(one.fingerprint() != other.fingerprint());
    other.tick();
    CHECK(one.fingerprint() == other.fingerprint());
    other.toggle_mover(1);
    CHECK(one.fingerprint() != other.fingerprint());
}

TEST_CASE("an i4sim snapshot refuses what is not one, and a state that does not fit") {
    auto simulation = showcase("corridor-passing");
    simulation.run();
    for (int i = 0; i < 20; ++i)
        simulation.tick();
    const auto text = snapshot_of(simulation);
    const auto replaced = [&text](const std::string &from, const std::string &to) {
        auto changed = text;
        const auto at = changed.find(from);
        REQUIRE(at != std::string::npos);
        return changed.replace(at, from.size(), to);
    };
    CHECK_THROWS_WITH_AS(restored(replaced(" i4sim 2 ", " evo 2 ")), doctest::Contains("not of i4sim"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced(" i4sim 2 ", " i4sim 1 ")), doctest::Contains("version 1"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("i4sim-state 2", "i4sim-state 9")),
                         doctest::Contains("i4sim state"), std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("\nend\n", "\n")), doctest::Contains("end"), std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("\nseed 7\n", "\nseed seven\n")), doctest::Contains("seed"),
                         std::runtime_error);
    // Another tick count: a state that is not the stored one, which its fingerprint shows.
    {
        // The run line: `run <state> <workload> <ups> <ticks> ...`.
        const auto at = text.find("\nrun ");
        REQUIRE(at != std::string::npos);
        std::istringstream words(text.substr(at + 1, text.find('\n', at + 1) - at - 1));
        std::string tag, state, workload, ups, ticks;
        words >> tag >> state >> workload >> ups >> ticks;
        REQUIRE(ticks == "20");
        const auto prefix = "\nrun " + state + ' ' + workload + ' ' + ups + ' ';
        CHECK_THROWS_WITH_AS(restored(replaced(prefix + "20 ", prefix + "19 ")),
                             doctest::Contains("fingerprint"), std::runtime_error);
    }
    // A state of more movers than the blueprint has.
    {
        const auto at = text.find("\nfleet ");
        REQUIRE(at != std::string::npos);
        const auto end = text.find('\n', at + 1);
        const auto count = std::stoul(text.substr(at + 7, end - at - 7));
        CHECK_THROWS_WITH_AS(
            restored(replaced(text.substr(at, end - at), "\nfleet " + std::to_string(count + 1))),
            doctest::Contains("blueprint"), std::runtime_error);
    }
    CHECK_THROWS_WITH_AS(restored(replaced("\nmover ", "\nrover ")), doctest::Contains("mover"),
                         std::runtime_error);
    // A blueprint the loader would refuse: its first mover of a producer's model.
    {
        const auto at = text.find("\nmover ");
        REQUIRE(at != std::string::npos);
        const auto model_end = text.find(' ', at + 7);
        CHECK_THROWS_WITH_AS(restored(replaced(text.substr(at, model_end - at), "\nmover 7")),
                             doctest::Contains("mover model"), std::runtime_error);
    }
    // Motion settings configure_motion() refuses: a steering profile that does not exist.
    {
        const auto at = text.find("\nmotion ");
        REQUIRE(at != std::string::npos);
        const auto profile_end = text.find(' ', at + 8);
        CHECK_THROWS_WITH_AS(restored(replaced(text.substr(at, profile_end - at), "\nmotion 9")),
                             doctest::Contains("motion settings"), std::runtime_error);
    }
    CHECK_THROWS_AS(restored(text.substr(0, text.size() / 2)), std::runtime_error);
}

TEST_CASE("an i4sim snapshot refuses a mover index beyond the fleet") {
    auto simulation = showcase("corridor-passing");
    simulation.run();
    simulation.shuttle(0, simulation.blueprint().dimension * 0.25f);
    for (int i = 0; i < 20; ++i)
        simulation.tick();
    const auto text = snapshot_of(simulation);
    // The shuttle line: `shuttle <arrived> <members> <mover> ...`.
    const auto at = text.find("\nshuttle ");
    REQUIRE(at != std::string::npos);
    std::istringstream words(text.substr(at + 1, text.find('\n', at + 1) - at - 1));
    std::string tag, arrived, members, mover;
    words >> tag >> arrived >> members >> mover;
    REQUIRE(members != "0");
    const auto prefix = "\nshuttle " + arrived + ' ' + members + ' ';
    auto changed = text;
    changed.replace(at, prefix.size() + mover.size(), prefix + "99");
    CHECK_THROWS_WITH_AS(restored(changed), doctest::Contains("shuttle mover"), std::runtime_error);
}

TEST_CASE("Simulation::store holds a name and ids with spaces and line breaks") {
    auto blueprint = i4sim::load_blueprint(i4sim::test::showcase_blueprint("corridor-passing"));
    blueprint.name = "two\nlines and 7 spaces";
    REQUIRE_FALSE(blueprint.movers.empty());
    blueprint.movers[0].id = "a b\nc";
    Simulation simulation(blueprint, 3);
    std::stringstream stored;
    simulation.store(stored);
    const auto again = Simulation::restored(stored);
    CHECK(again.blueprint().name == blueprint.name);
    CHECK(again.blueprint().movers[0].id == "a b\nc");
    CHECK(again.fingerprint() == simulation.fingerprint());
}

TEST_CASE("a paused i4sim snapshot restores paused, and once run goes on as the run does") {
    for (const std::string scene : {"h-crossing", "make-way"}) {
        CAPTURE(scene);
        auto simulation = showcase(scene);
        // Before its first tick, and after single steps while paused.
        for (int round = 0; round < 2; ++round) {
            CAPTURE(round);
            REQUIRE(simulation.state() == i4sim::RunState::paused);
            const auto text = snapshot_of(simulation);
            std::istringstream header_text(text);
            const auto header = kinetra::read_snapshot_header(header_text, i4sim::snapshot_kind);
            CHECK(header.version == i4sim::snapshot_version);
            CHECK(header.tick == simulation.ticks());
            CHECK(header.fingerprint == simulation.fingerprint());
            auto again = restored(text);
            CHECK(again.state() == i4sim::RunState::paused);
            auto ran_on = simulation;
            ran_on.run();
            again.run();
            for (int i = 0; i < 300; ++i) {
                ran_on.tick();
                again.tick();
            }
            REQUIRE(snapshot_of(again) == snapshot_of(ran_on));
            for (int i = 0; i < 5; ++i)
                simulation.single_step();
        }
    }
}
