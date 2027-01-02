#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/compare.h"
#include "i4sim/simulation/detail/motion_step.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/planned_run.h"
#include "i4sim/testing/showcase.h"
#include "kinetra_lab/side_by_side.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

using i4sim::AppliedDisruption;
using i4sim::BlueprintSession;
using i4sim::CompareChoice;
using i4sim::ComparedRun;
using i4sim::Disruption;
using i4sim::DisruptionKind;
using i4sim::MotionSettings;
using i4sim::Simulation;

namespace {
constexpr std::uint32_t seed = 42;
constexpr unsigned ups = 200;

std::filesystem::path factory() {
    return i4sim::test::blueprint_directory() / "3840x2400.json";
}

Simulation separate(const std::filesystem::path &path, std::optional<CompareChoice> choice,
                    std::uint64_t ticks) {
    Simulation simulation(i4sim::load_blueprint(path), seed);
    simulation.updates_per_second(ups);
    if (auto scenario = i4sim::load_scenario(path)) {
        if (choice)
            scenario->motion = i4sim::compared(scenario->motion, *choice);
        i4sim::apply_scenario(*scenario, simulation);
    } else if (choice) {
        simulation.configure_motion(i4sim::compared(simulation.motion_settings(), *choice));
    }
    simulation.run();
    while (simulation.ticks() < ticks && simulation.running())
        simulation.tick();
    return simulation;
}

void keep_up(const BlueprintSession &leader, ComparedRun &run) {
    run.follow(leader);
    kinetra_lab::lockstep(
        leader.simulation().ticks(), [&] { return run.ticks(); },
        [&] {
            run.mirror(leader.simulation());
            run.step();
        });
}

void play(BlueprintSession &leader, ComparedRun &run, const std::vector<double> &frames) {
    for (const double elapsed : frames) {
        leader.advance(elapsed);
        keep_up(leader, run);
        REQUIRE(run.ticks() == leader.simulation().ticks());
    }
}

std::vector<double> uneven_frames(std::size_t count) {
    std::vector<double> frames;
    for (std::size_t i = 0; i < count; ++i)
        frames.push_back(i % 3 == 0 ? 1.0 / 30 : i % 3 == 1 ? 1.0 / 144 : 1.0 / 60);
    return frames;
}
}

TEST_CASE("two runs of one seed side by side are the same as two separate runs" *
          doctest::test_suite("long")) {
    for (const auto &path : {i4sim::test::showcase_blueprint("junction-crossing"), factory()}) {
        CAPTURE(path.filename().string());
        for (const auto choice : {CompareChoice::guarantee, CompareChoice::steering}) {
            CAPTURE(std::string(i4sim::compare_name(choice)));
            BlueprintSession leader(seed, true, ups);
            REQUIRE(leader.load(path));
            ComparedRun run(leader, choice);
            for (int part = 0; part < 5; ++part) {
                play(leader, run, uneven_frames(240));
                if (run.simulation().fingerprint() != leader.simulation().fingerprint())
                    break;
            }
            const auto ticks = leader.simulation().ticks();
            REQUIRE(ticks > 0);
            CHECK(leader.simulation().fingerprint() == separate(path, std::nullopt, ticks).fingerprint());
            CHECK(run.simulation().fingerprint() == separate(path, choice, ticks).fingerprint());
            CHECK(i4sim::compare_value(choice, run.simulation().motion_settings()) !=
                  i4sim::compare_value(choice, leader.simulation().motion_settings()));
            CHECK(run.simulation().fingerprint() != leader.simulation().fingerprint());
        }
    }
}

