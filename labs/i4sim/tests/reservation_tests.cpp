#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/detail/planning.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/showcase.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace i4sim;
using kinetra::Vec2;

namespace {
MotionSettings driving() {
    MotionSettings settings;
    settings.profile = SteeringProfile::reciprocal;
    settings.heatmap = false;
    settings.route_recovery = settings.parking_traffic = settings.junction_traffic =
        settings.corridor_traffic = settings.predictive_passing = settings.make_way =
            settings.departure_check = settings.right_of_way = true;
    settings.geometry.guaranteed_avoidance = true;
    settings.planning = {.wait_for_graph = true,
                         .detour_clearance = true,
                         .assignment = WorkAssignment::together,
                         .reservations = true};
    return settings;
}

Simulation on_floor(std::string_view floor, const MotionSettings &settings = driving(),
                    std::uint32_t seed = 1) {
    const auto file = floor == "test-environment"
                          ? i4sim::test::fixture_blueprint(floor)
                          : i4sim::test::blueprint_directory() / (std::string(floor) + ".json");
    Simulation simulation(load_blueprint(file), seed);
    simulation.configure_motion(settings);
    simulation.record_events(true);
    simulation.run();
    return simulation;
}

Simulation crossing() {
    constexpr float lane = 200, side = 13 * lane;
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    Blueprint floor;
    floor.name = "crossing";
    floor.dimension = {side, side};
    floor.cell_size = {lane, lane};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    for (const Vec2 corner : {Vec2{0, 0}, Vec2{7 * lane, 0}, Vec2{0, 7 * lane}, Vec2{7 * lane, 7 * lane}})
        floor.zones.push_back({"wall", corner, {6 * lane, 6 * lane}});
    floor.movers = {{"0", Model::apm4220, Vec2{100, 6.5f * lane} - half},
                    {"1", Model::apm4220, Vec2{6.5f * lane, 300} - half}};
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(driving());
    REQUIRE(simulation.move_to(0, {side - 100, 6.5f * lane}));
    REQUIRE(simulation.move_to(1, {6.5f * lane, side - 100}));
    simulation.run();
    return simulation;
}
}

TEST_CASE("driving by plans needs path planning, the wait-for graph and the guarantee") {
    auto simulation = on_floor("test-environment", MotionSettings{});
    auto without_routes = driving(), without_graph = driving(), without_guarantee = driving(),
         other_profile = driving();
    without_routes.path_planning = false;
    without_graph.planning.wait_for_graph = false;
    without_guarantee.geometry.guaranteed_avoidance = false;
    other_profile.profile = SteeringProfile::improved;
    for (const auto &settings : {without_routes, without_graph, without_guarantee, other_profile})
        CHECK_THROWS_AS(simulation.configure_motion(settings), std::invalid_argument);
    CHECK_FALSE(simulation.motion_settings().planning.reservations);
    CHECK_NOTHROW(simulation.configure_motion(driving()));
}

TEST_CASE("what gives movers other targets rests while they drive by plans, and comes back after it") {
    auto simulation = on_floor("8640x4800");
    const auto remedies = [&] {
        const auto &timers = simulation.fleet().timers;
        const auto events = simulation.event_log().events();
        return timers.replans + timers.route_recoveries + timers.corridor_recoveries +
               std::uint64_t(std::ranges::count_if(events, [](const SimulationEvent &event) {
                   return event.kind == EventKind::right_of_way_granted ||
                          event.kind == EventKind::passing_formed;
               }));
    };
    for (int tick = 0; tick < 4000; ++tick) {
        simulation.tick();
        REQUIRE(simulation.fleet().junction_waiting() == 0);
        REQUIRE(simulation.fleet().corridor_waiting() == 0);
    }
    CHECK(remedies() == 0);
    CHECK(simulation.motion_settings().junction_traffic);

    auto off = driving();
    off.planning.reservations = false;
    simulation.configure_motion(off);
    for (int tick = 0; tick < 4000; ++tick)
        simulation.tick();
    CHECK(remedies() > 0);
}

TEST_CASE("a mover's route leads over the places of its plan") {
    auto simulation = on_floor("4320x2400");
    std::size_t seen = 0;
    for (int tick = 0; tick < 6000; ++tick) {
        simulation.tick();
        const double now = simulation.time_at(simulation.ticks() - 1);
        for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i) {
            const auto &plan = simulation.planning().plans()[i];
            const auto &mover = simulation.fleet().movers[i];
            if (!plan.planned || plan.tried != now || !mover.moving() || simulation.fleet().yields[i] ||
                mover.destination != plan.destination)
                continue;
            ++seen;
            REQUIRE(mover.route.route().back() == mover.destination);
            for (const Vec2 place : mover.route.route())
                REQUIRE(std::ranges::any_of(plan.segments, [&](const kinetra::TrajectorySegment &segment) {
                    return segment.to == place;
                }));
        }
    }
    CHECK(seen > 50);
}

