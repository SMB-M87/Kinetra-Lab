// Metamorphic relations of i4sim on short scenarios (#243, step 11).
//
// Each case runs a pressure scenario on its fixture and on the fixture transformed: turned by
// quarter turns, moved by whole cells (a few, and about 2^20 mm, where a float's step is an
// eighth of a millimeter), or with its movers relabeled. The transformed floor is the same
// factory, so the run must give the transformed outcome: the same passing plans, each mover's
// arrival within 0.05 s (the convergence checks' tolerance, ten default steps) and the closest
// approach within 2 mm, without contact, with every mover at its goal and none stuck. Both runs
// are at the default step, with predictive passing on and heatmap costs off, as in the pressure
// suite.
//
// The relations are not exact: a turned or moved floor rounds otherwise, and a relabeled one
// breaks ties otherwise. A relation that fails beyond its tolerance is a finding; such a case
// is named `finding:` and marked should_fail, with the run that shows it, until a change fixes
// it.
//
// KINETRA_PRINT_GOLDEN=1 prints each scenario's arrivals and closest approach, base and
// transformed.
#include "i4sim/simulation/flow_metrics.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/pressure.h"
#include "i4sim/testing/recorder.h"
#include "i4sim/testing/showcase.h"
#include "i4sim/testing/transform.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iomanip>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace i4sim;
using i4sim::test::FloorTransform;
using i4sim::test::PressureScenario;

/// Steps per second of every run: the default step.
constexpr unsigned steps_per_second = 200;
/// Ticks within which a mover's arrival must agree: 0.05 s, the convergence checks' tolerance.
constexpr std::int64_t arrival_tolerance_ticks = 10;
/// Millimeters within which the closest approach must agree: one default step at top speed.
constexpr float approach_tolerance_mm = 2;
/// Millimeters by which a mover may leave its transformed base position before the report names
/// the tick, for a reader who looks for where two runs part.
constexpr float divergence_mm = 1;

/// About 2^20 mm, rounded up to whole cells of the pressure fixtures (200 mm): 5,243 cells.
/// Floats from 2^20 to 2^21 step by 1/8 mm.
constexpr float far_mm = 1048600;

/// What a run gives the comparison, per mover of the original fixture.
struct Outcome {
    std::string plans;
    /// Per original mover, the tick after which it came to rest on its goal and stayed there;
    /// negative for one not on its goal at the end.
    std::vector<std::int64_t> arrival_ticks;
    float closest_mm{std::numeric_limits<float>::infinity()};
    std::uint64_t contacts{};
    std::size_t arrived{}, stuck{};
    /// Per tick, every original mover's center, on the floor the run ran on.
    std::vector<std::vector<Vec2>> centers;
};

/// Runs `scenario` under `profile` on its fixture transformed by `transform`, each mover sent
/// to its goal transformed alike.
Outcome run(const PressureScenario &scenario, SteeringProfile profile, const FloorTransform &transform) {
    const auto original = load_blueprint(i4sim::test::fixture_blueprint(scenario.fixture));
    REQUIRE(original.movers.size() == scenario.goals.size());
    Simulation simulation(i4sim::test::transformed(original, transform));
    simulation.set_workload(false);
    MotionSettings motion;
    motion.profile = profile;
    motion.predictive_passing = true;
    motion.heatmap = false;
    motion.steps_per_second = steps_per_second;
    simulation.configure_motion(motion);
    const auto movers = original.movers.size();
    // Mover i of the transformed floor is mover original_of[i] of the fixture.
    std::vector<std::size_t> original_of(movers);
    for (std::size_t i = 0; i < movers; ++i)
        original_of[i] = transform.order.empty() ? i : transform.order[i];
    for (std::size_t i = 0; i < movers; ++i)
        REQUIRE_MESSAGE(simulation.move_to(i, i4sim::test::transformed_point(scenario.goals[original_of[i]],
                                                                             original.dimension, transform)),
                        "Goal of mover " << original_of[i] << " rejected");
    simulation.record_events(true);
    simulation.run();
    FlowMetrics flow;
    Outcome result;
    result.arrival_ticks.assign(movers, -1);
    const auto &fleet = simulation.fleet().movers;
    const auto ticks = std::int64_t{scenario.seconds} * steps_per_second;
    for (std::int64_t tick = 1; tick <= ticks; ++tick) {
        simulation.tick();
        flow.observe(simulation);
        auto &centers = result.centers.emplace_back(movers);
        for (std::size_t i = 0; i < movers; ++i) {
            centers[original_of[i]] = fleet[i].body.position;
            auto &arrival = result.arrival_ticks[original_of[i]];
            // A mover that leaves its goal again has not arrived yet.
            if (!i4sim::test::at_goal(fleet[i]))
                arrival = -1;
            else if (arrival < 0)
                arrival = tick;
            for (std::size_t other = i + 1; other < movers; ++other)
                result.closest_mm = std::min(
                    result.closest_mm, kinetra::distance(fleet[i].body.position, fleet[other].body.position));
        }
    }
    result.plans = i4sim::test::plan_summary(simulation.event_log().events());
    result.contacts = simulation.motion().collisions();
    result.arrived = std::size_t(std::count_if(fleet.begin(), fleet.end(), i4sim::test::at_goal));
    result.stuck = flow.stuck_movers();
    return result;
}

