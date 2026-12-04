// Predictive passing under pressure: required outcomes since roadmap phase 7.
//
// Each case runs one blueprint fixture with manual goals under one steering profile,
// with predictive passing on and heatmap costs off. It first checks that the situation
// the scenario is about really occurs, then requires the outcome (no contact, every mover
// at its goal, no stuck mover), and finally compares one recorded line: contacts,
// passing plans and how they ended, arrivals, flow, and a fingerprint of trajectory and
// event log. The line pins the exact run, as the golden suite does, so a refactor cannot
// change it unnoticed.
//
// A second case per scenario and profile runs it at 200, 400, 800 and 1600 steps per second
// and requires the same at every step, with the same passing plans, arrival times in seconds
// and a closest approach that agree between the steps: the scenario is the same factory at a
// finer step, so what differs between two steps is an artifact of the step.
//
// KINETRA_PRINT_GOLDEN=1 prints the current lines, as in the golden suite, and the arrival
// times and closest approach of every step.
#include "i4sim/simulation/flow_metrics.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/event_counts.h"
#include "i4sim/testing/pressure.h"
#include "i4sim/testing/recorder.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iomanip>
#include <limits>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace i4sim;

using i4sim::test::at_goal;
using i4sim::test::passing_contacts;
using i4sim::test::plan_summary;
using i4sim::test::PressureScenario;
using i4sim::test::Recorder;

/// The steps per second of the convergence cases: 2, 1, 0.5 and 0.25 mm per step at the top
/// speed. The first is the default step, at which the recorded lines run.
constexpr unsigned convergence_steps[] = {200, 400, 800, 1600};
/// Seconds within which a mover's arrival times at the four steps must agree: ten steps at
/// the default step, 20 mm of travel at the top speed. The scenarios measure 0.034 s at most.
constexpr double arrival_tolerance_seconds = 0.05;
/// Millimeters within which the closest approach at the four steps must agree: what a mover
/// covers in one default step at the top speed. The scenarios measure 0.9 mm at most.
constexpr float approach_tolerance_mm = 2;

/// The arrival tolerances of the lane-stop scenario, per mover. Mover 0 drives around the
/// stopped mover along the edge of its clearance, and when its route is planned again, at
/// 3.87 s, it stands 0.005 to 0.012 mm outside that clearance: the straight line to its goal
/// is free at 0.012 mm (800 steps per second) and not at 0.005 mm (1600), which sends it over
/// two more waypoints and costs it 0.15 s under Improved and 0.3 s under Reciprocal. Half a
/// second still fails when the mover takes another way around the stopped mover or waits.
const std::vector<double> lane_stop_tolerance{0.5, arrival_tolerance_seconds, arrival_tolerance_seconds};

/// What a finished run gives its case.
struct Outcome {
    /// The recorded line, which pins the exact run at the default step.
    std::string line;
    /// The line's part on passing plans: formed, crossed and ended per reason.
    std::string plans;
    /// Per mover, the simulated second at which it came to rest on its goal and stayed there;
    /// negative for a mover that is not on its goal at the end.
    std::vector<double> arrival_seconds;
    /// The smallest distance between the centers of two movers during the run, in mm.
    float closest_mm{std::numeric_limits<float>::infinity()};
};

/// Called after every tick, to observe whether the scenario's situation occurs.
using Watch = std::function<void(const Simulation &)>;

