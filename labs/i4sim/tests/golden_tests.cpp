#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/event_counts.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/new_default.h"
#include "i4sim/testing/recorder.h"
#include "i4sim/testing/showcase.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <variant>

namespace {
using namespace i4sim;

using i4sim::test::count;
using i4sim::test::fixture_blueprint;
using i4sim::test::Recorder;
using i4sim::test::showcase_blueprint;

MotionSettings coordinated_motion() {
    MotionSettings motion;
    motion.profile = SteeringProfile::reciprocal;
    motion.route_recovery = motion.parking_traffic = motion.junction_traffic = motion.corridor_traffic = true;
    motion.predictive_passing = true;
    return motion;
}

MotionSettings profile_motion(SteeringProfile profile) {
    MotionSettings motion;
    motion.profile = profile;
    return motion;
}

MotionSettings profile_motion(SteeringProfile profile, void (*enable)(MotionSettings &)) {
    auto motion = profile_motion(profile);
    enable(motion);
    return motion;
}

std::filesystem::path catalog_blueprint(std::string_view name) {
    return default_blueprint_directory() / (std::string(name) + ".json");
}

Simulation run_factory(Recorder &recorder, const std::filesystem::path &blueprint, std::uint32_t seed,
                       MotionSettings motion, std::uint64_t ticks) {
    Simulation simulation(load_blueprint(blueprint), seed);
    simulation.configure_motion(motion);
    simulation.run();
    recorder.run(simulation, ticks);
    return simulation;
}

Simulation run_factory_with_events(Recorder &recorder, std::string_view blueprint, std::uint32_t seed,
                                   MotionSettings motion, std::uint64_t ticks) {
    Simulation simulation(load_blueprint(catalog_blueprint(blueprint)), seed);
    simulation.configure_motion(motion);
    simulation.record_events(true);
    simulation.run();
    recorder.run(simulation, ticks);
    return simulation;
}

std::string summary_with_events(const Recorder &recorder, const Simulation &simulation,
                                std::initializer_list<EventKind> kinds) {
    const auto events = simulation.event_log().events();
    std::ostringstream line;
    line << recorder.summary(simulation);
    for (const auto kind : kinds)
        line << ' ' << name(kind) << '=' << count(events, kind);
    line << " events=" << events.size() << " log=" << std::hex << std::setw(16) << std::setfill('0')
         << i4sim::test::event_log_fingerprint(events).value();
    return line.str();
}

Simulation run_pair(Recorder &recorder, std::string_view fixture, MotionSettings motion, Vec2 first_goal,
                    Vec2 second_goal, std::uint64_t ticks) {
    Simulation simulation(load_blueprint(showcase_blueprint(fixture)));
    simulation.set_workload(false);
    simulation.configure_motion(motion);
    REQUIRE_MESSAGE((simulation.move_to(0, first_goal) && simulation.move_to(1, second_goal)),
                    "Traffic fixture goals rejected");
    simulation.run();
    recorder.run(simulation, ticks);
    return simulation;
}

Simulation run_corridor_recovery(Recorder &recorder) {
    auto motion = profile_motion(SteeringProfile::reciprocal);
    auto simulation = run_pair(recorder, "corridor-recovery", motion, {1900, 700}, {300, 700}, 1500);
    simulation.pause();
    motion.corridor_traffic = true;
    simulation.configure_motion(motion);
    simulation.run();
    recorder.run(simulation, 6000);
    return simulation;
}

void check_summary(std::string_view name, const Recorder &recorder, const Simulation &simulation,
                   const std::string &expected) {
    i4sim::test::check_line(name, recorder.summary(simulation), expected);
}
}

TEST_CASE("the factory with default motion reproduces its recorded summary") {
    Recorder recorder;
    const auto simulation =
        run_factory(recorder, fixture_blueprint("test-environment"), 42, MotionSettings{}, 20000);
    check_summary(
        "factory default motion", recorder, simulation,
        "ticks=20000 completed=5 collisions=0 contact_ticks=0 interactions=35 distance_mm=25865.139 "
        "trajectory=cd1b6ca3c8ff3ff3");
}