/// The arrivals in seconds and the closest approach of `outcome`, for a reader.
std::string describe(const Outcome &outcome) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(3);
    for (const auto tick : outcome.arrival_ticks)
        text << double(tick) / steps_per_second << ' ';
    text << "| " << outcome.closest_mm << " mm | " << outcome.plans << " | contacts " << outcome.contacts
         << " arrived " << outcome.arrived << " stuck " << outcome.stuck;
    return text.str();
}

/// How far a transformed run gets from its base run transformed alike.
struct Divergence {
    /// The largest distance of a mover from its transformed base position, in mm.
    float farthest{};
    /// The first tick at which some mover lies more than divergence_mm from it.
    std::optional<std::size_t> first;
};

Divergence divergence(const Outcome &base, const Outcome &other, Vec2 dimension,
                      const FloorTransform &transform) {
    Divergence result;
    for (std::size_t tick = 0; tick < base.centers.size(); ++tick)
        for (std::size_t mover = 0; mover < base.centers[tick].size(); ++mover) {
            const float apart = kinetra::distance(
                other.centers[tick][mover],
                i4sim::test::transformed_point(base.centers[tick][mover], dimension, transform));
            result.farthest = std::max(result.farthest, apart);
            if (apart > divergence_mm && !result.first)
                result.first = tick + 1;
        }
    return result;
}

std::string describe(const Divergence &divergence) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(3) << "farthest apart " << divergence.farthest << " mm";
    if (divergence.first)
        text << ", more than " << divergence_mm << " mm from tick " << *divergence.first << " ("
             << double(*divergence.first) / steps_per_second << " s)";
    return text.str();
}

/// Requires of `scenario` under `profile` that the run on the floor transformed by `transform`
/// gives the run on the fixture, within the tolerances; with `trajectory_mm`, also that no mover
/// gets farther than that from its transformed base position.
void check_relation(std::string_view name, const PressureScenario &scenario, SteeringProfile profile,
                    const FloorTransform &transform, std::optional<float> trajectory_mm = std::nullopt) {
    const auto base = run(scenario, profile, FloorTransform{});
    const auto other = run(scenario, profile, transform);
    const auto dimension = load_blueprint(i4sim::test::fixture_blueprint(scenario.fixture)).dimension;
    const auto parted = divergence(base, other, dimension, transform);
    std::ostringstream report;
    report << name << " on " << scenario.fixture << " (goals";
    for (const auto goal : scenario.goals)
        report << ' ' << goal.x << ',' << goal.y;
    report << ")\n    base:        " << describe(base) << "\n    transformed: " << describe(other) << "\n    "
           << describe(parted);
    if (i4sim::test::print_lines())
        MESSAGE(report.str());
    INFO(report.str());
    CHECK(other.contacts == 0);
    CHECK(other.arrived == base.arrival_ticks.size());
    CHECK(other.stuck == 0);
    CHECK(other.plans == base.plans);
    for (std::size_t mover = 0; mover < base.arrival_ticks.size(); ++mover)
        CHECK_MESSAGE(std::abs(other.arrival_ticks[mover] - base.arrival_ticks[mover]) <=
                          arrival_tolerance_ticks,
                      "Mover " << mover << " arrives at another time");
    CHECK_MESSAGE(std::abs(other.closest_mm - base.closest_mm) <= approach_tolerance_mm,
                  "The closest approach differs");
    if (trajectory_mm)
        CHECK_MESSAGE(parted.farthest <= *trajectory_mm, "A mover leaves its transformed path");
}

/// Checks the relation `transform` on each of `chosen`.
void check_each(std::string_view name, std::initializer_list<PressureScenario> chosen,
                SteeringProfile profile, const FloorTransform &transform,
                std::optional<float> trajectory_mm = std::nullopt) {
    for (const auto &scenario : chosen)
        check_relation(name, scenario, profile, transform, trajectory_mm);
}

FloorTransform turned(int quarters) {
    return {quarters, {}, {}};
}

FloorTransform moved(Vec2 offset) {
    return {0, offset, {}};
}

FloorTransform reversed(std::size_t movers) {
    return {0, {}, i4sim::test::reversed_order(movers)};
}
} // namespace