/// Reduces a finished run to its recorded line.
std::string outcome(const Recorder &recorder, const Simulation &simulation, const FlowMetrics &flow) {
    const auto events = simulation.event_log().events();
    auto fingerprint = recorder.trajectory();
    for (const auto &event : events) {
        fingerprint.add(event.tick);
        fingerprint.add(std::uint64_t(event.kind));
        fingerprint.add(event.plan);
        for (std::size_t side = 0; side < 2; ++side) {
            fingerprint.add(std::uint64_t{event.movers[side]});
            fingerprint.add(event.entry[side]);
            fingerprint.add(event.exit[side]);
        }
        fingerprint.add(event.end ? std::uint64_t(*event.end) : ~std::uint64_t{});
        fingerprint.add(std::uint64_t{event.border});
        fingerprint.add(std::uint64_t{event.passing});
    }
    std::size_t arrived = 0;
    for (const auto &mover : simulation.fleet().movers) {
        fingerprint.add(std::uint64_t{mover.moving()});
        arrived += at_goal(mover);
    }
    std::ostringstream line;
    line << "ticks=" << simulation.ticks() << " contacts=" << simulation.motion().collisions()
         << " contact_ticks=" << simulation.motion().contact_ticks()
         << " passing_contacts=" << passing_contacts(events) << ' ' << plan_summary(events)
         << " arrived=" << arrived << '/' << simulation.fleet().movers.size()
         << " waiting_ticks=" << flow.waiting_ticks() << " stuck=" << flow.stuck_movers()
         << " fingerprint=" << std::hex << std::setw(16) << std::setfill('0') << fingerprint.value();
    return line.str();
}

/// Runs `scenario` under `profile` at `steps_per_second` with the numerical foundation's
/// switches `numerics`, requires that it ends without contact, with every mover at its goal
/// and without a stuck mover, and returns its outcome; `watch` sees every tick.
Outcome run(const PressureScenario &scenario, SteeringProfile profile, unsigned steps_per_second,
            const NumericsSettings &numerics, const Watch &watch) {
    Simulation simulation(load_blueprint(std::filesystem::path(__FILE__).parent_path() /
                                         (std::string(scenario.fixture) + ".json")));
    REQUIRE(simulation.fleet().movers.size() == scenario.goals.size());
    simulation.set_workload(false);
    MotionSettings motion;
    motion.profile = profile;
    motion.predictive_passing = true;
    motion.heatmap = false;
    motion.steps_per_second = steps_per_second;
    motion.numerics = numerics;
    simulation.configure_motion(motion);
    for (std::size_t mover = 0; mover < scenario.goals.size(); ++mover)
        REQUIRE_MESSAGE(simulation.move_to(mover, scenario.goals[mover]),
                        "Goal of mover " << mover << " rejected");
    simulation.record_events(true);
    simulation.run();
    Recorder recorder;
    FlowMetrics flow;
    Outcome result;
    const auto &movers = simulation.fleet().movers;
    result.arrival_seconds.assign(movers.size(), -1);
    const auto ticks = std::uint64_t{scenario.seconds} * steps_per_second;
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        recorder.step(simulation);
        flow.observe(simulation);
        watch(simulation);
        for (std::size_t mover = 0; mover < movers.size(); ++mover) {
            // A mover that leaves its goal again has not arrived yet.
            if (!at_goal(movers[mover]))
                result.arrival_seconds[mover] = -1;
            else if (result.arrival_seconds[mover] < 0)
                result.arrival_seconds[mover] = double(tick + 1) / steps_per_second;
            for (std::size_t other = mover + 1; other < movers.size(); ++other)
                result.closest_mm =
                    std::min(result.closest_mm,
                             kinetra::distance(movers[mover].body.position, movers[other].body.position));
        }
    }
    const auto arrived = std::size_t(std::count_if(movers.begin(), movers.end(), at_goal));
    CHECK_MESSAGE(simulation.motion().collisions() == 0, scenario.fixture << ": movers touched");
    CHECK_MESSAGE(arrived == movers.size(), scenario.fixture << ": not every mover arrived");
    CHECK_MESSAGE(flow.stuck_movers() == 0, scenario.fixture << ": a mover was stuck");
    result.line = outcome(recorder, simulation, flow);
    result.plans = plan_summary(simulation.event_log().events());
    return result;
}

/// A scenario of this suite under one profile at a given number of steps per second, with the
/// numerical foundation's switches: it runs, checks that its situation occurs and returns the
/// outcome.
using Run = std::function<Outcome(SteeringProfile, unsigned, const NumericsSettings &)>;