TEST_CASE("the compared run keeps the leader's ticks through a pause, a rate change and a restart") {
    BlueprintSession leader(seed, true, ups);
    REQUIRE(leader.load(factory()));
    ComparedRun run(leader, CompareChoice::guarantee);
    play(leader, run, uneven_frames(30));
    leader.toggle_pause();
    play(leader, run, uneven_frames(10));
    const auto paused_at = leader.simulation().ticks();
    CHECK(run.ticks() == paused_at);
    leader.toggle_pause();
    leader.double_update_rate();
    play(leader, run, uneven_frames(20));
    CHECK(run.simulation().updates_per_second() == leader.simulation().updates_per_second());
    CHECK(leader.simulation().ticks() > paused_at);
    const auto generation = leader.generation();
    leader.restart();
    CHECK(leader.generation() == generation + 1);
    keep_up(leader, run);
    CHECK(run.ticks() == leader.simulation().ticks());
    CHECK(run.ticks() == 0);
    CHECK(i4sim::guaranteed_avoidance(run.simulation().motion_settings()));
}

TEST_CASE("a restart the leader has run past the compared run's ticks still restarts it") {
    BlueprintSession leader(seed, true, ups);
    REQUIRE(leader.load(factory()));
    ComparedRun run(leader, CompareChoice::junction_traffic);
    play(leader, run, {1.0 / 60});
    leader.restart();
    leader.toggle_pause();
    for (int frame = 0; frame < 6; ++frame)
        leader.advance(1.0 / 60);
    REQUIRE(leader.simulation().ticks() > run.ticks());
    keep_up(leader, run);
    CHECK(run.ticks() == leader.simulation().ticks());
    CHECK(run.simulation().fingerprint() ==
          separate(factory(), CompareChoice::junction_traffic, run.ticks()).fingerprint());
}

TEST_CASE("an edit of the leader's motion reaches the compared run with its one change on top") {
    BlueprintSession leader(seed, true, ups);
    REQUIRE(leader.load(factory()));
    ComparedRun run(leader, CompareChoice::predictive_passing);
    play(leader, run, uneven_frames(10));
    auto edited = leader.simulation().motion_settings();
    edited.make_way = !edited.make_way;
    leader.motion_setter().set(edited);
    keep_up(leader, run);
    const auto &b = run.simulation().motion_settings();
    CHECK(b.make_way == edited.make_way);
    CHECK(b.predictive_passing != edited.predictive_passing);
}

TEST_CASE("the compared run keeps up when the leader's FORCE falls to 1 under way, whatever is compared") {
    for (const bool guaranteed : {false, true})
        for (const auto choice : i4sim::compare_choices) {
            CAPTURE(guaranteed);
            CAPTURE(i4sim::compare_name(choice));
            BlueprintSession leader(seed, true, ups);
            REQUIRE(leader.load(factory()));
            if (guaranteed)
                leader.motion_setter().set(i4sim::test::with_planner_off());
            ComparedRun run(leader, choice);
            play(leader, run, uneven_frames(8));
            auto edited = leader.simulation().motion_settings();
            edited.acceleration_limit = 1;
            leader.motion_setter().set(edited);
            REQUIRE_NOTHROW(play(leader, run, uneven_frames(8)));
            const auto &b = run.simulation().motion_settings();
            CHECK(b.acceleration_limit == 1);
            CHECK(i4sim::compare_value(choice, b) != i4sim::compare_value(choice, edited));
        }
}

TEST_CASE("STEERING and GUARANTEED AVOIDANCE compare a run on reservations with one where they rest") {
    for (const auto choice : {CompareChoice::steering, CompareChoice::guarantee}) {
        CAPTURE(i4sim::compare_name(choice));
        BlueprintSession leader(seed, true, ups);
        REQUIRE(leader.load(factory()));
        leader.motion_setter().set(i4sim::test::planned_motion());
        REQUIRE(leader.message().empty());
        ComparedRun run(leader, choice);
        play(leader, run, uneven_frames(120));
        CHECK(leader.simulation().planning().counts().plans > 0);
        CHECK(run.simulation().planning().plans().empty());
        CHECK(run.simulation().fleet_totals().distance > 0);
        CHECK(i4sim::compare_value(choice, run.simulation().motion_settings()) !=
              i4sim::compare_value(choice, leader.simulation().motion_settings()));
        leader.motion_setter().set(i4sim::test::with_planner_off());
        play(leader, run, uneven_frames(10));
        CHECK(leader.simulation().planning().plans().empty());
        leader.motion_setter().set(i4sim::test::planned_motion());
        REQUIRE_NOTHROW(play(leader, run, uneven_frames(30)));
        CHECK(leader.simulation().planning().counts().plans > 0);
        CHECK(run.simulation().planning().plans().empty());
    }
}

