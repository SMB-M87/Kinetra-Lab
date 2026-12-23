#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/detail/planning.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/showcase.h"

#include <doctest/doctest.h>

#include <kinetra/simulation/reservations.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <numeric>
#include <string>
#include <string_view>
#include <tuple>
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
    explicit PlannedRun(std::string_view floor)
        : simulation(load_blueprint(floor_file(floor)), 1),
          motion(detail::per_tick_settings(MotionSettings{}, simulation.blueprint().length_scale)) {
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

Vec2 position(const MoverPlan &plan, double time) {
    Vec2 result = plan.segments.front().from;
    for (const auto &segment : plan.segments)
        if (segment.start <= time)
            result = kinetra::position_at(segment, time);
    return result;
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
    CHECK(cannot_wait > 10);
}

TEST_CASE("a mover without a plan waits only while something holds the place it needs") {
    PlannedRun run("4320x2400");
    const auto &simulation = run.simulation;
    const auto clearance = float(run.motion.scaled(detail::clearance_mm));
    const auto braking = float(detail::braking_distance(run.motion.speed, run.motion.acceleration_limit));
    std::vector<int> ticks_free(simulation.fleet().movers.size());
    int waiting = 0, longest_free = 0;
    for (int tick = 0; tick < 12000; ++tick) {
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
    CHECK(waiting > 100);
}

TEST_CASE("a mover leaves and enters a parking place between neighbours with the clearance alone") {
    PlannedRun run("test-environment");
    for (int tick = 0; tick < 1200; ++tick)
        run.tick();
    CHECK(run.planning.counts().start_tight > 0);
    CHECK(run.planning.counts().goal_tight > 0);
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