TEST_CASE(
    "the factory with default motion reproduces its recorded summary over closed aisles and floor changes") {
    Recorder recorder;
    Simulation simulation(load_blueprint(catalog_blueprint("3840x2400")), 5);
    simulation.record_events(true);
    simulation.run();
    const auto edit = [&](auto change) {
        auto draft = std::get<Edit>(open_floor(simulation.blueprint())).floor;
        simulation = changed_floor(simulation, std::get<Edit>(change(draft)).floor);
    };
    for (std::size_t each = 0; each < 6; ++each) {
        recorder.run(simulation, 1200);
        const auto &floor = simulation.floor_plan();
        const auto &grid = floor.grid();
        for (int cell = 0; cell < grid.width() * grid.height(); ++cell)
            if (floor.aisle_origin(cell) && floor.aisle_closed(cell))
                simulation.disrupt({DisruptionKind::aisle_block, std::size_t(cell), false});
        std::size_t closed = 0;
        for (const auto &mover : simulation.fleet().movers) {
            const auto route = mover.route.route();
            if (closed == 3 || !mover.moving() || route.empty())
                continue;
            const int aisle = grid.cell(route.front());
            if (aisle >= 0 && floor.aisle_origin(aisle) && !floor.aisle_closed(aisle))
                closed += simulation.disrupt({DisruptionKind::aisle_block, std::size_t(aisle), true});
        }
        recorder.run(simulation, 800);
        if (each % 3 == 0)
            edit([&](const Blueprint &draft) { return delete_piece(draft, {PieceKind::mover, each}); });
        else if (each % 3 == 1)
            edit([&](const Blueprint &draft) { return resize_floor(draft, 17 + int(each), 10); });
        else
            edit([&](const Blueprint &draft) { return delete_piece(draft, {PieceKind::station, each}); });
    }
    recorder.run(simulation, 4000);
    CHECK(simulation.floor_changes().size() == 6);
    CHECK(simulation.disruptions().size() >= 12);
    i4sim::test::check_line(
        "factory default motion over changes",
        summary_with_events(recorder, simulation, {EventKind::stall_started, EventKind::floor_changed}),
        "ticks=16000 completed=9 collisions=0 contact_ticks=0 interactions=77 "
        "distance_mm=130105.981 trajectory=2d919e860b9f1741 stall_started=19 "
        "floor_changed=6 events=44 log=ca2731230b8a1b18");
}

TEST_CASE("the coordinated factory reproduces its recorded summary" * doctest::test_suite("long")) {
    Recorder recorder;
    const auto simulation =
        run_factory(recorder, fixture_blueprint("test-environment"), 42, coordinated_motion(), 20000);
    check_summary(
        "factory coordinated", recorder, simulation,
        "ticks=20000 completed=5 collisions=0 contact_ticks=0 interactions=35 distance_mm=25399.060 "
        "trajectory=233cefb2525dba2a");
}

TEST_CASE("the coordinated large factory reproduces its recorded summary" * doctest::test_suite("long")) {
    Recorder recorder;
    const auto simulation =
        run_factory(recorder, catalog_blueprint("3840x2400"), 915839214, coordinated_motion(), 12000);
    check_summary(
        "large factory coordinated", recorder, simulation,
        "ticks=12000 completed=8 collisions=0 contact_ticks=0 interactions=61 distance_mm=68358.088 "
        "trajectory=5b9f928d9e5f9fa9");
}

TEST_CASE("the original steering profile reproduces its recorded summary") {
    Recorder recorder;
    const auto simulation = run_factory(recorder, catalog_blueprint("1680x960+"), 7,
                                        profile_motion(SteeringProfile::original), 10000);
    check_summary("original profile", recorder, simulation,
                  "ticks=10000 completed=1 collisions=0 contact_ticks=0 interactions=14 distance_mm=8964.230 "
                  "trajectory=306f45004e3c90f5");
}