TEST_CASE("the blueprint transforms turn, move and relabel a floor") {
    const auto blueprint = load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    SUBCASE("four quarter turns give the floor back") {
        auto turned_floor = blueprint;
        for (int turn = 0; turn < 4; ++turn)
            turned_floor = i4sim::test::transformed(turned_floor, turned(1));
        REQUIRE(turned_floor.movers.size() == blueprint.movers.size());
        for (std::size_t i = 0; i < blueprint.movers.size(); ++i)
            CHECK(turned_floor.movers[i].position == blueprint.movers[i].position);
        for (std::size_t i = 0; i < blueprint.producers.size(); ++i) {
            CHECK(turned_floor.producers[i].position == blueprint.producers[i].position);
            CHECK(turned_floor.producers[i].processing_position ==
                  blueprint.producers[i].processing_position);
        }
        for (std::size_t i = 0; i < blueprint.zones.size(); ++i) {
            CHECK(turned_floor.zones[i].position == blueprint.zones[i].position);
            CHECK(turned_floor.zones[i].dimension == blueprint.zones[i].dimension);
        }
        CHECK(turned_floor.dimension == blueprint.dimension);
    }
    SUBCASE("a quarter turn sends the top-left corner to the top-right") {
        const auto floor = i4sim::test::transformed(blueprint, turned(1));
        CHECK(floor.dimension == Vec2{blueprint.dimension.y, blueprint.dimension.x});
        CHECK(i4sim::test::transformed_point({0, 0}, blueprint.dimension, turned(1)) ==
              Vec2{blueprint.dimension.y, 0});
        const auto size = mover_spec(blueprint.movers[0].model).dimension;
        const auto center = blueprint.movers[0].position + size / 2;
        CHECK(floor.movers[0].position + size / 2 ==
              i4sim::test::transformed_point(center, blueprint.dimension, turned(1)));
    }
    SUBCASE("a move grows the floor and forbids the strips it adds") {
        const auto floor = i4sim::test::transformed(blueprint, moved({480, 240}));
        CHECK(floor.dimension == blueprint.dimension + Vec2{480, 240});
        CHECK(floor.zones.size() == blueprint.zones.size() + 2);
        CHECK(floor.movers[0].position == blueprint.movers[0].position + Vec2{480, 240});
    }
    SUBCASE("a relabeling permutes the movers and nothing else") {
        const auto floor = i4sim::test::transformed(blueprint, reversed(blueprint.movers.size()));
        CHECK(floor.movers.front().id == blueprint.movers.back().id);
        CHECK(floor.movers.back().id == blueprint.movers.front().id);
    }
    SUBCASE("a transform that does not apply is refused") {
        CHECK_THROWS_AS(i4sim::test::transformed(blueprint, turned(4)), std::invalid_argument);
        CHECK_THROWS_AS(i4sim::test::transformed(blueprint, moved({100, 0})), std::invalid_argument);
        CHECK_THROWS_AS(i4sim::test::transformed(blueprint, moved({-240, 0})), std::invalid_argument);
        CHECK_THROWS_AS(i4sim::test::transformed(blueprint, {0, {}, {0, 0}}), std::invalid_argument);
        const auto aisle = load_blueprint(i4sim::test::fixture_blueprint("pressure-narrow-aisle"));
        CHECK_THROWS_AS(i4sim::test::transformed(aisle, turned(1)), std::invalid_argument);
        CHECK_NOTHROW(i4sim::test::transformed(aisle, turned(2)));
    }
    SUBCASE("a shuffled order is a permutation that depends on the seed") {
        const auto first = i4sim::test::shuffled_order(11, 1);
        CHECK(first == i4sim::test::shuffled_order(11, 1));
        CHECK(first != i4sim::test::shuffled_order(11, 2));
        CHECK_NOTHROW(i4sim::test::transformed(blueprint, {0, {}, first}));
    }
}

namespace {
using i4sim::test::lane_intrusion_scenario;
using i4sim::test::lane_stop_scenario;
using i4sim::test::narrow_aisle_scenario;
using i4sim::test::simultaneous_scenario;
using i4sim::test::three_oncoming_scenario;

/// The profiles every relation runs under, as in the pressure suite.
constexpr SteeringProfile profiles[] = {SteeringProfile::reciprocal, SteeringProfile::improved};
} // namespace

// The relations that hold. The narrow aisle has a long mover (APM4350), which cannot turn by a
// quarter, so it takes only the half turn.

TEST_CASE("a quarter turn keeps three oncoming movers and two simultaneous pairs") {
    for (const auto profile : profiles)
        check_each("quarter turn", {three_oncoming_scenario(), simultaneous_scenario()}, profile, turned(1));
}

