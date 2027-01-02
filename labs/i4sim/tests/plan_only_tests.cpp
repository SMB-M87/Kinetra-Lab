#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/motion_step.h"
#include "i4sim/simulation/detail/planning.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/detail/wait_graph.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/floor_changes.h"
#include "i4sim/testing/showcase.h"

#include <doctest/doctest.h>

#include <kinetra/simulation/reservations.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <numeric>
#include <optional>
#include <random>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using namespace i4sim;
using detail::MoverPlan;
using detail::PlanCause;
using kinetra::Vec2;

namespace {
std::filesystem::path floor_file(std::string_view floor) {
    if (floor == "test-environment")
        return i4sim::test::fixture_blueprint(floor);
    return i4sim::test::blueprint_directory() / (std::string(floor) + ".json");
}

struct PlannedRun {
    explicit PlannedRun(std::string_view floor, std::uint32_t seed = 1, const MotionSettings &settings = {})
        : simulation(load_blueprint(floor_file(floor)), seed),
          motion(detail::per_tick_settings(settings, simulation.blueprint().length_scale)) {
        simulation.configure_motion(settings);
        simulation.run();
    }

    void tick() {
        simulation.tick();
        planning.update(simulation.floor_plan(), simulation.fleet(), motion, simulation.time());
    }

    Simulation simulation;
    detail::PerTickSettings motion;
    detail::Planning planning;
};

Vec2 position(std::span<const kinetra::TrajectorySegment> way, double time) {
    Vec2 result = way.front().from;
    for (const auto &segment : way)
        if (segment.start <= time)
            result = kinetra::position_at(segment, time);
    return result;
}

Vec2 position(const MoverPlan &plan, double time) {
    return position(plan.claimed, time);
}

float gap(const Simulation &simulation, std::size_t a, Vec2 at, std::size_t b, Vec2 other) {
    const Vec2 reach =
        simulation.fleet().movers[a].body.half_extents + simulation.fleet().movers[b].body.half_extents;
    const float x = std::max(0.0f, std::abs(at.x - other.x) - reach.x);
    const float y = std::max(0.0f, std::abs(at.y - other.y) - reach.y);
    return std::hypot(x, y);
}

bool before(const Simulation &simulation, std::size_t a, std::size_t b) {
    const auto rank = [&](std::size_t index) {
        const auto &product = simulation.fleet().movers[index].product;
        return std::tuple{!product, product.value_or(0), index};
    };
    return rank(a) < rank(b);
}
}

TEST_CASE("a plan is extended before its claimed part ends") {
    PlannedRun run("3840x2400");
    for (int tick = 0; tick < 1200; ++tick) {
        run.tick();
        const double now = run.simulation.time();
        for (const auto &plan : run.planning.plans())
            if (plan.planned)
                REQUIRE(detail::claimed_until(plan) - now > 0.5 * detail::planning_horizon_seconds);
    }
    const auto &counts = run.planning.counts();
    CHECK(counts.by_cause[std::size_t(PlanCause::extend)] > 0);
    CHECK(counts.extend_failed <= counts.by_cause[std::size_t(PlanCause::extend)]);
    CHECK(std::accumulate(counts.by_cause.begin(), counts.by_cause.end(), std::uint64_t{}) == counts.plans);
    CHECK(counts.by_cause[std::size_t(PlanCause::goal)] == counts.goals);
}

TEST_CASE("sampled plans keep the clearance, and a plan says whether its mover can wait at its end") {
    int can_wait = 0, cannot_wait = 0;
    for (const std::string_view floor : {"test-environment", "3840x2400", "4320x2400"}) {
        CAPTURE(floor);
        PlannedRun run(floor);
        const auto &simulation = run.simulation;
        const auto clearance = float(run.motion.scaled(detail::clearance_mm));
        const auto braking = float(detail::braking_distance(run.motion.speed, run.motion.acceleration_limit));
        const float slack = clearance / 100;
        for (int tick = 0; tick < 7200; ++tick) {
            run.tick();
            if (tick % 45 != 0)
                continue;
            const double now = simulation.time();
            const auto check = run.planning.check(simulation.fleet());
            CHECK(check.conflicts == 0);
            const auto plans = run.planning.plans();
            for (std::size_t a = 0; a < plans.size(); ++a) {
                if (!plans[a].planned)
                    continue;
                const double until = detail::claimed_until(plans[a]);
                const Vec2 end = position(plans[a], until);
                float while_waiting = 1000 * braking;
                for (std::size_t b = 0; b < plans.size(); ++b) {
                    if (a == b)
                        continue;
                    const double both = std::min(until, detail::claimed_until(plans[b]));
                    float apart = 1000 * braking;
                    for (double time = now; time < both; time += 0.05)
                        apart = std::min(
                            apart, gap(simulation, a, position(plans[a], time), b, position(plans[b], time)));
                    CHECK(apart >= clearance - slack);
                    const double last = detail::claimed_until(plans[b]);
                    for (double time = until; time < last && time < until + 5; time += 0.05)
                        while_waiting =
                            std::min(while_waiting, gap(simulation, a, end, b, position(plans[b], time)));
                    if (plans[b].planned && (last > until || before(simulation, b, a)))
                        while_waiting =
                            std::min(while_waiting, gap(simulation, a, end, b, position(plans[b], last)));
                }
                if (check.can_wait[a]) {
                    ++can_wait;
                    CHECK(while_waiting >= clearance - slack);
                } else {
                    ++cannot_wait;
                    CHECK(while_waiting <= clearance + 2 * braking + slack);
                }
            }
        }
    }
    CHECK(can_wait > 100);
    CHECK(cannot_wait == 0);
}

TEST_CASE("a mover without a plan waits only while something holds the place it needs") {
    MotionSettings settings;
    settings.profile = SteeringProfile::reciprocal;
    settings.geometry.guaranteed_avoidance = true;
    int waiting = 0;
    for (std::uint32_t seed = 1; seed <= 6; ++seed) {
        CAPTURE(seed);
        PlannedRun run("4320x2400", seed, settings);
        const auto &simulation = run.simulation;
        const auto clearance = float(run.motion.scaled(detail::clearance_mm));
        const auto braking = float(detail::braking_distance(run.motion.speed, run.motion.acceleration_limit));
        std::vector<int> ticks_free(simulation.fleet().movers.size());
        int longest_free = 0;
        for (int tick = 0; tick < 19200; ++tick) {
            run.tick();
            const double now = simulation.time();
            const auto plans = run.planning.plans();
            for (std::size_t a = 0; a < plans.size(); ++a) {
                const auto &plan = plans[a];
                const bool waits = plan.moving && !plan.planned && plan.awaited &&
                                   now > plan.tried + detail::plan_interval_seconds;
                bool held = false;
                for (std::size_t b = 0; waits && b < plans.size(); ++b)
                    held = held || (b != a && gap(simulation, a, *plan.awaited, b, position(plans[b], now)) <=
                                                  1.05f * (clearance + braking));
                waiting += waits;
                ticks_free[a] = waits && !held ? ticks_free[a] + 1 : 0;
                longest_free = std::max(longest_free, ticks_free[a]);
            }
        }
        CHECK(longest_free <= 1);
    }
    CHECK(waiting > 100);
}

TEST_CASE("a mover leaves and enters a parking place between neighbours with the clearance alone") {
    PlannedRun run("test-environment");
    for (int tick = 0; tick < 1200; ++tick)
        run.tick();
    CHECK(run.planning.counts().start_tight > 0);
    CHECK(run.planning.counts().goal_tight > 0);
}

TEST_CASE("a mover passes a station where another stands when there is room for both") {
    const PlannedRun run("test-environment");
    const Vec2 west{600, 600}, east{1080, 600};
    const auto &movers = run.simulation.fleet().movers;
    for (const Vec2 station : run.simulation.floor_plan().processing_goals()) {
        if (station.y > 600 || station.x < west.x || station.x > east.x)
            continue;
        for (std::size_t passing = 0; passing < movers.size(); ++passing)
            for (std::size_t standing = 0; standing < movers.size(); ++standing) {
                const Vec2 half = movers[standing].body.half_extents;
                if (passing == standing || half.y + movers[passing].body.half_extents.y > 140)
                    continue;
                CAPTURE(passing);
                CAPTURE(standing);
                detail::Fleet fleet = run.simulation.fleet();
                detail::Planning planning;
                fleet.movers[standing].body.position = station;
                fleet.movers[passing].body.position = west;
                fleet.movers[passing].lifecycle = MoverLifecycle::moving;
                fleet.movers[passing].destination = east;
                planning.update(run.simulation.floor_plan(), fleet, run.motion, 0);
                CHECK(planning.plans()[passing].planned);
                CHECK(planning.check(fleet).conflicts == 0);
            }
    }
}

TEST_CASE("every mover can reach every processing goal and its own parking") {
    for (const std::string_view floor : {"test-environment", "1680x960+"}) {
        CAPTURE(floor);
        PlannedRun run(floor);
        run.tick();
        for (const auto &mover : run.simulation.fleet().movers)
            for (const Vec2 goal : run.simulation.floor_plan().processing_goals()) {
                CHECK(run.planning.reachable(mover, mover.parking, goal));
                CHECK(run.planning.reachable(mover, goal, mover.parking));
            }
    }
}

namespace {
constexpr double tick_seconds = 1.0 / 240;

Blueprint open_floor(const std::vector<Vec2> &places) {
    Blueprint result;
    result.name = "open floor";
    result.dimension = {2600, 2600};
    result.cell_size = {200, 200};
    result.mover_max_extent = 155;
    result.producer_max_queue = 2;
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    for (const Vec2 place : places)
        result.movers.push_back({std::to_string(result.movers.size()), Model::apm4220, place - half});
    return result;
}

Vec2 cell(int x, int y) {
    return {float(200 * x + 100), float(200 * y + 100)};
}

struct SetFloor {
    explicit SetFloor(const std::vector<Vec2> &places) : SetFloor(open_floor(places)) {}