/// Compares the recorded line of `scenario` at the default step with `expected`.
void check_line(std::string_view name, const Run &scenario, SteeringProfile profile,
                const std::string &expected) {
    i4sim::test::check_line(name, scenario(profile, convergence_steps[0], {}).line, expected);
}

/// Runs `scenario` at every step of `convergence_steps` and requires, between the steps, the
/// same passing plans, each mover's arrival within `arrival_tolerance` seconds (one value
/// for every mover, or one per mover) and the closest approach within
/// `approach_tolerance_mm`. The run itself requires no contact, every mover at its goal and
/// no stuck mover at every step. Every step runs with the switches `numerics`; without an
/// approach tolerance the closest approach is reported and not checked.
void check_convergence(std::string_view name, const Run &scenario, SteeringProfile profile,
                       std::vector<double> arrival_tolerance = {arrival_tolerance_seconds},
                       const NumericsSettings &numerics = {},
                       std::optional<float> approach_tolerance = approach_tolerance_mm) {
    std::vector<Outcome> outcomes;
    for (const auto steps : convergence_steps) {
        // Names the step in a failure of the run or of the scenario's own check.
        INFO("At " << steps << " steps per second");
        outcomes.push_back(scenario(profile, steps, numerics));
    }
    const auto movers = outcomes.front().arrival_seconds.size();
    arrival_tolerance.resize(movers, arrival_tolerance.back());
    std::ostringstream report;
    report << std::fixed << std::setprecision(3) << name << ", seconds of arrival per mover and closest mm";
    for (std::size_t step = 0; step < outcomes.size(); ++step) {
        report << "\n    " << convergence_steps[step] << ':';
        for (const auto seconds : outcomes[step].arrival_seconds)
            report << ' ' << seconds;
        report << " | " << outcomes[step].closest_mm;
    }
    if (i4sim::test::print_lines())
        MESSAGE(report.str());
    INFO(report.str());
    for (const auto &outcome : outcomes)
        CHECK(outcome.plans == outcomes.front().plans);
    for (std::size_t mover = 0; mover < movers; ++mover) {
        const auto [first, last] =
            std::minmax_element(outcomes.begin(), outcomes.end(), [&](const Outcome &a, const Outcome &b) {
                return a.arrival_seconds[mover] < b.arrival_seconds[mover];
            });
        CHECK_MESSAGE(last->arrival_seconds[mover] - first->arrival_seconds[mover] <=
                          arrival_tolerance[mover],
                      "Mover " << mover << " arrives at different times");
    }
    const auto [nearest, farthest] =
        std::minmax_element(outcomes.begin(), outcomes.end(),
                            [](const Outcome &a, const Outcome &b) { return a.closest_mm < b.closest_mm; });
    if (approach_tolerance)
        CHECK_MESSAGE(farthest->closest_mm - nearest->closest_mm <= *approach_tolerance,
                      "The closest approach differs");
}

/// True while movers 0 and 1 share a passing plan: they hold the only plan.
bool first_pair_passing(const Simulation &simulation) {
    return simulation.passing().pairs() == 1 && simulation.passing().target(0) &&
           simulation.passing().target(1);
}

/// Mover 0 meets movers 1 and 2, which drive in a column on its line toward it.
Outcome three_oncoming(SteeringProfile profile, unsigned steps_per_second, const NumericsSettings &numerics) {
    bool paired = false;
    auto result =
        run(i4sim::test::three_oncoming_scenario(), profile, steps_per_second, numerics,
            [&](const Simulation &simulation) { paired = paired || first_pair_passing(simulation); });
    CHECK_MESSAGE(paired, "The lone mover never formed a plan with the first oncoming mover");
    return result;
}

