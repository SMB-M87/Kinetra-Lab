#include "i4sim/blueprint/scenario.h"
#include "i4sim/simulation/run_report.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/policy_work.h"
#include "i4sim/testing/room_floor.h"
#include "i4sim/testing/showcase.h"
#include "i4sim/testing/walled_floor.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/fingerprint.h>
#include <kinetra/simulation/snapshot.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using i4sim::Simulation;

Simulation showcase(std::string_view name) {
    const auto path = i4sim::test::showcase_blueprint(name);
    Simulation simulation(i4sim::load_blueprint(path), 7);
    if (const auto scenario = i4sim::load_scenario(path))
        i4sim::apply_scenario(*scenario, simulation);
    return simulation;
}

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

Simulation with_planner_off(Simulation simulation) {
    simulation.configure_motion(i4sim::test::with_planner_off(simulation.motion_settings()));
    return simulation;
}

Simulation corridor_scene(bool planner_off) {
    auto simulation = showcase("corridor-passing");
    const auto motion = simulation.motion_settings();
    simulation.configure_motion(planner_off ? i4sim::test::with_planner_off(motion)
                                            : i4sim::test::with_plain_reciprocal(motion));
    return simulation;
}

void drive(Simulation &simulation) {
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

Simulation restored_state(const std::string &text) {
    std::istringstream in(text);
    return Simulation::restored(in);
}

i4sim::MotionSettings graph_alone(i4sim::MotionSettings motion) {
    motion.geometry.guaranteed_avoidance = true;
    motion.numerics.route_ties_by_travel = false;
    motion.planning = {.wait_for_graph = true,
                       .detour_clearance = false,
                       .assignment = i4sim::WorkAssignment::nearest,
                       .reservations = false,
                       .demand_parking = false};
    return motion;
}

std::array<i4sim::MotionSettings, 2> graph_alone_with_and_without_path_planning() {
    return {graph_alone(i4sim::test::with_plain_reciprocal()), graph_alone(i4sim::test::with_planner_off())};
}

Simulation head_on_pair(const i4sim::MotionSettings &motion) {
    Simulation simulation(i4sim::load_blueprint(i4sim::test::showcase_blueprint("corridor-passing")));
    simulation.set_workload(false);
    simulation.configure_motion(motion);
    REQUIRE(simulation.move_to(0, {1900, 700}));
    REQUIRE(simulation.move_to(1, {300, 700}));
    simulation.run();
    return simulation;
}

Simulation yielding_pair(const i4sim::MotionSettings &motion = i4sim::test::with_planner_off()) {
    auto simulation = head_on_pair(motion);
    while (!simulation.fleet().yields_to_cycle(0) && !simulation.fleet().yields_to_cycle(1)) {
        REQUIRE(simulation.ticks() < 4000);
        simulation.tick();
    }
    for (int tick = 0; tick < 20; ++tick)
        simulation.tick();
    return simulation;
}

std::string pinned_snapshot() {
    std::ifstream in(std::filesystem::path(KINETRA_I4SIM_TEST_FIXTURE_DIR) / "records" / "pinned.snapshot",
                     std::ios::binary);
    REQUIRE(in);
    return {std::istreambuf_iterator<char>(in), {}};
}

std::string pinned_state() {
    const auto text = pinned_snapshot();
    return text.substr(text.find('\n') + 1);
}

std::vector<std::string> words_of_line(const std::string &text, const std::string &tag) {
    const auto at = text.find('\n' + tag + ' ');
    REQUIRE(at != std::string::npos);
    std::istringstream line(text.substr(at + 1, text.find('\n', at + 1) - at - 1));
    std::vector<std::string> words;
    for (std::string word; line >> word;)
        words.push_back(word);
    return words;
}

}

TEST_CASE("an i4sim snapshot restores the simulation, which goes on with the same fingerprints") {
    for (const std::string scene : {"factory", "corridor-passing", "corridor-recovery", "junction-crossing",
                                    "make-way", "predictive-passing"}) {
        for (const bool planner_off : {false, true}) {
            CAPTURE(scene);
            CAPTURE(planner_off);
            auto simulation = planner_off ? with_planner_off(scene_named(scene)) : scene_named(scene);
            i4sim::test::PolicyWork work;
            drive(simulation);
            const auto text = snapshot_of(simulation);
            CHECK(text.starts_with("kinetra-snapshot 1 i4sim 7 tick " + std::to_string(simulation.ticks()) +
                                   " "));
            auto again = restored(text);
            REQUIRE(again.fingerprint() == simulation.fingerprint());
            CHECK(again.ticks() == simulation.ticks());
            CHECK(again.state() == simulation.state());
            CHECK(again.workload() == simulation.workload());
            CHECK(again.updates_per_second() == simulation.updates_per_second());
            CHECK(again.time() == simulation.time());
            CHECK(snapshot_of(again) == text);
            simulation.set_workload(true);
            again.set_workload(true);
            std::vector<std::uint64_t> ran_on, went_on;
            for (int i = 0; i < 600; ++i) {
                simulation.tick();
                again.tick();
                work.observe(simulation);
                ran_on.push_back(simulation.fingerprint());
                went_on.push_back(again.fingerprint());
                if (i % 100 == 99)
                    REQUIRE(snapshot_of(again) == snapshot_of(simulation));
            }
            CHECK_FALSE(kinetra::first_difference(ran_on, went_on).has_value());
            CHECK(again.motion().collisions() == simulation.motion().collisions());
            if (planner_off && scene == "corridor-passing")
                CHECK(work.corridor_stops > 0);
        }
    }
}

