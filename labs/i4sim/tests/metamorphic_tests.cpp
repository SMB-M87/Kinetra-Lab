#include "i4sim/simulation/detail/routing.h"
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

constexpr unsigned steps_per_second = 200;
constexpr std::int64_t arrival_tolerance_ticks = 10;
constexpr float approach_tolerance_mm = 2;
constexpr float divergence_mm = 1;

constexpr float far_mm = 1048600;

struct Outcome {
    std::string plans;
    std::vector<std::int64_t> arrival_ticks;
    float closest_mm{std::numeric_limits<float>::infinity()};
    std::uint64_t contacts{};
    std::size_t arrived{}, stuck{};
    std::vector<std::vector<Vec2>> centers;
};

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

std::string describe(const Outcome &outcome) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(3);
    for (const auto tick : outcome.arrival_ticks)
        text << double(tick) / steps_per_second << ' ';
    text << "| " << outcome.closest_mm << " mm | " << outcome.plans << " | contacts " << outcome.contacts
         << " arrived " << outcome.arrived << " stuck " << outcome.stuck;
    return text.str();
}

struct Divergence {
    float farthest{};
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

void check_each(std::string_view name, std::initializer_list<PressureScenario> chosen,
                SteeringProfile profile, const FloorTransform &transform,
                std::optional<float> trajectory_mm = std::nullopt, const NumericsSettings &numerics = {}) {
    for (const auto &scenario : chosen)
        check_relation(name, scenario, profile, transform, trajectory_mm, numerics);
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
}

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

constexpr SteeringProfile profiles[] = {SteeringProfile::reciprocal, SteeringProfile::improved};
constexpr NumericsSettings ties_by_travel{.route_ties_by_travel = true};
}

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

TEST_CASE("with ties by travel a quarter or a half turn keeps the path of every head-on pair") {
    for (const auto profile : profiles)
        for (const int quarters : {1, 2})
            check_each("turned, by path, ties by travel",
                       {three_oncoming_scenario(), simultaneous_scenario()}, profile, turned(quarters),
                       divergence_mm, ties_by_travel);
}

TEST_CASE("with ties by travel a quarter turn keeps how the lane intrusion and lane stop scenarios end") {
    for (const auto profile : profiles)
        check_each("quarter turn, ties by travel", {lane_intrusion_scenario(), lane_stop_scenario()}, profile,
                   turned(1), std::nullopt, ties_by_travel);
}

TEST_CASE("with ties by travel a half or three quarter turns keep how lane intrusion under Reciprocal and "
          "lane stop end") {
    for (const int quarters : {2, 3}) {
        check_each("turned, ties by travel", {lane_intrusion_scenario()}, SteeringProfile::reciprocal,
                   turned(quarters), std::nullopt, ties_by_travel);
        for (const auto profile : profiles)
            check_each("turned, ties by travel", {lane_stop_scenario()}, profile, turned(quarters),
                       std::nullopt, ties_by_travel);
    }
}

namespace {
constexpr float blocked_goal_mm = 300;

std::vector<Vec2> clearance_route_of(const Simulation &simulation, std::size_t mover, Vec2 goal,
                                     kinetra::RouteTies ties) {
    const auto &movers = simulation.fleet().movers;
    std::vector<const kinetra::Body *> others;
    for (std::size_t i = 0; i < movers.size(); ++i)
        if (i != mover && kinetra::distance(movers[i].body.position, goal) > blocked_goal_mm)
            others.push_back(&movers[i].body);
    return detail::clearance_route(simulation.floor_plan(), movers[mover], goal, others, true, ties);
}
}

TEST_CASE("with ties by travel a route around the movers in a lane turns with the floor") {
    const auto scenario = three_oncoming_scenario();
    const auto blueprint = load_blueprint(i4sim::test::fixture_blueprint(scenario.fixture));
    const Simulation floor(blueprint);
    std::size_t bends = 0;
    for (const int quarters : {1, 2, 3}) {
        const Simulation turned_floor(i4sim::test::transformed(blueprint, turned(quarters)));
        const auto on_turned = [&](Vec2 point) {
            return i4sim::test::transformed_point(point, blueprint.dimension, turned(quarters));
        };
        for (std::size_t mover = 0; mover < scenario.goals.size(); ++mover) {
            CAPTURE(quarters);
            CAPTURE(mover);
            const auto goal = scenario.goals[mover];
            const auto route = clearance_route_of(floor, mover, goal, kinetra::RouteTies::travel);
            const auto other =
                clearance_route_of(turned_floor, mover, on_turned(goal), kinetra::RouteTies::travel);
            REQUIRE_FALSE(route.empty());
            REQUIRE(other.size() == route.size());
            for (std::size_t i = 0; i < route.size(); ++i)
                CHECK(kinetra::distance(other[i], on_turned(route[i])) < 0.01f);
            bends += route.size() - 1;
        }
    }
    CHECK_MESSAGE(bends > 0, "No route goes around a mover");
}