    explicit SetFloor(Blueprint blueprint)
        : simulation(std::move(blueprint)), floor(simulation.floor_plan()), fleet(simulation.fleet()),
          motion(detail::per_tick_settings(MotionSettings{})) {
        step();
    }

    void send(std::size_t mover, Vec2 goal) {
        fleet.movers[mover].lifecycle = MoverLifecycle::moving;
        fleet.movers[mover].destination = goal;
    }

    void step() {
        now += tick_seconds;
        planning.update(floor, fleet, motion, now);
    }

    void step(double seconds) {
        for (const double until = now + seconds; now < until;)
            step();
    }

    void drive() {
        now += tick_seconds;
        for (std::size_t index = 0; index < fleet.movers.size(); ++index) {
            auto &mover = fleet.movers[index];
            const auto &plan = planning.plans()[index];
            if (!mover.moving() || !plan.planned)
                continue;
            mover.body.position = position(plan, now);
            if (mover.body.position == mover.destination)
                mover.lifecycle = MoverLifecycle::idle;
        }
        planning.update(floor, fleet, motion, now);
    }

    const MoverPlan &plan(std::size_t mover) const { return planning.plans()[mover]; }
    std::uint64_t caused(PlanCause cause) const { return planning.counts().by_cause[std::size_t(cause)]; }
    double needs(std::size_t mover) const { return plan(mover).segments.back().start - now; }
    double straight(Vec2 from, Vec2 to) const { return kinetra::distance(from, to) / motion.settings.speed; }

    Simulation simulation;
    detail::FloorPlan floor;
    detail::Fleet fleet;
    detail::PerTickSettings motion;
    detail::Planning planning;
    double now{};
};

bool same_way(std::span<const kinetra::TrajectorySegment> a, std::span<const kinetra::TrajectorySegment> b) {
    return std::ranges::equal(a, b, [](const auto &one, const auto &other) {
        return one.from == other.from && one.to == other.to && one.start == other.start &&
               one.end == other.end;
    });
}

bool same_plan(const MoverPlan &a, const MoverPlan &b) {
    return same_way(a.segments, b.segments);
}
}

TEST_CASE("a plan is one connected drive at the mover's speed, clear of walls, from the mover to its goal") {
    PlannedRun run("3840x2400");
    const double speed = run.motion.settings.speed;
    int plans = 0;
    for (int tick = 0; tick < 14400; ++tick) {
        run.tick();
        const double now = run.simulation.time();
        const auto &movers = run.simulation.fleet().movers;
        for (std::size_t index = 0; index < movers.size(); ++index) {
            const auto &plan = run.planning.plans()[index];
            if (!plan.planned || plan.tried != now)
                continue;
            ++plans;
            CAPTURE(tick);
            CAPTURE(index);
            const auto &body = movers[index].body;
            CHECK(kinetra::distance(plan.segments.front().from, body.position) <=
                  speed * detail::plan_interval_seconds);
            CHECK(plan.segments.front().start == now);
            CHECK(plan.segments.back().to == movers[index].destination);
            CHECK(std::isinf(plan.segments.back().end));
            for (std::size_t part = 0; part < plan.segments.size(); ++part) {
                const auto &segment = plan.segments[part];
                if (part > 0) {
                    CHECK(segment.from == plan.segments[part - 1].to);
                    CHECK(segment.start == plan.segments[part - 1].end);
                }
                if (segment.from != segment.to)
                    CHECK(segment.end - segment.start ==
                          doctest::Approx(kinetra::distance(segment.from, segment.to) / speed).epsilon(1e-4));
                CHECK(run.simulation.floor_plan().grid().clear(segment.from, segment.to, body.half_extents));
            }
        }
    }
    CHECK(plans > 100);
}

TEST_CASE("a plan between places with room keeps the clearance and the braking distance to every other") {
    PlannedRun run("4320x2400");
    const auto clearance = float(run.motion.scaled(detail::clearance_mm));
    const auto braking = float(detail::braking_distance(run.motion.speed, run.motion.acceleration_limit));
    float nearest = 1000 * braking;
    for (int tick = 0; tick < 7200; ++tick) {
        run.tick();
        if (tick % 60 != 0)
            continue;
        const double now = run.simulation.time();
        const auto plans = run.planning.plans();
        for (std::size_t a = 0; a < plans.size(); ++a)
            for (std::size_t b = 0; b < plans.size(); ++b) {
                if (a == b || !plans[a].planned || plans[a].start_tight || plans[a].goal_tight)
                    continue;
                const double both =
                    std::min(detail::claimed_until(plans[a]), detail::claimed_until(plans[b]));
                for (double time = now; time < both; time += 0.05)
                    nearest = std::min(nearest, gap(run.simulation, a, position(plans[a], time), b,
                                                    position(plans[b], time)));
            }
    }
    CHECK(nearest >= clearance + braking - clearance / 100);
    CHECK(nearest < 3 * (clearance + braking));
}

TEST_CASE("a mover with a product goes first, then the older product, then the order of the movers") {
    struct Order {
        std::optional<std::uint64_t> first, second;
        std::size_t ahead;
    };
    const Vec2 west = cell(2, 6), east = cell(10, 6), north = cell(6, 2), south = cell(6, 10);
    for (const Order &order : {Order{{}, {}, 0}, Order{{}, 9, 1}, Order{9, {}, 0}, Order{9, 4, 1},
                               Order{4, 9, 0}, Order{0, {}, 0}, Order{{}, 0, 1}}) {
        CAPTURE(order.first.value_or(99));
        CAPTURE(order.second.value_or(99));
        SetFloor set({west, north});
        set.fleet.movers[0].product = order.first;
        set.fleet.movers[1].product = order.second;
        set.send(0, east);
        set.send(1, south);
        set.step();
        const double alone = set.straight(west, east);
        CHECK(set.needs(order.ahead) == doctest::Approx(alone).epsilon(1e-4));
        CHECK(set.needs(1 - order.ahead) > alone + 0.001);
        CHECK(set.planning.check(set.fleet).conflicts == 0);
    }
}

TEST_CASE("a new goal displaces the plan of a mover behind it in the order, never of one ahead") {
    const Vec2 west = cell(2, 6), east = cell(10, 6), north = cell(6, 2), south = cell(6, 10);
    for (const std::size_t earlier : {std::size_t{0}, std::size_t{1}}) {
        CAPTURE(earlier);
        SetFloor set({west, north});
        const std::size_t later = 1 - earlier;
        const auto goal = [&](std::size_t mover) { return mover == 0 ? east : south; };
        set.send(earlier, goal(earlier));
        set.step();
        const MoverPlan alone = set.plan(earlier);
        set.send(later, goal(later));
        set.step();
        CHECK(set.plan(later).planned);
        CHECK(same_plan(alone, set.plan(earlier)) == (earlier == 0));
        CHECK(set.caused(PlanCause::displaced) == (earlier == 0 ? 0 : 1));
        CHECK(set.caused(PlanCause::goal) == 2);
        CHECK(set.planning.check(set.fleet).conflicts == 0);
    }
}

TEST_CASE("movers that drive by their plans never leave them, keep the clearance and arrive as promised") {
    std::vector<Vec2> places, goals;
    for (const int lane : {2, 4, 6, 8, 10}) {
        places.push_back(cell(0, lane));
        goals.push_back(cell(12, lane));
        places.push_back(cell(12, lane - 1));
        goals.push_back(cell(0, lane - 1));
        places.push_back(cell(lane, 0));
        goals.push_back(cell(lane, 12));
        places.push_back(cell(lane - 1, 12));
        goals.push_back(cell(lane - 1, 0));
    }
    SetFloor set(places);
    for (std::size_t mover = 0; mover < goals.size(); ++mover)
        set.send(mover, goals[mover]);
    set.step();
    const double promised = *set.plan(0).promised;
    std::optional<double> arrived;
    float nearest = 1000;
    const auto moving = [&] {
        return std::ranges::any_of(set.fleet.movers, [](const Mover &mover) { return mover.moving(); });
    };
    while (moving() && set.now < 30) {
        set.drive();
        if (!arrived && !set.fleet.movers[0].moving())
            arrived = set.now;
        for (std::size_t a = 0; a < places.size(); ++a)
            for (std::size_t b = a + 1; b < places.size(); ++b)
                nearest = std::min(nearest, gap(set.simulation, a, set.fleet.movers[a].body.position, b,
                                                set.fleet.movers[b].body.position));
    }
    CHECK_FALSE(moving());
    CHECK(set.caused(PlanCause::left) == 0);
    CHECK(set.caused(PlanCause::extend) > 0);
    CHECK(nearest >= detail::clearance_mm - 0.02f);
    REQUIRE(arrived);
    CHECK(std::abs(*arrived - promised) <= 1.5 * tick_seconds);
}

TEST_CASE("an arrival counts the promised time, the driven time and how far they are apart") {
    const Vec2 from = cell(2, 6), to = cell(5, 6);
    SetFloor set({from});
    const auto drive_late = [&](Vec2 goal, double after) {
        set.send(0, goal);
        set.step();
        const double given = set.now;
        set.step(after);
        set.fleet.movers[0].body.position = goal;
        set.fleet.movers[0].lifecycle = MoverLifecycle::idle;
        set.step();
        return set.now - given;
    };
    const double alone = set.straight(from, to);
    const double early = drive_late(to, alone / 2);
    const double late = drive_late(from, alone + 0.25);
    const auto &counts = set.planning.counts();
    CHECK(counts.goals == 2);
    CHECK(counts.arrivals == 2);
    CHECK(counts.planned_seconds == doctest::Approx(2 * alone).epsilon(1e-4));
    CHECK(counts.driven_seconds == doctest::Approx(early + late));
    CHECK(counts.error_seconds == doctest::Approx((alone - early) + (late - alone)).epsilon(1e-4));
}