TEST_CASE("each choice turns exactly its own setting the other way") {
    MotionSettings original;
    original.profile = i4sim::SteeringProfile::original;
    for (const MotionSettings &base : {MotionSettings{}, original})
        for (const auto choice : i4sim::compare_choices) {
            CAPTURE(int(base.profile));
            CAPTURE(std::string(i4sim::compare_name(choice)));
            const auto b = i4sim::compared(base, choice);
            const auto changed = [&](CompareChoice which) { return choice == which; };
            CHECK((b.junction_traffic != base.junction_traffic) == changed(CompareChoice::junction_traffic));
            CHECK((b.corridor_traffic != base.corridor_traffic) == changed(CompareChoice::corridor_traffic));
            CHECK((b.predictive_passing != base.predictive_passing) ==
                  changed(CompareChoice::predictive_passing));
            CHECK((b.make_way != base.make_way) == changed(CompareChoice::make_way));
            CHECK((i4sim::guaranteed_avoidance(b) != i4sim::guaranteed_avoidance(base)) ==
                  changed(CompareChoice::guarantee));
            CHECK((b.profile != base.profile) ==
                  (changed(CompareChoice::steering) ||
                   (changed(CompareChoice::guarantee) && base.profile == i4sim::SteeringProfile::original)));
            CHECK(i4sim::compare_value(choice, b) != i4sim::compare_value(choice, base));
            const auto back = i4sim::compared(b, choice);
            CHECK(i4sim::compare_value(choice, back) == i4sim::compare_value(choice, base));
        }
}

TEST_CASE("turning the guarantee off keeps the reciprocal steering it ran with") {
    MotionSettings on;
    on.profile = i4sim::SteeringProfile::reciprocal;
    on.geometry.guaranteed_avoidance = true;
    const auto off = i4sim::compared(on, CompareChoice::guarantee);
    CHECK(off.profile == i4sim::SteeringProfile::reciprocal);
    CHECK_FALSE(i4sim::guaranteed_avoidance(off));
    CHECK(i4sim::compare_value(CompareChoice::guarantee, off) == "OFF");
    CHECK(i4sim::compare_value(CompareChoice::steering, off) == "RECIPROCAL");
}

TEST_CASE("a system switched off in the debug menu during a comparison is switched off in the compared run") {
    BlueprintSession leader(seed, true, ups);
    REQUIRE(leader.load(factory()));
    ComparedRun run(leader, CompareChoice::make_way);
    play(leader, run, uneven_frames(6));
    for (std::size_t system = 0; system < i4sim::detail::MotionPipeline::size; ++system) {
        CAPTURE(system);
        leader.simulation().switch_system(system, false);
        keep_up(leader, run);
        CHECK_FALSE(run.simulation().system_on(system));
        leader.simulation().switch_system(system, true);
        keep_up(leader, run);
        CHECK(run.simulation().system_on(system));
    }
}

TEST_CASE("the compared run takes the leader's workload switch and its pause") {
    BlueprintSession leader(seed, true, ups);
    REQUIRE(leader.load(factory()));
    ComparedRun run(leader, CompareChoice::corridor_traffic);
    play(leader, run, uneven_frames(6));
    REQUIRE(leader.simulation().state() == i4sim::RunState::running);
    CHECK(run.simulation().state() == i4sim::RunState::running);
    leader.simulation().set_workload(!leader.simulation().workload());
    leader.toggle_pause();
    play(leader, run, uneven_frames(3));
    CHECK(run.simulation().workload() == leader.simulation().workload());
    CHECK(run.simulation().state() == leader.simulation().state());
    leader.toggle_pause();
    play(leader, run, uneven_frames(6));
    CHECK(run.simulation().state() == i4sim::RunState::running);
    CHECK(run.ticks() == leader.simulation().ticks());
}