namespace {
constexpr float same_side_mm = 100;

Blueprint lane_into_a_room() {
    Blueprint floor;
    floor.name = "a lane with a side bay into a room with a pillar";
    floor.dimension = {2600, 1000};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    const auto half = mover_spec(Model::apm4220).dimension / 2;
    floor.movers = {{"through", Model::apm4220, Vec2{300, 500} - half},
                    {"parked", Model::apm4220, Vec2{700, 500} - half}};
    floor.zones = {{"north", {0, 0}, {1400, 400}},
                   {"southwest", {0, 600}, {600, 400}},
                   {"bay end", {600, 800}, {200, 200}},
                   {"southeast", {800, 600}, {600, 400}},
                   {"pillar", {1800, 400}, {200, 200}}};
    return floor;
}

struct MakeWayRun {
    std::vector<Vec2> centers;
    bool cleared{};
};

MakeWayRun run_make_way(int quarters, const NumericsSettings &numerics) {
    const auto floor = lane_into_a_room();
    Simulation simulation(i4sim::test::transformed(floor, turned(quarters)));
    simulation.set_workload(false);
    MotionSettings motion;
    motion.profile = SteeringProfile::reciprocal;
    motion.heatmap = false;
    motion.make_way = true;
    motion.numerics = numerics;
    simulation.configure_motion(motion);
    REQUIRE(simulation.move_to(
        0, i4sim::test::transformed_point({2300, 500}, floor.dimension, turned(quarters))));
    simulation.record_events(true);
    simulation.run();
    MakeWayRun result;
    for (int tick = 0; tick < 4000; ++tick) {
        simulation.tick();
        for (const auto &mover : simulation.fleet().movers)
            result.centers.push_back(mover.body.position);
    }
    const auto events = simulation.event_log().events();
    result.cleared = std::any_of(events.begin(), events.end(), [](const SimulationEvent &event) {
        return event.make_way_end == MakeWayEnd::cleared;
    });
    return result;
}
}

TEST_CASE("with ties by travel a mover that another made way for passes a pillar on the turned side") {
    const auto dimension = lane_into_a_room().dimension;
    const auto base = run_make_way(0, ties_by_travel);
    const auto other = run_make_way(2, ties_by_travel);
    REQUIRE(base.cleared);
    REQUIRE(other.cleared);
    REQUIRE(other.centers.size() == base.centers.size());
    float farthest = 0;
    for (std::size_t i = 0; i < base.centers.size(); ++i)
        farthest = std::max(farthest,
                            kinetra::distance(other.centers[i], i4sim::test::transformed_point(
                                                                    base.centers[i], dimension, turned(2))));
    CHECK_MESSAGE(farthest < same_side_mm, "Farthest apart " << farthest << " mm");
}

TEST_CASE("a move by five and three cells keeps every pressure scenario") {
    for (const auto profile : profiles)
        check_each("near move",
                   {three_oncoming_scenario(), lane_intrusion_scenario(), lane_stop_scenario(),
                    simultaneous_scenario(), narrow_aisle_scenario()},
                   profile, moved({1000, 600}), divergence_mm);
}

TEST_CASE("a move by 2^20 mm along x or y keeps every pressure scenario") {
    for (const auto profile : profiles)
        for (const auto offset : {Vec2{far_mm, 0}, Vec2{0, far_mm}})
            check_each("far move",
                       {three_oncoming_scenario(), lane_intrusion_scenario(), lane_stop_scenario(),
                        simultaneous_scenario(), narrow_aisle_scenario()},
                       profile, moved(offset), divergence_mm);
}