/// Movers 0 and 1 pass head-on while mover 2 crosses their path at right angles.
Outcome lane_intrusion(SteeringProfile profile, unsigned steps_per_second, const NumericsSettings &numerics) {
    // Centers closer than 250 mm put the bodies (113 mm squares) within a body width of
    // each other, so the crossing mover is inside the passing lanes.
    float closest = std::numeric_limits<float>::infinity();
    auto result =
        run(i4sim::test::lane_intrusion_scenario(), profile, steps_per_second, numerics,
            [&](const Simulation &simulation) {
                if (!first_pair_passing(simulation))
                    return;
                const auto crossing = simulation.fleet().movers[2].body.position;
                for (std::size_t mover = 0; mover < 2; ++mover)
                    closest = std::min(
                        closest, kinetra::distance(crossing, simulation.fleet().movers[mover].body.position));
            });
    CHECK_MESSAGE(closest < 250, "The crossing mover never came near an active passing pair");
    return result;
}

/// Movers 0 and 1 pass head-on while mover 2 drives to a goal on mover 0's exit target
/// and stops there. The plan's lanes are checked only when it forms, before mover 2
/// arrives; the case is the in-plan contact replayed from the 8640x4800 benchmark.
Outcome lane_stop(SteeringProfile profile, unsigned steps_per_second, const NumericsSettings &numerics) {
    // A center within 130 mm of the target puts the stopping mover's body (113 mm square)
    // on the place mover 0 heads for.
    bool blocked = false;
    auto result =
        run(i4sim::test::lane_stop_scenario(), profile, steps_per_second, numerics,
            [&](const Simulation &simulation) {
                const auto target = simulation.passing().target(0);
                blocked =
                    blocked || (first_pair_passing(simulation) && target &&
                                kinetra::distance(simulation.fleet().movers[2].body.position, *target) < 130);
            });
    CHECK_MESSAGE(blocked, "The stopping mover never stood on an active passing target");
    return result;
}

/// Two head-on pairs on parallel lines 400 mm apart.
Outcome simultaneous(SteeringProfile profile, unsigned steps_per_second, const NumericsSettings &numerics) {
    std::size_t most = 0;
    auto result =
        run(i4sim::test::simultaneous_scenario(), profile, steps_per_second, numerics,
            [&](const Simulation &simulation) { most = std::max(most, simulation.passing().pairs()); });
    CHECK_MESSAGE(most == 2, "The two pairs never held passing plans at the same time");
    return result;
}

/// A short and a long mover meet in a vertical aisle two cells (400 mm) wide, between
/// y = 600 and y = 1600.
Outcome narrow_aisle(SteeringProfile profile, unsigned steps_per_second, const NumericsSettings &numerics) {
    bool met = false;
    auto result = run(i4sim::test::narrow_aisle_scenario(), profile, steps_per_second, numerics,
                      [&](const Simulation &simulation) {
                          const auto inside = [&](std::size_t mover) {
                              const float y = simulation.fleet().movers[mover].body.position.y;
                              return y > 600 && y < 1600;
                          };
                          met = met || (inside(0) && inside(1));
                      });
    CHECK_MESSAGE(met, "The movers were never in the aisle at the same time");
    return result;
}
} // namespace

TEST_CASE("three oncoming movers under reciprocal steering end with every mover arrived and no contact") {
    check_line(
        "three oncoming", three_oncoming, SteeringProfile::reciprocal,
        "ticks=6000 contacts=0 contact_ticks=0 passing_contacts=0 plans=2 crossings=2 ends=completed:2 "
        "arrived=3/3 waiting_ticks=10 stuck=0 fingerprint=168ab73210881492");
}

TEST_CASE("three oncoming movers under improved steering end with every mover arrived and no contact") {
    check_line(
        "three oncoming", three_oncoming, SteeringProfile::improved,
        "ticks=6000 contacts=0 contact_ticks=0 passing_contacts=0 plans=2 crossings=2 ends=completed:2 "
        "arrived=3/3 waiting_ticks=10 stuck=0 fingerprint=7c9f2d3ef5c6ad29");
}