TEST_CASE("the junction crossing reproduces its recorded summary") {
    Recorder recorder;
    const auto simulation = run_pair(
        recorder, "junction-crossing",
        profile_motion(SteeringProfile::reciprocal, [](MotionSettings &m) { m.junction_traffic = true; }),
        {1100, 700}, {700, 1100}, 3000);
    check_summary("junction crossing", recorder, simulation,
                  "ticks=3000 completed=0 collisions=0 contact_ticks=0 interactions=0 distance_mm=1604.742 "
                  "trajectory=1134666160b8c9cb");
}

TEST_CASE("corridor passing reproduces its recorded summary") {
    Recorder recorder;
    const auto simulation = run_pair(
        recorder, "corridor-passing",
        profile_motion(SteeringProfile::reciprocal, [](MotionSettings &m) { m.corridor_traffic = true; }),
        {1900, 700}, {300, 700}, 5000);
    check_summary("corridor passing", recorder, simulation,
                  "ticks=5000 completed=0 collisions=0 contact_ticks=0 interactions=0 distance_mm=3894.833 "
                  "trajectory=70704db85cf4460e");
}

TEST_CASE("corridor recovery reproduces its recorded summary") {
    Recorder recorder;
    const auto simulation = run_corridor_recovery(recorder);
    check_summary("corridor recovery", recorder, simulation,
                  "ticks=7500 completed=0 collisions=0 contact_ticks=0 interactions=0 distance_mm=3399.420 "
                  "trajectory=cf2d82d6b76d2c71");
}

TEST_CASE("predictive passing reproduces its recorded summary") {
    Recorder recorder;
    const auto simulation = run_pair(recorder, "predictive-passing",
                                     profile_motion(SteeringProfile::reciprocal,
                                                    [](MotionSettings &m) {
                                                        m.predictive_passing = true;
                                                        m.heatmap = false;
                                                    }),
                                     {1900, 800}, {500, 800}, 5000);
    check_summary("predictive passing", recorder, simulation,
                  "ticks=5000 completed=0 collisions=0 contact_ticks=0 interactions=0 distance_mm=2984.298 "
                  "trajectory=e2ce5c674aa12953");
}

TEST_CASE("a factory whose guarantee drops its hard constraint reproduces its recorded summary, contacts "
          "included") {
    Recorder recorder;
    auto motion = i4sim::test::with_plain_reciprocal();
    motion.speed = 6 * 200;
    motion.acceleration_limit = 6 * 200 * 200;
    motion.horizon = 4.0 / 200;
    motion.geometry.guaranteed_avoidance = true;
    motion.geometry.guarantee_mutation = kinetra::GuaranteeMutation::drop_hard_constraint;
    const auto simulation = run_factory_with_events(recorder, "3840x2400", 2, motion, 16000);
    const auto events = simulation.event_log().events();
    REQUIRE(count(events, EventKind::contact) >= 5);
    REQUIRE(simulation.motion().collisions() == count(events, EventKind::contact));
    REQUIRE(simulation.motion().contact_ticks() > simulation.motion().collisions());
    REQUIRE(simulation.motion().safety_stops() == 0);
    REQUIRE(count(events, EventKind::safety_stop) == 0);
    i4sim::test::check_line(
        "factory without the hard constraint",
        summary_with_events(recorder, simulation, {EventKind::contact, EventKind::stall_started}),
        "ticks=16000 completed=18 collisions=9 contact_ticks=15 interactions=114 distance_mm=128094.713 "
        "trajectory=af588b90b57618e3 contact=9 stall_started=0 events=9 log=3bfe5162a1e9ea03");
}

