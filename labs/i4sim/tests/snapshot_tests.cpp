// Tests for i4sim's snapshot (i4sim/simulation/snapshot.h): a simulation stored as its
// blueprint, seed and journal, restored, goes on as the one that ran on (SMB-M87/Kinetra#426).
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

/// Runs `simulation` with every kind of journaled command between its ticks.
void drive(Simulation &simulation) {
    simulation.run();
    for (int i = 0; i < 150; ++i)
        simulation.tick();
    auto motion = simulation.motion_settings();
    motion.predictive_passing = !motion.predictive_passing;
    motion.speed *= 0.75;
    simulation.configure_motion(motion);
    simulation.add_product(i4sim::ProductKind::personalized);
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
    for (const std::string scene : {"corridor-passing", "junction-crossing", "make-way"}) {
        CAPTURE(scene);
        auto simulation = showcase(scene);
        drive(simulation);
        const auto text = snapshot_of(simulation);
        CHECK(
            text.starts_with("kinetra-snapshot 1 i4sim 1 tick " + std::to_string(simulation.ticks()) + " "));
        auto again = restored(text);
        REQUIRE(again.fingerprint() == simulation.fingerprint());
        CHECK(again.ticks() == simulation.ticks());
        CHECK(again.state() == simulation.state());
        CHECK(again.workload() == simulation.workload());
        CHECK(again.updates_per_second() == simulation.updates_per_second());
        // Stored again, it is the same snapshot: the journal of the restored run is the same.
        CHECK(snapshot_of(again) == text);
        std::vector<std::uint64_t> ran_on, went_on;
        for (int i = 0; i < 400; ++i) {
            simulation.tick();
            again.tick();
            ran_on.push_back(simulation.fingerprint());
            went_on.push_back(again.fingerprint());
        }
        CHECK_FALSE(kinetra::first_difference(ran_on, went_on).has_value());
    }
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

TEST_CASE("an i4sim snapshot refuses what is not one, and a journal that does not lead to it") {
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
    // Fewer ticks in the journal: the restored simulation is not the stored one.
    CHECK_THROWS_WITH_AS(restored(replaced("\nticks 20\n", "\nticks 19\n")), doctest::Contains("fingerprint"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced(" i4sim 1 ", " evo 1 ")), doctest::Contains("not of i4sim"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced(" i4sim 1 ", " i4sim 2 ")), doctest::Contains("version 2"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("i4sim-journal 1", "i4sim-journal 9")),
                         doctest::Contains("journal"), std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("\nrun\n", "\nfly\n")), doctest::Contains("unknown command"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("\nrun\n", "\n")), doctest::Contains("ticks while not running"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("\nend\n", "\n")), doctest::Contains("ends early"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("\nseed 7\n", "\nseed seven\n")), doctest::Contains("seed"),
                         std::runtime_error);
    CHECK_THROWS_AS(restored(text.substr(0, text.size() / 2)), std::runtime_error);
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
