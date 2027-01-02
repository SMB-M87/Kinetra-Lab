#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/compare.h"
#include "i4sim/control/controller_menu.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/floors.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/new_default.h"
#include "i4sim/testing/same_motion.h"
#include "i4sim/testing/showcase.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <sstream>
#include <string>
#include <string_view>

using namespace i4sim;
using i4sim::test::check_same_motion;
using i4sim::test::new_default;

namespace {
MotionSettings named_in_a_file(std::string_view json) {
    return parse_motion_settings(json, "motion");
}

void check_same_runs(const std::filesystem::path &floor, std::string_view json, const MotionSettings &named,
                     std::uint64_t ticks, std::initializer_list<std::uint32_t> seeds = {1, 2, 3}) {
    const auto blueprint = load_blueprint(floor);
    for (const auto seed : seeds) {
        CAPTURE(seed);
        Simulation by_default(blueprint, seed), by_name = by_default;
        by_default.configure_motion(named_in_a_file(json));
        by_name.configure_motion(named);
        by_default.run();
        by_name.run();
        while (by_default.ticks() < ticks) {
            for (int i = 0; i < 20; ++i) {
                by_default.tick();
                by_name.tick();
            }
            REQUIRE(by_default.fingerprint() == by_name.fingerprint());
        }
        CHECK(by_default.fleet_totals().distance > 0);
    }
}

constexpr std::string_view original_alone = R"({"profile": "original"})";

bool shows(ControllerMenu &menu, std::string_view label) {
    return std::ranges::any_of(menu.entries(), [&](const auto &row) { return row.label == label; });
}

void press(ControllerMenu &menu, std::initializer_list<std::string_view> path) {
    for (auto label = path.begin(); label != path.end(); ++label) {
        CAPTURE(std::string(*label));
        if (label + 1 != path.end() && shows(menu, *(label + 1)))
            continue;
        const auto rows = menu.entries();
        const auto row = std::ranges::find(rows, *label, &kinetra::DebugEntry::label);
        REQUIRE(row != rows.end());
        row->action();
    }
}

struct Menu {
    BlueprintSession session{42, false, 200};
    ViewControl view;
    ControllerMenu rows{session, view};
    explicit Menu(const std::filesystem::path &floor) { REQUIRE(session.load(floor)); }
    void choose(std::string_view row, std::string_view value) { press(rows, {"MOTION", row, value}); }
    const MotionSettings &motion() const { return session.simulation().motion_settings(); }
};

std::filesystem::path large_floor(std::string_view name) {
    return test::blueprint_directory() / (std::string(name) + ".json");
}

std::filesystem::path small_floor() {
    return test::blueprint_directory() / "1680x960+.json";
}
}

TEST_CASE("without a named setting test-environment drives bit for bit as the named new default") {
    check_same_runs(test::fixture_blueprint("test-environment"), "{}", new_default(), 6000);
}

TEST_CASE("ORIGINAL named alone drives test-environment bit for bit as with every old setting named") {
    check_same_runs(test::fixture_blueprint("test-environment"), original_alone, test::with_original(), 6000);
}

TEST_CASE("without a named setting 1680x960+ drives bit for bit as the named new default") {
    check_same_runs(small_floor(), "{}", new_default(), 6000);
}

TEST_CASE("ORIGINAL named alone drives 1680x960+ bit for bit as with every old setting named") {
    check_same_runs(small_floor(), original_alone, test::with_original(), 6000);
}

TEST_CASE("without a named setting 3840x2400 drives bit for bit as the named new default") {
    check_same_runs(large_floor("3840x2400"), "{}", new_default(), 2400);
}

TEST_CASE("ORIGINAL named alone drives 3840x2400 bit for bit as with every old setting named") {
    check_same_runs(large_floor("3840x2400"), original_alone, test::with_original(), 6000);
}

TEST_CASE("without a named setting 4320x2400 drives bit for bit as the named new default") {
    check_same_runs(large_floor("4320x2400"), "{}", new_default(), 2000);
}

TEST_CASE("ORIGINAL named alone drives 4320x2400 bit for bit as with every old setting named") {
    check_same_runs(large_floor("4320x2400"), original_alone, test::with_original(), 6000);
}

TEST_CASE("without a named setting 8640x4800 drives bit for bit as the named new default") {
    check_same_runs(large_floor("8640x4800"), "{}", new_default(), 200, {1});
}

TEST_CASE("without a named setting 8640x4800 drives on a second seed as the named new default") {
    check_same_runs(large_floor("8640x4800"), "{}", new_default(), 200, {2});
}