TEST_CASE("a factory that drives by plans and drops its hard constraint reproduces its recorded summary, "
          "contacts included" *
          doctest::test_suite("long")) {
    Recorder recorder;
    auto motion = i4sim::test::new_default();
    motion.speed = 6 * 200;
    motion.acceleration_limit = 6 * 200 * 200;
    motion.horizon = 4.0 / 200;
    motion.geometry.guarantee_mutation = kinetra::GuaranteeMutation::drop_hard_constraint;
    const auto simulation = run_factory_with_events(recorder, "4320x2400", 3, motion, 16000);
    const auto events = simulation.event_log().events();
    REQUIRE(count(events, EventKind::contact) >= 5);
    REQUIRE(simulation.motion().collisions() == count(events, EventKind::contact));
    REQUIRE(simulation.motion().contact_ticks() > simulation.motion().collisions());
    REQUIRE(simulation.motion().safety_stops() == 0);
    i4sim::test::check_line(
        "factory by plans without the hard constraint",
        summary_with_events(recorder, simulation, {EventKind::contact, EventKind::stall_started}),
        "ticks=16000 completed=22 collisions=10 contact_ticks=15 interactions=161 distance_mm=374013.951 "
        "trajectory=bb45ebda51459fb8 contact=10 stall_started=2 events=14 log=69a42266f5fa73f5");
}

TEST_CASE("a factory under the relief policies reproduces its recorded summary" *
          doctest::test_suite("long")) {
    Recorder recorder;
    auto motion = profile_motion(SteeringProfile::reciprocal);
    motion.route_recovery = motion.make_way = motion.right_of_way = true;
    const auto simulation = run_factory_with_events(recorder, "4320x2400", 139, motion, 12000);
    const auto events = simulation.event_log().events();
    REQUIRE(count(events, EventKind::right_of_way_granted) >= 5);
    REQUIRE(count(events, EventKind::right_of_way_ended) >= 5);
    REQUIRE(count(events, EventKind::make_way_started) >= 1);
    REQUIRE(count(events, EventKind::make_way_ended) >= 1);
    REQUIRE(simulation.motion().collisions() == 0);
    i4sim::test::check_line(
        "factory relief policies",
        summary_with_events(recorder, simulation,
                            {EventKind::right_of_way_granted, EventKind::right_of_way_ended,
                             EventKind::make_way_started, EventKind::make_way_unavailable,
                             EventKind::make_way_ended, EventKind::stall_started, EventKind::safety_stop}),
        "ticks=12000 completed=5 collisions=0 contact_ticks=0 interactions=71 distance_mm=158282.504 "
        "trajectory=730dbc0c4dc0f91a right_of_way_granted=10 right_of_way_ended=9 make_way_started=1 "
        "make_way_unavailable=0 make_way_ended=1 stall_started=21 safety_stop=0 events=63 "
        "log=9cb24447e99a8e93");
}

TEST_CASE("a factory under the relief policies and traffic coordination reproduces its recorded summary" *
          doctest::test_suite("long")) {
    Recorder recorder;
    auto motion = profile_motion(SteeringProfile::reciprocal);
    motion.route_recovery = motion.make_way = motion.right_of_way = true;
    motion.parking_traffic = motion.junction_traffic = motion.corridor_traffic = true;
    const auto simulation = run_factory_with_events(recorder, "4320x2400", 1, motion, 12000);
    REQUIRE(simulation.floor_plan().junction_count() + simulation.floor_plan().corridor_count() > 0);
    const auto events = simulation.event_log().events();
    REQUIRE(count(events, EventKind::right_of_way_granted) >= 5);
    REQUIRE(count(events, EventKind::right_of_way_ended) >= 5);
    i4sim::test::check_line(
        "factory relief policies with traffic",
        summary_with_events(recorder, simulation,
                            {EventKind::right_of_way_granted, EventKind::right_of_way_ended,
                             EventKind::stall_started, EventKind::safety_stop}),
        "ticks=12000 completed=7 collisions=0 contact_ticks=0 interactions=64 distance_mm=151391.836 "
        "trajectory=04f24c848f901c44 right_of_way_granted=10 right_of_way_ended=10 stall_started=27 "
        "safety_stop=0 events=74 log=8c47f3865060cb5f");
}