TEST_CASE(
    "a mover crossing passing lanes under reciprocal steering ends with every mover arrived and no contact") {
    check_line(
        "lane intrusion", lane_intrusion, SteeringProfile::reciprocal,
        "ticks=5000 contacts=0 contact_ticks=0 passing_contacts=0 plans=1 crossings=1 ends=completed:1 "
        "arrived=3/3 waiting_ticks=300 stuck=0 fingerprint=2440ba3d3fb13e34");
}

TEST_CASE(
    "a mover crossing passing lanes under improved steering ends with every mover arrived and no contact") {
    check_line(
        "lane intrusion", lane_intrusion, SteeringProfile::improved,
        "ticks=5000 contacts=0 contact_ticks=0 passing_contacts=0 plans=1 crossings=1 ends=completed:1 "
        "arrived=3/3 waiting_ticks=300 stuck=0 fingerprint=4054f543148075e6");
}

TEST_CASE("a mover stopping on a passing target under reciprocal steering ends with every mover arrived and "
          "no contact") {
    check_line(
        "lane stop", lane_stop, SteeringProfile::reciprocal,
        "ticks=5000 contacts=0 contact_ticks=0 passing_contacts=0 plans=1 crossings=1 ends=obstructed:1 "
        "arrived=3/3 waiting_ticks=176 stuck=0 fingerprint=aa2396b3a5b8a0df");
}

TEST_CASE("a mover stopping on a passing target under improved steering ends with every mover arrived and no "
          "contact") {
    check_line(
        "lane stop", lane_stop, SteeringProfile::improved,
        "ticks=5000 contacts=0 contact_ticks=0 passing_contacts=0 plans=1 crossings=1 ends=obstructed:1 "
        "arrived=3/3 waiting_ticks=100 stuck=0 fingerprint=c04d6494697aa106");
}

TEST_CASE(
    "simultaneous passing pairs under reciprocal steering end with every mover arrived and no contact") {
    check_line(
        "simultaneous", simultaneous, SteeringProfile::reciprocal,
        "ticks=5000 contacts=0 contact_ticks=0 passing_contacts=0 plans=2 crossings=2 ends=completed:2 "
        "arrived=4/4 waiting_ticks=8 stuck=0 fingerprint=919dcde9a2fe88c4");
}

TEST_CASE("simultaneous passing pairs under improved steering end with every mover arrived and no contact") {
    check_line(
        "simultaneous", simultaneous, SteeringProfile::improved,
        "ticks=5000 contacts=0 contact_ticks=0 passing_contacts=0 plans=2 crossings=2 ends=completed:2 "
        "arrived=4/4 waiting_ticks=8 stuck=0 fingerprint=186d628e1afd5634");
}

TEST_CASE("a narrow aisle under reciprocal steering ends with every mover arrived and no contact") {
    check_line(
        "narrow aisle", narrow_aisle, SteeringProfile::reciprocal,
        "ticks=6000 contacts=0 contact_ticks=0 passing_contacts=0 plans=1 crossings=1 ends=completed:1 "
        "arrived=2/2 waiting_ticks=48 stuck=0 fingerprint=3c58ca4e4b8dd6af");
}

TEST_CASE("a narrow aisle under improved steering ends with every mover arrived and no contact") {
    check_line(
        "narrow aisle", narrow_aisle, SteeringProfile::improved,
        "ticks=6000 contacts=0 contact_ticks=0 passing_contacts=0 plans=1 crossings=1 ends=completed:1 "
        "arrived=2/2 waiting_ticks=48 stuck=0 fingerprint=1e8604b710fc2f7f");
}

// The same scenarios at 200, 400, 800 and 1600 steps per second. The times a case measured
// when it was written stand in
// https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks.

TEST_CASE("three oncoming movers under reciprocal steering arrive at the same times at every step") {
    check_convergence("three oncoming", three_oncoming, SteeringProfile::reciprocal);
}