TEST_CASE("a moved floor runs bit for bit as the unmoved one") {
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

namespace {
float opaque(float value) {
    volatile float stored = value;
    return stored;
}

std::vector<float> scale_factors() {
    return {opaque(0.25f), opaque(8.f), opaque(1024.f)};
}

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

FlowLimits scaled(FlowLimits limits, float factor) {
    limits.arrival_distance *= factor;
    limits.progress_distance *= factor;
    limits.waiting_distance *= factor;
    return limits;
}

struct ScaledRun {
    std::vector<Vec2> positions, velocities;
    std::vector<SimulationEvent> events;
    std::uint64_t contacts{}, safety_stops{}, completed{};
    std::uint64_t limited{};
    double waiting_seconds{};
    std::size_t stuck{};
};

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
    result.waiting_seconds = flow.waiting_by_displacement();
    result.stuck = flow.stuck_movers();
    return result;
}

bool same_bits(float a, float b) {
    return std::bit_cast<std::uint32_t>(a) == std::bit_cast<std::uint32_t>(b);
}

bool scales(float scaled, float base, float factor) {
    const float squares_subnormal = std::sqrt(std::numeric_limits<float>::min());
    if (std::abs(scaled) < squares_subnormal || std::abs(base) < squares_subnormal)
        return true;
    return same_bits(scaled, base * factor);
}

bool scales_exactly(Vec2 scaled, Vec2 base, float factor) {
    return same_bits(scaled.x, base.x * factor) && same_bits(scaled.y, base.y * factor);
}

std::optional<std::size_t> first_unscaled(std::span<const Vec2> scaled, std::span<const Vec2> base,
                                          float factor, bool velocities = false) {
    for (std::size_t i = 0; i < base.size(); ++i)
        if (velocities ? !scales(scaled[i].x, base[i].x, factor) || !scales(scaled[i].y, base[i].y, factor)
                       : !scales_exactly(scaled[i], base[i], factor))
            return i;
    return std::nullopt;
}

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
        CHECK(other.waiting_seconds == base.waiting_seconds);
        CHECK(other.stuck == base.stuck);
    }
}

void check_pressure_scaling(const MotionSettings &motion) {
    for (const auto &scenario : {three_oncoming_scenario(), lane_intrusion_scenario(), lane_stop_scenario(),
                                 simultaneous_scenario(), narrow_aisle_scenario()})
        check_scaling(scenario.fixture, load_blueprint(i4sim::test::fixture_blueprint(scenario.fixture)),
                      motion, scenario.goals, scenario.seconds);
}

MotionSettings pressure_motion(SteeringProfile profile) {
    MotionSettings motion;
    motion.profile = profile;
    motion.predictive_passing = true;
    motion.heatmap = false;
    return motion;
}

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

}

TEST_CASE("a pressure scenario scaled by a power of two runs bit for bit scaled") {
    for (const auto profile : every_profile)
        check_pressure_scaling(pressure_motion(profile));
}

TEST_CASE("a factory with its workload and every policy, scaled by a power of two, runs bit for bit scaled") {
    const auto blueprint = load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json");
    for (const auto profile : every_profile)
        check_scaling("3840x2400", blueprint, factory_motion(profile), {}, 120);
}

TEST_CASE(
    "finding: with ties by travel a half or three quarter turns change how lane intrusion under Improved "
    "ends (#546)" *
    doctest::should_fail()) {
    for (const int quarters : {2, 3})
        check_each("turned, ties by travel", {lane_intrusion_scenario()}, SteeringProfile::improved,
                   turned(quarters), std::nullopt, ties_by_travel);
}

TEST_CASE("finding: a quarter or a half turn passes a head-on pair on the other side" *
          doctest::should_fail()) {
    for (const auto profile : profiles)
        for (const int quarters : {1, 2})
            check_each("turned, by path", {three_oncoming_scenario(), simultaneous_scenario()}, profile,
                       turned(quarters), divergence_mm);
}

TEST_CASE("finding: a quarter turn changes how the lane intrusion and lane stop scenarios end" *
          doctest::should_fail()) {
    for (const auto profile : profiles)
        check_each("quarter turn", {lane_intrusion_scenario(), lane_stop_scenario()}, profile, turned(1));
}

TEST_CASE("finding: a half turn changes how the lane intrusion and lane stop scenarios end" *
          doctest::should_fail()) {
    for (const auto profile : profiles)
        check_each("half turn", {lane_intrusion_scenario(), lane_stop_scenario()}, profile, turned(2));
}