TEST_CASE("a mover whose goal is taken gets no plan, tries nothing while it is, and plans once it is free") {
    const Vec2 from = cell(2, 6), taken = cell(8, 6);
    SetFloor set({from, taken});
    set.send(0, taken);
    set.step();
    CHECK_FALSE(set.plan(0).planned);
    CHECK(set.planning.counts().goal_taken == 1);
    CHECK(set.planning.counts().goals_without_plan == 1);
    set.step(3);
    CHECK(set.planning.counts().plans == 1);
    set.send(1, cell(8, 2));
    set.step();
    set.step(2 * tick_seconds);
    CHECK(set.plan(0).planned);
    CHECK(set.planning.counts().goals == 2);
    CHECK(set.planning.check(set.fleet).conflicts == 0);
}

TEST_CASE("a mover without a plan that stops elsewhere is planned from there, and not while it drives") {
    const Vec2 from = cell(2, 6), taken = cell(8, 6), stop = from + Vec2{50, 0};
    SetFloor set({from, taken});
    set.send(0, taken);
    set.step();
    REQUIRE_FALSE(set.plan(0).planned);
    auto &body = set.fleet.movers[0].body;
    body.position = stop;
    body.velocity = {set.motion.speed, 0};
    set.step(2 * detail::plan_interval_seconds);
    CHECK(set.plan(0).position == from);
    body.velocity = {};
    set.step();
    CHECK(set.plan(0).position == stop);
    CHECK(set.caused(PlanCause::left) == 1);
    const auto plans = set.planning.counts().plans;
    body.position = stop + Vec2{5, 0};
    set.step(2 * detail::plan_interval_seconds);
    CHECK(set.planning.counts().plans == plans);
}

TEST_CASE("a mover that drives on without a plan keeps its claim, and its next plan starts where it is") {
    const Vec2 from = cell(2, 6), taken = cell(8, 6), later = from + Vec2{100, 0};
    SetFloor set({from, taken, cell(10, 10)});
    set.send(0, taken);
    set.step();
    auto &body = set.fleet.movers[0].body;
    body.position = later;
    body.velocity = {set.motion.speed, 0};
    set.step(2 * detail::plan_interval_seconds);
    set.send(1, cell(10, 10));
    set.step();
    REQUIRE_FALSE(set.plan(0).planned);
    CHECK(set.plan(0).position == from);
    set.send(1, cell(8, 2));
    for (int tick = 0; tick < 240 && !set.plan(0).planned; ++tick)
        set.step();
    REQUIRE(set.plan(0).planned);
    CHECK(set.plan(0).position == later);
    CHECK(set.plan(0).segments.front().from == later);
}

TEST_CASE("a mover held by the operator claims the place it stands on and has a plan again when let go") {
    const Vec2 west = cell(2, 6), east = cell(10, 6), middle = cell(6, 6);
    SetFloor set({west, middle});
    set.send(1, cell(6, 2));
    set.step();
    set.fleet.movers[1].operator_held = true;
    set.step();
    CHECK_FALSE(set.plan(1).planned);
    set.send(0, east);
    set.step();
    REQUIRE(set.plan(0).planned);
    CHECK(set.needs(0) > set.straight(west, east) + 0.01);
    for (double time = set.now; time < detail::claimed_until(set.plan(0)); time += 0.02)
        CHECK(gap(set.simulation, 0, position(set.plan(0), time), 1, middle) >= detail::clearance_mm);
    set.fleet.movers[1].operator_held = false;
    set.step();
    CHECK(set.plan(1).planned);
    CHECK(set.planning.check(set.fleet).conflicts == 0);
}

TEST_CASE("a goal where the mover already stands is reached at once") {
    SetFloor set({cell(6, 6)});
    set.send(0, cell(6, 6));
    set.step();
    REQUIRE(set.plan(0).planned);
    CHECK(set.needs(0) == 0);
    set.fleet.movers[0].lifecycle = MoverLifecycle::idle;
    set.step();
    CHECK(set.planning.counts().arrivals == 1);
}

TEST_CASE("no plan enters a closed aisle") {
    const Vec2 west = cell(2, 6), east = cell(10, 6);
    SetFloor set({west});
    const int aisle = set.floor.grid().cell(cell(6, 6));
    REQUIRE(set.floor.aisle_origin(aisle));
    set.floor.close_aisle(aisle, true);
    const auto cells = set.floor.aisle_cells(aisle);
    set.send(0, east);
    set.step();
    REQUIRE(set.plan(0).planned);
    for (double time = set.now; time < set.now + set.needs(0); time += 0.01) {
        const int at = set.floor.grid().cell(position(set.plan(0), time));
        CHECK(std::ranges::find(cells, at) == cells.end());
    }
}

TEST_CASE("a mover inside a closed aisle has a plan out of it") {
    const Vec2 inside = cell(6, 6);
    SetFloor set({inside});
    set.floor.close_aisle(set.floor.grid().cell(inside), true);
    set.send(0, cell(6, 1));
    set.step();
    CHECK(set.plan(0).planned);
}

TEST_CASE("an aisle that closes elsewhere is no new goal for a mover on its way") {
    const Vec2 from = cell(2, 6), to = cell(10, 6);
    SetFloor set({from});
    set.send(0, to);
    set.step();
    const double given = set.plan(0).given;
    set.drive();
    set.floor.close_aisle(set.floor.grid().cell(cell(6, 1)), true);
    set.drive();
    CHECK(set.plan(0).planned);
    CHECK(set.planning.counts().goals == 1);
    CHECK(set.plan(0).given == given);
}

TEST_CASE("an aisle that closes on the way moves the plan around it, and one that opens lets a mover go") {
    const Vec2 from = cell(2, 6), to = cell(10, 6);
    SetFloor set({from});
    set.send(0, to);
    set.step();
    const double given = set.plan(0).given;
    const int aisle = set.floor.grid().cell(cell(6, 6));
    const auto cells = set.floor.aisle_cells(aisle);
    const auto crosses = [&] {
        for (double time = set.now; time < set.now + 20; time += 0.01)
            if (std::ranges::find(cells, set.floor.grid().cell(position(set.plan(0).segments, time))) !=
                cells.end())
                return true;
        return false;
    };
    REQUIRE(crosses());
    set.floor.close_aisle(aisle, true);
    set.step();
    REQUIRE(set.plan(0).planned);
    CHECK_FALSE(crosses());
    CHECK(set.plan(0).given == given);
    CHECK(set.planning.counts().goals == 1);
    CHECK(set.caused(PlanCause::displaced) == 1);

    SetFloor shut({from});
    shut.floor.close_aisle(shut.floor.grid().cell(to), true);
    shut.send(0, to);
    shut.step();
    REQUIRE_FALSE(shut.plan(0).planned);
    shut.floor.close_aisle(shut.floor.grid().cell(to), false);
    shut.step(1.1 * detail::plan_interval_seconds);
    CHECK(shut.plan(0).planned);
    CHECK(shut.planning.counts().goals == 1);
}

TEST_CASE("two movers that stop in one tick both keep their place, in either order") {
    for (const std::size_t ahead : {0u, 1u}) {
        CAPTURE(ahead);
        const std::size_t behind = 1 - ahead;
        std::vector<Vec2> places(3, cell(4, 1));
        places[ahead] = cell(6, 6);
        places[behind] = cell(4, 6);
        SetFloor set(places);
        set.send(ahead, cell(6, 11));
        set.send(behind, cell(10, 6));
        set.step();
        REQUIRE(set.plan(ahead).planned);
        REQUIRE(set.plan(behind).planned);
        set.fleet.movers[ahead].operator_held = set.fleet.movers[behind].operator_held = true;
        set.step();
        CHECK_FALSE(set.plan(ahead).planned);
        CHECK_FALSE(set.plan(behind).planned);
        set.step(1.1 * detail::planning_horizon_seconds);
        set.send(2, cell(4, 11));
        set.step();
        REQUIRE(set.plan(2).planned);
        float nearest = 1000;
        for (double time = set.now; time < detail::claimed_until(set.plan(2)); time += 0.01)
            for (const std::size_t mover : {ahead, behind})
                nearest = std::min(nearest, gap(set.simulation, 2, position(set.plan(2), time), mover,
                                                set.fleet.movers[mover].body.position));
        CHECK(nearest >= 0.99f * float(detail::clearance_mm));
    }
}

TEST_CASE("an aisle that closes between a mover and its plan ahead moves the plan out of it") {
    const Vec2 from = cell(2, 6), to = cell(10, 6);
    for (const double behind : {0.2, 0.4}) {
        CAPTURE(behind);
        SetFloor set({from});
        const int aisle = set.floor.grid().cell(cell(6, 6));
        const auto cells = set.floor.aisle_cells(aisle);
        const auto inside = [&](Vec2 place) {
            return std::ranges::find(cells, set.floor.grid().cell(place)) != cells.end();
        };
        set.send(0, to);
        set.step();
        auto &body = set.fleet.movers[0].body;
        while (!inside(position(set.plan(0), set.now + tick_seconds))) {
            REQUIRE(set.now < 20);
            body.position = position(set.plan(0), std::max(set.plan(0).given, set.now - behind));
            set.step();
        }
        body.position = position(set.plan(0), set.now - behind);
        REQUIRE_FALSE(inside(body.position));
        set.floor.close_aisle(aisle, true);
        set.step();
        REQUIRE(set.plan(0).planned);
        for (double time = set.now; time < set.now + set.needs(0); time += 0.01)
            CHECK_FALSE(inside(position(set.plan(0).segments, time)));
    }
}