TEST_CASE("a mover stops where its plan stops, within the braking distance, and leaves at its departure") {
    auto simulation = crossing();
    simulation.tick();
    const auto &body = simulation.fleet().movers[1].body;
    const auto braking = detail::braking_distance(float(simulation.motion_settings().speed),
                                                  float(simulation.motion_settings().acceleration_limit));
    int stood = 0;
    double left = 0, departure = 0;
    Vec2 stop;
    while (simulation.fleet().movers[1].moving() && simulation.ticks() < 6000) {
        const double now = simulation.time_at(simulation.ticks() - 1);
        const auto &segments = simulation.planning().plans()[1].segments;
        const auto here = std::ranges::find_if(
            segments, [&](const kinetra::TrajectorySegment &segment) { return segment.end > now; });
        if (here != segments.end() && here->from == here->to && here->end < 1e6 && now > here->start + 0.05) {
            ++stood;
            stop = here->to;
            departure = here->end;
            REQUIRE(kinetra::distance(body.position, stop) < braking);
        }
        simulation.tick();
        if (departure > 0 && left == 0 && kinetra::distance(body.position, stop) > braking)
            left = simulation.time();
    }
    CHECK(stood > 20);
    CHECK(left > departure);
    CHECK(left < departure + 0.05);
    CHECK_FALSE(simulation.fleet().movers[1].moving());
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("a mover is told to stop only once the stop is the next place on its route") {
    auto simulation = on_floor("4320x2400");
    std::size_t told = 0;
    for (int tick = 0; tick < 8000; ++tick) {
        simulation.tick();
        for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i) {
            const auto &control = simulation.fleet().controls[i];
            const auto route = simulation.fleet().movers[i].route.route();
            if (!control || control->zone != detail::plan_control || route.empty())
                continue;
            ++told;
            const bool passed = std::ranges::find(route, control->target) == route.end();
            REQUIRE((passed || route.front() == control->target));
        }
    }
    CHECK(told > 100);
}

TEST_CASE("a mover drives to a stop at full speed and stands on it when the plan does") {
    auto simulation = on_floor("4320x2400");
    const auto braking = detail::braking_distance(float(simulation.motion_settings().speed),
                                                  float(simulation.motion_settings().acceleration_limit));
    std::vector<double> driven_to(simulation.fleet().movers.size());
    int stops = 0, late = 0;
    for (int tick = 0; tick < 16000; ++tick) {
        simulation.tick();
        const double now = simulation.time_at(simulation.ticks());
        for (std::size_t i = 0; i < driven_to.size(); ++i) {
            const auto &plan = simulation.planning().plans()[i];
            if (!plan.planned || !simulation.fleet().movers[i].moving())
                continue;
            for (std::size_t part = 1; part + 1 < plan.claimed.size(); ++part) {
                const auto &stop = plan.claimed[part];
                if (stop.from != stop.to || stop.start == driven_to[i] || now < stop.start + 0.02 ||
                    now > stop.start + 0.03 || stop.end < now + 0.02)
                    continue;
                driven_to[i] = stop.start;
                ++stops;
                late += kinetra::distance(simulation.fleet().movers[i].body.position, stop.to) > braking;
            }
        }
    }
    CHECK(stops > 10);
    CHECK(late * 10 <= stops);
}

TEST_CASE("on a factory floor a mover that waits for its departure has no edge, one at its claim's end has") {
    auto simulation = on_floor("8640x4800");
    int timed = 0, for_others = 0;
    for (int tick = 0; tick < 16000; ++tick) {
        simulation.tick();
        const auto &planning = simulation.planning();
        const auto graph = simulation.wait_graph();
        for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i) {
            const auto holders = graph.holders(i);
            if (planning.waits_until_departure(i)) {
                ++timed;
                REQUIRE(holders.empty());
            } else if (!holders.empty() && planning.plans()[i].planned) {
                for (const std::size_t owner : planning.waits_for(simulation.fleet(), i))
                    REQUIRE(std::ranges::find(holders, owner) != holders.end());
                for_others += !planning.waits_for(simulation.fleet(), i).empty();
            }
        }
    }
    CHECK(timed > 1000);
    CHECK(for_others > 100);
}

TEST_CASE("a route on which its mover can wait nowhere is no plan") {
    auto simulation = on_floor("8640x4800");
    while (simulation.planning().counts().no_place_to_wait == 0) {
        REQUIRE(simulation.time() < 30);
        simulation.tick();
        REQUIRE(simulation.planning().check(simulation.fleet()).conflicts == 0);
    }
}

TEST_CASE("plans are made before the movers move, at the time of the places they stand on") {
    auto simulation = on_floor("3840x2400");
    simulation.add_product(ProductKind::trimmer);
    simulation.tick();
    simulation.tick();
    const auto plans = simulation.planning().plans();
    REQUIRE(std::ranges::any_of(plans, &detail::MoverPlan::planned));
    for (const auto &plan : plans)
        if (plan.planned)
            CHECK(plan.given < simulation.time());
    for (std::size_t i = 0; i < plans.size(); ++i)
        if (plans[i].planned && plans[i].tried == simulation.time_at(1))
            CHECK(plans[i].position == simulation.fleet().movers[i].previous_position);
}

TEST_CASE("plans made for another speed are dropped, others stay") {
    auto simulation = on_floor("3840x2400");
    for (int tick = 0; tick < 400; ++tick)
        simulation.tick();
    REQUIRE(simulation.planning().counts().plans > 0);
    auto settings = driving();
    settings.horizon = 0.2;
    simulation.configure_motion(settings);
    CHECK(simulation.planning().counts().plans > 0);
    settings.speed = 300;
    simulation.configure_motion(settings);
    CHECK(simulation.planning().plans().empty());
    CHECK(simulation.planning().counts().plans == 0);
}

TEST_CASE("a run that drives by plans is not stored without them") {
    auto simulation = on_floor("test-environment");
    std::ostringstream out;
    CHECK_THROWS_AS(simulation.store(out), std::runtime_error);
}

TEST_CASE("movers that drive by plans finish work without a contact, and no two plans meet") {
    for (const std::string_view floor : {"1680x960+", "3840x2400", "4320x2400"}) {
        CAPTURE(floor);
        auto simulation = on_floor(floor);
        for (int tick = 0; tick < 8000; ++tick) {
            simulation.tick();
            if (tick % 100 == 0)
                REQUIRE(simulation.planning().check(simulation.fleet()).conflicts == 0);
        }
        CHECK(simulation.motion().collisions() == 0);
        CHECK(simulation.production().completed() > 0);
    }
}