TEST_CASE("ORIGINAL named alone drives 8640x4800 bit for bit as with every old setting named") {
    check_same_runs(large_floor("8640x4800"), original_alone, test::with_original(), 200, {1, 2});
}

TEST_CASE("a file that names no setting, or ORIGINAL alone, has every setting of that default") {
    check_same_motion(MotionSettings{}, new_default());
    check_same_motion(Scenario{}.motion, new_default());
    check_same_motion(named_in_a_file("{}"), new_default());
    check_same_motion(named_in_a_file(R"({"profile": "reciprocal"})"), new_default());
    const auto original = named_in_a_file(original_alone);
    check_same_motion(settings_in_force(original), test::with_original());
    CHECK(bool(original.heatmap));
    CHECK_FALSE(bool(original.parking_traffic));
    CHECK_FALSE(bool(original.make_way));
    CHECK_FALSE(bool(original.departure_check));
    CHECK(WorkAssignment(original.planning.assignment) == WorkAssignment::nearest);
    check_same_motion(named_in_a_file(R"({"pathPlanning": false})"), [] {
        auto motion = test::with_planner_off();
        motion.planning.reservations = true;
        return motion;
    }());
}

TEST_CASE(
    "a value named in a file wins over the default of either profile, and a press of PROFILE keeps it") {
    for (const bool value : {false, true})
        for (const auto profile : {SteeringProfile::reciprocal, SteeringProfile::original}) {
            CAPTURE(value);
            CAPTURE(int(profile));
            const std::string json = value ? "true" : "false";
            const auto motion =
                named_in_a_file(std::string(R"({"profile": ")") + profile_name(profile) +
                                R"(", "heatmap": )" + json + R"(, "parkingTraffic": )" + json +
                                R"(, "makeWay": )" + json + R"(, "departureCheck": )" + json + "}");
            Simulation simulation(load_blueprint(small_floor()), 1);
            simulation.configure_motion(motion);
            const auto check = [&] {
                const auto &now = simulation.motion_settings();
                CHECK(bool(now.heatmap) == value);
                CHECK(bool(now.parking_traffic) == value);
                CHECK(bool(now.make_way) == value);
                CHECK(bool(now.departure_check) == value);
                CHECK(WorkAssignment(now.planning.assignment) == (now.profile == SteeringProfile::original
                                                                      ? WorkAssignment::nearest
                                                                      : WorkAssignment::together));
            };
            check();
            for (const auto next :
                 {SteeringProfile::original, SteeringProfile::reciprocal, SteeringProfile::original}) {
                auto pressed = simulation.motion_settings();
                pressed.profile = next;
                simulation.configure_motion(pressed);
                check();
            }
        }
}

TEST_CASE("a press of PROFILE gives ORIGINAL its own defaults, and the way back those of the new default") {
    Menu menu(small_floor());
    check_same_motion(menu.motion(), new_default());
    menu.choose("PROFILE", "ORIGINAL");
    check_same_motion(settings_in_force(menu.motion()), test::with_original());
    menu.choose("PROFILE", "RECIPROCAL");
    check_same_motion(menu.motion(), new_default());
    menu.choose("PLANNER", "OFF");
    menu.choose("PLANNER", "A*");
    menu.choose("PROFILE", "ORIGINAL");
    check_same_motion(settings_in_force(menu.motion()), test::with_original());
}

TEST_CASE(
    "MAKE WAY, PARKING TRAFFIC and DEPARTURE CHECK chosen by hand stay at a press of PROFILE and back") {
    for (const bool under_original : {false, true})
        for (const int clicks : {1, 2}) {
            CAPTURE(under_original);
            CAPTURE(clicks);
            Menu menu(small_floor());
            if (under_original)
                menu.choose("PROFILE", "ORIGINAL");
            press(menu.rows, {"TRAFFIC"});
            for (int click = 0; click < clicks; ++click)
                for (const auto label : {"MAKE WAY", "PARKING TRAFFIC", "DEPARTURE CHECK"})
                    press(menu.rows, {label});
            const bool chosen = under_original == (clicks == 1);
            const auto check = [&] {
                CHECK(bool(menu.motion().make_way) == chosen);
                CHECK(bool(menu.motion().parking_traffic) == chosen);
                CHECK(bool(menu.motion().departure_check) == chosen);
            };
            check();
            menu.choose("PROFILE", "RECIPROCAL");
            check();
            menu.choose("PROFILE", "ORIGINAL");
            check();
            menu.choose("PROFILE", "RECIPROCAL");
            check();
        }
}

