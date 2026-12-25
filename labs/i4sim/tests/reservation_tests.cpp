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
                         .reservations = true,
                         .assignment = WorkAssignment::together};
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