TEST_CASE("a mover beside a goal off the roadmap drives straight to it") {
    const Vec2 centre = cell(6, 6), from{centre.x + 20, centre.y + 10}, to{centre.x + 20, centre.y - 18};
    SetFloor set({cell(2, 6)});
    set.fleet.movers[0].body.position = from;
    set.send(0, to);
    set.step();
    REQUIRE(set.plan(0).planned);
    CHECK(set.needs(0) == doctest::Approx(set.straight(from, to)).epsilon(0.01));
}

TEST_CASE("a tight goal off the roadmap drops the braking distance only beside the goal") {
    const Vec2 off{0, 20}, from = cell(2, 6) + off, halfway = cell(6, 6) + off, goal = cell(10, 6) + off;
    SetFloor set({cell(2, 6), cell(6, 9), cell(10, 9)});
    auto &movers = set.fleet.movers;
    const float side = 2 * movers[0].body.half_extents.y;
    movers[0].body.position = from;
    movers[1].body.position = {halfway.x, halfway.y + side + 4};
    movers[2].body.position = {goal.x, goal.y + side + 5};
    set.step();
    set.send(0, goal);
    set.step();
    REQUIRE(set.plan(0).planned);
    REQUIRE(set.plan(0).goal_tight);
    float nearest = 1000;
    for (double time = set.now; time < detail::claimed_until(set.plan(0)); time += 0.01)
        nearest = std::min(nearest,
                           gap(set.simulation, 0, position(set.plan(0), time), 1, movers[1].body.position));
    const auto braking = float(detail::braking_distance(set.motion.speed, set.motion.acceleration_limit));
    CHECK(nearest >= 0.99f * (float(detail::clearance_mm) + braking));
}

TEST_CASE("an aisle that closes behind a mover ahead of its plan leaves no claim in it") {
    SetFloor set({cell(2, 6)});
    const int aisle = set.floor.grid().cell(cell(6, 6));
    const auto cells = set.floor.aisle_cells(aisle);
    const auto inside = [&](Vec2 place) {
        return std::ranges::find(cells, set.floor.grid().cell(place)) != cells.end();
    };
    set.send(0, cell(10, 6));
    set.step();
    auto &body = set.fleet.movers[0].body;
    const auto drives_ahead = [&] { return position(set.plan(0), set.now + 0.2); };
    while (!inside(body.position) || inside(drives_ahead())) {
        REQUIRE(set.now < 20);
        body.position = drives_ahead();
        set.step();
    }
    body.position = drives_ahead();
    REQUIRE(inside(position(set.plan(0), set.now + tick_seconds)));
    set.floor.close_aisle(aisle, true);
    set.step();
    CHECK(set.caused(PlanCause::displaced) == 1);
    CHECK_FALSE(inside(position(set.plan(0), set.now)));
}

TEST_CASE("an aisle that closes on the only way leaves no claim in it, and the mover its way up to it") {
    const Vec2 from = cell(2, 6);
    for (const bool goal_taken : {false, true}) {
        CAPTURE(goal_taken);
        auto blueprint = open_floor({from, cell(12, 0)});
        if (!goal_taken) {
            blueprint.zones.push_back({"wall", {0, 0}, {2600, 1200}});
            blueprint.zones.push_back({"wall", {0, 1400}, {2600, 1200}});
            blueprint.movers.pop_back();
        }
        SetFloor set(std::move(blueprint));
        const int aisle = set.floor.grid().cell(cell(6, 6));
        REQUIRE(set.floor.aisle_origin(aisle));
        const auto cells = set.floor.aisle_cells(aisle);
        const auto claims_it = [&] {
            for (double time = set.now; time < detail::claimed_until(set.plan(0)); time += 0.01)
                if (std::ranges::find(cells, set.floor.grid().cell(position(set.plan(0), time))) !=
                    cells.end())
                    return true;
            return false;
        };
        set.send(0, cell(10, 6));
        set.step();
        while (!claims_it()) {
            REQUIRE(set.now < 20);
            set.drive();
        }
        if (goal_taken)
            set.fleet.movers[1].body.position = cell(10, 6);
        set.floor.close_aisle(aisle, true);
        set.drive();
        CHECK(set.caused(PlanCause::displaced) == 1);
        CHECK(set.plan(0).planned);
        for (int tick = 0; tick < 1920; ++tick) {
            if (tick % 20 == 0)
                REQUIRE_FALSE(claims_it());
            set.drive();
        }
        CHECK(set.fleet.movers[0].body.position.x > from.x);
    }
}

TEST_CASE("on a factory floor, movers that drive by their plans never leave them and keep the clearance") {
    for (const std::string_view name : {"1680x960+", "3840x2400"}) {
        CAPTURE(name);
        SetFloor set(load_blueprint(floor_file(name)));
        const auto goals = set.floor.processing_goals();
        const auto &movers = set.fleet.movers;
        std::vector<std::size_t> trips(movers.size());
        float nearest = 1000;
        for (int tick = 0; tick < 4800; ++tick) {
            for (std::size_t index = 0; index < movers.size(); ++index)
                if (!movers[index].moving() && std::size_t(tick) % 240 == 13 * index % 240) {
                    const bool parked = movers[index].body.position == movers[index].parking;
                    set.send(index,
                             parked ? goals[(index + trips[index]++) % goals.size()] : movers[index].parking);
                }
            set.drive();
            for (std::size_t a = 0; a < movers.size(); ++a)
                for (std::size_t b = a + 1; b < movers.size(); ++b)
                    nearest = std::min(
                        nearest, gap(set.simulation, a, movers[a].body.position, b, movers[b].body.position));
        }
        CHECK(nearest >= detail::clearance_mm - 0.02f);
        CHECK(set.caused(PlanCause::left) == 0);
        CHECK(set.planning.counts().goal_tight > 0);
        CHECK(set.planning.counts().arrivals > 10);
    }
}

namespace {
std::vector<Vec2> free_cells(const kinetra::WeightedGrid &grid, Vec2 half_extents) {
    std::vector<Vec2> result;
    for (int id = 0; id < grid.width() * grid.height(); ++id)
        if (!grid.blocked(id) && grid.clear(grid.center(id), grid.center(id), half_extents))
            result.push_back(grid.center(id));
    return result;
}

void shuffle_cells(std::vector<Vec2> &cells, std::mt19937 &random) {
    REQUIRE(cells.size() % 2 == 1);
    for (std::size_t at = 1; at < cells.size(); at += 2) {
        const std::uint64_t first = at + 1, second = at + 2;
        const auto drawn = std::size_t(random() * (first * second) >> 32U);
        std::swap(cells[at], cells[drawn / second]);
        std::swap(cells[at + 1], cells[drawn % second]);
    }
}

SetFloor random_floor(std::mt19937 &random, std::size_t movers) {
    std::vector<Vec2> cells;
    for (int y = 0; y < 13; ++y)
        for (int x = 0; x < 13; ++x)
            cells.push_back(cell(x, y));
    shuffle_cells(cells, random);
    auto blueprint = open_floor({cells.begin(), cells.begin() + std::ptrdiff_t(movers)});
    for (std::size_t wall = movers; wall < movers + 40; ++wall)
        blueprint.zones.push_back({"wall", cells[wall] - Vec2{100, 100}, {200, 200}});
    return SetFloor(std::move(blueprint));
}
}

TEST_CASE("a claim ends where its mover can stand on, on random floors, whatever the others plan") {
    std::uint64_t extended = 0, failed = 0, displaced = 0;
    for (unsigned seed = 1; seed <= 8; ++seed) {
        CAPTURE(seed);
        std::mt19937 random(seed);
        auto set = random_floor(random, 10);
        auto &movers = set.fleet.movers;
        const auto cells = free_cells(set.floor.grid(), movers[0].body.half_extents);
        std::vector<MoverPlan> checked(movers.size());
        detail::PlanCheck check;
        for (int tick = 0; tick < 4800; ++tick) {
            for (std::size_t index = 0; index < movers.size(); ++index)
                if (!movers[index].moving() && random() % 240 == 0) {
                    movers[index].product.reset();
                    if (random() % 2 == 0)
                        movers[index].product = random() % 20;
                    set.send(index, cells[random() % cells.size()]);
                }
            set.drive();
            if (tick % 5 != 0)
                continue;
            const auto plans = set.planning.plans();
            const bool changed =
                !std::ranges::equal(checked, plans, [](const MoverPlan &before, const MoverPlan &plan) {
                    return before.planned == plan.planned && before.moving == plan.moving &&
                           same_way(before.claimed, plan.claimed);
                });
            if (changed) {
                checked.assign(plans.begin(), plans.end());
                check = set.planning.check(set.fleet);
            }
            REQUIRE(check.conflicts == 0);
            for (std::size_t index = 0; index < movers.size(); ++index) {
                CAPTURE(index);
                const auto &plan = set.plan(index);
                if (!plan.planned)
                    continue;
                REQUIRE(check.can_wait[index]);
                const auto &wait = plan.claimed.back();
                REQUIRE(wait.from == wait.to);
                REQUIRE(wait.start <= std::max(plan.asked, plan.tried) + detail::planning_horizon_seconds);
                REQUIRE(wait.end - set.now >= detail::planning_horizon_seconds);
                for (std::size_t part = 0; part + 1 < plan.claimed.size(); ++part) {
                    REQUIRE(plan.claimed[part].to == plan.segments[part].to);
                    REQUIRE(plan.claimed[part].end == plan.segments[part].end);
                    REQUIRE(plan.claimed[part].to == plan.claimed[part + 1].from);
                }
            }
        }
        extended += set.caused(PlanCause::extend);
        displaced += set.caused(PlanCause::displaced);
        failed += set.planning.counts().extend_failed;
        CHECK(set.caused(PlanCause::left) == 0);
    }
    CHECK(extended > 300);
    CHECK(displaced > 50);
    CHECK(failed > 10);
}

