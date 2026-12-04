// Golden summaries that pin the observable i4sim behavior before it is restructured.
//
// Each scenario runs a seeded simulation for a fixed number of ticks and reduces it to
// one line: the totals the HUD and summary export show, plus a 64-bit fingerprint of
// the trajectory, meaning the exact position and velocity bits of every mover after
// every tick and the open products at the end. A behavior-preserving refactor leaves
// every line unchanged. A deliberate behavior change updates the expected lines in the
// same commit and says why in the commit message.
//
// Set KINETRA_PRINT_GOLDEN=1 to print the current line of every scenario, for a
// deliberate update of the expected values below. The run still compares, so a changed
// line also fails its case and shows expected and actual.
//
// Two scenarios pin what the others never show: movers that touch, with SAFETY STOP off, and
// the relief policies RIGHT OF WAY and MAKE WAY. Their line adds the event log (how many
// events of the kinds the scenario is about, and a fingerprint of every event), and each case
// first requires that those events occur: a line cannot pin a run in which its subject never
// happened.
//
// The recorder and its floating-point caveats are in recorder.h, shared with the
// pressure scenarios.
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/event_counts.h"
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

namespace {
using namespace i4sim;

using i4sim::test::count;
using i4sim::test::fixture_blueprint;
using i4sim::test::Recorder;
using i4sim::test::showcase_blueprint;

/// Motion settings with every coordination feature on, on the steering profile they target.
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

/// Motion settings for one steering profile with the features `enable` switches on.
MotionSettings profile_motion(SteeringProfile profile, void (*enable)(MotionSettings &)) {
    auto motion = profile_motion(profile);
    enable(motion);
    return motion;
}

/// Path of `<name>.json` in the catalog copied beside the test executable.
std::filesystem::path catalog_blueprint(std::string_view name) {
    return default_blueprint_directory() / (std::string(name) + ".json");
}

/// Runs a factory blueprint with its automatic workload.
Simulation run_factory(Recorder &recorder, const std::filesystem::path &blueprint, std::uint32_t seed,
                       MotionSettings motion, std::uint64_t ticks) {
    Simulation simulation(load_blueprint(blueprint), seed);
    simulation.configure_motion(motion);
    simulation.run();
    recorder.run(simulation, ticks);
    return simulation;
}

/// Runs a catalog factory with its automatic workload and the event log recorded.
Simulation run_factory_with_events(Recorder &recorder, std::string_view blueprint, std::uint32_t seed,
                                   MotionSettings motion, std::uint64_t ticks) {
    Simulation simulation(load_blueprint(catalog_blueprint(blueprint)), seed);
    simulation.configure_motion(motion);
    simulation.record_events(true);
    simulation.run();
    recorder.run(simulation, ticks);
    return simulation;
}

/// The line of a scenario with a recorded event log: the summary, the number of events of
/// each of `kinds` by name, the number of all events and the fingerprint of the log.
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

/// Sends the two movers of a traffic fixture to manual goals, without workload.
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

/// Lets two movers stall in a corridor without coordination, then enables corridor
/// traffic so recovery has to resolve the deadlock.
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

/// Compares the summary of a finished scenario with `expected`; a mismatch shows both lines.
void check_summary(std::string_view name, const Recorder &recorder, const Simulation &simulation,
                   const std::string &expected) {
    i4sim::test::check_line(name, recorder.summary(simulation), expected);
}
} // namespace

TEST_CASE("the factory with default motion reproduces its recorded summary") {
    Recorder recorder;
    const auto simulation =
        run_factory(recorder, fixture_blueprint("test-environment"), 42, MotionSettings{}, 20000);
    check_summary(
        "factory default motion", recorder, simulation,
        "ticks=20000 completed=5 collisions=0 contact_ticks=0 interactions=35 distance_mm=26391.375 "
        "trajectory=fc9eeedc61ea73ef");
}

TEST_CASE("the coordinated factory reproduces its recorded summary") {
    Recorder recorder;
    const auto simulation =
        run_factory(recorder, fixture_blueprint("test-environment"), 42, coordinated_motion(), 20000);
    check_summary(
        "factory coordinated", recorder, simulation,
        "ticks=20000 completed=5 collisions=0 contact_ticks=0 interactions=35 distance_mm=25399.060 "
        "trajectory=233cefb2525dba2a");
}

