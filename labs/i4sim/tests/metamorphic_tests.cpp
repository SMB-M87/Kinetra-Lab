// Metamorphic relations of i4sim on short scenarios (#243, step 11).
//
// Each case runs a pressure scenario on its fixture and on the fixture transformed: turned by
// quarter turns, moved by whole cells (a few, and about 2^20 mm, where a float's step is an
// eighth of a millimeter: a move changes only the floor's origin, as i4sim simulates in floor
// coordinates, so a moved run equals its base bit for bit), or with its movers relabeled. The transformed
// floor is the same factory, so the run must give the transformed outcome: the same passing plans, each
// mover's arrival within 0.05 s (the convergence checks' tolerance, ten default steps) and the closest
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
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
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
/// to its goal transformed alike, with the numerical foundation's switches `numerics`.
Outcome run(const PressureScenario &scenario, SteeringProfile profile, const FloorTransform &transform,
            const NumericsSettings &numerics = {}) {
    const auto original = load_blueprint(i4sim::test::fixture_blueprint(scenario.fixture));
    REQUIRE(original.movers.size() == scenario.goals.size());
    Simulation simulation(i4sim::test::transformed(original, transform));
    simulation.set_workload(false);
    MotionSettings motion;
    motion.profile = profile;
    motion.predictive_passing = true;
    motion.heatmap = false;
    motion.steps_per_second = steps_per_second;
    motion.numerics = numerics;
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
/// gets farther than that from its transformed base position. Both run with `numerics`.
void check_relation(std::string_view name, const PressureScenario &scenario, SteeringProfile profile,
                    const FloorTransform &transform, std::optional<float> trajectory_mm = std::nullopt,
                    const NumericsSettings &numerics = {}) {
    const auto base = run(scenario, profile, FloorTransform{}, numerics);
    const auto other = run(scenario, profile, transform, numerics);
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
    SUBCASE("a move keeps the floor's coordinates and moves its origin") {
        const auto floor = i4sim::test::transformed(blueprint, moved({480, 240}));
        CHECK(floor.origin == blueprint.origin + Vec2{480, 240});
        CHECK(floor.dimension == blueprint.dimension);
        CHECK(floor.zones.size() == blueprint.zones.size());
        CHECK(floor.movers[0].position == blueprint.movers[0].position);
        CHECK(i4sim::test::transformed_point({10, 20}, blueprint.dimension, moved({480, 240})) ==
              Vec2{10, 20});
        const auto both = i4sim::test::transformed(blueprint, {2, {480, 240}, {}});
        CHECK(both.origin == Vec2{480, 240});
        CHECK(both.movers[0].position == i4sim::test::transformed(blueprint, turned(2)).movers[0].position);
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

TEST_CASE("a move by 2^20 mm along x or y keeps every pressure scenario") {
    // #381: before the floor kept its origin, every scenario arrived up to ten steps late along
    // x, and the lane stop, lane intrusion and narrow aisle 13 to 88 steps late.
    for (const auto profile : profiles)
        for (const auto offset : {Vec2{far_mm, 0}, Vec2{0, far_mm}})
            check_each("far move",
                       {three_oncoming_scenario(), lane_intrusion_scenario(), lane_stop_scenario(),
                        simultaneous_scenario(), narrow_aisle_scenario()},
                       profile, moved(offset), divergence_mm);
}

TEST_CASE("a moved floor runs bit for bit as the unmoved one") {
    // A move changes only the floor's origin (Blueprint::origin): i4sim simulates in floor
    // coordinates, so no tick sees it (#381, design D8 of #244).
    for (const auto profile : profiles)
        for (const auto &scenario : {lane_stop_scenario(), narrow_aisle_scenario()})
            for (const auto offset : {Vec2{1000, 600}, Vec2{far_mm, far_mm}}) {
                CAPTURE(profile);
                CAPTURE(scenario.fixture);
                const auto base = run(scenario, profile, FloorTransform{});
                const auto other = run(scenario, profile, moved(offset));
                CHECK(other.centers == base.centers);
                CHECK(other.arrival_ticks == base.arrival_ticks);
                CHECK(other.plans == base.plans);
            }
}

TEST_CASE("movers in reverse order keep every pressure scenario") {
    for (const auto profile : profiles)
        for (const auto &scenario : {three_oncoming_scenario(), lane_intrusion_scenario(),
                                     lane_stop_scenario(), simultaneous_scenario(), narrow_aisle_scenario()})
            check_relation("reverse order", scenario, profile, reversed(scenario.goals.size()),
                           divergence_mm);
}

TEST_CASE("with the pair time of impact movers in reverse order keep every pressure scenario") {
    // SAFETY STOP cuts every pair at once (#244, step 8), so it reads no mover order; the relation
    // holds at the same tolerances as without.
    NumericsSettings numerics;
    numerics.pair_time_of_impact = true;
    for (const auto profile : profiles)
        for (const auto &scenario : {three_oncoming_scenario(), lane_intrusion_scenario(),
                                     lane_stop_scenario(), simultaneous_scenario(), narrow_aisle_scenario()})
            check_relation("reverse order", scenario, profile, reversed(scenario.goals.size()), divergence_mm,
                           numerics);
}

// Power-of-two scaling (#243, step 10, design D13): a floor with every length and speed
// multiplied by 2^k, its blueprint's `length_scale` with them, runs the same factory bit for
// bit: every position and velocity times 2^k, every event the same. Unlike the relations above
// it is exact, since floating point multiplies, adds, divides and takes square roots exactly
// under such a factor. Base and scaled run both run at run time: from literals the compiler
// could compute one beforehand, and Clang fuses a product and a sum otherwise than at run time
// (Kinetra's tests/scaling.h).
namespace {
/// `value`, read back through a volatile, so that the compiler cannot compute at compile time
/// what depends on it.
float opaque(float value) {
    volatile float stored = value;
    return stored;
}

/// The factors each relation runs at, as in Kinetra's scaling suites: down two octaves, up
/// three and up ten.
std::vector<float> scale_factors() {
    return {opaque(0.25f), opaque(8.f), opaque(1024.f)};
}

/// `blueprint` with every length times `factor`: floor, cells, the processing square, every
/// unit's position and every zone, and its `length_scale`, which scales the movers' footprints
/// and the simulation's own lengths.
Blueprint scaled(Blueprint blueprint, float factor) {
    blueprint.dimension = blueprint.dimension * factor;
    blueprint.cell_size = blueprint.cell_size * factor;
    blueprint.mover_max_extent *= factor;
    blueprint.length_scale *= factor;
    for (auto &mover : blueprint.movers)
        mover.position = mover.position * factor;
    for (auto &producer : blueprint.producers) {
        producer.position = producer.position * factor;
        producer.processing_position = producer.processing_position * factor;
    }
    for (auto &zone : blueprint.zones) {
        zone.position = zone.position * factor;
        zone.dimension = zone.dimension * factor;
    }
    return blueprint;
}

/// `limits` with every length and speed times `factor`.
FlowLimits scaled(FlowLimits limits, float factor) {
    limits.waiting_speed *= factor;
    limits.arrival_distance *= factor;
    limits.progress_distance *= factor;
    limits.waiting_distance *= factor;
    return limits;
}

/// A run to compare: every mover's center and velocity per tick, the events and the counts.
struct ScaledRun {
    std::vector<Vec2> positions, velocities;
    std::vector<SimulationEvent> events;
    std::uint64_t contacts{}, safety_stops{}, completed{}, waiting_ticks{};
    /// Reciprocal's movers whose avoidance was limited, summed over the ticks.
    std::uint64_t limited{};
    double waiting_seconds{};
    std::size_t stuck{};
};

/// Runs `blueprint` scaled by `factor` for `seconds` under `motion` with its speed and
/// acceleration scaled alike: with the workload, or each mover sent to its goal of `goals`.
ScaledRun run_scaled(const Blueprint &blueprint, MotionSettings motion, std::span<const Vec2> goals,
                     unsigned seconds, float factor) {
    Simulation simulation(scaled(blueprint, factor), 7);
    simulation.set_workload(goals.empty());
    motion.speed *= factor;
    motion.acceleration_limit *= factor;
    simulation.configure_motion(motion);
    for (std::size_t i = 0; i < goals.size(); ++i)
        REQUIRE(simulation.move_to(i, goals[i] * factor));
    simulation.record_events(true);
    simulation.run();
    FlowMetrics flow(scaled(FlowLimits{}, factor));
    ScaledRun result;
    const auto ticks = std::uint64_t{seconds} * motion.steps_per_second;
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        simulation.tick();
        flow.observe(simulation);
        result.limited += simulation.motion().avoidance_limited();
        for (const auto &m : simulation.fleet().movers) {
            result.positions.push_back(m.body.position);
            result.velocities.push_back(m.body.velocity);
        }
    }
    const auto events = simulation.event_log().events();
    result.events.assign(events.begin(), events.end());
    result.contacts = simulation.motion().collisions();
    result.safety_stops = simulation.motion().safety_stops();
    result.completed = simulation.production().completed();
    result.waiting_ticks = flow.waiting_ticks();
    result.waiting_seconds = flow.waiting_by_displacement();
    result.stuck = flow.stuck_movers();
    return result;
}

/// Whether `a` and `b` have the same bits: unlike ==, it tells -0 from +0.
bool same_bits(float a, float b) {
    return std::bit_cast<std::uint32_t>(a) == std::bit_cast<std::uint32_t>(b);
}

/// Whether `scaled` is `base` times `factor` bit for bit, or one of the two runs holds a value
/// whose square is subnormal there: power-of-two scaling is exact barring subnormals, and
/// length() squares a vector's components. A velocity component that the exact relaxation lets
/// decay by e^-1 per step reaches that range (below 2^-63, the square root of the smallest
/// normal float), where the linear one closed the gap in one step. A velocity that small moves
/// no position of a floor by a bit, and the positions and events are compared without it.
bool scales(float scaled, float base, float factor) {
    const float squares_subnormal = std::sqrt(std::numeric_limits<float>::min());
    if (std::abs(scaled) < squares_subnormal || std::abs(base) < squares_subnormal)
        return true;
    return same_bits(scaled, base * factor);
}

/// Whether every component of `scaled` is `base` times `factor` bit for bit.
bool scales_exactly(Vec2 scaled, Vec2 base, float factor) {
    return same_bits(scaled.x, base.x * factor) && same_bits(scaled.y, base.y * factor);
}

/// The first index at which `scaled` is not `base` times `factor` bit for bit, if any; with
/// `velocities`, a component whose square is subnormal in either run counts as scaled
/// (scales()).
std::optional<std::size_t> first_unscaled(std::span<const Vec2> scaled, std::span<const Vec2> base,
                                          float factor, bool velocities = false) {
    for (std::size_t i = 0; i < base.size(); ++i)
        if (velocities ? !scales(scaled[i].x, base[i].x, factor) || !scales(scaled[i].y, base[i].y, factor)
                       : !scales_exactly(scaled[i], base[i], factor))
            return i;
    return std::nullopt;
}

/// Requires the run of `blueprint` scaled by each factor to be the base run scaled.
void check_scaling(std::string_view label, const Blueprint &blueprint, const MotionSettings &motion,
                   std::span<const Vec2> goals, unsigned seconds) {
    const auto base = run_scaled(blueprint, motion, goals, seconds, opaque(1));
    const auto movers = blueprint.movers.size();
    for (const float factor : scale_factors()) {
        INFO(label << " under " << i4sim::profile_name(motion.profile) << " scaled by " << factor);
        const auto other = run_scaled(blueprint, motion, goals, seconds, factor);
        REQUIRE(other.positions.size() == base.positions.size());
        const auto position = first_unscaled(other.positions, base.positions, factor);
        const auto velocity = first_unscaled(other.velocities, base.velocities, factor, true);
        CHECK_MESSAGE(!position, "Mover " << *position % movers << " leaves its scaled path at tick "
                                          << *position / movers + 1);
        CHECK_MESSAGE(!velocity, "Mover " << *velocity % movers << " leaves its scaled velocity at tick "
                                          << *velocity / movers + 1);
        REQUIRE(other.events.size() == base.events.size());
        for (std::size_t i = 0; i < base.events.size(); ++i) {
            const auto &a = base.events[i];
            const auto &b = other.events[i];
            INFO("Event " << i << " at tick " << a.tick << ": " << name(a.kind));
            CHECK((b.tick == a.tick && b.kind == a.kind && b.plan == a.plan && b.movers == a.movers &&
                   b.end == a.end && b.border == a.border && b.passing == a.passing &&
                   b.make_way_end == a.make_way_end));
            for (std::size_t side = 0; side < 2; ++side) {
                CHECK(!first_unscaled(std::span(&b.entry[side], 1), std::span(&a.entry[side], 1), factor));
                CHECK(!first_unscaled(std::span(&b.exit[side], 1), std::span(&a.exit[side], 1), factor));
            }
        }
        CHECK(other.contacts == base.contacts);
        CHECK(other.safety_stops == base.safety_stops);
        CHECK(other.limited == base.limited);
        CHECK(other.completed == base.completed);
        CHECK(other.waiting_ticks == base.waiting_ticks);
        CHECK(other.waiting_seconds == base.waiting_seconds);
        CHECK(other.stuck == base.stuck);
    }
}

/// The pressure scenarios with their goals, under `motion`.
void check_pressure_scaling(const MotionSettings &motion) {
    for (const auto &scenario : {three_oncoming_scenario(), lane_intrusion_scenario(), lane_stop_scenario(),
                                 simultaneous_scenario(), narrow_aisle_scenario()})
        check_scaling(scenario.fixture, load_blueprint(i4sim::test::fixture_blueprint(scenario.fixture)),
                      motion, scenario.goals, scenario.seconds);
}

/// `profile` with predictive passing and heatmap costs as in the pressure suite.
MotionSettings pressure_motion(SteeringProfile profile) {
    MotionSettings motion;
    motion.profile = profile;
    motion.predictive_passing = true;
    motion.heatmap = false;
    return motion;
}

/// `profile` with every traffic and relief policy on, for a factory with its workload.
MotionSettings factory_motion(SteeringProfile profile) {
    MotionSettings motion;
    motion.profile = profile;
    motion.route_recovery = motion.parking_traffic = motion.junction_traffic = motion.corridor_traffic = true;
    motion.make_way = motion.departure_check = motion.right_of_way = true;
    motion.predictive_passing =
        profile == SteeringProfile::improved || profile == SteeringProfile::reciprocal;
    return motion;
}

constexpr SteeringProfile every_profile[] = {SteeringProfile::improved, SteeringProfile::original,
                                             SteeringProfile::experimental_rvo, SteeringProfile::reciprocal};

/// `motion` with the numerical foundation's relative rounding guards (#244, step 4): no guard
/// is scaled with the floor any more, each is derived from the magnitudes it compares.
MotionSettings relative_guards(MotionSettings motion) {
    motion.numerics.relative_guards = true;
    return motion;
}

/// `motion` with the exact relaxation (#244, step 7): a time constant relaxes over a step as
/// the continuous model does. The factor depends on times only, so scaling keeps holding.
MotionSettings exact_relaxation(MotionSettings motion) {
    motion.numerics.exact_relaxation = true;
    return motion;
}

/// `motion` with SAFETY STOP at the pair time of impact (#244, step 8).
MotionSettings pair_time_of_impact(MotionSettings motion) {
    motion.numerics.pair_time_of_impact = true;
    return motion;
}

/// `motion` with SAFETY STOP's flush exit at touch (kinetra::FlushExit::at_touch).
MotionSettings flush_exit_at_touch(MotionSettings motion) {
    motion.numerics.flush_exit_at_touch = true;
    return motion;
}

/// `motion` with the pair time of impact and a receding mover keeping its move (#244, step 8).
MotionSettings receding_keeps_move(MotionSettings motion) {
    motion = pair_time_of_impact(motion);
    motion.numerics.receding_keeps_move = true;
    return motion;
}
} // namespace

TEST_CASE("a pressure scenario scaled by a power of two runs bit for bit scaled") {
    for (const auto profile : every_profile)
        check_pressure_scaling(pressure_motion(profile));
}

TEST_CASE("a factory with its workload and every policy, scaled by a power of two, runs bit for bit scaled") {
    const auto blueprint = load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json");
    for (const auto profile : every_profile)
        check_scaling("3840x2400", blueprint, factory_motion(profile), {}, 120);
}

TEST_CASE("with relative rounding guards, unscaled, a scaled pressure scenario runs bit for bit scaled") {
    for (const auto profile : every_profile)
        check_pressure_scaling(relative_guards(pressure_motion(profile)));
}

TEST_CASE("with the exact relaxation a scaled pressure scenario runs bit for bit scaled") {
    for (const auto profile : every_profile)
        check_pressure_scaling(exact_relaxation(pressure_motion(profile)));
}

TEST_CASE("with the pair time of impact a scaled pressure scenario runs bit for bit scaled") {
    for (const auto profile : every_profile)
        check_pressure_scaling(pair_time_of_impact(pressure_motion(profile)));
}

TEST_CASE("with a receding mover keeping its move a scaled pressure scenario runs bit for bit scaled") {
    for (const auto profile : every_profile)
        check_pressure_scaling(receding_keeps_move(pressure_motion(profile)));
}

TEST_CASE("with the flush exit at touch a scaled pressure scenario runs bit for bit scaled") {
    for (const auto profile : every_profile)
        check_pressure_scaling(flush_exit_at_touch(pressure_motion(profile)));
}

TEST_CASE("with relative rounding guards, unscaled, a scaled factory runs bit for bit scaled") {
    const auto blueprint = load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json");
    for (const auto profile : every_profile)
        check_scaling("3840x2400 with relative guards", blueprint, relative_guards(factory_motion(profile)),
                      {}, 120);
}

TEST_CASE("with the exact relaxation a scaled factory runs bit for bit scaled") {
    const auto blueprint = load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json");
    for (const auto profile : every_profile)
        check_scaling("3840x2400 with the exact relaxation", blueprint,
                      exact_relaxation(factory_motion(profile)), {}, 120);
}

TEST_CASE("with the flush exit at touch a scaled factory runs bit for bit scaled") {
    // Sequential and at the pair time of impact, with absolute and with relative guards.
    const auto blueprint = load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json");
    for (const auto profile : every_profile) {
        check_scaling("3840x2400 with the flush exit at touch", blueprint,
                      flush_exit_at_touch(factory_motion(profile)), {}, 120);
        check_scaling(
            "3840x2400 with the flush exit at touch, the pair time of impact and relative guards", blueprint,
            relative_guards(flush_exit_at_touch(pair_time_of_impact(factory_motion(profile)))), {}, 120);
    }
}

TEST_CASE("with a receding mover keeping its move a scaled factory runs bit for bit scaled") {
    // The cut behind a receding mover's end adds its move to its center, which a power of two
    // scales exactly too.
    const auto blueprint = load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json");
    for (const auto profile : every_profile) {
        check_scaling("3840x2400 with a receding mover keeping its move", blueprint,
                      receding_keeps_move(factory_motion(profile)), {}, 120);
        check_scaling("3840x2400 with a receding mover keeping its move and relative guards", blueprint,
                      relative_guards(receding_keeps_move(factory_motion(profile))), {}, 120);
    }
}

TEST_CASE("with the pair time of impact a scaled factory runs bit for bit scaled") {
    // Kinetra's pair time of impact scales by a power of two bit for bit, with the flush scaled as
    // a length or, with relative rounding guards, derived from the centers.
    const auto blueprint = load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json");
    for (const auto profile : every_profile) {
        check_scaling("3840x2400 with the pair time of impact", blueprint,
                      pair_time_of_impact(factory_motion(profile)), {}, 120);
        check_scaling("3840x2400 with the pair time of impact and relative guards", blueprint,
                      relative_guards(pair_time_of_impact(factory_motion(profile))), {}, 120);
    }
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