TEST_CASE("a plan that cannot be extended is kept, and its mover waits where its claim ends") {
    const Vec2 from = cell(0, 6), to = cell(12, 6);
    SetFloor set({from, cell(12, 0)});
    set.send(0, to);
    set.step();
    REQUIRE(set.needs(0) > detail::planning_horizon_seconds + 1);
    auto &blocker = set.fleet.movers[1].body;
    blocker.position = to;
    for (const double until = set.now + 3 * detail::planning_horizon_seconds; set.now < until;) {
        set.drive();
        REQUIRE(set.plan(0).planned);
        REQUIRE(detail::claimed_until(set.plan(0)) - set.now >= detail::planning_horizon_seconds);
        REQUIRE(set.planning.check(set.fleet).conflicts == 0);
    }
    CHECK(set.planning.counts().extend_failed > 10);
    CHECK(set.caused(PlanCause::left) == 0);
    const auto &body = set.fleet.movers[0].body;
    CHECK(body.position.x > from.x + 1000);
    CHECK(body.position.x < to.x - 150);
    blocker.position = cell(12, 0);
    for (const double until = set.now + 5; set.now < until && set.fleet.movers[0].moving();)
        set.drive();
    CHECK(body.position == to);
}

TEST_CASE("a mover whose way is taken drives the free first part of its plan") {
    const Vec2 from = cell(2, 6), to = cell(8, 6);
    SetFloor set({from, cell(12, 0)});
    set.send(0, to);
    for (int tick = 0; tick < 60; ++tick)
        set.drive();
    set.fleet.movers[1].body.position = to;
    set.drive();
    CHECK(set.caused(PlanCause::displaced) == 1);
    REQUIRE(set.plan(0).planned);
    for (const double until = set.now + 3; set.now < until;)
        set.drive();
    CHECK(set.caused(PlanCause::left) == 0);
    CHECK(set.fleet.movers[0].body.position.x > from.x + 700);
    CHECK(set.planning.check(set.fleet).conflicts == 0);
}

TEST_CASE("a mover between two parked ones keeps its plan when its way is taken on its first metres") {
    const Vec2 from = cell(6, 1), goal = cell(6, 7);
    const Vec2 beside{mover_spec(Model::apm4220).dimension.x + 5, 0};
    SetFloor set({from, from - beside, from + beside, cell(12, 12)});
    set.send(0, goal);
    set.step();
    REQUIRE(set.plan(0).planned);
    REQUIRE(set.plan(0).start_tight);
    const auto first = std::ranges::find_if(set.plan(0).segments,
                                            [](const auto &segment) { return segment.from != segment.to; });
    const double halfway = (first->start + first->end) / 2;
    const Vec2 end = first->to;
    while (set.now < halfway)
        set.drive();
    set.fleet.movers[3].body.position = goal;
    set.drive();
    REQUIRE(set.caused(PlanCause::displaced) == 1);
    REQUIRE(set.planning.counts().goal_taken == 1);
    CHECK(set.plan(0).planned);
    CHECK(set.planning.check(set.fleet).conflicts == 0);
    for (const double until = set.now + 1; set.now < until;)
        set.drive();
    CHECK(set.fleet.movers[0].body.position.y >= end.y);
}

namespace {
Blueprint one_lane(const std::vector<Vec2> &places) {
    auto result = open_floor(places);
    result.zones.push_back({"wall", {0, 0}, {2600, 1200}});
    result.zones.push_back({"wall", {0, 1400}, {2600, 1200}});
    return result;
}
}

TEST_CASE("a mover that loses its plan has it back when the others leave it room, but not for ever") {
    const Vec2 west = cell(0, 6), dead_end = cell(6, 6), niche = cell(3, 5);
    auto lane = open_floor({dead_end, west, niche});
    lane.zones = {{"wall", {0, 0}, {2600, 1000}},
                  {"wall", {0, 1000}, {600, 200}},
                  {"wall", {800, 1000}, {1800, 200}},
                  {"wall", {0, 1400}, {2600, 1200}},
                  {"wall", {1400, 1200}, {1200, 200}}};
    SetFloor set(std::move(lane));
    set.fleet.movers[1].product = 1;
    set.fleet.movers[2].product = 2;
    set.step();
    set.send(0, niche);
    for (const double until = set.now + 2; set.now < until;)
        set.drive();
    const auto before = set.plan(0);
    const Vec2 waiting = set.fleet.movers[0].body.position;
    REQUIRE(before.planned);
    REQUIRE(position(before, set.now + 1) == waiting);
    const auto displaced = set.caused(PlanCause::displaced);
    set.send(1, dead_end);
    set.drive();
    CHECK(set.caused(PlanCause::displaced) > displaced);
    CHECK(same_plan(set.plan(0), before));
    bool goes_on = false;
    for (const double until = set.now + 8; set.now < until; set.drive()) {
        goes_on = goes_on || !set.plan(0).planned;
        REQUIRE(set.planning.check(set.fleet).conflicts == 0);
    }
    CHECK(goes_on);
}

namespace {
Blueprint ring_road(const std::vector<Vec2> &places) {
    auto ring = open_floor(places);
    ring.zones = {{"wall", {200, 200}, {2200, 2200}}};
    return ring;
}
}

TEST_CASE("a mover does not wait where others shut it in: it goes round, or claims less of its way") {
    const Vec2 goal = cell(12, 0), behind = cell(3, 0), ahead = cell(10, 0);
    for (const bool waits : {true, false})
        for (const bool shut_in : {true, false}) {
            CAPTURE(waits);
            CAPTURE(shut_in);
            SetFloor set(ring_road({cell(1, 0), waits ? cell(8, 0) : cell(12, 12), cell(0, 3)}));
            set.fleet.movers[1].product = 1;
            set.step();
            if (!waits)
                set.send(1, ahead);
            if (shut_in)
                set.send(2, behind);
            set.send(0, goal);
            set.step();
            const auto &plan = set.plan(0);
            REQUIRE(plan.planned);
            CHECK((plan.claimed.back().to.x < behind.x) == shut_in);
            const bool straight = std::ranges::all_of(
                plan.segments, [&](const auto &segment) { return segment.to.y == goal.y; });
            CHECK(straight == !(waits && shut_in));
            CHECK(set.planning.check(set.fleet).conflicts == 0);
        }
}

TEST_CASE("a mover goes round others that shut it in, also from a place close beside another's") {
    const Vec2 from = cell(1, 0), goal = cell(12, 0), behind = cell(3, 0);
    for (const float apart : {15.f, 5.f}) {
        CAPTURE(apart);
        const Vec2 beside = from + Vec2{mover_spec(Model::apm4220).dimension.x + apart, 0};
        SetFloor set(ring_road({from, cell(8, 0), cell(0, 3), cell(12, 12)}));
        set.fleet.movers[1].product = 1;
        set.step();
        set.send(2, behind);
        set.send(3, beside);
        set.send(0, goal);
        set.step();
        const auto &plan = set.plan(0);
        REQUIRE(plan.planned);
        CHECK(plan.claimed.back().to.x < behind.x);
        CHECK(plan.start_tight == (apart < 10));
        CHECK(set.planning.check(set.fleet).conflicts == 0);
    }
}

TEST_CASE("a mover goes round others that shut it in, also to a goal close beside another's") {
    const Vec2 from = cell(1, 0), goal = cell(12, 0), behind = cell(3, 0);
    for (const float apart : {15.f, 5.f}) {
        CAPTURE(apart);
        const Vec2 beside = goal - Vec2{mover_spec(Model::apm4220).dimension.x + apart, 0};
        SetFloor set(ring_road({from, cell(8, 0), cell(0, 3), cell(12, 12)}));
        set.fleet.movers[1].product = 1;
        set.step();
        set.send(2, behind);
        set.send(3, beside);
        set.send(0, goal);
        set.step();
        const auto &plan = set.plan(0);
        REQUIRE(plan.planned);
        CHECK(plan.claimed.back().to.x < behind.x);
        CHECK(plan.goal_tight == (apart < 10));
        CHECK(set.planning.check(set.fleet).conflicts == 0);
    }
}

TEST_CASE("a mover whose goal is out of reach from here too keeps a claim that ends where it stands") {
    const Vec2 niche = cell(3, 5) - Vec2{0, 40}, close_behind = cell(3, 6) - Vec2{380, 0};
    auto lane = open_floor({niche, close_behind});
    lane.zones = {{"wall", {0, 0}, {2600, 1000}},
                  {"wall", {0, 1000}, {600, 200}},
                  {"wall", {800, 1000}, {1800, 200}},
                  {"wall", {0, 1400}, {2600, 1200}}};
    SetFloor set(std::move(lane));
    set.fleet.movers[1].product = 1;
    set.send(1, cell(11, 6));
    set.send(0, cell(12, 6));
    set.step();
    const auto &plan = set.plan(0);
    REQUIRE(plan.planned);
    REQUIRE(plan.segments.front().from != plan.segments.front().to);
    CHECK(plan.claimed.back().from == niche);
    CHECK(plan.claimed.back().to == niche);
    CHECK(set.planning.check(set.fleet).conflicts == 0);
}

namespace {
Blueprint corner_between_two_stops(Vec2 beside_its_goal) {
    auto corner = open_floor({cell(0, 8), cell(5, 12), beside_its_goal});
    corner.zones = {{"wall", {200, 2000}, {200, 200}}};
    return corner;
}
}