TEST_CASE("three oncoming movers under improved steering arrive at the same times at every step") {
    check_convergence("three oncoming", three_oncoming, SteeringProfile::improved);
}

TEST_CASE("a mover crossing passing lanes under reciprocal steering arrives with the pair at the same times "
          "at every step") {
    check_convergence("lane intrusion", lane_intrusion, SteeringProfile::reciprocal);
}

TEST_CASE("a mover crossing passing lanes under improved steering arrives with the pair at the same times "
          "at every step") {
    check_convergence("lane intrusion", lane_intrusion, SteeringProfile::improved);
}

TEST_CASE("a mover stopping on a passing target under reciprocal steering is passed at every step with "
          "arrivals half a second apart at most") {
    check_convergence("lane stop", lane_stop, SteeringProfile::reciprocal, lane_stop_tolerance);
}

TEST_CASE("a mover stopping on a passing target under improved steering is passed at every step with "
          "arrivals half a second apart at most") {
    check_convergence("lane stop", lane_stop, SteeringProfile::improved, lane_stop_tolerance);
}

TEST_CASE("simultaneous passing pairs under reciprocal steering arrive at the same times at every step") {
    check_convergence("simultaneous", simultaneous, SteeringProfile::reciprocal);
}

TEST_CASE("simultaneous passing pairs under improved steering arrive at the same times at every step") {
    check_convergence("simultaneous", simultaneous, SteeringProfile::improved);
}

TEST_CASE(
    "a narrow aisle under reciprocal steering lets both movers arrive at the same times at every step") {
    check_convergence("narrow aisle", narrow_aisle, SteeringProfile::reciprocal);
}

TEST_CASE("a narrow aisle under improved steering lets both movers arrive at the same times at every step") {
    check_convergence("narrow aisle", narrow_aisle, SteeringProfile::improved);
}

// The same step cases with the exact relaxation (#244, step 7): the time constants of seek and
// of Reciprocal's overlap escape relax over a step as the continuous model does, so the
// default step, as long as both, no longer closes a whole gap in one step. Each case requires
// what its counterpart above requires, at the same tolerances, but for Reciprocal's closest
// approach, which is a finding below.

namespace {
/// The numerical foundation's switches with the exact relaxation on.
NumericsSettings exact_relaxation() {
    NumericsSettings numerics;
    numerics.exact_relaxation = true;
    return numerics;
}

/// Every scenario's step case under `profile` with the exact relaxation, the closest approach
/// within `approach_tolerance`, or unchecked without one.
void check_every_convergence_exactly(SteeringProfile profile, std::optional<float> approach_tolerance) {
    const auto numerics = exact_relaxation();
    const std::vector<double> arrival{arrival_tolerance_seconds};
    SUBCASE("three oncoming") {
        check_convergence("three oncoming", three_oncoming, profile, arrival, numerics, approach_tolerance);
    }
    SUBCASE("lane intrusion") {
        check_convergence("lane intrusion", lane_intrusion, profile, arrival, numerics, approach_tolerance);
    }
    SUBCASE("lane stop") {
        check_convergence("lane stop", lane_stop, profile, lane_stop_tolerance, numerics, approach_tolerance);
    }
    SUBCASE("simultaneous") {
        check_convergence("simultaneous", simultaneous, profile, arrival, numerics, approach_tolerance);
    }
    SUBCASE("narrow aisle") {
        check_convergence("narrow aisle", narrow_aisle, profile, arrival, numerics, approach_tolerance);
    }
}
} // namespace

TEST_CASE("with the exact relaxation every scenario under improved steering arrives at the same times at "
          "every step") {
    check_every_convergence_exactly(SteeringProfile::improved, approach_tolerance_mm);
}

TEST_CASE("with the exact relaxation every scenario under reciprocal steering arrives at the same times and "
          "with the same plans at every step") {
    check_every_convergence_exactly(SteeringProfile::reciprocal, std::nullopt);
}