TEST_CASE("the coordinated large factory reproduces its recorded summary") {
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

TEST_CASE("the experimental RVO profile reproduces its recorded summary") {
    Recorder recorder;
    const auto simulation = run_factory(recorder, catalog_blueprint("1680x960+"), 7,
                                        profile_motion(SteeringProfile::experimental_rvo), 10000);
    check_summary(
        "experimental rvo profile", recorder, simulation,
        "ticks=10000 completed=1 collisions=0 contact_ticks=0 interactions=13 distance_mm=20986.010 "
        "trajectory=068c5a1168cb0682");
}

TEST_CASE("the improved profile with recovery reproduces its recorded summary") {
    Recorder recorder;
    const auto simulation = run_factory(
        recorder, catalog_blueprint("1680x960+"), 7,
        profile_motion(SteeringProfile::improved, [](MotionSettings &m) { m.route_recovery = true; }), 10000);
    check_summary("improved profile with recovery", recorder, simulation,
                  "ticks=10000 completed=1 collisions=0 contact_ticks=0 interactions=14 distance_mm=8965.976 "
                  "trajectory=93012ce56b4eed98");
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

TEST_CASE("a factory without SAFETY STOP reproduces its recorded summary, contacts included") {
    Recorder recorder;
    // Since #244's last step the default steering keeps movers apart even without SAFETY STOP
    // (seeds 1-40 of this floor touch twice at most), so the scenario steers as the Original
    // profile at six times the speed and acceleration with a four-step horizon, as the bench
    // adapter's mutation test does.
    auto motion = profile_motion(SteeringProfile::original);
    motion.speed = 6 * 200;
    motion.acceleration_limit = 6 * 200 * 200;
    motion.horizon = 4.0 / 200;
    motion.safety_stop = false;
    const auto simulation = run_factory_with_events(recorder, "3840x2400", 2, motion, 16000);
    // The subject: movers touch each other, and nothing stops them short of it.
    const auto events = simulation.event_log().events();
    REQUIRE(count(events, EventKind::contact) >= 5);
    REQUIRE(simulation.motion().collisions() == count(events, EventKind::contact));
    REQUIRE(simulation.motion().contact_ticks() > simulation.motion().collisions());
    REQUIRE(simulation.motion().safety_stops() == 0);
    REQUIRE(count(events, EventKind::safety_stop) == 0);
    i4sim::test::check_line(
        "factory without safety stop",
        summary_with_events(recorder, simulation, {EventKind::contact, EventKind::stall_started}),
        "ticks=16000 completed=18 collisions=78 contact_ticks=82 interactions=114 distance_mm=129654.052 "
        "trajectory=5e66905cdba58460 contact=78 stall_started=0 events=78 log=89865c0e30686650");
}

TEST_CASE("a factory under the relief policies reproduces its recorded summary") {
    Recorder recorder;
    auto motion = profile_motion(SteeringProfile::reciprocal);
    motion.route_recovery = motion.make_way = motion.right_of_way = true;
    // Making way is rare on this floor: seed 139 is one of three seeds in 1-3000 in which a
    // parked mover makes way and is released within 12000 ticks, with five grants of the right
    // of way.
    const auto simulation = run_factory_with_events(recorder, "4320x2400", 139, motion, 12000);
    // The subject: a stalled mover gets the right of way and loses it again, and a parked
    // mover leaves for a refuge and is released.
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

TEST_CASE("a factory under the relief policies and traffic coordination reproduces its recorded summary") {
    Recorder recorder;
    auto motion = profile_motion(SteeringProfile::reciprocal);
    motion.route_recovery = motion.make_way = motion.right_of_way = true;
    motion.parking_traffic = motion.junction_traffic = motion.corridor_traffic = true;
    const auto simulation = run_factory_with_events(recorder, "4320x2400", 1, motion, 12000);
    // The subject: RIGHT OF WAY decides on a floor whose junctions and corridors make the
    // motion tick prepare every route first, so it must decide from the routes of the last
    // tick, before they are followed.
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