TEST_CASE("a mover stays out of a corner whose ways out are the goals of others, who go round it") {
    const Vec2 goal = cell(0, 9), corner = cell(0, 12);
    SetFloor set(corner_between_two_stops(goal + Vec2{8, 0}));
    set.send(1, cell(1, 12));
    set.send(2, goal);
    set.step();
    REQUIRE(set.plan(2).planned);
    set.send(0, cell(0, 11));
    bool into_the_corner = false;
    const double sent = set.now;
    while (set.fleet.movers[2].moving() && set.now < sent + 2) {
        set.drive();
        into_the_corner = into_the_corner || set.plan(2).claimed.back().to == corner;
        REQUIRE(set.planning.check(set.fleet).conflicts == 0);
    }
    CHECK(set.caused(PlanCause::displaced) > 0);
    CHECK_FALSE(into_the_corner);
    CHECK(set.fleet.movers[2].body.position == goal);
    while (set.fleet.movers[0].moving() && set.now < sent + 8) {
        set.drive();
        REQUIRE(set.planning.check(set.fleet).conflicts == 0);
    }
    CHECK(set.fleet.movers[0].body.position == cell(0, 11));
}

TEST_CASE("a mover that stays out of a corner in the first tick counts on movers that come after it") {
    const Vec2 goal = cell(0, 9), beside_its_goal = goal + Vec2{8, 0};
    auto floor = corner_between_two_stops(beside_its_goal);
    floor.movers.push_back({"3", Model::apm4220, cell(9, 3) - mover_spec(Model::apm4220).dimension / 2});
    SetFloor set(floor);
    set.send(0, cell(0, 11));
    set.send(1, cell(1, 12));
    set.send(2, goal);
    set.send(3, cell(9, 9));
    set.planning = {};
    set.step();
    CHECK_FALSE(set.plan(2).planned);
    CHECK(set.plan(2).position == beside_its_goal);
    CHECK(set.plan(3).planned);
}

TEST_CASE("a mover stays out of a corner when the other goes round it before a third comes up behind") {
    const Vec2 goal = cell(0, 9), behind = cell(0, 8);
    auto floor = corner_between_two_stops(goal + Vec2{8, 0});
    floor.movers.push_back({"3", Model::apm4220, cell(0, 4) - mover_spec(Model::apm4220).dimension / 2});
    SetFloor set(floor);
    set.fleet.movers[3].product = 1;
    set.send(1, cell(1, 12));
    set.send(2, goal);
    set.step();
    set.send(3, behind);
    set.send(0, cell(0, 11));
    bool into_the_corner = false;
    const double sent = set.now;
    while ((set.fleet.movers[0].moving() || set.fleet.movers[3].moving()) && set.now < sent + 8) {
        set.drive();
        into_the_corner = into_the_corner || set.plan(2).claimed.back().to == cell(0, 12);
        REQUIRE(set.planning.check(set.fleet).conflicts == 0);
    }
    CHECK_FALSE(into_the_corner);
    CHECK(set.fleet.movers[0].body.position == cell(0, 11));
    CHECK(set.fleet.movers[3].body.position == behind);
}

TEST_CASE("a mover stays out of a corner when the other follows a mover with a product to the same stop") {
    const Vec2 goal = cell(0, 9), stop = cell(0, 11);
    for (const Vec2 from : {cell(4, 9), cell(4, 11), cell(5, 8)}) {
        CAPTURE(from.x);
        CAPTURE(from.y);
        auto floor = corner_between_two_stops(goal + Vec2{8, 0});
        floor.movers.push_back({"3", Model::apm4220, from - mover_spec(Model::apm4220).dimension / 2});
        SetFloor set(floor);
        set.fleet.movers[3].product = 1;
        set.send(1, cell(1, 12));
        set.send(2, goal);
        set.send(3, stop);
        set.step();
        REQUIRE(set.plan(2).planned);
        REQUIRE(set.plan(3).planned);
        const auto displaced = set.caused(PlanCause::displaced);
        set.send(0, stop);
        bool into_the_corner = false;
        const double sent = set.now;
        while (set.fleet.movers[2].moving() && set.now < sent + 2) {
            set.drive();
            into_the_corner = into_the_corner || set.plan(2).claimed.back().to == cell(0, 12);
            REQUIRE(set.planning.check(set.fleet).conflicts == 0);
        }
        CHECK(set.caused(PlanCause::displaced) > displaced);
        CHECK_FALSE(into_the_corner);
        CHECK(set.fleet.movers[2].body.position == goal);
        while (set.fleet.movers[3].moving() && set.now < sent + 8)
            set.drive();
        REQUIRE(set.fleet.movers[3].body.position == stop);
        REQUIRE(set.fleet.movers[0].moving());
        set.send(3, cell(6, 3));
        while (set.fleet.movers[0].moving() && set.now < sent + 20)
            set.drive();
        CHECK(set.fleet.movers[0].body.position == stop);
    }
}

TEST_CASE("a mover in the only way of another makes room in a corner that others then shut") {
    const Vec2 corner = cell(0, 0), stop = cell(0, 1);
    SetFloor set(ring_road({cell(0, 10), cell(4, 0), cell(0, 4)}));
    set.send(1, cell(1, 0));
    set.send(0, stop);
    set.step();
    set.send(2, cell(2, 12));
    bool into_the_corner = false;
    const double sent = set.now;
    while (set.fleet.movers[0].moving() && set.now < sent + 12) {
        set.drive();
        into_the_corner = into_the_corner || set.plan(2).claimed.back().to == corner;
        REQUIRE(set.planning.check(set.fleet).conflicts == 0);
    }
    CHECK(into_the_corner);
    CHECK(set.fleet.movers[0].body.position == stop);
}

TEST_CASE("three movers on a ring road do not wait for each other for good") {
    Blueprint ring = open_floor({cell(7, 4), cell(7, 6), cell(5, 7)});
    ring.dimension = {1600, 1600};
    ring.zones = {{"wall", {200, 200}, {1200, 1200}}};
    SetFloor set(ring);
    set.fleet.movers[0].product = 951;
    set.fleet.movers[2].product = 753;
    const auto drive = [&](double seconds) {
        for (const double until = set.now + seconds; set.now < until;) {
            set.drive();
            REQUIRE(set.planning.check(set.fleet).conflicts == 0);
        }
    };
    set.send(0, cell(0, 5));
    drive(0.6);
    set.send(1, cell(5, 0));
    drive(0.8);
    set.send(2, cell(4, 0));
    drive(0.4);
    set.send(1, cell(0, 4));
    const auto displaced = set.caused(PlanCause::displaced);
    drive(20);
    CHECK(set.caused(PlanCause::displaced) > displaced);
    for (std::size_t mover = 0; mover < 3; ++mover) {
        CAPTURE(mover);
        CHECK_FALSE(set.fleet.movers[mover].moving());
    }
}

TEST_CASE("a mover that stands with a product blocks a way for some seconds, a parked mover for ever") {
    const Vec2 west = cell(2, 6), middle = cell(6, 6), east = cell(10, 6);
    for (const bool goes_on : {true, false}) {
        CAPTURE(goes_on);
        SetFloor set(one_lane({west, middle}));
        if (goes_on)
            set.fleet.movers[1].product = 1;
        set.step();
        set.send(0, east);
        set.step();
        CHECK(set.plan(0).planned == goes_on);
        CHECK(std::isinf(detail::claimed_until(set.plan(1))) != goes_on);
        for (const double until = set.now + 10; set.now < until;) {
            set.drive();
            for (const std::size_t mover : {0u, 1u})
                REQUIRE(detail::claimed_until(set.plan(mover)) - set.now >= detail::planning_horizon_seconds);
            REQUIRE(set.planning.check(set.fleet).conflicts == 0);
            REQUIRE(set.fleet.movers[0].body.position.x < middle.x - 155);
        }
    }
}

TEST_CASE("a mover that waits goes on soon after what it waited for is gone") {
    const Vec2 west = cell(2, 6), middle = cell(6, 6), east = cell(10, 6);
    for (const double waited : {2.2, 2.7, 3.2, 3.7}) {
        CAPTURE(waited);
        SetFloor set(one_lane({west, middle}));
        set.fleet.movers[1].product = 1;
        set.step();
        set.send(0, east);
        for (const double until = set.now + waited; set.now < until;)
            set.drive();
        REQUIRE(set.plan(0).planned);
        const Vec2 stop = set.fleet.movers[0].body.position;
        set.fleet.movers[1].body.position = cell(12, 6);
        const double gone = set.now;
        while (set.fleet.movers[0].moving() && set.now < gone + 10)
            set.drive();
        CHECK(set.now < gone + detail::plan_interval_seconds + set.straight(stop, east) + 4 * tick_seconds);
    }
}

TEST_CASE("a neighbour that will go on lets a mover beside it at its goal, as a parked one does") {
    const Vec2 from = cell(2, 6), goal = cell(8, 6);
    SetFloor set({from, cell(8, 8)});
    auto &neighbour = set.fleet.movers[1];
    neighbour.body.position = goal + Vec2{0, 2 * neighbour.body.half_extents.y + 5};
    neighbour.product = 1;
    set.step();
    set.send(0, goal);
    set.step();
    REQUIRE(set.plan(0).planned);
    CHECK(set.plan(0).goal_tight);
    CHECK(set.needs(0) == doctest::Approx(set.straight(from, goal)).epsilon(0.01));
}

TEST_CASE("every mover that is not parked in has a way out of its place while all others are parked") {
    int ways = 0;
    for (const std::string_view floor : {"test-environment", "1680x960+"}) {
        CAPTURE(floor);
        const auto movers = SetFloor(load_blueprint(floor_file(floor))).fleet.movers.size();
        for (std::size_t mover = 0; mover < movers; ++mover) {
            CAPTURE(mover);
            SetFloor set(load_blueprint(floor_file(floor)));
            if (set.fleet.parks_enclosed(mover))
                continue;
            ++ways;
            set.send(mover, set.floor.processing_goals().front());
            set.step();
            CHECK(set.plan(mover).planned);
        }
    }
    CHECK(ways > 10);
}