TEST_CASE("an i4sim snapshot keeps the run report: stalls and the busiest places") {
    auto simulation = scene_named("factory");
    drive(simulation);
    std::stringstream stored;
    i4sim::store_snapshot(stored, simulation);
    auto restored = i4sim::restored_snapshot(stored);
    for (int i = 0; i < 40; ++i) {
        simulation.tick();
        restored.tick();
    }
    const auto a = i4sim::run_report(simulation), b = i4sim::run_report(restored);
    CHECK(a.presence.ticks == b.presence.ticks);
    CHECK(a.stall_count == b.stall_count);
    REQUIRE(a.stalls.size() == b.stalls.size());
    for (std::size_t i = 0; i < a.stalls.size(); ++i) {
        CHECK(a.stalls[i].mover == b.stalls[i].mover);
        CHECK(a.stalls[i].started == b.stalls[i].started);
        CHECK(a.stalls[i].ticks == b.stalls[i].ticks);
    }
    CHECK(a.throughput.finished == b.throughput.finished);
}

TEST_CASE("an i4sim snapshot taken at any tick goes on as the run does") {
    for (const std::string scene : {"factory", "corridor-recovery", "corridor-passing", "junction-crossing",
                                    "make-way", "predictive-passing"}) {
        for (const bool planner_off : {false, true}) {
            CAPTURE(scene);
            CAPTURE(planner_off);
            auto simulation = planner_off ? with_planner_off(scene_named(scene)) : scene_named(scene);
            i4sim::test::PolicyWork work;
            simulation.set_workload(true);
            simulation.run();
            for (int tick = 0; tick < 1200; ++tick) {
                simulation.tick();
                work.observe(simulation);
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
            if (planner_off) {
                CHECK((work.corridor_retreats > 0) == (scene == "corridor-recovery"));
                CHECK((work.corridor_stops > 0) == scene.starts_with("corridor"));
                if (scene == "junction-crossing")
                    CHECK(work.junction_stops > 0);
                if (scene == "predictive-passing")
                    CHECK(work.passing > 0);
            }
        }
    }
}

TEST_CASE("an i4sim snapshot of a floor cut into rooms goes on as the run does") {
    for (const int ticks : {1, 20, 300})
        for (std::uint32_t seed = 1; seed <= 12; ++seed) {
            CAPTURE(ticks);
            CAPTURE(seed);
            Simulation simulation(i4sim::test::room_floor(seed), seed);
            simulation.set_workload(true);
            simulation.run();
            for (int tick = 0; tick < ticks; ++tick)
                simulation.tick();
            const auto text = snapshot_of(simulation);
            auto again = restored(text);
            REQUIRE(snapshot_of(again) == text);
            for (int tick = 0; tick < 300; ++tick) {
                simulation.tick();
                again.tick();
            }
            CHECK(snapshot_of(again) == snapshot_of(simulation));
        }
}

TEST_CASE("an i4sim snapshot goes on with the blocked cells it holds") {
    const auto blocked_line = [](const std::string &text) {
        const auto at = text.find("\ngrid.blocked ");
        REQUIRE(at != std::string::npos);
        return std::pair{at, text.find('\n', at + 1) - at};
    };
    const auto carried = [](const std::string &text) {
        auto simulation = restored(text);
        simulation.set_workload(true);
        simulation.run();
        for (int tick = 0; tick < 20; ++tick)
            simulation.tick();
        return std::ranges::any_of(simulation.production().products(),
                                   [](const i4sim::Product &product) { return product.mover.has_value(); });
    };
    auto walled = snapshot_of(Simulation(i4sim::test::walled_floor(12, 9)));
    const auto open = snapshot_of(Simulation(i4sim::test::walled_floor(12, 9, false)));
    CHECK_FALSE(carried(walled));
    const auto [open_at, open_size] = blocked_line(open);
    const auto [at, size] = blocked_line(walled);
    walled.replace(at, size, open, open_at, open_size);
    CHECK(carried(walled));
}

TEST_CASE(
    "an i4sim snapshot taken during a contact goes on with the same contact times, across STEP changes") {
    i4sim::Blueprint blueprint;
    blueprint.name = "overlapping movers";
    blueprint.dimension = {2400, 1600};
    blueprint.cell_size = {200, 200};
    blueprint.mover_max_extent = 155;
    blueprint.producer_max_queue = 2;
    blueprint.movers = {{"left", i4sim::Model::apm4220, {1000, 700}},
                        {"middle", i4sim::Model::apm4220, {1100, 700}},
                        {"right", i4sim::Model::apm4220, {1200, 700}}};
    Simulation simulation(blueprint);
    simulation.set_workload(false);
    for (std::size_t mover = 0; mover < blueprint.movers.size(); ++mover)
        simulation.toggle_mover(mover);
    simulation.run();
    const auto go_on = [](Simulation &run, unsigned rate, int ticks) {
        auto motion = run.motion_settings();
        motion.steps_per_second = rate;
        run.configure_motion(motion);
        for (int tick = 0; tick < ticks; ++tick)
            run.tick();
    };
    go_on(simulation, 200, 7);
    go_on(simulation, 300, 11);
    const auto text = snapshot_of(simulation);
    auto again = restored(text);
    CHECK(snapshot_of(again) == text);
    for (Simulation *run : {&simulation, &again}) {
        go_on(*run, 300, 5);
        go_on(*run, 70, 13);
    }
    CHECK(snapshot_of(again) == snapshot_of(simulation));
    const double seconds = 7.0 / 200 + 16.0 / 300 + 13.0 / 70;
    CHECK(again.motion().contact_seconds() == doctest::Approx(2 * seconds));
    CHECK(again.fleet().movers[0].contact_seconds == doctest::Approx(seconds));
    CHECK(again.fleet().movers[1].contact_seconds == doctest::Approx(2 * seconds));
    CHECK(again.fleet().movers[2].contact_seconds == doctest::Approx(seconds));
}

TEST_CASE("an i4sim snapshot of an older version is refused by its version") {
    const auto text = pinned_snapshot();
    const std::string version = " i4sim " + std::to_string(i4sim::snapshot_version) + ' ';
    const auto at = text.find(version);
    REQUIRE(at != std::string::npos);
    for (const std::string older : {"3", "4", "5", "6"}) {
        CAPTURE(older);
        auto changed = text;
        changed.replace(at, version.size(), " i4sim " + older + ' ');
        CHECK_THROWS_WITH_AS(restored(changed),
                             doctest::Contains(("version " + older + " is not supported").c_str()),
                             std::runtime_error);
    }

    const auto state = pinned_state();
    const auto heading = state.substr(0, state.find('\n'));
    for (const std::string older : {"i4sim-state 4", "i4sim-state 5", "i4sim-state 6", "i4sim-state 7",
                                    "i4sim-state 8", "i4sim-state 9", "i4sim-state 10"}) {
        CAPTURE(older);
        auto changed = state;
        changed.replace(0, heading.size(), older);
        CHECK_THROWS_WITH_AS(restored_state(changed), doctest::Contains("Not an i4sim state of version"),
                             std::runtime_error);
    }
}

TEST_CASE("an i4sim snapshot restores without running again: it costs no ticks") {
    for (const bool planner_off : {false, true}) {
        CAPTURE(planner_off);
        auto simulation = corridor_scene(planner_off);
        simulation.run();
        i4sim::test::PolicyWork work;
        for (int i = 0; i < 300; ++i) {
            simulation.tick();
            work.observe(simulation);
        }
        if (planner_off)
            CHECK(work.corridor_stops > 0);
        const auto text = snapshot_of(simulation);
        CHECK(text.find("\nticks ") == std::string::npos);
        CHECK(text.find("\nmover ") != std::string::npos);
        CHECK(text.find("\nrandom ") != std::string::npos);
    }
}

TEST_CASE("a new i4sim simulation stores and restores before its first tick") {
    const auto simulation = showcase("h-crossing");
    const auto again = restored(snapshot_of(simulation));
    CHECK(again.fingerprint() == simulation.fingerprint());
    CHECK(again.ticks() == 0);
}

TEST_CASE("the i4sim fingerprint changes with what decides how the simulation goes on") {
    for (const bool planner_off : {false, true}) {
        CAPTURE(planner_off);
        auto one = corridor_scene(planner_off), other = corridor_scene(planner_off);
        CHECK(one.fingerprint() == other.fingerprint());
        one.run();
        CHECK(one.fingerprint() != other.fingerprint());
        other.run();
        one.tick();
        CHECK(one.fingerprint() != other.fingerprint());
        other.tick();
        CHECK(one.fingerprint() == other.fingerprint());
        if (planner_off)
            CHECK(other.fleet().corridor_waiting() == 1);
        other.toggle_mover(1);
        CHECK(one.fingerprint() != other.fingerprint());
    }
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
    CHECK_THROWS_WITH_AS(restored(replaced(" i4sim 7 ", " evo 7 ")), doctest::Contains("not of i4sim"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced(" i4sim 7 ", " i4sim 1 ")), doctest::Contains("version 1"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("i4sim-state 11", "i4sim-state 17")),
                         doctest::Contains("i4sim state"), std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("i4sim-state 11", "i4sim-state 15")),
                         doctest::Contains("planning"), std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("\nend\n", "\n")), doctest::Contains("end"), std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("\nseed 7\n", "\nseed seven\n")), doctest::Contains("seed"),
                         std::runtime_error);
    {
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
    {
        const auto at = text.find("\nmover ");
        REQUIRE(at != std::string::npos);
        const auto model_end = text.find(' ', at + 7);
        CHECK_THROWS_WITH_AS(restored(replaced(text.substr(at, model_end - at), "\nmover 7")),
                             doctest::Contains("mover model"), std::runtime_error);
    }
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

TEST_CASE("an i4sim snapshot keeps the disruptions, the schedule and what is still to come") {
    auto simulation = scene_named("factory");
    simulation.schedule({{{i4sim::DisruptionKind::mover_failure, 1, true}, 1e6},
                         {{i4sim::DisruptionKind::producer_stop, 0, true}, 0}});
    drive(simulation);
    simulation.disrupt({i4sim::DisruptionKind::mover_failure, 0, true});
    std::stringstream stored;
    i4sim::store_snapshot(stored, simulation);
    auto restored = i4sim::restored_snapshot(stored);
    CHECK(restored.disruptions() == simulation.disruptions());
    CHECK(restored.scheduled() == simulation.scheduled());
    CHECK(restored.fingerprint() == simulation.fingerprint());
    for (int i = 0; i < 200; ++i) {
        simulation.tick();
        restored.tick();
    }
    CHECK(restored.fingerprint() == simulation.fingerprint());
    CHECK(restored.disrupted(i4sim::DisruptionKind::mover_failure, 0));
    CHECK(restored.disrupted(i4sim::DisruptionKind::producer_stop, 0));
}

TEST_CASE("an i4sim snapshot refuses a disruption that names nothing") {
    auto simulation = scene_named("factory");
    simulation.disrupt({i4sim::DisruptionKind::mover_failure, 0, true});
    std::stringstream stored;
    i4sim::store_snapshot(stored, simulation);
    auto text = stored.str();
    const auto at = text.find("\napplied 0 0 1 ");
    REQUIRE(at != std::string::npos);
    auto broken = text;
    broken.replace(at, 15, "\napplied 0 999 1 ");
    std::stringstream in(broken);
    CHECK_THROWS_WITH_AS(i4sim::restored_snapshot(in), doctest::Contains("disruption target"),
                         std::runtime_error);
    broken = text;
    broken.replace(at, 15, "\napplied 7 0 1 ");
    std::stringstream kind(broken);
    CHECK_THROWS_AS(i4sim::restored_snapshot(kind), std::runtime_error);
}

TEST_CASE("a snapshot taken between scheduled disruptions continues without applying the past ones again") {
    const auto make = [] {
        auto simulation = scene_named("factory");
        simulation.schedule({{{i4sim::DisruptionKind::mover_failure, 1, true}, 0.2},
                             {{i4sim::DisruptionKind::mover_failure, 1, false}, 0.4},
                             {{i4sim::DisruptionKind::mover_failure, 1, true}, 0.9}});
        simulation.set_workload(true);
        simulation.run();
        return simulation;
    };
    auto simulation = make();
    while (simulation.time() < 0.6)
        simulation.tick();
    REQUIRE(simulation.disruptions().size() == 2);
    std::stringstream stored;
    i4sim::store_snapshot(stored, simulation);
    auto restored = i4sim::restored_snapshot(stored);
    restored.run();
    while (simulation.time() < 1.2) {
        simulation.tick();
        restored.tick();
    }
    CHECK(simulation.disruptions().size() == 3);
    CHECK(restored.disruptions() == simulation.disruptions());
    CHECK(restored.fingerprint() == simulation.fingerprint());
}

TEST_CASE("a snapshot keeps several disruptions applied at one tick boundary") {
    const auto make = [] {
        auto simulation = scene_named("factory");
        simulation.schedule({{{i4sim::DisruptionKind::mover_failure, 0, true}, 0},
                             {{i4sim::DisruptionKind::mover_failure, 1, true}, 0},
                             {{i4sim::DisruptionKind::mover_failure, 0, false}, 0}});
        simulation.set_workload(true);
        simulation.run();
        return simulation;
    };
    for (const bool paused_taps : {false, true}) {
        auto simulation = make();
        if (paused_taps) {
            simulation.disrupt({i4sim::DisruptionKind::mover_failure, 2, true});
            simulation.disrupt({i4sim::DisruptionKind::mover_failure, 2, false});
            simulation.disrupt({i4sim::DisruptionKind::mover_failure, 2, true});
        }
        simulation.tick();
        const auto at_once = simulation.disruptions().size();
        REQUIRE(at_once > simulation.ticks() + 1);
        CHECK(std::ranges::all_of(simulation.disruptions(),
                                  [](const i4sim::AppliedDisruption &entry) { return entry.tick == 1; }));
        std::stringstream stored;
        i4sim::store_snapshot(stored, simulation);
        auto restored = i4sim::restored_snapshot(stored);
        CHECK(restored.disruptions() == simulation.disruptions());
        CHECK(restored.fingerprint() == simulation.fingerprint());
        restored.run();
        for (int i = 0; i < 200; ++i) {
            simulation.tick();
            restored.tick();
        }
        CHECK(restored.fingerprint() == simulation.fingerprint());
    }
}

TEST_CASE("an i4sim snapshot refuses disruptions whose ticks go back") {
    auto simulation = scene_named("factory");
    simulation.run();
    simulation.disrupt({i4sim::DisruptionKind::mover_failure, 0, true});
    for (int i = 0; i < 5; ++i)
        simulation.tick();
    simulation.disrupt({i4sim::DisruptionKind::mover_failure, 0, false});
    REQUIRE(simulation.disruptions().size() == 2);
    std::stringstream stored;
    i4sim::store_snapshot(stored, simulation);
    auto text = stored.str();
    const std::string later = "\napplied 0 0 0 " + std::to_string(simulation.disruptions()[1].tick) + " ";
    const auto at = text.find(later);
    REQUIRE(at != std::string::npos);
    text.replace(at, later.size(), "\napplied 0 0 0 0 ");
    std::stringstream in(text);
    CHECK_THROWS_WITH_AS(i4sim::restored_snapshot(in), doctest::Contains("disruption tick"),
                         std::runtime_error);
}

TEST_CASE("the pinned i4sim snapshot reads and is written back byte for byte") {
    const auto text = pinned_snapshot();
    const auto simulation = restored(text);
    CHECK(snapshot_of(simulation) == text);
    CHECK(simulation.ticks() == 30);
    const auto &blueprint = simulation.blueprint();
    CHECK(blueprint.name == "pinned\nfactory 7");
    CHECK(blueprint.time_cap == 90.5);
    CHECK(blueprint.dimension == kinetra::Vec2{1680, 960});
    CHECK(blueprint.cell_size == kinetra::Vec2{240, 120});
    CHECK(blueprint.origin == kinetra::Vec2{3, 4});
    CHECK(blueprint.mover_max_extent == 155);
    CHECK(blueprint.length_scale == 1.5f);
    CHECK(blueprint.producer_max_queue == 5);
    REQUIRE(blueprint.movers.size() == 2);
    CHECK(blueprint.movers[0].id == "a b\nc");
    CHECK(blueprint.movers[0].model == i4sim::Model::apm4330);
    CHECK(blueprint.movers[0].position == kinetra::Vec2{360, 300});
    REQUIRE(blueprint.producers.size() == 2);
    CHECK(blueprint.producers[0].model == i4sim::Model::kuka);
    CHECK(blueprint.producers[0].position == kinetra::Vec2{600, 60});
    CHECK(blueprint.producers[0].processing_position == kinetra::Vec2{600, 180});
    CHECK(blueprint.producers[0].rectangular);
    CHECK_FALSE(blueprint.producers[1].rectangular);
    REQUIRE(blueprint.zones.size() == 1);
    CHECK(blueprint.zones[0].position == kinetra::Vec2{1200, 600});
    CHECK(blueprint.zones[0].dimension == kinetra::Vec2{240, 120});
    const auto &motion = simulation.motion_settings();
    CHECK(motion.profile == i4sim::SteeringProfile::reciprocal);
    CHECK(motion.speed == 300);
    CHECK(motion.acceleration_limit == 20000);
    CHECK(motion.horizon == 0.125);
    CHECK(motion.steps_per_second == 250);
    CHECK(motion.geometry.guarantee_mutation == kinetra::GuaranteeMutation::minimax_relaxation);
    CHECK(motion.numerics.route_ties_by_travel);
}

TEST_CASE("an i4sim snapshot refuses a blueprint or motion line that does not fit") {
    const auto text = pinned_snapshot();
    const std::vector<std::pair<std::string, std::string>> changes{
        {"\nname 16 ", "\nname 15 "},         {"\nname 16 ", "\nname 99999 "},
        {"\nmovers 2\n", "\nmovers 10001\n"}, {"\nmovers 2\n", "\nmovers 1\n"},
        {"\nmover 3 ", "\nmover 11 "},        {"\nproducer 7 ", "\nproducer -1 "},
        {" 5\nmovers", "\nmovers"},           {" 5\nmovers", " 5 5\nmovers"},
        {" 1 0 2 1\nrun", " 1 0 3 1\nrun"},   {" 1 0 2 1\nrun", " 1 0 2 1 0\nrun"},
        {" 1 0 2 1\nrun", " 1 2 2 1\nrun"},   {" 1 0 2 1\nrun", " 1 0 2\nrun"},
        {" 1 0 2 1\nrun", " 1 0 2 2\nrun"},   {"\nmotion 1 ", "\nmotion -1 "}};
    for (const auto &[from, to] : changes) {
        CAPTURE(to);
        auto changed = text;
        const auto at = changed.find(from);
        REQUIRE(at != std::string::npos);
        changed.replace(at, from.size(), to);
        CHECK_THROWS_AS(restored(changed), std::runtime_error);
    }
}

TEST_CASE(
    "an i4sim snapshot numbers Original 0 and Reciprocal 1 and refuses the numbers of removed profiles") {
    using i4sim::SteeringProfile;
    const auto numbered = [](const std::string &number) {
        auto text = pinned_snapshot();
        const std::string line = "\nmotion ";
        const auto at = text.find(line);
        REQUIRE(at != std::string::npos);
        const auto from = at + line.size();
        text.replace(from, text.find(' ', from) - from, number);
        return text;
    };
    CHECK(restored(numbered("0")).motion_settings().profile == SteeringProfile::original);
    CHECK(restored(numbered("1")).motion_settings().profile == SteeringProfile::reciprocal);
    for (const std::string number : {"2", "3", "4"}) {
        CAPTURE(number);
        CHECK_THROWS_AS(restored(numbered(number)), std::runtime_error);
    }
}

TEST_CASE("each motion switch keeps its own place in an i4sim snapshot") {
    using Switch = bool &(*)(i4sim::MotionSettings &);
    const std::vector<std::pair<std::size_t, Switch>> switches{
        {2, [](i4sim::MotionSettings &motion) -> bool & { return motion.path_planning; }},
        {3, [](i4sim::MotionSettings &motion) -> bool & { return motion.heatmap; }},
        {4, [](i4sim::MotionSettings &motion) -> bool & { return motion.route_recovery; }},
        {5, [](i4sim::MotionSettings &motion) -> bool & { return motion.parking_traffic; }},
        {6, [](i4sim::MotionSettings &motion) -> bool & { return motion.junction_traffic; }},
        {7, [](i4sim::MotionSettings &motion) -> bool & { return motion.corridor_traffic; }},
        {8, [](i4sim::MotionSettings &motion) -> bool & { return motion.predictive_passing; }},
        {13, [](i4sim::MotionSettings &motion) -> bool & { return motion.make_way; }},
        {14, [](i4sim::MotionSettings &motion) -> bool & { return motion.departure_check; }},
        {15, [](i4sim::MotionSettings &motion) -> bool & { return motion.right_of_way; }},
        {16, [](i4sim::MotionSettings &motion) -> bool & { return motion.geometry.exact_predicates; }},
        {17, [](i4sim::MotionSettings &motion) -> bool & { return motion.geometry.guaranteed_avoidance; }},
        {19, [](i4sim::MotionSettings &motion) -> bool & { return motion.numerics.route_ties_by_travel; }}};
    const auto simulation = showcase("h-crossing");
    const auto before = words_of_line(snapshot_of(simulation), "motion");
    REQUIRE(before.size() == 20);
    for (const auto &[place, at] : switches) {
        CAPTURE(place);
        auto changed = simulation;
        auto motion = changed.motion_settings();
        const bool value = !at(motion);
        at(motion) = value;
        changed.configure_motion(motion);
        const auto text = snapshot_of(changed);
        auto expected = before;
        expected[place] = value ? "1" : "0";
        CHECK(words_of_line(text, "motion") == expected);
        auto read = restored(text).motion_settings();
        CHECK(at(read) == value);
    }
}

TEST_CASE("an i4sim snapshot cut off at any place is refused") {
    const auto text = pinned_state();
    REQUIRE(text.ends_with("\nend\n"));
    for (std::size_t size = 0; size + 1 < text.size(); ++size) {
        CAPTURE(size);
        CHECK_THROWS_AS(restored_state(text.substr(0, size)), std::runtime_error);
    }
}

TEST_CASE("an i4sim snapshot refuses a word too many or too few on any line of its state") {
    const auto text = pinned_state();
    std::size_t lines = 0;
    for (std::size_t start = 0; start < text.size(); ++lines) {
        const auto end = text.find('\n', start);
        REQUIRE(end != std::string::npos);
        const auto line = text.substr(start, end - start);
        CAPTURE(line);
        auto longer = text;
        longer.insert(end, " 0");
        CHECK_THROWS_AS(restored_state(longer), std::runtime_error);
        const auto space = line.rfind(' ');
        const auto kept = space == std::string::npos ? std::size_t{0} : space;
        auto shorter = text;
        shorter.erase(start + kept, line.size() - kept);
        CHECK_THROWS_AS(restored_state(shorter), std::runtime_error);
        start = end + 1;
    }
    CHECK(lines > 30);
}

TEST_CASE("an i4sim snapshot taken while a mover yields to a cycle goes on as the run does") {
    for (const auto &motion : graph_alone_with_and_without_path_planning()) {
        CAPTURE(motion.path_planning);
        const auto simulation = yielding_pair(motion);
        const auto text = snapshot_of(simulation);
        CHECK(text.find("\ni4sim-state 13\n") != std::string::npos);
        CHECK(words_of_line(text, "planning") == std::vector<std::string>{"planning", "1", "0", "0"});
        auto going = simulation, back = restored(text);
        CHECK(back.motion_settings().planning.wait_for_graph);
        CHECK_FALSE(back.motion_settings().planning.detour_clearance);
        CHECK(snapshot_of(back) == text);
        for (int tick = 0; tick < 2000; ++tick) {
            going.tick();
            back.tick();
            REQUIRE(going.fingerprint() == back.fingerprint());
        }
        CHECK(snapshot_of(back) == snapshot_of(going));
    }
}

namespace {
struct Sampled {
    std::size_t yielding{}, lasting{}, remedied{};
};

bool a_remedy_was_given(const std::string &text) {
    constexpr std::size_t words_after_remedies = 4;
    for (auto at = text.find("\nwait 1 "); at != std::string::npos; at = text.find("\nwait 1 ", at + 1)) {
        const auto words = words_of_line(text.substr(at), "wait");
        REQUIRE(words.size() > words_after_remedies);
        if (std::stoul(words[words.size() - 1 - words_after_remedies]) > 0)
            return true;
    }
    return false;
}

void goes_on_from_any_tick(Simulation simulation, int ticks, Sampled &sampled) {
    for (int tick = 0; tick < ticks; ++tick) {
        simulation.tick();
        const auto &fleet = simulation.fleet();
        bool yields = false;
        for (std::size_t i = 0; i < fleet.movers.size(); ++i)
            yields = yields || fleet.yields_to_cycle(i);
        if (tick % (yields ? 40 : 400) != 0)
            continue;
        CAPTURE(tick);
        const auto text = snapshot_of(simulation);
        sampled.yielding += yields ? 1U : 0U;
        sampled.lasting += text.find("\nwait 1 ") != std::string::npos ? 1U : 0U;
        sampled.remedied += a_remedy_was_given(text) ? 1U : 0U;
        auto again = restored(text);
        REQUIRE(snapshot_of(again) == text);
        auto ran_on = simulation;
        for (int i = 0; i < 200; ++i) {
            ran_on.tick();
            again.tick();
        }
        REQUIRE(snapshot_of(again) == snapshot_of(ran_on));
    }
}
}

TEST_CASE(
    "an i4sim snapshot of a factory on the wait-for graph, taken at any tick, goes on as the run does") {
    Sampled sampled;
    for (const std::uint32_t seed : {2U, 9U}) {
        CAPTURE(seed);
        Simulation simulation(i4sim::load_blueprint(i4sim::test::fixture_blueprint("test-environment")),
                              seed);
        auto motion = i4sim::test::with_planner_off();
        motion.route_recovery = motion.junction_traffic = motion.corridor_traffic =
            motion.predictive_passing = motion.right_of_way = true;
        simulation.configure_motion(motion);
        simulation.run();
        goes_on_from_any_tick(std::move(simulation), 12000, sampled);
    }
    CHECK(sampled.remedied > 0);
    CHECK(sampled.lasting > 0);
}

TEST_CASE("an i4sim snapshot of a head-on pair on the wait-for graph, taken at any tick, goes on as the run "
          "does") {
    Sampled sampled;
    goes_on_from_any_tick(head_on_pair(i4sim::test::with_planner_off()), 6000, sampled);
    CHECK(sampled.yielding > 0);
    CHECK(sampled.lasting > 0);
}

TEST_CASE("an i4sim snapshot taken right after the wait-for graph goes off under a yielding mover goes on") {
    for (auto motion : graph_alone_with_and_without_path_planning()) {
        CAPTURE(motion.path_planning);
        auto simulation = yielding_pair(motion);
        motion = simulation.motion_settings();
        motion.planning.wait_for_graph = false;
        simulation.configure_motion(motion);
        const auto text = snapshot_of(simulation);
        CHECK(text.find("\ni4sim-state 11\n") != std::string::npos);
        auto back = restored(text);
        CHECK(snapshot_of(back) == text);
        for (int tick = 0; tick < 2000; ++tick) {
            simulation.tick();
            back.tick();
        }
        CHECK(snapshot_of(back) == snapshot_of(simulation));
    }
}

TEST_CASE("an i4sim snapshot keeps how often a lasting wait was tried") {
    auto simulation = yielding_pair();
    simulation.toggle_mover(simulation.fleet().yields_to_cycle(0) ? 0 : 1);
    for (int tick = 0; tick < 2000; ++tick)
        simulation.tick();
    const auto text = snapshot_of(simulation);
    const auto wait = text.find("\nwait 1 ");
    REQUIRE(wait != std::string::npos);
    const auto words = words_of_line(text.substr(wait), "wait");
    REQUIRE(words.size() > 7);
    REQUIRE(std::stoul(words[7]) >= 2);
    CHECK(snapshot_of(restored(text)) == text);
}

TEST_CASE("an i4sim snapshot refuses a wait whose holder is beyond the fleet") {
    auto simulation = yielding_pair();
    simulation.toggle_mover(simulation.fleet().yields_to_cycle(0) ? 0 : 1);
    for (int tick = 0; tick < 2000; ++tick)
        simulation.tick();
    auto text = snapshot_of(simulation);
    const auto wait = text.find("\nwait 1 ");
    REQUIRE(wait != std::string::npos);
    const auto end = text.find('\n', wait + 1);
    const auto space = text.rfind(' ', end);
    text.replace(space, end - space, " 2");
    CHECK_THROWS_WITH_AS(restored(text), doctest::Contains("wait's holder"), std::runtime_error);
}

TEST_CASE("an i4sim snapshot refuses a yield whose beneficiary is beyond the fleet") {
    const auto simulation = yielding_pair();
    auto text = snapshot_of(simulation);
    const auto yield = text.find("\nyield 1 ");
    REQUIRE(yield != std::string::npos);
    const auto end = text.find('\n', yield + 1);
    const auto words = words_of_line(text.substr(yield), "yield");
    REQUIRE(words.size() == 9);
    const auto cleared = text.rfind(' ', end);
    const auto arrived = text.rfind(' ', cleared - 1);
    const auto beneficiary = text.rfind(' ', arrived - 1);
    text.replace(beneficiary, arrived - beneficiary, " 2");
    CHECK_THROWS_WITH_AS(restored(text), doctest::Contains("yield's beneficiary"), std::runtime_error);
}

TEST_CASE("an i4sim snapshot refuses a number of yields that is not its number of movers") {
    for (const auto &motion : graph_alone_with_and_without_path_planning()) {
        CAPTURE(motion.path_planning);
        const auto text = snapshot_of(yielding_pair(motion));
        const auto head = text.find("\nyields 2\n") + 1;
        REQUIRE(head != 0);
        const auto first = text.find('\n', head) + 1;
        const auto second = text.find("\nyield ", first) + 1;
        const auto rest = text.find("\nfloor_changes ", second) + 1;
        REQUIRE((second != 0 && rest != 0));
        for (const auto &kept : {std::pair{first, second}, std::pair{second, rest}}) {
            const auto fewer = text.substr(0, head) + "yields 1\n" +
                               text.substr(kept.first, kept.second - kept.first) + text.substr(rest);
            CHECK_THROWS_WITH_AS(restored(fewer), doctest::Contains("1 yields for 2 movers"),
                                 std::runtime_error);
            CHECK_THROWS_AS(restored_state(fewer), std::runtime_error);
        }
        const auto none = text.substr(0, head) + "yields 0\n" + text.substr(rest);
        CHECK(snapshot_of(restored(none)) == none);
    }
}

TEST_CASE("the planning switches stand in an i4sim snapshot only when one is on") {
    auto simulation = showcase("h-crossing");
    const auto off = snapshot_of(simulation);
    CHECK(off.find("\ni4sim-state 11\n") != std::string::npos);
    CHECK(off.find("\nplanning ") == std::string::npos);
    auto motion = simulation.motion_settings();
    motion.planning.detour_clearance = true;
    simulation.configure_motion(motion);
    const auto on = snapshot_of(simulation);
    CHECK(words_of_line(on, "planning") == std::vector<std::string>{"planning", "0", "1", "0"});
    CHECK(restored(on).motion_settings().planning.detour_clearance);
    motion.planning.detour_clearance = false;
    simulation.configure_motion(motion);
    CHECK(snapshot_of(simulation) == off);
    auto none = on;
    none.replace(none.find("\nplanning 0 1 0\n"), 16, "\nplanning 0 0 0\n");
    CHECK_THROWS_WITH_AS(restored(none), doctest::Contains("planning"), std::runtime_error);
}

TEST_CASE("an i4sim snapshot of work assigned together goes on as the run does, whenever it is taken") {
    Simulation going(i4sim::load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json"), 5);
    i4sim::MotionSettings motion;
    motion.profile = i4sim::SteeringProfile::reciprocal;
    motion.geometry.guaranteed_avoidance = true;
    motion.make_way = motion.departure_check = true;
    motion.planning.assignment = i4sim::WorkAssignment::together;
    going.configure_motion(motion);
    going.run();
    for (int taken = 0; taken < 12; ++taken) {
        for (int tick = 0; tick < 97; ++tick)
            going.tick();
        const auto text = snapshot_of(going);
        CHECK(words_of_line(text, "planning") == std::vector<std::string>{"planning", "0", "0", "1"});
        CHECK(words_of_line(text, "matched_movers").size() > 2);
        auto back = restored(text);
        CHECK(snapshot_of(back) == text);
        auto copy = going;
        for (int tick = 0; tick < 400; ++tick) {
            copy.tick();
            back.tick();
            REQUIRE(copy.fingerprint() == back.fingerprint());
        }
        REQUIRE(snapshot_of(back) == snapshot_of(copy));
    }
}

TEST_CASE("an i4sim snapshot refuses a broken line of the matched work") {
    auto simulation = showcase("h-crossing");
    auto motion = simulation.motion_settings();
    motion.planning.assignment = i4sim::WorkAssignment::together;
    simulation.configure_motion(motion);
    const auto text = snapshot_of(simulation);
    for (const std::string tag : {"matched_products", "matched_movers"}) {
        CAPTURE(tag);
        const auto end = text.find('\n', text.find('\n' + tag + ' ') + 1);
        auto longer = text, shorter = text;
        longer.insert(end, " 0");
        CHECK_THROWS_AS(restored(longer), std::runtime_error);
        const auto space = text.rfind(' ', end);
        shorter.erase(space, end - space);
        CHECK_THROWS_AS(restored(shorter), std::runtime_error);
    }
    auto unknown = text;
    unknown.replace(unknown.find("\nplanning 0 0 1\n"), 16, "\nplanning 0 0 2\n");
    CHECK_THROWS_AS(restored(unknown), std::runtime_error);
    motion.planning.assignment = i4sim::WorkAssignment::nearest;
    simulation.configure_motion(motion);
    CHECK(snapshot_of(simulation).find("matched") == std::string::npos);
}

TEST_CASE("an i4sim snapshot refuses matched work or movers that are not in ascending order") {
    auto simulation = scene_named("factory");
    auto motion = simulation.motion_settings();
    motion.planning.assignment = i4sim::WorkAssignment::together;
    simulation.configure_motion(motion);
    simulation.set_workload(false);
    simulation.run();
    for (int i = 0; i < 2; ++i)
        simulation.add_product(i4sim::ProductKind::trimmer);
    simulation.tick();
    const auto text = snapshot_of(simulation);
    REQUIRE_NOTHROW(restored(text));
    for (const std::string tag : {"matched_products", "matched_movers"}) {
        CAPTURE(tag);
        const auto words = words_of_line(text, tag);
        REQUIRE(words.size() == (tag == "matched_products" ? 5U : 2U + simulation.fleet().movers.size()));
        const auto &before_last = words[words.size() - 2], &last = words.back();
        const auto end = text.find('\n', text.find('\n' + tag + ' ') + 1);
        const auto length = before_last.size() + 1 + last.size();
        for (const auto &wrong : {last + ' ' + before_last, last + ' ' + last}) {
            auto broken = text;
            broken.replace(end - length, length, wrong);
            CHECK_THROWS_WITH_AS(restored(broken), doctest::Contains("ascending"), std::runtime_error);
        }
    }
}

TEST_CASE("an i4sim snapshot with a yielding mover refuses a word too many or too few on its lines") {
    const auto text = snapshot_of(yielding_pair());
    for (const std::string tag : {"planning", "waits", "wait", "yields", "yield"}) {
        CAPTURE(tag);
        const auto at = text.find('\n' + tag + ' ');
        REQUIRE(at != std::string::npos);
        const auto end = text.find('\n', at + 1);
        auto longer = text, shorter = text;
        longer.insert(end, " 0");
        CHECK_THROWS_AS(restored(longer), std::runtime_error);
        const auto space = text.rfind(' ', end);
        shorter.erase(space, end - space);
        CHECK_THROWS_AS(restored(shorter), std::runtime_error);
    }
}

TEST_CASE("an i4sim snapshot keeps names and ids that look like its own lines") {
    auto blueprint = restored(pinned_snapshot()).blueprint();
    REQUIRE(blueprint.movers.size() == 2);
    REQUIRE(blueprint.producers.size() == 2);
    REQUIRE(blueprint.zones.size() == 1);
    blueprint.name = "4 name\nmovers 0\nproducers 0\nzones 0\n";
    blueprint.movers[0].id = "\n";
    blueprint.movers[1].id = " two  spaces ";
    blueprint.producers[0].id = "id 1 x\nproducer 7";
    blueprint.producers[1].id = "\ttab\r";
    blueprint.zones[0].id = "";
    const Simulation simulation(blueprint, 7);
    const auto text = snapshot_of(simulation);
    const auto read = restored(text);
    CHECK(read.blueprint().name == blueprint.name);
    CHECK(read.blueprint().movers[0].id == blueprint.movers[0].id);
    CHECK(read.blueprint().movers[1].id == blueprint.movers[1].id);
    CHECK(read.blueprint().producers[0].id == blueprint.producers[0].id);
    CHECK(read.blueprint().producers[1].id == blueprint.producers[1].id);
    CHECK(read.blueprint().zones[0].id.empty());
    CHECK(snapshot_of(read) == text);
}

TEST_CASE("an i4sim snapshot keeps the outermost values of its blueprint and seed") {
    auto blueprint = restored(pinned_snapshot()).blueprint();
    blueprint.time_cap = std::numeric_limits<double>::infinity();
    blueprint.origin = {-0.0f, std::numeric_limits<float>::denorm_min()};
    blueprint.producer_max_queue = 100000;
    blueprint.zones.clear();
    const Simulation simulation(blueprint, std::numeric_limits<std::uint32_t>::max());
    const auto text = snapshot_of(simulation);
    CHECK(words_of_line(text, "seed") == std::vector<std::string>{"seed", "4294967295"});
    const auto read = restored(text);
    CHECK(read.blueprint().time_cap == std::numeric_limits<double>::infinity());
    CHECK(read.blueprint().origin.x == 0);
    CHECK(std::signbit(read.blueprint().origin.x));
    CHECK(read.blueprint().origin.y == std::numeric_limits<float>::denorm_min());
    CHECK(read.blueprint().producer_max_queue == 100000);
    CHECK(read.blueprint().zones.empty());
    CHECK(snapshot_of(read) == text);
}

TEST_CASE("an i4sim snapshot refuses contact seconds that no run can have") {
    const auto text = pinned_state();
    const auto joined = [](const std::vector<std::string> &words) {
        std::string line;
        for (const auto &word : words)
            line += (line.empty() ? "" : " ") + word;
        return line;
    };
    const auto fleet = text.find("\nfleet ");
    REQUIRE(fleet != std::string::npos);
    const struct {
        std::string tag;
        std::size_t from, word;
    } places[]{{"contacts", 0, 2}, {"mover", fleet, 15}};
    for (const auto &place : places)
        for (const std::string seconds : {"7ff8000000000000", "7ff0000000000000", "bff0000000000000"}) {
            CAPTURE(place.tag);
            CAPTURE(seconds);
            const auto part = text.substr(place.from);
            auto words = words_of_line(part, place.tag);
            const auto line = joined(words);
            REQUIRE(words.at(place.word) == "0000000000000000");
            words[place.word] = seconds;
            auto changed = text;
            changed.replace(text.find(line, place.from), line.size(), joined(words));
            CHECK_THROWS_WITH_AS(restored_state(changed), doctest::Contains("contact seconds"),
                                 std::runtime_error);
        }
}

TEST_CASE("an i4sim snapshot refuses a seed, a count or a flag outside its range") {
    const auto text = pinned_state();
    const auto seed = "\nseed " + words_of_line(text, "seed").at(1) + '\n';
    const std::vector<std::pair<std::string, std::string>> changes{
        {seed, "\nseed 4294967296\n"},
        {seed, "\nseed -1\n"},
        {"\nmovers 2\n", "\nmovers 1152921504606846976\n"},
        {"\nproducers 2\n", "\nproducers 1152921504606846976\n"},
        {"\nzones 1\n", "\nzones 1152921504606846976\n"},
        {"\nzones 1\n", "\nzones -1\n"},
        {"\nrun 1 1 200 30 1\n", "\nrun 1 1 200 30 31\n"},
        {"\nrun 1 1 200 30 1\n", "\nrun 1 1 200 18446744073709551615 1152921504606846976\n"},
        {" 1\nid ", " 2\nid "}};
    for (const auto &[from, to] : changes) {
        CAPTURE(to);
        auto changed = text;
        const auto at = changed.find(from);
        REQUIRE(at != std::string::npos);
        changed.replace(at, from.size(), to);
        CHECK_THROWS_AS(restored_state(changed), std::runtime_error);
    }
}