TEST_CASE("a run stored and loaded keeps what differs from its profile's defaults at a press of PROFILE") {
    Simulation simulation(load_blueprint(small_floor()), 1);
    auto motion = new_default();
    motion.make_way = false;
    simulation.configure_motion(motion);
    std::stringstream state;
    store_snapshot(state, simulation);
    auto loaded = restored_snapshot(state);
    check_same_motion(loaded.motion_settings(), motion);
    for (const auto profile : {SteeringProfile::original, SteeringProfile::reciprocal}) {
        auto pressed = loaded.motion_settings();
        pressed.profile = profile;
        loaded.configure_motion(pressed);
        CHECK_FALSE(bool(loaded.motion_settings().make_way));
        CHECK(bool(loaded.motion_settings().parking_traffic) == (profile == SteeringProfile::reciprocal));
    }
}

TEST_CASE("every world a player starts drives by the new default: a floor, an own one, a restart, a change") {
    for (const auto &floor : discover_blueprints(test::blueprint_directory())) {
        CAPTURE(floor.string());
        BlueprintSession session(42, false, 200);
        REQUIRE(session.load(floor));
        check_same_motion(session.simulation().motion_settings(), new_default());
    }
    BlueprintSession session(42, false, 200);
    const auto floor = load_blueprint(small_floor());
    REQUIRE(session.run(floor));
    check_same_motion(session.simulation().motion_settings(), new_default());
    session.restart();
    check_same_motion(session.simulation().motion_settings(), new_default());
    session.toggle_pause();
    session.advance(0.5);
    REQUIRE(session.simulation().ticks() > 0);
    auto smaller = floor;
    smaller.movers.pop_back();
    REQUIRE(session.change_floor(smaller));
    check_same_motion(session.simulation().motion_settings(), new_default());
    REQUIRE(session.set_aside());
    REQUIRE(session.continue_with(floor));
    check_same_motion(session.simulation().motion_settings(), new_default());
}

TEST_CASE("a showcase scene is the new default but for what its file names, the launcher's h-crossing too") {
    const auto scene = [](std::string_view name) {
        BlueprintSession session(42, true, 200);
        REQUIRE(session.load(test::showcase_blueprint(name)));
        return session.simulation().motion_settings();
    };
    auto planner_off = new_default();
    planner_off.path_planning = false;
    auto h_crossing = planner_off;
    h_crossing.horizon = 0.9;
    check_same_motion(scene("h-crossing"), h_crossing);
    check_same_motion(scene("make-way"), new_default());
    auto corridor = planner_off;
    corridor.corridor_traffic = true;
    check_same_motion(scene("corridor-passing"), corridor);
    check_same_motion(scene("corridor-recovery"), corridor);
    auto junction = planner_off;
    junction.junction_traffic = true;
    check_same_motion(scene("junction-crossing"), junction);
    auto passing = planner_off;
    passing.predictive_passing = true;
    check_same_motion(scene("predictive-passing"), passing);
}

TEST_CASE(
    "RESET PARAMETERS gives the new default back after a change of its numbers, and keeps the profile") {
    Menu menu(small_floor());
    const auto step = [&](std::string_view label) {
        const auto rows = menu.rows.entries();
        const auto row = std::ranges::find(rows, label, &kinetra::DebugEntry::label);
        REQUIRE(row != rows.end());
        row->increase();
    };
    press(menu.rows, {"MOTION"});
    for (const auto label : {"SPEED", "FORCE", "HORIZON", "STEP"})
        step(label);
    const auto &motion = menu.motion();
    CHECK(motion.speed > new_default().speed);
    CHECK(motion.acceleration_limit > new_default().acceleration_limit);
    CHECK(motion.horizon > new_default().horizon);
    CHECK(motion.steps_per_second > new_default().steps_per_second);
    press(menu.rows, {"RESET PARAMETERS"});
    check_same_motion(menu.motion(), new_default());
    step("SPEED");
    menu.choose("PROFILE", "ORIGINAL");
    press(menu.rows, {"RESET PARAMETERS"});
    check_same_motion(settings_in_force(menu.motion()), test::with_original());
}

TEST_CASE("COMPARE's STEERING compares the new default with ORIGINAL as it drives by itself, and back") {
    BlueprintSession leader(42, true, 200);
    REQUIRE(leader.load(small_floor()));
    check_same_motion(
        settings_in_force(ComparedRun(leader, CompareChoice::steering).simulation().motion_settings()),
        test::with_original());
    auto original = leader.simulation().motion_settings();
    original.profile = SteeringProfile::original;
    leader.motion_setter().set(original);
    check_same_motion(ComparedRun(leader, CompareChoice::steering).simulation().motion_settings(),
                      new_default());
}
