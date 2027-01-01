#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/event_counts.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/new_default.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <string>

using namespace i4sim;
using kinetra::Vec2;

namespace {
constexpr float cell = 200;
constexpr std::size_t first = 0, second = 1;
const Vec2 station{300, 300};

enum class Planning { off, on, reservations };
constexpr std::array plannings{Planning::off, Planning::on, Planning::reservations};

MotionSettings motion_with(Planning planning) {
    if (planning == Planning::off)
        return test::with_planner_off();
    auto motion = test::new_default();
    motion.planning.reservations = planning == Planning::reservations;
    return motion;
}

Blueprint floor_with_a_queue(float height) {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    Blueprint floor;
    floor.name = "a station with a queue";
    floor.dimension = {2200, height};
    floor.cell_size = {cell, cell};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.movers = {{"first", Model::apm4220, Vec2{1900, 300} - half},
                    {"second", Model::apm4220, Vec2{300, 150} - half}};
    floor.producers = {{"station", Model::kuka, {-cell, -cell}, station - Vec2{155, 155} / 2}};
    return floor;
}

Blueprint open_floor() {
    return floor_with_a_queue(600);
}

Blueprint lane_with_a_bay() {
    auto floor = floor_with_a_queue(400);
    for (const float x : {0.f, 400.f, 600.f, 800.f, 1200.f, 1400.f, 1600.f, 1800.f, 2000.f})
        floor.zones.push_back({"wall " + std::to_string(int(x)), {x, 0}, {cell, cell}});
    return floor;
}

Simulation second_waits_before_first(const Blueprint &floor, Planning planning) {
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.record_events(true);
    simulation.configure_motion(motion_with(planning));
    simulation.run();
    const auto &movers = simulation.fleet().movers;
    simulation.toggle_mover(second);
    simulation.add_product(ProductKind::trimmer);
    while (movers[first].body.position.x > 1700) {
        REQUIRE(simulation.time() < 10);
        simulation.tick();
    }
    simulation.toggle_mover(first);
    simulation.toggle_mover(second);
    simulation.add_product(ProductKind::trimmer);
    simulation.tick();
    while (movers[second].moving()) {
        REQUIRE(simulation.time() < 20);
        simulation.tick();
    }
    REQUIRE(movers[first].destination == station);
    REQUIRE(movers[second].product);
    REQUIRE(movers[second].destination != movers[second].parking);
    REQUIRE(movers[second].body.position.y == station.y);
    simulation.toggle_mover(first);
    return simulation;
}

std::size_t trips(const Simulation &simulation) {
    return test::count(simulation.event_log().events(), EventKind::make_way_started);
}

bool is_away(const Simulation &simulation) {
    return simulation.fleet().movers[second].goal_source == GoalKind::making_way;
}

std::size_t steps_done(const Simulation &simulation) {
    std::size_t steps = 0;
    for (const auto &product : simulation.production().products())
        steps += product.step;
    return steps;
}

void both_are_served(Simulation &simulation, double seconds = 50) {
    const double start = simulation.time();
    while (steps_done(simulation) < 4) {
        REQUIRE(simulation.time() < start + seconds);
        simulation.tick();
    }
    CHECK(simulation.motion().contact_ticks() == 0);
}

}

TEST_CASE("with path planning off the mover whose turn is first goes round one that waits for its turn") {
    auto simulation = second_waits_before_first(open_floor(), Planning::off);
    const auto &movers = simulation.fleet().movers;
    const Vec2 waiting_place = movers[second].body.position;
    const double start = simulation.time();
    while (movers[first].moving()) {
        REQUIRE(simulation.time() < start + 10);
        simulation.tick();
        REQUIRE(movers[second].body.position == waiting_place);
    }
    CHECK(movers[first].body.position == station);
    both_are_served(simulation);
    CHECK(trips(simulation) == 0);
}

TEST_CASE("a mover that waits for its turn in a lane lets the one before it pass and comes back") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        auto simulation = second_waits_before_first(lane_with_a_bay(), planning);
        const auto &movers = simulation.fleet().movers;
        const Vec2 waiting_place = movers[second].body.position;
        const double start = simulation.time();
        while (movers[first].moving() || is_away(simulation)) {
            REQUIRE(simulation.time() < start + 10);
            simulation.tick();
        }
        CHECK(movers[first].body.position == station);
        CHECK(movers[second].body.position == waiting_place);
        CHECK(movers[second].goal_source == GoalKind::automatic);
        CHECK(trips(simulation) == 1);
        both_are_served(simulation);
    }
}
