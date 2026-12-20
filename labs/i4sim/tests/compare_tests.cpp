#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/compare.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/showcase.h"
#include "kinetra_lab/side_by_side.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

using i4sim::BlueprintSession;
using i4sim::CompareChoice;
using i4sim::ComparedRun;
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
    kinetra_lab::lockstep(leader.simulation().ticks(), [&] { return run.ticks(); }, [&] { run.step(); });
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

TEST_CASE("two runs of one seed side by side are the same as two separate runs") {
    for (const auto &path : {i4sim::test::showcase_blueprint("junction-crossing"), factory()}) {
        CAPTURE(path.filename().string());
        for (const auto choice :
             {CompareChoice::guarantee, CompareChoice::steering, CompareChoice::safety_stop}) {
            CAPTURE(std::string(i4sim::compare_name(choice)));
            BlueprintSession leader(seed, true, ups);
            REQUIRE(leader.load(path));
            ComparedRun run(leader, choice);
            play(leader, run, uneven_frames(240));
            const auto ticks = leader.simulation().ticks();
            REQUIRE(ticks > 0);
            CHECK(leader.simulation().fingerprint() == separate(path, std::nullopt, ticks).fingerprint());
            CHECK(run.simulation().fingerprint() == separate(path, choice, ticks).fingerprint());
            CHECK(i4sim::compare_value(choice, run.simulation().motion_settings()) !=
                  i4sim::compare_value(choice, leader.simulation().motion_settings()));
            if (choice != CompareChoice::safety_stop)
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

TEST_CASE("each choice turns exactly its own setting the other way") {
    const MotionSettings base;
    for (const auto choice : i4sim::compare_choices) {
        CAPTURE(std::string(i4sim::compare_name(choice)));
        const auto b = i4sim::compared(base, choice);
        const auto changed = [&](CompareChoice which) { return choice == which; };
        CHECK((b.junction_traffic != base.junction_traffic) == changed(CompareChoice::junction_traffic));
        CHECK((b.corridor_traffic != base.corridor_traffic) == changed(CompareChoice::corridor_traffic));
        CHECK((b.predictive_passing != base.predictive_passing) ==
              changed(CompareChoice::predictive_passing));
        CHECK((b.make_way != base.make_way) == changed(CompareChoice::make_way));
        CHECK((b.safety_stop != base.safety_stop) == changed(CompareChoice::safety_stop));
        CHECK((i4sim::guaranteed_avoidance(b) != i4sim::guaranteed_avoidance(base)) ==
              changed(CompareChoice::guarantee));
        CHECK((b.profile != base.profile) ==
              (changed(CompareChoice::steering) || changed(CompareChoice::guarantee)));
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