TEST_CASE("the chooser's value for B is the other one for every choice, whatever A runs with") {
    std::vector<MotionSettings> starts(4);
    starts[1].profile = i4sim::SteeringProfile::original;
    starts[2].profile = i4sim::SteeringProfile::reciprocal;
    starts[2].geometry.guaranteed_avoidance = true;
    starts[3].profile = i4sim::SteeringProfile::original;
    starts[3].geometry.guaranteed_avoidance = true;
    starts[3].junction_traffic = !starts[3].junction_traffic;
    for (std::size_t start = 0; start < starts.size(); ++start)
        for (const auto choice : i4sim::compare_choices) {
            CAPTURE(start);
            CAPTURE(std::string(i4sim::compare_name(choice)));
            const auto &a = starts[start];
            CHECK(i4sim::compare_value(choice, i4sim::compared(a, choice)) !=
                  i4sim::compare_value(choice, a));
        }
}

TEST_CASE("the differences between two settings name every choice whose value differs") {
    MotionSettings a;
    a.profile = i4sim::SteeringProfile::reciprocal;
    a.geometry.guaranteed_avoidance = true;
    const auto b = i4sim::compared(a, CompareChoice::steering);
    CHECK(i4sim::compare_differences(a, b) ==
          std::vector<CompareChoice>{CompareChoice::guarantee, CompareChoice::steering});
    CHECK(i4sim::compare_differences(a, a).empty());
    for (const auto choice : {CompareChoice::junction_traffic, CompareChoice::make_way})
        CHECK(i4sim::compare_differences(a, i4sim::compared(a, choice)) ==
              std::vector<CompareChoice>{choice});
}

namespace {
std::size_t open_aisle(const Simulation &simulation) {
    const auto &floor = simulation.floor_plan();
    const int cells = floor.grid().width() * floor.grid().height();
    for (int cell = cells / 2; cell < cells; ++cell)
        if (floor.aisle_origin(cell) && floor.aisle_cells(cell).size() > 2)
            return std::size_t(cell);
    FAIL("no aisle on the floor");
    return 0;
}

std::optional<std::size_t> carried(const Simulation &simulation) {
    for (const auto &mover : simulation.fleet().movers)
        if (mover.product)
            return std::size_t(*mover.product);
    return std::nullopt;
}

struct Disrupted {
    std::uint64_t leader, compared;
    std::vector<AppliedDisruption> leader_records, compared_records;
};

Disrupted disrupt_both() {
    BlueprintSession leader(seed, true, ups);
    REQUIRE(leader.load(factory()));
    ComparedRun run(leader, CompareChoice::steering);
    play(leader, run, uneven_frames(120));
    const auto aisle = open_aisle(leader.simulation());
    REQUIRE(leader.simulation().disrupt({DisruptionKind::aisle_block, aisle, true}));
    play(leader, run, uneven_frames(60));
    std::optional<std::size_t> product;
    for (int frame = 0; frame < 600 && !product; ++frame) {
        play(leader, run, {1.0 / 60});
        product = carried(leader.simulation());
    }
    REQUIRE(product);
    REQUIRE(leader.simulation().disrupt({DisruptionKind::rush_order, *product, true}));
    play(leader, run, uneven_frames(240));
    REQUIRE(leader.simulation().disrupt({DisruptionKind::aisle_block, aisle, false}));
    play(leader, run, uneven_frames(60));
    return {leader.simulation().fingerprint(), run.simulation().fingerprint(),
            leader.simulation().disruptions(), run.simulation().disruptions()};
}
}

TEST_CASE("a closed aisle and a rush order of the leader reach the compared run at the same tick") {
    const auto first = disrupt_both();
    REQUIRE(first.leader_records.size() == 3);
    REQUIRE(first.compared_records.size() == first.leader_records.size());
    for (std::size_t i = 0; i < first.leader_records.size(); ++i) {
        CAPTURE(i);
        CHECK(first.compared_records[i].disruption == first.leader_records[i].disruption);
        CHECK(first.compared_records[i].tick == first.leader_records[i].tick);
    }
    CHECK(first.compared != first.leader);
    const auto second = disrupt_both();
    CHECK(second.leader == first.leader);
    CHECK(second.compared == first.compared);
    CHECK(second.compared_records == first.compared_records);
}

