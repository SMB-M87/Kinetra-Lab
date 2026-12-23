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
#include <iterator>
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

constexpr unsigned convergence_steps[] = {200, 400, 800, 1600};
constexpr std::size_t first_judged_step = 1;
constexpr double arrival_tolerance_seconds = 0.05;
constexpr float approach_tolerance_mm = 2 * 400.0f / 200;

const std::vector<double> lane_stop_tolerance{0.5, arrival_tolerance_seconds, arrival_tolerance_seconds};

struct Outcome {
    std::string line;
    std::string plans;
    std::vector<double> arrival_seconds;
    float closest_mm{std::numeric_limits<float>::infinity()};
};

using Watch = std::function<void(const Simulation &)>;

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
         << " waiting_mover_s=" << std::fixed << std::setprecision(1) << flow.waiting_by_displacement()
         << std::defaultfloat << " stuck=" << flow.stuck_movers() << " fingerprint=" << std::hex
         << std::setw(16) << std::setfill('0') << fingerprint.value();
    return line.str();
}

Outcome run(const PressureScenario &scenario, SteeringProfile profile, unsigned steps_per_second,
            const NumericsSettings &numerics, const Watch &watch, const GeometrySettings &geometry = {}) {
    Simulation simulation(load_blueprint(std::filesystem::path(KINETRA_I4SIM_TEST_FIXTURE_DIR) /
                                         (std::string(scenario.fixture) + ".json")));
    REQUIRE(simulation.fleet().movers.size() == scenario.goals.size());
    simulation.set_workload(false);
    MotionSettings motion;
    motion.profile = profile;
    motion.predictive_passing = true;
    motion.heatmap = false;
    motion.steps_per_second = steps_per_second;
    motion.numerics = numerics;
    motion.geometry = geometry;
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

using Run = std::function<Outcome(SteeringProfile, unsigned, const NumericsSettings &)>;

void check_line(std::string_view name, const Run &scenario, SteeringProfile profile,
                const std::string &expected) {
    i4sim::test::check_line(name, scenario(profile, convergence_steps[0], {}).line, expected);
}

void check_convergence(std::string_view name, const Run &scenario, SteeringProfile profile,
                       std::vector<double> arrival_tolerance = {arrival_tolerance_seconds},
                       const NumericsSettings &numerics = {},
                       std::optional<float> approach_tolerance = approach_tolerance_mm) {
    std::vector<Outcome> outcomes;
    for (const auto steps : convergence_steps) {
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
    const auto judged = std::next(outcomes.begin(), std::ptrdiff_t(first_judged_step));
    for (auto outcome = judged; outcome != outcomes.end(); ++outcome)
        CHECK(outcome->plans == judged->plans);
    for (std::size_t mover = 0; mover < movers; ++mover) {
        const auto [first, last] =
            std::minmax_element(judged, outcomes.end(), [&](const Outcome &a, const Outcome &b) {
                return a.arrival_seconds[mover] < b.arrival_seconds[mover];
            });
        CHECK_MESSAGE(last->arrival_seconds[mover] - first->arrival_seconds[mover] <=
                          arrival_tolerance[mover],
                      "Mover " << mover << " arrives at different times");
    }
    const auto [nearest, farthest] =
        std::minmax_element(judged, outcomes.end(),
                            [](const Outcome &a, const Outcome &b) { return a.closest_mm < b.closest_mm; });
    if (approach_tolerance)
        CHECK_MESSAGE(farthest->closest_mm - nearest->closest_mm <= *approach_tolerance,
                      "The closest approach differs");
}

bool first_pair_passing(const Simulation &simulation) {
    return simulation.passing().pairs() == 1 && simulation.passing().target(0) &&
           simulation.passing().target(1);
}

Outcome three_oncoming(SteeringProfile profile, unsigned steps_per_second, const NumericsSettings &numerics) {
    bool paired = false;
    auto result =
        run(i4sim::test::three_oncoming_scenario(), profile, steps_per_second, numerics,
            [&](const Simulation &simulation) { paired = paired || first_pair_passing(simulation); });
    CHECK_MESSAGE(paired, "The lone mover never formed a plan with the first oncoming mover");
    return result;
}

Outcome lane_intrusion(SteeringProfile profile, unsigned steps_per_second, const NumericsSettings &numerics) {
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

Outcome lane_stop(SteeringProfile profile, unsigned steps_per_second, const NumericsSettings &numerics) {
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

Outcome simultaneous(SteeringProfile profile, unsigned steps_per_second, const NumericsSettings &numerics) {
    std::size_t most = 0;
    auto result =
        run(i4sim::test::simultaneous_scenario(), profile, steps_per_second, numerics,
            [&](const Simulation &simulation) { most = std::max(most, simulation.passing().pairs()); });
    CHECK_MESSAGE(most == 2, "The two pairs never held passing plans at the same time");
    return result;
}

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
}

TEST_CASE("three oncoming movers under reciprocal steering end with every mover arrived and no contact") {
    check_line(
        "three oncoming", three_oncoming, SteeringProfile::reciprocal,
        "ticks=6000 contacts=0 contact_ticks=0 passing_contacts=0 plans=2 crossings=2 ends=completed:2 "
        "arrived=3/3 waiting_mover_s=0.0 stuck=0 fingerprint=168ab73210881492");
}

TEST_CASE("three oncoming movers under improved steering end with every mover arrived and no contact") {
    check_line(
        "three oncoming", three_oncoming, SteeringProfile::improved,
        "ticks=6000 contacts=0 contact_ticks=0 passing_contacts=0 plans=2 crossings=2 ends=completed:2 "
        "arrived=3/3 waiting_mover_s=0.0 stuck=0 fingerprint=8003aad3e4868380");
}

TEST_CASE(
    "a mover crossing passing lanes under reciprocal steering ends with every mover arrived and no contact") {
    check_line(
        "lane intrusion", lane_intrusion, SteeringProfile::reciprocal,
        "ticks=5000 contacts=0 contact_ticks=0 passing_contacts=0 plans=1 crossings=1 ends=completed:1 "
        "arrived=3/3 waiting_mover_s=1.4 stuck=0 fingerprint=2440ba3d3fb13e34");
}

TEST_CASE(
    "a mover crossing passing lanes under improved steering ends with every mover arrived and no contact") {
    check_line(
        "lane intrusion", lane_intrusion, SteeringProfile::improved,
        "ticks=5000 contacts=0 contact_ticks=0 passing_contacts=0 plans=1 crossings=1 ends=completed:1 "
        "arrived=3/3 waiting_mover_s=1.4 stuck=0 fingerprint=759c8f1ba7535eec");
}

TEST_CASE("a mover stopping on a passing target under reciprocal steering ends with every mover arrived and "
          "no contact") {
    check_line(
        "lane stop", lane_stop, SteeringProfile::reciprocal,
        "ticks=5000 contacts=0 contact_ticks=0 passing_contacts=0 plans=1 crossings=1 ends=obstructed:1 "
        "arrived=3/3 waiting_mover_s=0.7 stuck=0 fingerprint=160e4189d8ae0442");
}

TEST_CASE("a mover stopping on a passing target under improved steering ends with every mover arrived and no "
          "contact") {
    check_line(
        "lane stop", lane_stop, SteeringProfile::improved,
        "ticks=5000 contacts=0 contact_ticks=0 passing_contacts=0 plans=1 crossings=1 ends=obstructed:1 "
        "arrived=3/3 waiting_mover_s=0.3 stuck=0 fingerprint=cf871dc845090400");
}

TEST_CASE(
    "simultaneous passing pairs under reciprocal steering end with every mover arrived and no contact") {
    check_line(
        "simultaneous", simultaneous, SteeringProfile::reciprocal,
        "ticks=5000 contacts=0 contact_ticks=0 passing_contacts=0 plans=2 crossings=2 ends=completed:2 "
        "arrived=4/4 waiting_mover_s=0.0 stuck=0 fingerprint=919dcde9a2fe88c4");
}

TEST_CASE("simultaneous passing pairs under improved steering end with every mover arrived and no contact") {
    check_line(
        "simultaneous", simultaneous, SteeringProfile::improved,
        "ticks=5000 contacts=0 contact_ticks=0 passing_contacts=0 plans=2 crossings=2 ends=completed:2 "
        "arrived=4/4 waiting_mover_s=0.0 stuck=0 fingerprint=46bb65bba497b299");
}

TEST_CASE("a narrow aisle under reciprocal steering ends with every mover arrived and no contact") {
    check_line(
        "narrow aisle", narrow_aisle, SteeringProfile::reciprocal,
        "ticks=6000 contacts=0 contact_ticks=0 passing_contacts=0 plans=1 crossings=1 ends=completed:1 "
        "arrived=2/2 waiting_mover_s=0.2 stuck=0 fingerprint=3c58ca4e4b8dd6af");
}

TEST_CASE("a narrow aisle under improved steering ends with every mover arrived and no contact") {
    check_line(
        "narrow aisle", narrow_aisle, SteeringProfile::improved,
        "ticks=6000 contacts=0 contact_ticks=0 passing_contacts=0 plans=1 crossings=1 ends=completed:1 "
        "arrived=2/2 waiting_mover_s=0.2 stuck=0 fingerprint=334a28bd20552c03");
}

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

TEST_CASE("guaranteed avoidance keeps every pressure scenario free of contact without SAFETY STOP") {
    GeometrySettings geometry;
    geometry.guaranteed_avoidance = true;
    for (const auto &scenario : {i4sim::test::three_oncoming_scenario(),
                                 i4sim::test::lane_intrusion_scenario(), i4sim::test::lane_stop_scenario(),
                                 i4sim::test::simultaneous_scenario(), i4sim::test::narrow_aisle_scenario()})
        for (const unsigned steps : {200u, 800u}) {
            INFO(scenario.fixture << " at " << steps << " steps per second");
            const auto outcome =
                run(scenario, SteeringProfile::reciprocal, steps, {}, [](const Simulation &) {}, geometry);
            CHECK(outcome.line.find(" contact_ticks=0 ") != std::string::npos);
        }
}