TEST_CASE("a half turn keeps three oncoming movers, two simultaneous pairs and the narrow aisle") {
    for (const auto profile : profiles)
        check_each("half turn", {three_oncoming_scenario(), simultaneous_scenario(), narrow_aisle_scenario()},
                   profile, turned(2));
}

TEST_CASE("three quarter turns keep every pressure scenario of square movers") {
    for (const auto profile : profiles)
        check_each("three quarter turns",
                   {three_oncoming_scenario(), lane_intrusion_scenario(), lane_stop_scenario(),
                    simultaneous_scenario()},
                   profile, turned(3), divergence_mm);
}

TEST_CASE("a move by five and three cells keeps every pressure scenario") {
    for (const auto profile : profiles)
        check_each("near move",
                   {three_oncoming_scenario(), lane_intrusion_scenario(), lane_stop_scenario(),
                    simultaneous_scenario(), narrow_aisle_scenario()},
                   profile, moved({1000, 600}), divergence_mm);
}

TEST_CASE("a move by 2^20 mm along x keeps every pressure scenario but the lane stop") {
    for (const auto profile : profiles)
        check_each("far move along x",
                   {three_oncoming_scenario(), lane_intrusion_scenario(), simultaneous_scenario(),
                    narrow_aisle_scenario()},
                   profile, moved({far_mm, 0}));
}

TEST_CASE("a move by 2^20 mm along y keeps three oncoming movers and two simultaneous pairs") {
    for (const auto profile : profiles)
        check_each("far move along y", {three_oncoming_scenario(), simultaneous_scenario()}, profile,
                   moved({0, far_mm}));
}

TEST_CASE("movers in reverse order keep every pressure scenario") {
    for (const auto profile : profiles)
        for (const auto &scenario : {three_oncoming_scenario(), lane_intrusion_scenario(),
                                     lane_stop_scenario(), simultaneous_scenario(), narrow_aisle_scenario()})
            check_relation("reverse order", scenario, profile, reversed(scenario.goals.size()),
                           divergence_mm);
}

// Findings: relations that fail beyond their tolerance today. Each is marked should_fail, so
// that the change that fixes it drops the mark. KINETRA_PRINT_GOLDEN=1 and -tc='<name>' replay
// one with its arrivals, closest approach and the tick where the runs part.

TEST_CASE("finding: a quarter or a half turn passes a head-on pair on the other side" *
          doctest::should_fail()) {
    // Three oncoming movers and two simultaneous pairs keep their plans and arrivals, but from
    // the second tick on each pair passes on the side opposite to its base run, turned: its
    // movers lie up to 200 mm, the two mirrored lanes, from their turned base paths. Three
    // quarter turns keep the side. Which side a pair passes on thus depends on the
    // floor's orientation, not on the pair's own headings alone.
    for (const auto profile : profiles)
        for (const int quarters : {1, 2})
            check_each("turned, by path", {three_oncoming_scenario(), simultaneous_scenario()}, profile,
                       turned(quarters), divergence_mm);
}

TEST_CASE("finding: a quarter turn changes how the lane intrusion and lane stop scenarios end" *
          doctest::should_fail()) {
    // The base and three quarter turns agree within a step; a quarter and a half turn agree with
    // each other: the pair passes on the other side (the finding above), so the third mover
    // meets it otherwise. The passing plan of lane intrusion ends obstructed instead of
    // completed, and that of lane stop completed instead of obstructed, arrivals up to 2.2 s
    // apart.
    for (const auto profile : profiles)
        check_each("quarter turn", {lane_intrusion_scenario(), lane_stop_scenario()}, profile, turned(1));
}

TEST_CASE("finding: a half turn changes how the lane intrusion and lane stop scenarios end" *
          doctest::should_fail()) {
    for (const auto profile : profiles)
        check_each("half turn", {lane_intrusion_scenario(), lane_stop_scenario()}, profile, turned(2));
}

TEST_CASE("finding: 2^20 mm from the origin along x, the lane stop scenario arrives late" *
          doctest::should_fail()) {
    // Floats step by 1/8 mm there. Every scenario arrives up to ten steps late; the lane stop
    // arrives 13 (improved) to 51 (reciprocal) steps late.
    for (const auto profile : profiles)
        check_each("far move along x", {lane_stop_scenario()}, profile, moved({far_mm, 0}));
}

TEST_CASE(
    "finding: 2^20 mm from the origin along y, lane intrusion, lane stop and the narrow aisle arrive late" *
    doctest::should_fail()) {
    for (const auto profile : profiles)
        check_each("far move along y",
                   {lane_intrusion_scenario(), lane_stop_scenario(), narrow_aisle_scenario()}, profile,
                   moved({0, far_mm}));
}