TEST_CASE("a scheduled disruption the compared run applies itself is not applied twice" *
          doctest::test_suite("long")) {
    const auto path = i4sim::test::fixture_blueprint("aisle-rush-environment");
    BlueprintSession leader(seed, true, ups);
    REQUIRE(leader.load(path));
    ComparedRun run(leader, CompareChoice::guarantee);
    play(leader, run, uneven_frames(3600));
    REQUIRE_FALSE(leader.simulation().disruptions().empty());
    CHECK(run.simulation().disruptions().size() == leader.simulation().disruptions().size());
    for (std::size_t i = 0; i < run.simulation().disruptions().size(); ++i)
        CHECK(run.simulation().disruptions()[i].tick == leader.simulation().disruptions()[i].tick);
}

namespace {
i4sim::Blueprint hall() {
    i4sim::Blueprint floor;
    floor.name = "hall";
    floor.dimension = {2000, 1200};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    const auto half = i4sim::mover_spec(i4sim::Model::apm4220).dimension / 2;
    floor.movers = {{"left", i4sim::Model::apm4220, i4sim::Vec2{300, 900} - half},
                    {"right", i4sim::Model::apm4220, i4sim::Vec2{1700, 900} - half}};
    floor.producers = {{"KUKA_LEFT", i4sim::Model::kuka, {500, 100}, {422.5f, 222.5f}},
                       {"KUKA_RIGHT", i4sim::Model::kuka, {1500, 100}, {1422.5f, 222.5f}}};
    return floor;
}
constexpr std::size_t passage = 3 * 10 + 5;

std::vector<AppliedDisruption> mirrored_after(Disruption gone, bool ended, const i4sim::Blueprint &floor) {
    BlueprintSession leader(seed, true, ups);
    REQUIRE(leader.run(hall()));
    ComparedRun run(leader, CompareChoice::guarantee);
    play(leader, run, uneven_frames(6));
    REQUIRE(leader.simulation().disrupt(gone));
    REQUIRE(leader.simulation().disrupt({DisruptionKind::mover_failure, 1, true}));
    play(leader, run, uneven_frames(6));
    gone.active = false;
    if (ended)
        REQUIRE(leader.simulation().disrupt(gone));
    REQUIRE(leader.change_floor(floor));
    REQUIRE(leader.simulation().floor_changes().size() == 1);
    play(leader, run, uneven_frames(6));
    return run.simulation().disruptions();
}
}

TEST_CASE("the compared run leaves out the failure of a mover that a floor change deleted") {
    auto floor = hall();
    floor.movers.erase(floor.movers.begin());
    const auto records = mirrored_after({DisruptionKind::mover_failure, 0, true}, false, floor);
    REQUIRE(records.size() == 1);
    CHECK(records[0].disruption == Disruption{DisruptionKind::mover_failure, 0, true});
}

TEST_CASE("the compared run leaves out the stop of a station that a floor change deleted") {
    auto floor = hall();
    floor.producers.erase(floor.producers.begin());
    const auto records = mirrored_after({DisruptionKind::producer_stop, 0, true}, false, floor);
    REQUIRE(records.size() == 1);
    CHECK(records[0].disruption == Disruption{DisruptionKind::mover_failure, 1, true});
}

TEST_CASE("the compared run leaves out an aisle that closed and opened where a floor change put a wall") {
    auto floor = hall();
    floor.zones.push_back({"wall", {1000, 600}, floor.cell_size});
    const auto records = mirrored_after({DisruptionKind::aisle_block, passage, true}, true, floor);
    REQUIRE(records.size() == 1);
    CHECK(records[0].disruption == Disruption{DisruptionKind::mover_failure, 1, true});
}
