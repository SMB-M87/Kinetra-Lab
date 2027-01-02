#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/planning.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/flow_metrics.h"
#include "i4sim/simulation/planning_metrics.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/policy_work.h"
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
#include <map>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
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

MotionSettings pressure_run(SteeringProfile profile, const NumericsSettings &numerics = {}) {
    MotionSettings motion;
    motion.profile = profile;
    motion.predictive_passing = true;
    motion.heatmap = false;
    motion.steps_per_second = steps_per_second;
    motion.numerics = numerics;
    return motion;
}

Outcome run(const PressureScenario &scenario, const MotionSettings &motion, const FloorTransform &transform) {
    const auto original = load_blueprint(i4sim::test::fixture_blueprint(scenario.fixture));
    REQUIRE(original.movers.size() == scenario.goals.size());
    Simulation simulation(i4sim::test::transformed(original, transform));
    simulation.set_workload(false);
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

void check_relation(std::string_view name, const PressureScenario &scenario, const MotionSettings &motion,
                    const FloorTransform &transform, std::optional<float> trajectory_mm = std::nullopt) {
    const auto base = run(scenario, motion, FloorTransform{});
    const auto other = run(scenario, motion, transform);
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
                const MotionSettings &motion, const FloorTransform &transform,
                std::optional<float> trajectory_mm = std::nullopt) {
    for (const auto &scenario : chosen)
        check_relation(name, scenario, motion, transform, trajectory_mm);
}

void check_each(std::string_view name, std::initializer_list<PressureScenario> chosen,
                SteeringProfile profile, const FloorTransform &transform,
                std::optional<float> trajectory_mm = std::nullopt, const NumericsSettings &numerics = {}) {
    check_each(name, chosen, pressure_run(profile, numerics), transform, trajectory_mm);
}

MotionSettings plain_pressure_run() {
    auto motion = i4sim::test::with_plain_reciprocal();
    motion.predictive_passing = true;
    motion.heatmap = false;
    return motion;
}

MotionSettings passing_with_planner_off() {
    auto motion = i4sim::test::with_planner_off();
    motion.predictive_passing = true;
    return motion;
}

void check_each_passing(std::string_view name, std::initializer_list<PressureScenario> chosen,
                        const FloorTransform &transform, float trajectory_mm) {
    for (const auto &scenario : chosen) {
        CHECK_MESSAGE(
            !run(scenario, passing_with_planner_off(), FloorTransform{}).plans.starts_with("plans=0 "),
            scenario.fixture << ": no passing plan formed");
        check_relation(name, scenario, passing_with_planner_off(), transform, trajectory_mm);
    }
}

void check_each_with_and_without_path_planning(std::string_view name,
                                               std::initializer_list<PressureScenario> chosen,
                                               const FloorTransform &transform, float trajectory_mm) {
    check_each(name, chosen, plain_pressure_run(), transform, trajectory_mm);
    check_each_passing(name, chosen, transform, trajectory_mm);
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
    SUBCASE("shifted starts depend on the seed alone and lie at most as far as asked") {
        const auto shifted = i4sim::test::with_shifted_starts(blueprint, 0.02f, 1);
        REQUIRE(shifted.movers.size() == blueprint.movers.size());
        for (std::size_t i = 0; i < blueprint.movers.size(); ++i) {
            CHECK(shifted.movers[i].position != blueprint.movers[i].position);
            CHECK(kinetra::distance(shifted.movers[i].position, blueprint.movers[i].position) <= 0.02f);
        }
        CHECK(shifted == i4sim::test::with_shifted_starts(blueprint, 0.02f, 1));
        CHECK(shifted.movers != i4sim::test::with_shifted_starts(blueprint, 0.02f, 2).movers);
        auto back = shifted;
        back.movers = blueprint.movers;
        CHECK(back == blueprint);
    }
    SUBCASE("a floor whose starts have no room for a shift is refused") {
        const auto refused = [&](const Blueprint &floor) {
            CHECK_THROWS_AS(i4sim::test::with_shifted_starts(floor, 0.02f, 1), std::invalid_argument);
        };
        const auto size = mover_spec(blueprint.movers[0].model).dimension;
        auto pair = blueprint;
        pair.movers = {blueprint.movers[0], blueprint.movers[0]};
        pair.movers[1].position.x += size.x + 2.03f;
        refused(pair);
        pair.movers[1].position.x += 0.02f;
        CHECK_NOTHROW(i4sim::test::with_shifted_starts(pair, 0.02f, 1));
        auto edge = blueprint;
        edge.movers[0].position.y = 0.01f;
        refused(edge);
        auto wall = blueprint;
        wall.zones.push_back({"beside", blueprint.movers[0].position - Vec2{12, 0}, {10, 10}});
        refused(wall);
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

constexpr NumericsSettings ties_by_travel{.route_ties_by_travel = true};
}

TEST_CASE("a quarter turn keeps three oncoming movers and two simultaneous pairs") {
    check_each("quarter turn", {three_oncoming_scenario(), simultaneous_scenario()}, plain_pressure_run(),
               turned(1));
}

TEST_CASE("a half turn keeps three oncoming movers, two simultaneous pairs and the narrow aisle") {
    check_each("half turn", {three_oncoming_scenario(), simultaneous_scenario(), narrow_aisle_scenario()},
               plain_pressure_run(), turned(2));
}

TEST_CASE("three quarter turns keep every pressure scenario of square movers") {
    check_each_with_and_without_path_planning(
        "three quarter turns",
        {three_oncoming_scenario(), lane_intrusion_scenario(), lane_stop_scenario(), simultaneous_scenario()},
        turned(3), divergence_mm);
}

TEST_CASE("with ties by travel a quarter or a half turn keeps the path of every head-on pair") {
    for (const int quarters : {1, 2})
        check_each("turned, by path, ties by travel", {three_oncoming_scenario(), simultaneous_scenario()},
                   SteeringProfile::reciprocal, turned(quarters), divergence_mm, ties_by_travel);
}

TEST_CASE("with ties by travel a quarter turn keeps how the lane intrusion and lane stop scenarios end") {
    check_each("quarter turn, ties by travel", {lane_intrusion_scenario(), lane_stop_scenario()},
               SteeringProfile::reciprocal, turned(1), std::nullopt, ties_by_travel);
}

TEST_CASE("with ties by travel a half or three quarter turns keep how lane intrusion under Reciprocal and "
          "lane stop end") {
    for (const int quarters : {2, 3}) {
        check_each("turned, ties by travel", {lane_intrusion_scenario()}, SteeringProfile::reciprocal,
                   turned(quarters), std::nullopt, ties_by_travel);
        check_each("turned, ties by travel", {lane_stop_scenario()}, SteeringProfile::reciprocal,
                   turned(quarters), std::nullopt, ties_by_travel);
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

namespace {
Vec2 on_turned_floor(Vec2 point, const Blueprint &floor, int quarters) {
    return i4sim::test::transformed_point(point, floor.dimension, turned(quarters));
}

Vec2 corner_of(Vec2 center) {
    return center - mover_spec(Model::apm4220).dimension / 2;
}

Blueprint two_cell_lane_into_a_room() {
    Blueprint floor;
    floor.name = "a room with a lane two cells wide";
    floor.dimension = {1000, 600};
    floor.cell_size = {100, 100};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.zones = {{"above the lane", {600, 0}, {400, 200}}, {"below the lane", {600, 400}, {400, 200}}};
    return floor;
}

Simulation with_ties(const Blueprint &floor, bool by_travel) {
    Simulation simulation(floor);
    simulation.set_workload(false);
    auto motion = simulation.motion_settings();
    motion.numerics.route_ties_by_travel = by_travel;
    simulation.configure_motion(motion);
    return simulation;
}

class ParkedFloor {
  public:
    explicit ParkedFloor(const Blueprint &blueprint) : floor_(blueprint), traffic_(floor_) {
        fleet_.movers = Simulation(blueprint).fleet().movers;
        fleet_.progress.resize(fleet_.movers.size());
        for (const auto &m : fleet_.movers)
            fleet_.max_half = {std::max(fleet_.max_half.x, m.body.half_extents.x),
                               std::max(fleet_.max_half.y, m.body.half_extents.y)};
        MotionSettings motion;
        motion.numerics = ties_by_travel;
        step_ = detail::per_tick_settings(motion);
    }
    void weigh_movers() { floor_.update_heatmap(fleet_.movers, true, kinetra::RouteTies::travel); }
    float weight_at(Vec2 position) const { return floor_.grid().weight(floor_.grid().cell(position)); }
    Vec2 waiting_place(std::size_t mover, Vec2 from, Vec2 target, bool carrying_far_from_home = false) {
        fleet_.enclosed.assign(fleet_.movers.size(), false);
        fleet_.enclosed[mover] = carrying_far_from_home;
        auto &m = fleet_.movers[mover];
        const auto before = m;
        m.body.position = from;
        if (carrying_far_from_home)
            m.product = 1;
        const detail::Goals goals{floor_, fleet_, traffic_, passing_, log_, step_, 0};
        const auto place = goals.holding_position(m, target);
        m = before;
        return place;
    }

    std::vector<Vec2> route_past_a_lasting_seal(Vec2 goal) {
        auto step = step_;
        step.settings.planning.wait_for_graph = true;
        detail::MakeWay make_way;
        kinetra::WaitForGraph graph(fleet_.movers.size());
        graph.add_wait(0, 1);
        detail::Goals goals{floor_, fleet_, traffic_, passing_, log_, step, 0};
        goals.set(fleet_.movers[0], goal);
        for (; goals.tick <= step.wait_retry; ++goals.tick) {
            make_way.observe(goals, graph, {});
            make_way.update(goals, {}, {}, detail::StallDetector(fleet_.movers.size()));
        }
        const auto route = fleet_.movers[0].route.route();
        return {route.begin(), route.end()};
    }

  private:
    detail::FloorPlan floor_;
    detail::Fleet fleet_;
    detail::Traffic traffic_;
    detail::PredictivePassing passing_;
    detail::EventLog log_;
    detail::PerTickSettings step_;
};

Vec2 waiting_place(const Blueprint &blueprint, std::size_t mover, Vec2 from, Vec2 target,
                   bool carrying_far_from_home = false) {
    return ParkedFloor(blueprint).waiting_place(mover, from, target, carrying_far_from_home);
}
}

TEST_CASE("with ties by travel a manual goal is accepted wherever a route leads, on every turned floor") {
    auto lane = two_cell_lane_into_a_room();
    const Vec2 start{700, 300}, goal{900, 300};
    lane.movers = {{"mover", Model::apm4220, corner_of(start)}};
    for (const int quarters : {0, 1, 2, 3}) {
        CAPTURE(quarters);
        const auto floor = i4sim::test::transformed(lane, turned(quarters));
        const auto target = on_turned_floor(goal, lane, quarters);
        CHECK(with_ties(floor, false).move_to(0, target).rejection == GoalRejection::unreachable);
        auto simulation = with_ties(floor, true);
        REQUIRE(simulation.move_to(0, target));
        const auto &mover = simulation.fleet().movers[0];
        CHECK(mover.lifecycle == MoverLifecycle::moving);
        simulation.run();
        for (int tick = 0; tick < 2000; ++tick)
            simulation.tick();
        CHECK(i4sim::test::at_goal(mover));
        CHECK(kinetra::distance(mover.body.position, target) < 1);
    }
}

TEST_CASE("with ties by travel a mover waits at the turned place on every turned floor") {
    auto floor = two_cell_lane_into_a_room();
    SUBCASE("its parking place, two cells into the lane") {
        const Vec2 parking{800, 300}, from{600, 300}, target{250, 260};
        floor.movers = {{"waiting", Model::apm4220, corner_of(parking)}};
        for (const int quarters : {0, 1, 2, 3}) {
            CAPTURE(quarters);
            const auto place = waiting_place(i4sim::test::transformed(floor, turned(quarters)), 0,
                                             on_turned_floor(from, floor, quarters),
                                             on_turned_floor(target, floor, quarters));
            CHECK(kinetra::distance(place, on_turned_floor(parking, floor, quarters)) < 0.01f);
        }
    }
    SUBCASE("the free cell nearest its goal, when its parking place is out of reach") {
        const Vec2 parking{900, 300}, from{600, 300}, target{250, 260}, nearest{250, 450};
        floor.movers = {{"waiting", Model::apm4220, corner_of(parking)},
                        {"at the goal", Model::apm4220, corner_of({250, 250})}};
        for (const int quarters : {0, 1, 2, 3}) {
            CAPTURE(quarters);
            const auto place = waiting_place(i4sim::test::transformed(floor, turned(quarters)), 0,
                                             on_turned_floor(from, floor, quarters),
                                             on_turned_floor(target, floor, quarters));
            CHECK(kinetra::distance(place, on_turned_floor(nearest, floor, quarters)) < 0.01f);
        }
    }
}

namespace {
Blueprint room_with_a_pocket() {
    Blueprint floor;
    floor.name = "a room with a closed pocket at its corner";
    floor.dimension = {1700, 1700};
    floor.cell_size = {100, 100};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.zones = {{"east", {1500, 0}, {200, 1500}}, {"south", {0, 1500}, {1500, 200}}};
    return floor;
}
}

TEST_CASE("with ties by travel a mover takes the turned one of equally good waiting places") {
    auto floor = room_with_a_pocket();
    const Vec2 pocket{1600, 1600}, target{750, 750};
    floor.movers = {{"waiting", Model::apm4220, corner_of(pocket)}};
    SUBCASE("on its way to the goal, by its own travel") {
        const Vec2 from{1050, 1050}, near_and_right{950, 750};
        floor.movers.push_back({"at the goal", Model::apm4220, corner_of(target)});
        constexpr float rounding = 0.0005f;
        for (const int quarters : {0, 1, 2, 3})
            for (const float shift : {-rounding, 0.f, rounding}) {
                CAPTURE(quarters);
                CAPTURE(shift);
                const auto place = waiting_place(i4sim::test::transformed(floor, turned(quarters)), 0,
                                                 on_turned_floor(from + Vec2{shift, -shift}, floor, quarters),
                                                 on_turned_floor(target, floor, quarters));
                CHECK(kinetra::distance(place, on_turned_floor(near_and_right, floor, quarters)) < 0.01f);
            }
    }
    SUBCASE("standing on the goal, by the way from its parking place") {
        const Vec2 near_home_and_right{1150, 1050};
        for (const int quarters : {0, 1, 2, 3}) {
            CAPTURE(quarters);
            const auto goal = on_turned_floor(target, floor, quarters);
            const auto place =
                waiting_place(i4sim::test::transformed(floor, turned(quarters)), 0, goal, goal, true);
            CHECK(kinetra::distance(place, on_turned_floor(near_home_and_right, floor, quarters)) < 0.01f);
        }
    }
}

TEST_CASE("with ties by travel the waiting places of a factory turn with the floor") {
    const auto check = [](const Blueprint &floor, int quarters) {
        CAPTURE(floor.name);
        CAPTURE(quarters);
        ParkedFloor parked(floor), turned_floor(i4sim::test::transformed(floor, turned(quarters)));
        std::size_t compared = 0;
        for (const auto &producer : floor.producers) {
            const Vec2 goal =
                producer.processing_position + Vec2{floor.mover_max_extent, floor.mover_max_extent} / 2;
            const auto other_goal = on_turned_floor(goal, floor, quarters);
            for (std::size_t mover = 0; mover < floor.movers.size(); mover += 1 + floor.movers.size() / 6) {
                const auto &definition = floor.movers[mover];
                const Vec2 home = definition.position + mover_spec(definition.model).dimension / 2;
                for (const Vec2 from : {goal, home}) {
                    const auto place = parked.waiting_place(mover, from, goal, true);
                    const auto other = turned_floor.waiting_place(
                        mover, on_turned_floor(from, floor, quarters), other_goal, true);
                    CHECK(kinetra::distance(other, on_turned_floor(place, floor, quarters)) < 0.01f);
                    ++compared;
                }
            }
        }
        CHECK(compared > 20);
    };
    const auto square = load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    for (const int quarters : {1, 2, 3})
        check(square, quarters);
    for (const char *name : {"3840x2400.json", "8640x4800.json"})
        check(load_blueprint(i4sim::test::blueprint_directory() / name), 2);
}

TEST_CASE("with ties by travel a weighed waiting place is as good as a farther one on every turned floor") {
    auto floor = load_blueprint(i4sim::test::blueprint_directory() / "1680x960-.json");
    const Vec2 from{1320, 360}, goal{356.25f, 843.75f}, weighed_and_ahead{840, 840}, farther{360, 120};
    floor.movers = {{"waiting", Model::apm4220, corner_of(from)}};
    for (const Vec2 parked : {Vec2{360, 360}, Vec2{600, 360}, Vec2{840, 360}, Vec2{910, 670}})
        floor.movers.push_back({"parked", Model::apm4220, corner_of(parked)});
    for (const int quarters : {0, 1, 2, 3}) {
        CAPTURE(quarters);
        ParkedFloor parked(i4sim::test::transformed(floor, turned(quarters)));
        parked.weigh_movers();
        REQUIRE(parked.weight_at(on_turned_floor(weighed_and_ahead, floor, quarters)) == 1);
        REQUIRE(parked.weight_at(on_turned_floor(farther, floor, quarters)) == 0);
        const auto place = parked.waiting_place(0, on_turned_floor(from, floor, quarters),
                                                on_turned_floor(goal, floor, quarters), true);
        CAPTURE(place.x);
        CAPTURE(place.y);
        CHECK(kinetra::distance(place, on_turned_floor(weighed_and_ahead, floor, quarters)) < 0.01f);
    }
}

TEST_CASE("with ties by travel a corner on a cell's edge weighs on the cell under its mover") {
    Blueprint blueprint;
    blueprint.name = "four by four cells";
    blueprint.dimension = {400, 400};
    blueprint.cell_size = {100, 100};
    blueprint.mover_max_extent = 155;
    blueprint.producer_max_queue = 2;
    detail::FloorPlan floor(blueprint);
    const auto &grid = floor.grid();
    std::vector<Mover> movers(1);
    movers[0].body.half_extents = {50, 50};
    const auto weigh = [&](Vec2 center) {
        movers[0].body.position = center;
        floor.update_heatmap(movers, true, kinetra::RouteTies::travel);
    };
    constexpr float corner_weight = 4;
    constexpr float rounding = 0.0005f;
    for (const int column : {0, 1, 3})
        for (const int row : {0, 2, 3})
            for (const float shift : {-rounding, 0.f, rounding}) {
                CAPTURE(column);
                CAPTURE(row);
                CAPTURE(shift);
                const int own = row * grid.width() + column;
                weigh(grid.center(own) + Vec2{shift, -shift});
                for (int cell = 0; cell < grid.width() * grid.height(); ++cell) {
                    CAPTURE(cell);
                    CHECK(grid.weight(cell) == (cell == own ? 4 * corner_weight : 0));
                }
            }
    weigh({151, 150});
    CHECK(grid.weight(5) == 2 * corner_weight);
    CHECK(grid.weight(6) == 2 * corner_weight);
}

TEST_CASE("a change of the rule for ties replans every moving mover") {
    const auto scenario = three_oncoming_scenario();
    const auto original = load_blueprint(i4sim::test::fixture_blueprint(scenario.fixture));
    const auto floor = i4sim::test::transformed(original, turned(2));
    const auto routes_after = [&](bool planned_by_travel, bool changed_to_travel) {
        auto simulation = with_ties(floor, planned_by_travel);
        for (std::size_t i = 0; i < scenario.goals.size(); ++i)
            REQUIRE(simulation.move_to(i, on_turned_floor(scenario.goals[i], original, 2)));
        auto motion = simulation.motion_settings();
        motion.numerics.route_ties_by_travel = changed_to_travel;
        simulation.configure_motion(motion);
        std::vector<std::vector<Vec2>> routes;
        for (const auto &mover : simulation.fleet().movers)
            routes.emplace_back(mover.route.route().begin(), mover.route.route().end());
        return routes;
    };
    const auto by_travel = routes_after(true, true), by_index = routes_after(false, false);
    REQUIRE(by_travel != by_index);
    CHECK_MESSAGE(routes_after(false, true) == by_travel, "Switched on, a mover keeps its route by index");
    CHECK_MESSAGE(routes_after(true, false) == by_index, "Switched off, a mover keeps its route by travel");
}

namespace {
struct RouteComparison {
    std::size_t compared{}, unlike{};
};

RouteComparison compare_routes(const Blueprint &blueprint, int quarters, bool heatmap) {
    auto floor = with_ties(blueprint, true);
    auto turned_floor = with_ties(i4sim::test::transformed(blueprint, turned(quarters)), true);
    for (auto *simulation : {&floor, &turned_floor}) {
        auto motion = simulation->motion_settings();
        motion.heatmap = heatmap;
        simulation->configure_motion(motion);
    }
    const auto &grid = floor.floor_plan().grid();
    const int cells = grid.width() * grid.height();
    const std::size_t movers = blueprint.movers.size();
    RouteComparison result;
    for (std::size_t mover = 0; mover < movers; mover += 1 + movers / 12)
        for (int cell = 0; cell < cells; cell += 1 + cells / 80) {
            if (grid.blocked(cell))
                continue;
            const auto goal = grid.center(cell);
            const bool accepted = bool(floor.move_to(mover, goal));
            const bool turned_accepted =
                bool(turned_floor.move_to(mover, on_turned_floor(goal, blueprint, quarters)));
            CHECK(turned_accepted == accepted);
            if (!accepted || !turned_accepted)
                continue;
            const auto &route = floor.fleet().movers[mover].route.route();
            const auto &other = turned_floor.fleet().movers[mover].route.route();
            const bool alike = std::equal(
                route.begin(), route.end(), other.begin(), other.end(), [&](Vec2 point, Vec2 turned_point) {
                    return kinetra::distance(turned_point, on_turned_floor(point, blueprint, quarters)) <
                           0.1f;
                });
            ++result.compared;
            result.unlike += !alike;
        }
    return result;
}

void check_routes(const Blueprint &blueprint, int quarters, bool heatmap) {
    CAPTURE(blueprint.name);
    CAPTURE(quarters);
    const auto result = compare_routes(blueprint, quarters, heatmap);
    CHECK(result.compared > 100);
    CHECK_MESSAGE(result.unlike == 0,
                  result.unlike << " of " << result.compared << " routes do not turn with the floor");
}
}

TEST_CASE("with ties by travel the routes from every part of a floor turn with it, without the heatmap") {
    const auto square = load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    for (const int quarters : {1, 2, 3})
        check_routes(square, quarters, false);
    for (const char *name : {"3840x2400.json", "8640x4800.json"})
        check_routes(load_blueprint(i4sim::test::blueprint_directory() / name), 2, false);
}

TEST_CASE("with ties by travel the routes of 8640x4800 turn with the floor under the heatmap") {
    check_routes(load_blueprint(i4sim::test::blueprint_directory() / "8640x4800.json"), 2, true);
}

TEST_CASE("with ties by travel three quarter turns keep the path of every head-on pair") {
    check_each("three quarter turns, by path, ties by travel",
               {three_oncoming_scenario(), simultaneous_scenario()}, SteeringProfile::reciprocal, turned(3),
               divergence_mm, ties_by_travel);
}

namespace {
struct Retreat {
    std::size_t mover{};
    Vec2 refuge{};
};

std::optional<Retreat> corridor_retreat(const Blueprint &blueprint, int quarters) {
    auto simulation = with_ties(i4sim::test::transformed(blueprint, turned(quarters)), true);
    auto motion = i4sim::test::with_planner_off();
    motion.corridor_traffic = true;
    simulation.configure_motion(motion);
    REQUIRE(simulation.move_to(0, on_turned_floor({1900, 700}, blueprint, quarters)));
    REQUIRE(simulation.move_to(1, on_turned_floor({300, 700}, blueprint, quarters)));
    simulation.run();
    std::optional<Retreat> last;
    for (int tick = 0; tick < 6000; ++tick) {
        simulation.tick();
        for (std::size_t mover = 0; mover < 2; ++mover)
            if (const auto target = simulation.traffic().retreat_target(mover))
                last = Retreat{mover, *target};
    }
    CHECK(simulation.motion().collisions() == 0);
    for (const auto &mover : simulation.fleet().movers)
        CHECK(i4sim::test::at_goal(mover));
    return last;
}
}

TEST_CASE("with ties by travel a mover backs out of a corridor to the turned refuge") {
    const auto blueprint = load_blueprint(i4sim::test::showcase_blueprint("corridor-recovery"));
    const auto base = corridor_retreat(blueprint, 0);
    REQUIRE(base);
    for (const int quarters : {1, 2, 3}) {
        CAPTURE(quarters);
        const auto other = corridor_retreat(blueprint, quarters);
        REQUIRE(other);
        CHECK(other->mover == base->mover);
        const float apart =
            kinetra::distance(other->refuge, on_turned_floor(base->refuge, blueprint, quarters));
        CHECK_MESSAGE(apart < 1, "The refuge lies " << apart << " mm from the turned one");
    }
}

TEST_CASE("with ties by travel a mover drives past a lasting seal over the turned corner") {
    Blueprint floor;
    floor.name = "an open floor";
    floor.dimension = {1400, 1000};
    floor.cell_size = {100, 100};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    const Vec2 from{250, 250}, holder{650, 450}, goal{1050, 650};
    floor.movers = {{"waiting", Model::apm4220, corner_of(from)},
                    {"holder", Model::apm4220, corner_of(holder)}};
    for (const auto &[start, end] : {std::pair{from, goal}, {goal, from}}) {
        floor.movers[0].position = corner_of(start);
        const auto base = ParkedFloor(floor).route_past_a_lasting_seal(end);
        REQUIRE(base.size() == 2);
        for (const int quarters : {1, 2, 3}) {
            CAPTURE(quarters);
            const auto route = ParkedFloor(i4sim::test::transformed(floor, turned(quarters)))
                                   .route_past_a_lasting_seal(on_turned_floor(end, floor, quarters));
            REQUIRE(route.size() == 2);
            for (std::size_t i = 0; i < route.size(); ++i)
                CHECK(kinetra::distance(route[i], on_turned_floor(base[i], floor, quarters)) < 0.01f);
        }
    }
}

namespace {
Blueprint lane_with_two_bays(float from, float to, Vec2 west, Vec2 east) {
    Blueprint floor;
    floor.name = "a lane with a bay on either side";
    floor.dimension = {2200, 1000};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.movers = {{"west", Model::apm4220, corner_of(west)}, {"east", Model::apm4220, corner_of(east)}};
    const Vec2 before{from, 400}, beyond{floor.dimension.x - to, 400};
    floor.zones = {{"northwest", {0, 0}, before},
                   {"northeast", {to, 0}, beyond},
                   {"southwest", {0, 600}, before},
                   {"southeast", {to, 600}, beyond}};
    return floor;
}

struct YieldingRun {
    std::vector<Vec2> centers;
    std::vector<std::int64_t> yielded, made_way, first_remedy;
    std::size_t arrived{};
    std::uint64_t contacts{};
};

MotionSettings on_the_graph(const NumericsSettings &numerics = ties_by_travel) {
    MotionSettings motion;
    motion.profile = SteeringProfile::reciprocal;
    motion.heatmap = false;
    motion.steps_per_second = steps_per_second;
    motion.geometry.guaranteed_avoidance = true;
    motion.planning.wait_for_graph = true;
    motion.numerics = numerics;
    return motion;
}

YieldingRun run_on_the_graph(const Blueprint &floor, std::span<const std::optional<Vec2>> goals, int quarters,
                             const MotionSettings &motion = on_the_graph()) {
    Simulation simulation(i4sim::test::transformed(floor, turned(quarters)));
    simulation.set_workload(false);
    simulation.configure_motion(motion);
    for (std::size_t i = 0; i < goals.size(); ++i)
        if (goals[i])
            REQUIRE(simulation.move_to(i, on_turned_floor(*goals[i], floor, quarters)));
    simulation.run();
    YieldingRun result;
    result.yielded.resize(goals.size());
    result.made_way.resize(goals.size());
    result.first_remedy.resize(goals.size());
    for (int tick = 0; tick < 40000; ++tick) {
        simulation.tick();
        for (std::size_t i = 0; i < goals.size(); ++i) {
            const auto &mover = simulation.fleet().movers[i];
            result.centers.push_back(mover.body.position);
            result.yielded[i] += simulation.fleet().yields_to_cycle(i) ? 1 : 0;
            result.made_way[i] += mover.goal_source == GoalKind::making_way ? 1 : 0;
            result.first_remedy[i] += result.yielded[i] + result.made_way[i] == 0 ? 1 : 0;
        }
    }
    const auto &movers = simulation.fleet().movers;
    result.arrived = std::size_t(std::count_if(movers.begin(), movers.end(), i4sim::test::at_goal));
    result.contacts = simulation.motion().collisions();
    return result;
}

float farthest_apart(const YieldingRun &base, const YieldingRun &other, const Blueprint &floor,
                     int quarters) {
    float farthest = 0;
    for (std::size_t i = 0; i < base.centers.size(); ++i)
        farthest = std::max(
            farthest, kinetra::distance(other.centers[i], on_turned_floor(base.centers[i], floor, quarters)));
    return farthest;
}

YieldingRun check_yields_turn(const Blueprint &floor, std::span<const std::optional<Vec2>> goals,
                              const MotionSettings &motion = on_the_graph()) {
    CAPTURE(floor.name);
    const auto base = run_on_the_graph(floor, goals, 0, motion);
    CHECK(base.contacts == 0);
    CHECK(base.arrived == goals.size());
    for (const int quarters : {1, 2, 3}) {
        CAPTURE(quarters);
        const auto other = run_on_the_graph(floor, goals, quarters, motion);
        CHECK(other.contacts == 0);
        CHECK(other.arrived == base.arrived);
        for (std::size_t i = 0; i < goals.size(); ++i) {
            CAPTURE(i);
            CHECK(std::abs(other.yielded[i] - base.yielded[i]) <= arrival_tolerance_ticks);
            CHECK(std::abs(other.made_way[i] - base.made_way[i]) <= arrival_tolerance_ticks);
            CHECK(std::abs(other.first_remedy[i] - base.first_remedy[i]) <= arrival_tolerance_ticks);
        }
        const float apart = farthest_apart(base, other, floor, quarters);
        CHECK_MESSAGE(apart < same_side_mm, "A mover is " << apart << " mm from its turned path");
    }
    return base;
}

MotionSettings plainly_on_the_graph() {
    auto motion = i4sim::test::with_plain_reciprocal();
    motion.heatmap = false;
    motion.steps_per_second = steps_per_second;
    motion.numerics = ties_by_travel;
    motion.geometry.guaranteed_avoidance = true;
    motion.planning.wait_for_graph = true;
    return motion;
}

using Goals = std::vector<std::optional<Vec2>>;
constexpr float shifts_mm[] = {-0.0005f, 0.f, 0.0005f};
}

TEST_CASE("with ties by travel a mover yields to a cycle at the turned refuge on every turned floor") {
    for (const auto &[from, to, start] : {std::tuple{1000.f, 1200.f, 1500.f},
                                          {1000.f, 1200.f, 1600.f},
                                          {1000.f, 1200.f, 1900.f},
                                          {800.f, 1400.f, 1400.f},
                                          {800.f, 1400.f, 1500.f}})
        for (const float shift : shifts_mm) {
            CAPTURE(from);
            CAPTURE(start);
            CAPTURE(shift);
            const auto floor = lane_with_two_bays(from, to, {300, 500}, {start, 500 + shift});
            const auto base =
                check_yields_turn(floor, Goals{Vec2{1900, 500}, Vec2{300, 500}}, plainly_on_the_graph());
            CHECK(base.yielded[0] + base.yielded[1] > 0);
        }
}

TEST_CASE("with path planning off one of a head-on pair yields and both arrive, on every turned floor") {
    auto motion = i4sim::test::with_planner_off();
    motion.steps_per_second = steps_per_second;
    for (const auto &[from, to, start] : {std::tuple{1000.f, 1200.f, 1500.f},
                                          {1000.f, 1200.f, 1600.f},
                                          {1000.f, 1200.f, 1900.f},
                                          {800.f, 1400.f, 1400.f},
                                          {800.f, 1400.f, 1500.f}})
        for (const float shift : shifts_mm)
            for (const int quarters : {0, 1, 2, 3}) {
                CAPTURE(from);
                CAPTURE(start);
                CAPTURE(shift);
                CAPTURE(quarters);
                const auto floor = lane_with_two_bays(from, to, {300, 500}, {start, 500 + shift});
                const Goals goals{Vec2{1900, 500}, Vec2{300, 500}};
                const auto outcome = run_on_the_graph(floor, goals, quarters, motion);
                CHECK(outcome.yielded[0] + outcome.yielded[1] > 0);
                CHECK(outcome.arrived == goals.size());
                CHECK(outcome.contacts == 0);
            }
}

TEST_CASE("with ties by travel a parked mover makes way into the turned bay on every turned floor") {
    for (const auto &[from, to, parked] :
         {std::tuple{1000.f, 1200.f, 1100.f}, {800.f, 1400.f, 1200.f}, {1400.f, 1600.f, 1000.f}})
        for (const float shift : shifts_mm) {
            CAPTURE(from);
            CAPTURE(parked);
            CAPTURE(shift);
            const auto floor = lane_with_two_bays(from, to, {300, 500}, {parked, 500 + shift});
            const auto base = check_yields_turn(floor, Goals{Vec2{1900, 500}, std::nullopt});
            CHECK(base.made_way[1] > 0);
        }
}

TEST_CASE("a move by five and three cells keeps every pressure scenario") {
    check_each_with_and_without_path_planning("near move",
                                              {three_oncoming_scenario(), lane_intrusion_scenario(),
                                               lane_stop_scenario(), simultaneous_scenario(),
                                               narrow_aisle_scenario()},
                                              moved({1000, 600}), divergence_mm);
}

TEST_CASE("a move by 2^20 mm along x or y keeps every pressure scenario") {
    for (const auto offset : {Vec2{far_mm, 0}, Vec2{0, far_mm}})
        check_each_with_and_without_path_planning("far move",
                                                  {three_oncoming_scenario(), lane_intrusion_scenario(),
                                                   lane_stop_scenario(), simultaneous_scenario(),
                                                   narrow_aisle_scenario()},
                                                  moved(offset), divergence_mm);
}

TEST_CASE("a moved floor runs bit for bit as the unmoved one") {
    for (const auto &motion : {plain_pressure_run(), passing_with_planner_off()})
        for (const auto &scenario : {lane_stop_scenario(), narrow_aisle_scenario()})
            for (const auto offset : {Vec2{1000, 600}, Vec2{far_mm, far_mm}}) {
                CAPTURE(motion.path_planning);
                CAPTURE(scenario.fixture);
                const auto base = run(scenario, motion, FloorTransform{});
                const auto other = run(scenario, motion, moved(offset));
                if (!motion.path_planning)
                    CHECK_FALSE(base.plans.starts_with("plans=0 "));
                CHECK(other.centers == base.centers);
                CHECK(other.arrival_ticks == base.arrival_ticks);
                CHECK(other.plans == base.plans);
            }
}

TEST_CASE("movers in reverse order keep every pressure scenario") {
    for (const auto &scenario : {three_oncoming_scenario(), lane_intrusion_scenario(), lane_stop_scenario(),
                                 simultaneous_scenario(), narrow_aisle_scenario()})
        check_relation("reverse order", scenario, plain_pressure_run(), reversed(scenario.goals.size()),
                       divergence_mm);
}

TEST_CASE(
    "with path planning off movers in reverse order keep every pressure scenario and its passing plans") {
    for (const auto &scenario : {three_oncoming_scenario(), lane_intrusion_scenario(), lane_stop_scenario(),
                                 simultaneous_scenario(), narrow_aisle_scenario()})
        check_each_passing("reverse order", {scenario}, reversed(scenario.goals.size()), divergence_mm);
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
    std::vector<std::pair<std::size_t, std::size_t>> waits;
    std::vector<double> planning;
    i4sim::test::PolicyWork work;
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
    PlanningLimits planning_limits;
    planning_limits.progress_distance *= factor;
    PlanningMetrics planning(planning_limits);
    planning.start(simulation, flow.windows());
    ScaledRun result;
    const auto ticks = std::uint64_t{seconds} * motion.steps_per_second;
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        simulation.tick();
        flow.observe(simulation);
        planning.observe(simulation, flow.windows());
        result.work.observe(simulation);
        const auto graph = simulation.wait_graph();
        for (const auto &wait : graph.waits())
            result.waits.emplace_back(wait.from, wait.to);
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
    result.planning = {planning.longest_standstill(), planning.empty_travel() / double(factor)};
    for (const auto &standstills : {planning.cycles(), planning.seals()}) {
        result.planning.push_back(double(standstills.found));
        result.planning.push_back(double(standstills.late));
        result.planning.push_back(standstills.longest_seconds);
    }
    for (std::size_t cause = 0; cause < wait_cause_count; ++cause)
        result.planning.push_back(planning.waiting_seconds(WaitCause(cause)));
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

ScaledRun check_scaling(std::string_view label, const Blueprint &blueprint, const MotionSettings &motion,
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
        CHECK((other.waits == base.waits));
        CHECK((other.planning == base.planning));
    }
    return base;
}

void check_pressure_scaling(const MotionSettings &motion) {
    for (const auto &scenario : {three_oncoming_scenario(), lane_intrusion_scenario(), lane_stop_scenario(),
                                 simultaneous_scenario(), narrow_aisle_scenario()}) {
        const auto base =
            check_scaling(scenario.fixture, load_blueprint(i4sim::test::fixture_blueprint(scenario.fixture)),
                          motion, scenario.goals, scenario.seconds);
        if (!motion.path_planning)
            CHECK_MESSAGE(base.work.passing > 0, scenario.fixture << ": no passing plan formed");
    }
}

MotionSettings pressure_motion(SteeringProfile profile) {
    auto motion = profile == SteeringProfile::original ? i4sim::test::with_original() : MotionSettings{};
    motion.profile = profile;
    motion.predictive_passing = true;
    motion.heatmap = false;
    return motion;
}

MotionSettings factory_motion(SteeringProfile profile) {
    auto motion = profile == SteeringProfile::original ? i4sim::test::with_original() : MotionSettings{};
    motion.profile = profile;
    motion.route_recovery = motion.parking_traffic = motion.junction_traffic = motion.corridor_traffic = true;
    motion.make_way = motion.departure_check = motion.right_of_way = true;
    motion.predictive_passing = profile == SteeringProfile::reciprocal;
    return motion;
}

struct ScaledPlans {
    std::vector<Vec2> places;
    std::vector<double> times;
    detail::PlanningCounts counts;
};

ScaledPlans plan_scaled(const Blueprint &blueprint, unsigned seconds, float factor) {
    Simulation simulation(scaled(blueprint, factor), 7);
    MotionSettings motion;
    motion.speed *= factor;
    motion.acceleration_limit *= factor;
    simulation.configure_motion(motion);
    simulation.run();
    const auto step = detail::per_tick_settings(motion, simulation.blueprint().length_scale);
    detail::Planning planning;
    ScaledPlans result;
    for (std::uint64_t tick = 0; tick < std::uint64_t{seconds} * motion.steps_per_second; ++tick) {
        simulation.tick();
        planning.update(simulation.floor_plan(), simulation.fleet(), step, simulation.time());
        for (const auto &plan : planning.plans())
            if (plan.planned && plan.tried == simulation.time())
                for (const auto &segment : plan.segments) {
                    result.places.push_back(segment.to);
                    result.times.push_back(segment.start);
                }
    }
    result.counts = planning.counts();
    return result;
}

constexpr SteeringProfile every_profile[] = {SteeringProfile::reciprocal, SteeringProfile::original};

}

TEST_CASE("a pressure scenario scaled by a power of two runs bit for bit scaled") {
    for (const auto profile : every_profile)
        check_pressure_scaling(pressure_motion(profile));
    check_pressure_scaling(passing_with_planner_off());
}

TEST_CASE(
    "with ties by travel a pressure scenario and a factory scaled by a power of two run bit for bit scaled") {
    const auto factory = load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json");
    const auto profile = SteeringProfile::reciprocal;
    auto pressure = pressure_motion(profile);
    pressure.numerics = ties_by_travel;
    check_pressure_scaling(pressure);
    auto motion = factory_motion(profile);
    motion.numerics = ties_by_travel;
    check_scaling("3840x2400 with ties by travel", factory, motion, {}, 60);
}

TEST_CASE("a factory with its workload and every policy, scaled by a power of two, runs bit for bit scaled") {
    const auto blueprint = load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json");
    for (const auto profile : every_profile)
        check_scaling("3840x2400", blueprint, factory_motion(profile), {}, 120);
    const auto base =
        check_scaling("3840x2400", blueprint,
                      i4sim::test::with_planner_off(factory_motion(SteeringProfile::reciprocal)), {}, 120);
    CHECK(base.work.passing > 0);
    CHECK(base.work.route_recoveries > 0);
}

namespace {
MotionSettings motion_together() {
    auto motion = factory_motion(SteeringProfile::reciprocal);
    motion.geometry.guaranteed_avoidance = true;
    motion.heatmap = false;
    motion.planning.assignment = WorkAssignment::together;
    return motion;
}

std::vector<std::map<std::uint64_t, std::string>> first_pairs(const Blueprint &blueprint) {
    Simulation simulation(blueprint, 3);
    simulation.configure_motion(motion_together());
    simulation.run();
    std::vector<std::map<std::uint64_t, std::string>> result(40);
    for (auto &pairs : result) {
        simulation.tick();
        for (const auto &product : simulation.production().products())
            if (product.mover)
                pairs[product.id] = simulation.fleet().movers[*product.mover].definition.id;
    }
    return result;
}
}

TEST_CASE("work assigned together, scaled by a power of two, runs bit for bit scaled") {
    for (const auto &motion : {motion_together(), i4sim::test::with_planner_off(motion_together())}) {
        const auto base =
            check_scaling("3840x2400", load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json"),
                          motion, {}, 60);
        if (!motion.path_planning)
            CHECK(base.work.passing > 0);
    }
}

TEST_CASE("work assigned together on the wait-for graph, scaled by a power of two, runs bit for bit scaled") {
    auto motion = motion_together();
    motion.make_way = motion.departure_check = motion.right_of_way = true;
    motion.planning.wait_for_graph = motion.planning.detour_clearance = true;
    for (const auto &each : {motion, i4sim::test::with_planner_off(motion)}) {
        const auto base = check_scaling("1680x960+ with every planning switch",
                                        load_blueprint(i4sim::test::blueprint_directory() / "1680x960+.json"),
                                        each, {}, 60);
        if (!each.path_planning)
            CHECK(base.work.route_recoveries > 0);
    }
}

TEST_CASE("movers that drive by their planned routes, scaled by a power of two, run bit for bit scaled") {
    auto motion = motion_together();
    motion.make_way = motion.departure_check = true;
    motion.planning.wait_for_graph = motion.planning.detour_clearance = motion.planning.reservations = true;
    check_scaling("3840x2400 with reservations",
                  load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json"), motion, {}, 30);
}

TEST_CASE("movers that park by demand, scaled by a power of two, run bit for bit scaled") {
    auto motion = motion_together();
    motion.parking_traffic = motion.make_way = motion.departure_check = true;
    motion.planning.wait_for_graph = motion.planning.detour_clearance = motion.planning.demand_parking = true;
    check_scaling("1680x960+ with parking by demand",
                  load_blueprint(i4sim::test::blueprint_directory() / "1680x960+.json"), motion, {}, 40);
}

namespace {
MotionSettings every_planning_switch() {
    MotionSettings motion;
    motion.profile = SteeringProfile::reciprocal;
    motion.heatmap = false;
    motion.steps_per_second = steps_per_second;
    motion.parking_traffic = motion.make_way = motion.departure_check = true;
    motion.geometry.guaranteed_avoidance = true;
    motion.planning = {.wait_for_graph = true,
                       .detour_clearance = true,
                       .assignment = WorkAssignment::together,
                       .reservations = true,
                       .demand_parking = true};
    motion.numerics = ties_by_travel;
    return motion;
}
}

TEST_CASE("with ties by travel movers that drive by plans pass each other on the turned side") {
    for (const int quarters : {1, 2, 3})
        for (const auto &scenario : {three_oncoming_scenario(), simultaneous_scenario()})
            check_relation("turned, driving by plans", scenario, every_planning_switch(), turned(quarters),
                           divergence_mm);
}

TEST_CASE("with ties by travel lane scenarios of movers that drive by plans end alike on a turned floor") {
    for (const int quarters : {1, 2, 3})
        for (const auto &scenario : {lane_intrusion_scenario(), lane_stop_scenario()})
            check_relation("turned, driving by plans", scenario, every_planning_switch(), turned(quarters));
}

TEST_CASE("with ties by travel a mover that drives by its plan passes a pillar on the turned side") {
    const auto base =
        check_yields_turn(lane_into_a_room(), Goals{Vec2{2300, 500}, std::nullopt}, every_planning_switch());
    CHECK(base.made_way[1] > 0);
}

namespace {
float farthest_from_other_factory(const std::string &name, const FloorTransform &transform, int ticks,
                                  std::uint32_t seed = 3) {
    const auto blueprint = load_blueprint(i4sim::test::blueprint_directory() / (name + ".json"));
    Simulation base(blueprint, seed), other(i4sim::test::transformed(blueprint, transform), seed);
    for (auto *simulation : {&base, &other}) {
        simulation->configure_motion(every_planning_switch());
        simulation->run();
    }
    const auto &movers = base.fleet().movers;
    float farthest = 0;
    for (int tick = 0; tick < ticks; ++tick) {
        base.tick();
        other.tick();
        for (std::size_t i = 0; i < movers.size(); ++i) {
            const std::size_t same = transform.order.empty() ? i : transform.order[i];
            const auto place =
                i4sim::test::transformed_point(movers[same].body.position, blueprint.dimension, transform);
            farthest = std::max(farthest, kinetra::distance(other.fleet().movers[i].body.position, place));
        }
    }
    CHECK(base.production().products().size() > 1);
    return farthest;
}
}

TEST_CASE("with ties by travel a factory that drives by plans turns with its floor") {
    for (const int quarters : {1, 2, 3}) {
        CAPTURE(quarters);
        CHECK(farthest_from_other_factory("1680x960+", turned(quarters), 3000) < divergence_mm);
    }
}

TEST_CASE("with ties by travel a factory that drives by plans keeps its paths in any order of movers") {
    const auto movers = load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json").movers.size();
    CHECK(farthest_from_other_factory("3840x2400", reversed(movers), 6000) < divergence_mm);
}

TEST_CASE("with ties by travel the ways out of close starting places are the same in any order of movers") {
    const auto movers = load_blueprint(i4sim::test::blueprint_directory() / "4320x2400.json").movers.size();
    CHECK(farthest_from_other_factory("4320x2400", reversed(movers), 1000) < divergence_mm);
}

TEST_CASE("with ties by travel the ways out of close starting places turn with their floor") {
    CHECK(farthest_from_other_factory("4320x2400", turned(2), 300) < divergence_mm);
}

TEST_CASE("with ties by travel a factory keeps its plans in any order of movers that carry no product") {
    const auto movers = load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json").movers.size();
    CHECK(farthest_from_other_factory("3840x2400", reversed(movers), 8700, 7) < divergence_mm);
}

TEST_CASE("in reverse order movers without products that drive by plans take turns in the same order") {
    check_relation("reverse order, driving by plans", lane_intrusion_scenario(), every_planning_switch(),
                   reversed(lane_intrusion_scenario().goals.size()), divergence_mm);
}

TEST_CASE("work assigned together picks the same movers in any order of the list and on a turned floor") {
    for (const std::string name : {"1680x960+", "3840x2400"}) {
        CAPTURE(name);
        const auto blueprint = load_blueprint(i4sim::test::blueprint_directory() / (name + ".json"));
        const auto movers = blueprint.movers.size();
        const auto pairs = first_pairs(blueprint);
        REQUIRE(pairs.back().size() > 1);
        for (const auto &order :
             {i4sim::test::reversed_order(movers), i4sim::test::shuffled_order(movers, 4)})
            CHECK((first_pairs(i4sim::test::transformed(blueprint, {0, {}, order})) == pairs));
        const bool square = name == "1680x960+";
        for (const int quarters : square ? std::vector<int>{1, 2, 3} : std::vector<int>{2}) {
            CAPTURE(quarters);
            CHECK((first_pairs(i4sim::test::transformed(blueprint, {quarters, {}, {}})) == pairs));
        }
    }
}

TEST_CASE("a factory scaled by a power of two gets the same plans, scaled") {
    const auto blueprint = load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json");
    const auto base = plan_scaled(blueprint, 30, opaque(1));
    REQUIRE(base.places.size() > 100);
    for (const float factor : scale_factors()) {
        CAPTURE(factor);
        const auto other = plan_scaled(blueprint, 30, factor);
        CHECK(other.counts.goals == base.counts.goals);
        CHECK(other.counts.by_cause == base.counts.by_cause);
        REQUIRE(other.places.size() == base.places.size());
        float furthest = 0;
        double latest = 0;
        for (std::size_t i = 0; i < base.places.size(); ++i) {
            furthest = std::max(furthest, kinetra::distance(other.places[i] / factor, base.places[i]));
            latest = std::max(latest, std::abs(other.times[i] - base.times[i]));
        }
        CHECK(furthest < 0.01f);
        CHECK(latest < 0.01);
    }
}

TEST_CASE(
    "a factory on the wait-for graph with detours for the box, scaled by a power of two, runs bit for bit "
    "scaled") {
    const auto blueprint = load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    auto motion = factory_motion(SteeringProfile::reciprocal);
    motion.geometry.guaranteed_avoidance = true;
    motion.heatmap = false;
    motion.planning.wait_for_graph = motion.planning.detour_clearance = true;
    for (const auto &each : {motion, i4sim::test::with_planner_off(motion)}) {
        const auto base = check_scaling("test-environment on the wait-for graph", blueprint, each, {}, 60);
        if (!each.path_planning)
            CHECK(base.work.route_recoveries > 0);
    }
}

TEST_CASE("movers that yield to each other in a corridor, scaled by a power of two, run bit for bit scaled") {
    auto graph = i4sim::test::with_plain_reciprocal();
    graph.geometry.guaranteed_avoidance = true;
    graph.planning.wait_for_graph = true;
    for (const auto &motion : {graph, i4sim::test::with_planner_off()}) {
        const std::vector<Vec2> goals{{1900, 700}, {300, 700}};
        const auto base = check_scaling("corridor-passing on the wait-for graph",
                                        load_blueprint(i4sim::test::showcase_blueprint("corridor-passing")),
                                        motion, goals, 20);
        if (!motion.path_planning)
            CHECK(base.work.yields > 0);
    }
}

TEST_CASE("a passing plan forms in every scene that a quarter or a half turn is compared on, turned or not") {
    const auto forms = [](const PressureScenario &scenario, std::initializer_list<int> turns) {
        for (const int quarters : turns) {
            CAPTURE(quarters);
            const auto outcome = run(scenario, plain_pressure_run(), turned(quarters));
            CHECK_MESSAGE(!outcome.plans.starts_with("plans=0 "),
                          scenario.fixture << ": no passing plan formed");
        }
    };
    for (const auto &scenario : {three_oncoming_scenario(), simultaneous_scenario(),
                                 lane_intrusion_scenario(), lane_stop_scenario()})
        forms(scenario, {0, 1, 2});
    forms(narrow_aisle_scenario(), {0, 2});
}

TEST_CASE("finding: a quarter or a half turn passes a head-on pair on the other side" *
          doctest::should_fail()) {
    for (const int quarters : {1, 2})
        check_each("turned, by path", {three_oncoming_scenario(), simultaneous_scenario()},
                   plain_pressure_run(), turned(quarters), divergence_mm);
}

TEST_CASE("finding: a quarter turn changes how the lane intrusion and lane stop scenarios end" *
          doctest::should_fail()) {
    check_each("quarter turn", {lane_intrusion_scenario(), lane_stop_scenario()}, plain_pressure_run(),
               turned(1));
}

TEST_CASE("finding: a half turn changes how the lane intrusion and lane stop scenarios end" *
          doctest::should_fail()) {
    check_each("half turn", {lane_intrusion_scenario(), lane_stop_scenario()}, plain_pressure_run(),
               turned(2));
}