namespace {
using Held = std::tuple<std::size_t, double, double, float, float, float, float, float, float, float>;

Held held(std::size_t owner, const kinetra::TrajectorySegment &segment, const kinetra::ConvexShape &shape,
          float margin) {
    const Vec2 corner = shape.core().front();
    return {owner,        segment.start, segment.end, segment.from.x, segment.from.y,
            segment.to.x, segment.to.y,  margin,      corner.x,       corner.y};
}

std::vector<Held> promised_by(std::span<const MoverPlan> plans) {
    std::vector<Held> result;
    for (std::size_t owner = 0; owner < plans.size(); ++owner) {
        const auto &plan = plans[owner];
        for (const auto &segment : plan.claimed) {
            const auto touches = [&](Vec2 place) { return segment.from == place || segment.to == place; };
            const bool tight = (plan.start_tight && touches(plan.position)) ||
                               (plan.goal_tight && touches(plan.destination));
            result.push_back(held(owner, segment, plan.shape.shape, tight ? 0 : plan.shape.margin));
        }
    }
    std::ranges::sort(result);
    return result;
}

std::vector<Held> kept_by(const detail::Planning &planning) {
    const auto &table = planning.reservations();
    std::vector<Held> result;
    for (std::size_t index = 0; index < table.reservations().size(); ++index) {
        const auto &[owner, segment] = table.reservations()[index];
        const auto &shape = table.shape(index);
        result.push_back(held(owner, segment, shape.shape, shape.margin));
    }
    std::ranges::sort(result);
    return result;
}

void keeps_every_claim(PlannedRun &run, int ticks) {
    for (int tick = 0; tick < ticks; ++tick) {
        run.tick();
        CAPTURE(run.simulation.ticks());
        REQUIRE(run.planning.plans().size() == run.simulation.fleet().movers.size());
        REQUIRE(kept_by(run.planning) == promised_by(run.planning.plans()));
    }
}

Simulation with_a_wall_and_a_mover(const Simulation &run) {
    const auto draft = test::draft_of(run);
    const auto &grid = run.floor_plan().grid();
    const auto changed = [&](const Simulation &before, const auto &place) {
        for (int cell = 0; cell < grid.width() * grid.height(); ++cell)
            try {
                if (const auto result = place(cell); std::holds_alternative<Edit>(result))
                    return changed_floor(before, std::get<Edit>(result).floor);
            } catch (const std::invalid_argument &) {
                continue;
            }
        throw std::runtime_error("no free cell");
    };
    const auto walled = changed(run, [&](int cell) { return place_wall(draft, cell); });
    const auto next = test::draft_of(walled);
    return changed(walled, [&](int cell) { return place_unit(next, Model::apm4220, cell); });
}
}

namespace {
Blueprint crossing_lanes(const std::vector<Vec2> &places) {
    auto result = open_floor(places);
    for (const Vec2 corner : {Vec2{0, 0}, Vec2{1400, 0}, Vec2{0, 1400}, Vec2{1400, 1400}})
        result.zones.push_back({"wall", corner, {1200, 1200}});
    return result;
}

struct DrivenFloor : SetFloor {
    explicit DrivenFloor(Blueprint blueprint) : SetFloor(std::move(blueprint)) {
        motion.settings.profile = SteeringProfile::reciprocal;
        motion.settings.geometry.guaranteed_avoidance = true;
        motion.settings.planning.wait_for_graph = motion.settings.planning.reservations = true;
        REQUIRE(plans_drive(motion.settings));
    }

    void send_along(std::size_t mover, Vec2 goal) {
        send(mover, goal);
        fleet.movers[mover].route.follow({goal});
    }

    void yield_to(std::size_t mover, Vec2 refuge) {
        fleet.yields.resize(fleet.movers.size());
        fleet.yields[mover].emplace().route.follow({refuge});
    }

    void step() {
        SetFloor::step();
        steer();
    }

    void drive() {
        for (std::size_t index = 0; index < fleet.movers.size(); ++index) {
            const auto &plan = planning.plans()[index];
            if (!plan.planned || !fleet.movers[index].moving())
                continue;
            std::vector<Vec2> left;
            for (const auto &segment : plan.segments)
                if (segment.from != segment.to && segment.end > now + tick_seconds)
                    left.push_back(segment.to);
            if (left.empty())
                left.push_back(plan.destination);
            driven(index).follow(std::move(left));
        }
        SetFloor::drive();
        steer();
    }

    kinetra::RouteFollower &driven(std::size_t mover) {
        return fleet.yields_to_cycle(mover) ? fleet.yields[mover]->route : fleet.movers[mover].route;
    }

    std::vector<Vec2> route(std::size_t mover) {
        const auto places = driven(mover).route();
        return {places.begin(), places.end()};
    }

    void steer() {
        detail::Goals goals{floor, fleet, traffic, passing, log, motion, 0};
        planning.steer(goals);
    }

    void hold() {
        fleet.controls.assign(fleet.movers.size(), std::nullopt);
        planning.hold(fleet);
    }

    std::vector<std::size_t> holders(std::size_t mover) const {
        const auto graph = detail::wait_graph(fleet, traffic, passing, motion_step, motion, &planning);
        const auto found = graph.holders(mover);
        return {found.begin(), found.end()};
    }

    detail::Traffic traffic{floor};
    detail::PredictivePassing passing;
    detail::MotionStep motion_step;
    detail::EventLog log;
};
}

TEST_CASE("a mover that waits for its departure waits for no other mover, and does not stall") {
    DrivenFloor set(crossing_lanes({cell(1, 6), cell(6, 1), cell(6, 0)}));
    set.send_along(0, cell(11, 6));
    set.send_along(1, cell(6, 11));
    set.step();
    int stood = 0;
    for (const double until = set.now + 10; set.now < until && set.fleet.movers[1].moving(); set.drive()) {
        const bool waits = set.planning.waits_until_departure(1);
        set.fleet.progress[1].no_progress = 7;
        set.hold();
        REQUIRE(set.fleet.progress[1].no_progress == (waits ? 0u : 7u));
        if (!waits)
            continue;
        ++stood;
        const auto &waiting = set.fleet.movers[1].body;
        auto &ahead = set.fleet.movers[2].body;
        const Vec2 parked = ahead.position;
        ahead.position = waiting.position + Vec2{0, 2 * waiting.half_extents.y + 5};
        REQUIRE(detail::nearest_on_route(set.fleet, set.motion, 1) == 2);
        REQUIRE(set.holders(1).empty());
        ahead.position = parked;
    }
    CHECK(stood > 20);
    CHECK_FALSE(set.fleet.movers[1].moving());
}

TEST_CASE("a mover at the end of its claim waits for the mover whose claim is in its way") {
    DrivenFloor set(one_lane({cell(2, 6), cell(8, 6)}));
    set.fleet.movers[1].product = 1;
    set.step();
    set.send(0, cell(11, 6));
    set.step();
    for (const double until = set.now + 6; set.now < until;)
        set.drive();
    REQUIRE(set.plan(0).planned);
    REQUIRE_FALSE(set.planning.waits_until_departure(0));
    REQUIRE_FALSE(detail::nearest_on_route(set.fleet, set.motion, 0));
    CHECK(set.holders(0) == std::vector<std::size_t>{1});
    CHECK(set.holders(1).empty());
}

TEST_CASE("no mover waits for one that gives way to it") {
    auto lanes = open_floor({cell(0, 6), cell(10, 3)});
    for (const Vec2 corner : {Vec2{0, 0}, Vec2{0, 1400}})
        lanes.zones.push_back({"wall", corner, {2000, 1200}});
    DrivenFloor set(std::move(lanes));
    set.send(0, cell(12, 6));
    set.send(1, cell(10, 9));
    set.step();
    REQUIRE(set.plan(0).planned);
    REQUIRE(set.plan(1).planned);
    CHECK(set.planning.waits_for(set.fleet, 0).empty());
    set.fleet.movers[1].product = 1;
    CHECK(set.planning.waits_for(set.fleet, 0) == std::vector<std::size_t>{1});
}

TEST_CASE("a mover without a plan waits for the mover on the place it needs") {
    DrivenFloor set(open_floor({cell(2, 6), cell(8, 6), cell(10, 10)}));
    set.send(0, cell(8, 6));
    set.step();
    REQUIRE_FALSE(set.plan(0).planned);
    CHECK(set.holders(0) == std::vector<std::size_t>{1});
}

TEST_CASE("a mover that makes way drives its plan to the refuge and keeps the route to its goal") {
    const Vec2 goal = cell(11, 6), refuge = cell(6, 11);
    DrivenFloor set(crossing_lanes({cell(6, 1), cell(1, 6)}));
    set.send_along(1, goal);
    set.yield_to(1, refuge);
    set.step();
    REQUIRE(set.plan(1).planned);
    CHECK(set.plan(1).destination == refuge);
    set.steer();
    const auto route = set.fleet.movers[1].route.route();
    CHECK(std::vector<Vec2>(route.begin(), route.end()) == std::vector<Vec2>{goal});
    const auto way = set.fleet.yields[1]->route.route();
    CHECK(way.size() > 1);
    CHECK(way.back() == refuge);
}