// Finding (#244, step 7): with the exact relaxation, Reciprocal's closest approach converges at
// first order, toward the value the linear relaxation keeps at every step, and errs by more
// than the 2 mm tolerance at the default step: in the three oncoming movers 143.1, 140.3,
// 139.1 and 138.5 mm at 200, 400, 800 and 1600 steps per second (linear: 137.9 at each); in
// the narrow aisle 168.1 to 162.2 mm (linear: 161.5). The pairs pass up to 6 mm wider at the
// default step. Arrivals and plans agree within their tolerances (the case above). Marked
// should_fail until a step of #244 makes the approach converge; drop the mark then.
TEST_CASE("finding: with the exact relaxation reciprocal steering's closest approach differs between steps" *
          doctest::should_fail()) {
    check_every_convergence_exactly(SteeringProfile::reciprocal, approach_tolerance_mm);
}

// The same step cases with SAFETY STOP at the pair time of impact (#244, step 8), alone and with
// the exact relaxation: each pair of movers is cut at the time of impact of its relative move,
// both movers, so a pair stops at the gap at every step.

namespace {
/// Every scenario's step case under `profile` with `numerics`, the closest approach within
/// `approach_tolerance`, or unchecked without one.
void check_every_convergence(SteeringProfile profile, const NumericsSettings &numerics,
                             std::optional<float> approach_tolerance) {
    const std::vector<double> arrival{arrival_tolerance_seconds};
    SUBCASE("three oncoming") {
        check_convergence("three oncoming", three_oncoming, profile, arrival, numerics, approach_tolerance);
    }
    SUBCASE("lane intrusion") {
        check_convergence("lane intrusion", lane_intrusion, profile, arrival, numerics, approach_tolerance);
    }
    SUBCASE("lane stop") {
        check_convergence("lane stop", lane_stop, profile, lane_stop_tolerance, numerics, approach_tolerance);
    }
    SUBCASE("simultaneous") {
        check_convergence("simultaneous", simultaneous, profile, arrival, numerics, approach_tolerance);
    }
    SUBCASE("narrow aisle") {
        check_convergence("narrow aisle", narrow_aisle, profile, arrival, numerics, approach_tolerance);
    }
}

/// The numerical foundation's switches with the pair time of impact on, and with `exact` the
/// exact relaxation too.
NumericsSettings pair_time_of_impact(bool exact) {
    NumericsSettings numerics;
    numerics.pair_time_of_impact = true;
    numerics.exact_relaxation = exact;
    return numerics;
}
} // namespace

TEST_CASE("with the pair time of impact every scenario arrives at the same times at every step") {
    for (const auto profile : {SteeringProfile::improved, SteeringProfile::reciprocal}) {
        CAPTURE(profile);
        check_every_convergence(profile, pair_time_of_impact(false), approach_tolerance_mm);
    }
}

TEST_CASE("with the pair time of impact and the exact relaxation every scenario under improved steering "
          "arrives at the same times at every step") {
    check_every_convergence(SteeringProfile::improved, pair_time_of_impact(true), approach_tolerance_mm);
}

TEST_CASE("with the pair time of impact and the exact relaxation every scenario under reciprocal steering "
          "arrives at the same times and with the same plans at every step") {
    // Its closest approach is the exact relaxation's finding above.
    check_every_convergence(SteeringProfile::reciprocal, pair_time_of_impact(true), std::nullopt);
}

TEST_CASE("the exact relaxation reaches Improved's and Reciprocal's steering") {
    // At the default step both time constants are one step long, where the two relaxations
    // differ most: the run at that step is another run.
    for (const auto profile : {SteeringProfile::reciprocal, SteeringProfile::improved}) {
        CAPTURE(profile);
        CHECK(three_oncoming(profile, convergence_steps[0], {}).line !=
              three_oncoming(profile, convergence_steps[0], exact_relaxation()).line);
    }
}