TEST_CASE("a mover that makes way stops where its plan to the refuge stops") {
    DrivenFloor set(crossing_lanes({cell(1, 6), cell(6, 1)}));
    set.send_along(0, cell(11, 6));
    set.send(1, cell(11, 6));
    set.fleet.movers[1].route.follow(std::vector<Vec2>(30, cell(11, 6)));
    set.yield_to(1, cell(6, 11));
    set.step();
    int stood = 0;
    for (const double until = set.now + 10; set.now < until && set.fleet.movers[0].moving(); set.drive()) {
        set.steer();
        set.hold();
        if (set.planning.waits_until_departure(1)) {
            ++stood;
            REQUIRE(set.fleet.controls[1]);
            CHECK(set.fleet.controls[1]->zone == detail::plan_control);
            CHECK(set.fleet.controls[1]->target == set.fleet.movers[1].body.position);
        }
        detail::MakeWay::steer_yields(set.floor, set.fleet, set.motion);
    }
    CHECK(stood > 20);
}

TEST_CASE("a mover that makes way by its plan is steered on past its stops, and holds nobody up") {
    for (const bool planned : {true, false}) {
        CAPTURE(planned);
        DrivenFloor set(one_lane({cell(4, 6), cell(5, 6)}));
        set.motion.settings.planning.reservations = planned;
        set.send_along(0, cell(11, 6));
        set.send_along(1, cell(2, 6));
        set.yield_to(1, cell(5, 6));
        set.fleet.yields[1]->beneficiary = 0;
        set.fleet.controls.assign(2, std::nullopt);
        set.fleet.movers[1].body.velocity = {1, 0};
        detail::MakeWay::steer_yields(set.floor, set.fleet, set.motion);
        CHECK(set.fleet.controls[0].has_value() != planned);
        REQUIRE(set.fleet.controls[1]);
        CHECK(set.fleet.controls[1]->zone == detail::yield_control);

        set.fleet.controls.assign(2, std::nullopt);
        set.fleet.controls[1] = detail::TrafficControl{detail::plan_control, cell(4, 6), false};
        set.fleet.movers[1].body.velocity = {};
        detail::MakeWay::steer_yields(set.floor, set.fleet, set.motion);
        CHECK(set.fleet.controls[1]->zone == detail::plan_control);
        CHECK(set.fleet.yields[1]->arrived == planned);
    }
}

namespace {
std::vector<Vec2> places_of(const MoverPlan &plan) {
    std::vector<Vec2> places;
    for (const auto &segment : plan.segments)
        if (segment.from != segment.to)
            places.push_back(segment.to);
    if (places.empty())
        places.push_back(plan.destination);
    return places;
}
}

TEST_CASE("a plan ends when its mover is given another route, and the next plan gives the mover its own") {
    const Vec2 from = cell(2, 6), goal = cell(10, 6);
    const std::vector<Vec2> around{cell(2, 8), cell(10, 8), goal};
    for (const bool goal_taken : {false, true}) {
        CAPTURE(goal_taken);
        DrivenFloor set(open_floor({from, cell(12, 0)}));
        set.send_along(0, goal);
        set.step();
        set.drive();
        REQUIRE(set.plan(0).planned);
        const double given = set.plan(0).given;
        set.fleet.movers[0].route.follow(around);
        if (goal_taken)
            set.fleet.movers[1].body.position = goal;
        set.step();
        CHECK(set.caused(PlanCause::rerouted) == 1);
        CHECK(set.planning.counts().goals == 1);
        CHECK(set.plan(0).given == given);
        CHECK(set.plan(0).tried == set.now);
        CHECK(set.plan(0).planned != goal_taken);
        CHECK(set.route(0) == (goal_taken ? around : places_of(set.plan(0))));
        set.step();
        CHECK(set.caused(PlanCause::rerouted) == 1);
    }
}

TEST_CASE("a route past the next bend ends the plan of a mover over half a second of driving before it") {
    auto floor = open_floor({cell(2, 2)});
    floor.zones.push_back({"wall", {600, 0}, {2000, 1800}});
    for (const float before : {260.f, 140.f}) {
        CAPTURE(before);
        DrivenFloor set(floor);
        const auto half_a_second = float(set.motion.settings.speed / 2);
        const auto left = [&set](Vec2 place) {
            return kinetra::distance(set.fleet.movers[0].body.position, place);
        };
        set.send_along(0, cell(10, 10));
        set.step();
        const auto places = places_of(set.plan(0));
        const auto past = std::ranges::find_if(places, [&](Vec2 place) { return place.x > places[0].x; });
        REQUIRE(past - places.begin() > 3);
        REQUIRE(past != places.end());
        const Vec2 bend = *(past - 1);
        while (left(bend) > before) {
            REQUIRE(set.now < 20);
            set.drive();
        }
        REQUIRE((left(bend) > half_a_second) == (before > half_a_second));
        REQUIRE(set.caused(PlanCause::rerouted) == 0);
        set.fleet.movers[0].route.follow({past, places.end()});
        set.step();
        CHECK(set.caused(PlanCause::rerouted) == (before > half_a_second ? 1 : 0));
    }
}

TEST_CASE("a plan stays when its mover is given a route along the same way, and the mover keeps its stop") {
    DrivenFloor set(crossing_lanes({cell(1, 6), cell(6, 1)}));
    const Vec2 goal = cell(6, 11);
    set.send_along(0, cell(11, 6));
    set.send_along(1, goal);
    set.step();
    int stood = 0;
    for (const double until = set.now + 10; set.now < until && set.fleet.movers[1].moving();) {
        set.drive();
        if (!set.planning.waits_until_departure(1))
            continue;
        ++stood;
        const auto own = set.route(1);
        const Vec2 stop = set.fleet.movers[1].body.position, next = own.front() == stop ? own[1] : own[0];
        auto longer = own;
        const auto after = std::ranges::find(longer, next);
        REQUIRE(after != longer.end());
        longer.erase(longer.begin(), after);
        longer.insert(longer.begin(), 3, stop + (next - stop) / 2);
        set.fleet.movers[1].route.follow(longer);
        set.hold();
        REQUIRE(set.fleet.controls[1]);
        REQUIRE(set.fleet.controls[1]->target == stop);
    }
    CHECK(stood > 20);
    CHECK(set.caused(PlanCause::rerouted) == 0);
}

TEST_CASE("a mover that is planned twice in one tick drives the route of the plan it keeps") {
    const auto at = [](int x, int y) { return Vec2{float(400 * x + 200), float(400 * y + 200)}; };
    const Vec2 fork = at(1, 4), goal = at(6, 4), elsewhere = at(8, 8);
    auto floor = open_floor({fork + Vec2{0, 40}, fork + Vec2{0, 360}, at(3, 4) - Vec2{100, 0}, elsewhere});
    floor.dimension = {3600, 3600};
    floor.cell_size = {400, 400};
    floor.zones.push_back({"wall", {800, 1200}, {1600, 400}});
    floor.zones.push_back({"wall", {800, 2000}, {2800, 400}});
    DrivenFloor set(std::move(floor));
    set.fleet.movers[1].product = 1;
    set.fleet.movers[0].product = 2;
    set.fleet.movers[2].product = 3;
    set.send_along(0, goal);
    set.send_along(1, at(4, 2));
    set.send_along(2, elsewhere);
    set.step();
    REQUIRE(set.caused(PlanCause::goal) == 3);
    REQUIRE(set.caused(PlanCause::displaced) == 1);
    REQUIRE(set.planning.counts().no_place_to_wait == 1);
    REQUIRE(set.planning.counts().goal_taken == 1);
    REQUIRE(set.plan(0).planned);
    CHECK(set.plan(0).promised);
    CHECK(set.planning.counts().goals_without_plan == 1);
    CHECK(set.route(0) == places_of(set.plan(0)));
    CHECK(set.planning.check(set.fleet).conflicts == 0);
}

TEST_CASE("the planner's reservations are the claims of all plans after every tick, whatever stops a mover") {
    PlannedRun run("4320x2400");
    auto settings = run.simulation.motion_settings();
    settings.planning = {
        .wait_for_graph = true, .detour_clearance = true, .assignment = WorkAssignment::together};
    run.simulation.configure_motion(settings);
    keeps_every_claim(run, 1200);
    const auto &grid = run.simulation.floor_plan().grid();
    int aisle = 0;
    while (!run.simulation.floor_plan().aisle_origin(aisle))
        REQUIRE(++aisle < grid.width() * grid.height());
    const auto &movers = run.simulation.fleet().movers;
    while (std::ranges::none_of(movers, &Mover::moving)) {
        REQUIRE(run.simulation.time() < 60);
        keeps_every_claim(run, 1);
    }
    const auto broken = std::size_t(std::ranges::find_if(movers, &Mover::moving) - movers.begin());
    for (const bool active : {true, false}) {
        REQUIRE(run.simulation.disrupt({DisruptionKind::aisle_block, std::size_t(aisle), active}));
        REQUIRE(run.simulation.disrupt({DisruptionKind::mover_failure, broken, active}));
        keeps_every_claim(run, 1200);
    }
    CHECK(run.planning.counts().by_cause[std::size_t(PlanCause::displaced)] > 0);
    CHECK(run.planning.counts().by_cause[std::size_t(PlanCause::extend)] > 0);
}

TEST_CASE("the planner's reservations are the claims of all plans after a changed floor and a restored run") {
    PlannedRun run("4320x2400");
    keeps_every_claim(run, 1200);
    std::stringstream stored;
    store_snapshot(stored, run.simulation);
    run.simulation = restored_snapshot(stored);
    keeps_every_claim(run, 600);
    run.planning = {};
    keeps_every_claim(run, 600);
    const auto movers = run.simulation.fleet().movers.size();
    run.simulation = with_a_wall_and_a_mover(run.simulation);
    REQUIRE(run.simulation.fleet().movers.size() == movers + 1);
    run.planning = {};
    keeps_every_claim(run, 1200);
    CHECK(run.planning.counts().by_cause[std::size_t(PlanCause::displaced)] > 0);
}
