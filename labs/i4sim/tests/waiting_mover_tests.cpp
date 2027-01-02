#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/simulation/deletion_forecast.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/event_counts.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/new_default.h"
#include "i4sim/testing/resting.h"
#include "i4sim/testing/standing.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/exact_text.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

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

void tick(Simulation &simulation, double seconds) {
    for (int i = 0; i < int(seconds * simulation.motion_settings().steps_per_second); ++i)
        simulation.tick();
}

Simulation started(const Blueprint &floor, const MotionSettings &motion) {
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.record_events(true);
    simulation.configure_motion(motion);
    simulation.run();
    return simulation;
}

void let_second_wait_before_first(Simulation &simulation) {
    const auto &movers = simulation.fleet().movers;
    for (std::size_t other = second; other < movers.size(); ++other)
        simulation.toggle_mover(other);
    simulation.add_product(ProductKind::trimmer);
    while (movers[first].body.position.x > 1700) {
        REQUIRE(simulation.time() < 20);
        simulation.tick();
    }
    simulation.toggle_mover(first);
    for (std::size_t other = second; other < movers.size(); ++other)
        simulation.toggle_mover(other);
    simulation.add_product(ProductKind::trimmer);
    simulation.tick();
    while (movers[second].moving()) {
        REQUIRE(simulation.time() < 30);
        simulation.tick();
    }
    REQUIRE(movers[first].destination == station);
    REQUIRE(movers[second].product);
    REQUIRE(movers[second].body.position.y == station.y);
    simulation.toggle_mover(first);
}

Simulation second_waits_before_first(const Blueprint &floor, const MotionSettings &motion,
                                     std::optional<Vec2> by_hand = {}) {
    auto simulation = started(floor, motion);
    if (by_hand) {
        REQUIRE(simulation.move_to(second, *by_hand));
        tick(simulation, 3);
        REQUIRE(simulation.fleet().movers[second].body.position == *by_hand);
    }
    let_second_wait_before_first(simulation);
    return simulation;
}

Simulation second_waits_before_first(const Blueprint &floor, Planning planning) {
    auto simulation = second_waits_before_first(floor, motion_with(planning));
    const auto &mover = simulation.fleet().movers[second];
    REQUIRE(mover.destination != mover.parking);
    return simulation;
}

std::size_t trips(const Simulation &simulation) {
    return test::count(simulation.event_log().events(), EventKind::make_way_started);
}

bool is_away(const Simulation &simulation) {
    return simulation.fleet().movers[second].goal_source == GoalKind::making_way;
}

Simulation second_steps_aside(Planning planning) {
    auto simulation = second_waits_before_first(lane_with_a_bay(), planning);
    while (!is_away(simulation)) {
        REQUIRE(simulation.time() < 20);
        simulation.tick();
    }
    return simulation;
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

std::string stored(const Simulation &simulation) {
    std::ostringstream text;
    simulation.store(text);
    return text.str();
}

Simulation restored(const std::string &text) {
    std::istringstream in(text);
    return Simulation::restored(in);
}

std::string replaced(std::string text, std::string_view from, std::string_view to) {
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    return text.replace(at, from.size(), to);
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

TEST_CASE("a mover whose turn comes while it stands aside gets its turn, and the other one after it") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        auto simulation = second_steps_aside(planning);
        const auto product = *simulation.fleet().movers[second].product;
        SUBCASE("the other one breaks down") {
            simulation.toggle_mover(first);
            tick(simulation, 20);
            CHECK_FALSE(is_away(simulation));
            simulation.toggle_mover(first);
        }
        SUBCASE("its order is rushed") {
            REQUIRE(simulation.disrupt({DisruptionKind::rush_order, std::size_t(product), true}));
            simulation.tick();
            REQUIRE(simulation.production().producers()[0].queue.front() == product);
        }
        both_are_served(simulation);
    }
}

TEST_CASE("a run in which a mover left its waiting place goes on as before after a store, at any moment") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        for (const bool demand_parking : {true, false}) {
            CAPTURE(demand_parking);
            auto simulation = second_steps_aside(planning);
            auto motion = motion_with(planning);
            motion.planning.demand_parking = demand_parking;
            simulation.configure_motion(motion);
            REQUIRE(is_away(simulation));
            int stores = 0;
            for (; is_away(simulation); ++stores) {
                REQUIRE(simulation.time() < 30);
                const auto text = stored(simulation);
                CHECK(text.starts_with("i4sim-state 16\n"));
                auto again = restored(text);
                CHECK(again.motion_settings().planning.demand_parking == demand_parking);
                CHECK(again.motion_settings().planning.reservations == motion.planning.reservations);
                CHECK(stored(again) == text);
                for (int i = 0; i < 60; ++i) {
                    simulation.tick();
                    again.tick();
                }
                CHECK(again.fingerprint() == simulation.fingerprint());
            }
            CHECK(stores >= 3);
            CHECK_FALSE(stored(simulation).starts_with("i4sim-state 16\n"));
        }
    }
}

TEST_CASE("a state without reservations takes a left place only of a mover with a product, on the graph") {
    for (const auto planning : {Planning::off, Planning::on}) {
        CAPTURE(int(planning));
        const auto text = stored(second_steps_aside(planning));
        const std::string place = kinetra::point_text({1100, 300});
        const std::string kept = "\nleft_goals 2 0 1 " + place;
        REQUIRE_NOTHROW(restored(text));
        CHECK_THROWS_AS(restored(replaced(text, kept, "\nleft_goals 2 1 " + place + " 0")),
                        std::runtime_error);
        CHECK_THROWS_AS(restored(replaced(text, kept, "\nleft_goals 2 0 0")), std::runtime_error);
        CHECK_THROWS_WITH_AS(restored(replaced(text, " 1 3 0 1 2 ", " 1 3 0 0 ")),
                             doctest::Contains("no mover can return to"), std::runtime_error);
        const std::string switches = "\nplanning 1 1 1 3";
        CHECK_THROWS_WITH_AS(restored(replaced(text, switches, "\nplanning 0 1 1 3")),
                             doctest::Contains("wait-for graph"), std::runtime_error);
        for (const std::string other : {"1", "4", "-1"}) {
            CAPTURE(other);
            CHECK_THROWS_AS(restored(replaced(text, switches, "\nplanning 1 1 1 " + other)),
                            std::runtime_error);
        }
    }
}

TEST_CASE("a mover that left its waiting place goes back to it when the settings change on the way") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        auto simulation = second_steps_aside(planning);
        const auto &mover = simulation.fleet().movers[second];
        const Vec2 waiting_place{1100, 300};
        REQUIRE(simulation.fleet().left_goal(second) == waiting_place);
        auto motion = simulation.motion_settings();
        SUBCASE("FORCE falls") {
            motion.acceleration_limit = 2400;
            simulation.configure_motion(motion);
            CHECK(simulation.fleet().left_goal(second) == waiting_place);
        }
        SUBCASE("reservations go on, or off") {
            motion = motion_with(planning == Planning::reservations ? Planning::on : Planning::reservations);
            simulation.configure_motion(motion);
            CHECK(simulation.fleet().left_goal(second) == waiting_place);
        }
        SUBCASE("PATH PLANNING goes off, or on") {
            motion = motion_with(planning == Planning::off ? Planning::on : Planning::off);
            simulation.configure_motion(motion);
            CHECK(simulation.fleet().left_goal(second) == waiting_place);
        }
        SUBCASE("the wait-for graph goes off") {
            motion = motion_with(Planning::off);
            motion.planning.wait_for_graph = false;
            simulation.configure_motion(motion);
            CHECK_FALSE(simulation.fleet().any_left_goal());
            CHECK(mover.destination == waiting_place);
            CHECK(mover.goal_source == GoalKind::automatic);
            CHECK_NOTHROW(restored(stored(simulation)));
            simulation.configure_motion(motion_with(planning));
        }
        both_are_served(simulation);
    }
}

TEST_CASE("under ORIGINAL a mover that left its waiting place goes back though the graph is still chosen") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        const auto simulation = second_steps_aside(planning);
        const Vec2 waiting_place{1100, 300};
        REQUIRE(simulation.fleet().left_goal(second) == waiting_place);
        REQUIRE(simulation.fleet().movers[second].product);
        const auto motion = simulation.motion_settings();
        test::RunAndItsNamedTwin both(
            simulation, test::chosen_under(motion, SteeringProfile::original, motion.path_planning));
        CHECK_FALSE(both.run().fleet().any_left_goal());
        CHECK(both.run().fleet().movers[second].destination == waiting_place);
        both.tick(1000);
    }
}

TEST_CASE("a mover that breaks down while it stands aside goes back to its waiting place after the repair") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        for (const double moment : {0.0, 0.5, 1.5}) {
            CAPTURE(moment);
            auto simulation = second_steps_aside(planning);
            tick(simulation, moment);
            REQUIRE(is_away(simulation));
            simulation.toggle_mover(second);
            tick(simulation, 8);
            CHECK(is_away(simulation));
            simulation.toggle_mover(second);
            both_are_served(simulation);
        }
    }
}

TEST_CASE("a mover that waits for its turn and is broken down stays, and steps aside after the repair") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        auto simulation = second_waits_before_first(lane_with_a_bay(), planning);
        simulation.toggle_mover(second);
        tick(simulation, 20);
        CHECK(trips(simulation) == 0);
        CHECK(simulation.fleet().movers[second].body.position == Vec2{1100, 300});
        simulation.toggle_mover(second);
        both_are_served(simulation);
    }
}

TEST_CASE("a mover with a product takes no goal by hand while it stands aside") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        auto simulation = second_steps_aside(planning);
        CHECK(simulation.move_to(second, {1100, 300}).rejection == GoalRejection::carrying);
        CHECK(is_away(simulation));
        both_are_served(simulation);
    }
}

TEST_CASE("a floor change sends a mover that stands aside back to its waiting place, with its work") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        auto simulation = second_steps_aside(planning);
        auto floor = simulation.blueprint();
        SUBCASE("a row more") {
            floor.dimension.y += cell;
            auto changed = changed_floor(simulation, floor);
            CHECK(changed.fleet().movers[second].destination == Vec2{1100, 300});
            CHECK(changed.fleet().movers[second].goal_source == GoalKind::automatic);
            CHECK_FALSE(changed.fleet().any_left_goal());
            both_are_served(changed);
        }
        SUBCASE("without the one it lets pass") {
            floor.movers.erase(floor.movers.begin());
            auto changed = changed_floor(simulation, floor);
            const auto &mover = changed.fleet().movers[0];
            CHECK(mover.destination == Vec2{1100, 300});
            tick(changed, 30);
            CHECK(steps_done(changed) >= 2);
        }
        SUBCASE("without its station") {
            const auto forecast = deletion_forecast(simulation, floor, {PieceKind::station, 0});
            REQUIRE(forecast);
            CHECK(forecast->size() == 2);
            floor.producers.clear();
            auto changed = changed_floor(simulation, floor);
            tick(changed, 20);
            CHECK_FALSE(changed.fleet().movers[second].moving());
            CHECK(changed.fleet().movers[second].goal_source == GoalKind::automatic);
            CHECK(changed.motion().contact_ticks() == 0);
        }
    }
}

TEST_CASE("a mover that waits for its turn goes to its own parking cell when no other is free") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        auto floor = lane_with_a_bay();
        const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
        floor.movers.push_back({"in the bay", Model::apm4220, Vec2{1100, 100} - half});
        Simulation simulation = second_waits_before_first(floor, planning);
        const auto &mover = simulation.fleet().movers[second];
        while (!is_away(simulation)) {
            REQUIRE(simulation.time() < 40);
            simulation.tick();
        }
        CHECK(mover.destination == Vec2{300, 100});
        both_are_served(simulation);
    }
}

TEST_CASE("a mover that waits for its turn on its parking place has no left place while it stands aside") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        auto floor = lane_with_a_bay();
        const Vec2 place{1100, 300};
        floor.movers[second].position = place - mover_spec(Model::apm4220).dimension / 2;
        auto simulation = second_waits_before_first(floor, motion_with(planning), Vec2{1100, 100});
        const auto &mover = simulation.fleet().movers[second];
        REQUIRE(mover.parking == place);
        while (!is_away(simulation)) {
            REQUIRE(simulation.time() < 20);
            simulation.tick();
        }
        CHECK_FALSE(simulation.fleet().any_left_goal());
        while (is_away(simulation)) {
            REQUIRE(simulation.time() < 30);
            simulation.tick();
        }
        CHECK(mover.body.position == place);
        both_are_served(simulation);
    }
}

TEST_CASE("without the wait-for graph a mover that waits for its turn stays, also with MAKE WAY on") {
    for (const bool path_planning : {false, true}) {
        CAPTURE(path_planning);
        auto motion = test::with_planner_off();
        motion.path_planning = path_planning;
        motion.planning.wait_for_graph = false;
        REQUIRE(motion.make_way);
        auto simulation = second_waits_before_first(lane_with_a_bay(), motion);
        tick(simulation, 30);
        CHECK(trips(simulation) == 0);
        CHECK(simulation.fleet().movers[second].body.position == Vec2{1100, 300});
    }
}

TEST_CASE("with path planning off a mover behind one that is being processed waits for the station and asks "
          "for no way round") {
    auto floor = open_floor();
    floor.producers[0].processing_position = Vec2{1100, 300} - Vec2{155, 155} / 2;
    floor.movers[first].position.x = 1400;
    floor.movers[second].position = Vec2{300, 300} - mover_spec(Model::apm4220).dimension / 2;
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(motion_with(Planning::off));
    simulation.run();
    simulation.toggle_mover(second);
    simulation.add_product(ProductKind::trimmer);
    const auto &station_now = simulation.production().producers()[0];
    while (!station_now.product) {
        REQUIRE(simulation.time() < 20);
        simulation.tick();
    }
    simulation.toggle_mover(second);
    REQUIRE(simulation.move_to(second, {1900, 300}));
    tick(simulation, 5);
    REQUIRE(station_now.product);
    const auto &mover = simulation.fleet().movers[second];
    CHECK(mover.body.position.x < 1000);
    CHECK(mover.body.position.y < 320);
    CHECK_FALSE(mover.stepped_aside);
    CHECK(simulation.motion().contact_ticks() == 0);
}

namespace {
constexpr std::size_t third = 2;

Blueprint with_a_third_mover(Blueprint floor, Vec2 place) {
    floor.movers.push_back({"third", Model::apm4220, place - mover_spec(Model::apm4220).dimension / 2});
    return floor;
}

Simulation first_has_passed(const Blueprint &floor, Planning planning) {
    auto simulation = second_waits_before_first(floor, planning);
    while (simulation.fleet().movers[first].body.position.x > 850) {
        REQUIRE(simulation.time() < 20);
        simulation.tick();
    }
    REQUIRE(is_away(simulation));
    REQUIRE(simulation.fleet().left_goal(second) == Vec2{1100, 300});
    return simulation;
}
}

TEST_CASE("a mover that waits for its turn lets an empty one sent by hand pass, there and back") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        auto floor = with_a_third_mover(lane_with_a_bay(), {2100, 300});
        floor.movers[first].position.x -= 1800;
        Simulation simulation(floor);
        simulation.set_workload(false);
        simulation.record_events(true);
        simulation.configure_motion(motion_with(planning));
        simulation.run();
        simulation.toggle_mover(second);
        simulation.toggle_mover(third);
        simulation.add_product(ProductKind::trimmer);
        tick(simulation, 0.01);
        simulation.toggle_mover(first);
        simulation.toggle_mover(second);
        simulation.add_product(ProductKind::trimmer);
        tick(simulation, 6);
        const auto &movers = simulation.fleet().movers;
        const Vec2 waiting_place{1100, 300};
        REQUIRE(movers[second].product);
        REQUIRE(test::stands_on(movers[second], waiting_place));
        simulation.toggle_mover(third);
        std::size_t passes = 0;
        for (const Vec2 place : {Vec2{900, 300}, Vec2{1900, 300}}) {
            REQUIRE(simulation.move_to(third, place));
            tick(simulation, 10);
            CHECK(test::stands_on(movers[third], place));
            CHECK(test::stands_on(movers[second], waiting_place));
            CHECK(trips(simulation) == ++passes);
        }
        simulation.toggle_mover(first);
        both_are_served(simulation);
    }
}

TEST_CASE(
    "a mover whose waiting place is taken while it stands aside gets its turn once that is free again") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        auto simulation = first_has_passed(with_a_third_mover(lane_with_a_bay(), {2100, 300}), planning);
        const auto &movers = simulation.fleet().movers;
        const Vec2 waiting_place{1100, 300};
        simulation.toggle_mover(second);
        REQUIRE(simulation.move_to(third, waiting_place));
        while (!test::stands_on(movers[third], waiting_place)) {
            REQUIRE(simulation.time() < 20);
            simulation.tick();
        }
        simulation.toggle_mover(second);
        REQUIRE(is_away(simulation));
        const Vec2 aside = movers[second].body.position;
        tick(simulation, 2);
        for (int seconds = 0; seconds < 5; ++seconds) {
            tick(simulation, 1);
            CHECK(test::stands_on(movers[second], aside));
        }
        tick(simulation, 8);
        CHECK(movers[second].product);
        REQUIRE(simulation.move_to(third, {1900, 300}));
        both_are_served(simulation);
    }
}

TEST_CASE("a mover whose waiting place is closed while it stands aside gets its turn once that is open") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        auto simulation = first_has_passed(lane_with_a_bay(), planning);
        const auto aisle = std::size_t(simulation.floor_plan().grid().cell({1100, 300}));
        REQUIRE(simulation.disrupt({DisruptionKind::aisle_block, aisle, true}));
        tick(simulation, 1);
        const auto text = stored(simulation);
        auto again = restored(text);
        CHECK(stored(again) == text);
        for (auto *run : {&simulation, &again}) {
            tick(*run, 15);
            CHECK(run->fleet().movers[second].product);
            CHECK(run->fleet().movers[second].body.position.y < 200);
            REQUIRE(run->disrupt({DisruptionKind::aisle_block, aisle, false}));
            both_are_served(*run);
        }
        CHECK(again.fingerprint() == simulation.fingerprint());
    }
}

TEST_CASE("a floor change that puts a wall on the place a mover left gives it another waiting place") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        auto lane = lane_with_a_bay();
        std::erase_if(lane.zones, [](const Zone &wall) { return wall.position == Vec2{1200, 0}; });
        auto simulation = first_has_passed(lane, planning);
        const auto product = simulation.fleet().movers[second].product;
        auto floor = simulation.blueprint();
        floor.dimension.y += cell;
        floor.zones.push_back({"a new wall", {1000, 200}, {cell, cell}});
        auto changed = changed_floor(simulation, floor);
        const auto &mover = changed.fleet().movers[second];
        CHECK(mover.product == product);
        CHECK(mover.goal_source == GoalKind::automatic);
        CHECK_FALSE(changed.fleet().any_left_goal());
        const auto &grid = changed.floor_plan().grid();
        CHECK_FALSE(grid.blocked(grid.cell(mover.destination)));
        both_are_served(changed);
        CHECK(mover.product == product);
    }
}

TEST_CASE("a mover that waits for its turn and makes room leaves the place where it stands") {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    auto floor = floor_with_a_queue(400);
    floor.dimension.x = 2600;
    floor.producer_max_queue = 3;
    for (const float x : {0.f, 200.f, 1400.f, 2200.f})
        floor.zones.push_back({"wall " + std::to_string(int(x)), {x, 0}, {cell, cell}});
    floor.producers = {{"near", Model::kuka, {-cell, -cell}, Vec2{500, 300} - Vec2{155, 155} / 2},
                       {"far", Model::staubli, {-cell, -cell}, Vec2{1500, 300} - Vec2{155, 155} / 2}};
    floor.movers.clear();
    for (const Vec2 place : {Vec2{1300, 100}, Vec2{1100, 100}, Vec2{1300, 300}})
        floor.movers.push_back({std::to_string(floor.movers.size()), Model::apm4220, place - half});
    Simulation simulation(floor, 1);
    simulation.record_events(true);
    simulation.configure_motion(motion_with(Planning::reservations));
    simulation.run();
    const auto &movers = simulation.fleet().movers;
    std::size_t asked_with_a_product = 0;
    while (simulation.time() < 30) {
        const auto before = trips(simulation);
        simulation.tick();
        if (trips(simulation) == before)
            continue;
        for (const auto &event : simulation.event_log().events())
            if (event.kind == EventKind::make_way_started && event.tick + 1 >= simulation.ticks()) {
                const auto &asked = movers[event.movers[1]];
                asked_with_a_product += asked.product.has_value();
                CHECK(kinetra::distance(asked.body.position, asked.destination) > cell / 2);
            }
    }
    CHECK(asked_with_a_product >= 1);
    CHECK(simulation.motion().contact_ticks() == 0);
}

namespace {
constexpr std::size_t fourth = 3;

void arrives(Simulation &simulation, std::size_t mover, Vec2 place, double seconds = 15) {
    const double start = simulation.time();
    while (!test::stands_on(simulation.fleet().movers[mover], place)) {
        REQUIRE(simulation.time() < start + seconds);
        simulation.tick();
    }
}

Blueprint with_another_station(Blueprint floor, Vec2 stop) {
    floor.producers.push_back({"another", Model::staubli, {-cell, -cell}, stop - Vec2{155, 155} / 2});
    return floor;
}

void let_second_wait_for_a_broken_first(Simulation &simulation) {
    const auto movers = simulation.fleet().movers.size();
    for (std::size_t other = second; other < movers; ++other)
        simulation.toggle_mover(other);
    simulation.add_product(ProductKind::trimmer);
    tick(simulation, 0.01);
    simulation.toggle_mover(first);
    simulation.toggle_mover(second);
    simulation.add_product(ProductKind::trimmer);
    tick(simulation, 6);
    for (std::size_t other = third; other < movers; ++other)
        simulation.toggle_mover(other);
    const auto &waiting = simulation.fleet().movers[second];
    REQUIRE(waiting.product);
    REQUIRE(test::stands_on(waiting, {1100, 300}));
}
}

TEST_CASE("a mover that gives up its way back on another station's stop leaves it for the next one") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        const Vec2 waiting_place{1100, 300}, stop{900, 300};
        auto floor = with_another_station(lane_with_a_bay(), stop);
        floor.movers[first].position.x -= 1800;
        std::erase_if(floor.zones, [](const Zone &wall) { return wall.position == Vec2{600, 0}; });
        auto simulation = started(with_a_third_mover(with_a_third_mover(floor, {1900, 300}), {1700, 300}),
                                  motion_with(planning));
        const auto &movers = simulation.fleet().movers;
        REQUIRE(simulation.move_to(fourth, {1100, 100}));
        arrives(simulation, fourth, {1100, 100});
        let_second_wait_for_a_broken_first(simulation);
        REQUIRE(simulation.move_to(third, {500, 300}));
        while (movers[second].destination != waiting_place ||
               kinetra::distance(movers[second].body.position, stop) > cell / 2) {
            REQUIRE(simulation.time() < 30);
            simulation.tick();
        }
        simulation.toggle_mover(second);
        REQUIRE(simulation.move_to(fourth, waiting_place));
        arrives(simulation, fourth, waiting_place);
        simulation.toggle_mover(second);
        REQUIRE(is_away(simulation));
        while (is_away(simulation) || movers[second].moving()) {
            REQUIRE(simulation.time() < 40);
            simulation.tick();
        }
        const auto &floor_plan = simulation.floor_plan();
        REQUIRE(floor_plan.processing_cell(floor_plan.grid().cell(movers[second].body.position)));
        REQUIRE(simulation.move_to(fourth, {1900, 300}));
        arrives(simulation, third, {500, 300});
        arrives(simulation, fourth, {1900, 300});
        REQUIRE(simulation.move_to(third, stop));
        arrives(simulation, third, stop);
        CHECK(movers[second].product);
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}

TEST_CASE("a mover whose waiting place becomes the stop of a new station leaves it for the next one") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        const Vec2 stop{1100, 300};
        auto simulation = first_has_passed(with_a_third_mover(lane_with_a_bay(), {2100, 300}), planning);
        auto changed = changed_floor(simulation, with_another_station(simulation.blueprint(), stop));
        arrives(changed, second, stop);
        REQUIRE(changed.move_to(third, stop));
        arrives(changed, third, stop, 5);
        CHECK(changed.production().producers()[0].queue.size() == 2);
        CHECK(changed.fleet().movers[second].product);
        CHECK(changed.motion().contact_ticks() == 0);
    }
}

TEST_CASE("a mover whose waiting place is the goal of the one it lets pass waits on where it stands aside") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        for (const bool demand_parking : {true, false}) {
            CAPTURE(demand_parking);
            auto motion = motion_with(planning);
            motion.planning.demand_parking = demand_parking;
            auto floor = with_a_third_mover(lane_with_a_bay(), {2100, 300});
            floor.movers[first].position.x -= 1800;
            auto simulation = started(floor, motion);
            let_second_wait_for_a_broken_first(simulation);
            const auto &movers = simulation.fleet().movers;
            const Vec2 waiting_place{1100, 300};
            REQUIRE(simulation.move_to(third, waiting_place));
            while (trips(simulation) == 0) {
                REQUIRE(simulation.time() < 20);
                simulation.tick();
            }
            CHECK_FALSE(is_away(simulation));
            const Vec2 aside = movers[second].destination;
            CHECK(kinetra::distance(aside, waiting_place) > cell / 2);
            CHECK(stored(restored(stored(simulation))) == stored(simulation));
            tick(simulation, 10);
            CHECK(test::stands_on(movers[third], waiting_place));
            CHECK(test::stands_on(movers[second], aside));
            CHECK(movers[second].goal_source == GoalKind::automatic);
            CHECK(trips(simulation) == 1);
            simulation.toggle_mover(first);
            both_are_served(simulation);
        }
    }
}

TEST_CASE("a mover that waits for its turn does not make room on a parking place where it can be shut in") {
    for (const auto planning : plannings) {
        CAPTURE(int(planning));
        const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
        const Vec2 deep{1100, 700}, entrance{1100, 500}, bay{700, 500}, other_bay{1500, 500};
        auto floor = floor_with_a_queue(800);
        for (int x = 0; x < 11; ++x)
            for (const int y : {0, 2, 3}) {
                const Vec2 corner{float(x) * cell, float(y) * cell}, center = corner + Vec2{cell, cell} / 2;
                if (center != deep && center != entrance && center != bay && center != other_bay)
                    floor.zones.push_back(
                        {"wall " + std::to_string(floor.zones.size()), corner, {cell, cell}});
            }
        floor.movers[second].position = deep - half;
        auto motion = motion_with(planning);
        motion.planning.demand_parking = false;
        auto simulation = started(with_a_third_mover(floor, entrance), motion);
        REQUIRE(simulation.fleet().parks_enclosed(second));
        for (const Vec2 place : {Vec2{1500, 300}, other_bay}) {
            REQUIRE(simulation.move_to(third, place));
            arrives(simulation, third, place);
        }
        let_second_wait_before_first(simulation);
        while (!is_away(simulation)) {
            REQUIRE(simulation.time() < 40);
            simulation.tick();
        }
        CHECK(simulation.fleet().movers[second].destination == bay);
        both_are_served(simulation);
    }
}

namespace {
constexpr std::size_t in_the_row = 2, caller = 4, broken_down = 5;
const Vec2 place_in_the_row{476, 658};

Blueprint floor_with_a_row() {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    Blueprint floor;
    floor.name = "a row of parked movers";
    floor.dimension = {1200, 720};
    floor.cell_size = {240, 240};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    for (const Vec2 place :
         {Vec2{240, 658}, Vec2{358, 658}, place_in_the_row, Vec2{594, 658}, Vec2{840, 360}})
        floor.movers.push_back({std::to_string(floor.movers.size()), Model::apm4220, place - half});
    floor.zones = {{"wall", {720, 480}, {240, 240}}};
    return floor;
}

MotionSettings with_reservations(bool demand_parking) {
    auto motion = motion_with(Planning::reservations);
    motion.planning.demand_parking = demand_parking;
    return motion;
}

bool makes_way(const Simulation &simulation, std::size_t mover) {
    return simulation.fleet().movers[mover].goal_source == GoalKind::making_way;
}

void asks_it_aside(Simulation &simulation) {
    REQUIRE(simulation.move_to(caller, {178, 626}));
    const double start = simulation.time();
    while (!makes_way(simulation, in_the_row)) {
        REQUIRE(simulation.time() < start + 10);
        simulation.tick();
    }
}

void turns_back(Simulation &simulation) {
    const double start = simulation.time();
    while (simulation.fleet().movers[in_the_row].destination != place_in_the_row) {
        REQUIRE(simulation.time() < start + 10);
        simulation.tick();
    }
}
}

TEST_CASE("a mover with a product that made way gets back in between its two parked neighbors") {
    Blueprint floor;
    floor.name = "a row of parked movers below four stations";
    floor.dimension = {1680, 960};
    floor.cell_size = {240, 240};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 4;
    for (int i = 0; i < 8; ++i)
        floor.movers.push_back({std::to_string(i), Model::apm4220, {190 + 118 * float(i), 5}});
    const Vec2 half = Vec2{155, 155} / 2;
    floor.producers = {{"s0", Model::kuka, {-240, -240}, Vec2{1320, 600} - half},
                       {"s1", Model::staubli, {-240, -240}, Vec2{120, 360} - half},
                       {"s2", Model::viper, {-240, -240}, Vec2{360, 840} - half},
                       {"s3", Model::manuel, {-240, -240}, Vec2{600, 360} - half}};
    Simulation simulation(floor, 1);
    simulation.record_events(true);
    simulation.configure_motion(with_reservations(true));
    simulation.run();
    const auto &movers = simulation.fleet().movers;
    std::vector<int> away(movers.size());
    int longest = 0;
    std::size_t asked_with_a_product = 0;
    while (simulation.time() < 95) {
        simulation.tick();
        for (std::size_t i = 0; i < movers.size(); ++i) {
            away[i] = makes_way(simulation, i) ? away[i] + 1 : 0;
            asked_with_a_product += away[i] == 1 && movers[i].product;
            longest = std::max(longest, away[i]);
            REQUIRE(movers[i].goal_source != GoalKind::manual);
        }
    }
    CHECK(asked_with_a_product == 1);
    CHECK(longest < 5 * simulation.motion_settings().steps_per_second);
    CHECK(simulation.motion().contact_ticks() == 0);
}

TEST_CASE("an empty mover that made way gets back in between its two parked neighbors") {
    for (const bool demand_parking : {true, false}) {
        CAPTURE(demand_parking);
        auto simulation = started(floor_with_a_row(), with_reservations(demand_parking));
        asks_it_aside(simulation);
        turns_back(simulation);
        arrives(simulation, in_the_row, place_in_the_row, 5);
        CHECK(simulation.fleet().movers[in_the_row].goal_source == GoalKind::automatic);
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}

TEST_CASE("a mover that made way gets back to the place in between two parked ones that it was sent to") {
    for (const bool demand_parking : {true, false}) {
        CAPTURE(demand_parking);
        auto floor = floor_with_a_row();
        floor.movers[in_the_row].position = Vec2{600, 120} - mover_spec(Model::apm4220).dimension / 2;
        auto simulation = started(floor, with_reservations(demand_parking));
        REQUIRE(simulation.move_to(in_the_row, place_in_the_row));
        arrives(simulation, in_the_row, place_in_the_row);
        asks_it_aside(simulation);
        REQUIRE(simulation.fleet().left_goal(in_the_row) == place_in_the_row);
        turns_back(simulation);
        const auto &mover = simulation.fleet().movers[in_the_row];
        const double start = simulation.time();
        while (mover.moving()) {
            REQUIRE(simulation.time() < start + 5);
            REQUIRE(mover.goal_source != GoalKind::automatic);
            simulation.tick();
        }
        CHECK(test::stands_on(mover, place_in_the_row));
        CHECK(simulation.fleet().movers[in_the_row].goal_source == GoalKind::automatic);
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}

namespace {
Simulation one_breaks_down_on_its_way_back(Vec2 goal, int sent_after, int held_after) {
    auto simulation = started(with_a_third_mover(floor_with_a_row(), {600, 480}), with_reservations(false));
    const auto ticks = [&](int count) {
        for (int i = 0; i < count; ++i)
            simulation.tick();
    };
    asks_it_aside(simulation);
    turns_back(simulation);
    ticks(sent_after);
    REQUIRE(simulation.move_to(broken_down, goal));
    ticks(held_after);
    simulation.toggle_mover(broken_down);
    return simulation;
}
}

TEST_CASE("a mover on its way back goes round one that breaks down before its place") {
    for (const Vec2 goal : {Vec2{476, 520}, Vec2{440, 500}}) {
        CAPTURE(goal.x);
        auto simulation = one_breaks_down_on_its_way_back(goal, 60, 100);
        arrives(simulation, in_the_row, place_in_the_row, 6);
        CHECK(simulation.fleet().movers[broken_down].operator_held);
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}

TEST_CASE("a mover that one breaks down before on its way out stops and goes on making way") {
    auto simulation = started(with_a_third_mover(floor_with_a_row(), {600, 480}), with_reservations(false));
    asks_it_aside(simulation);
    const auto &mover = simulation.fleet().movers[in_the_row];
    const Vec2 aside = mover.destination;
    REQUIRE(simulation.move_to(broken_down, aside));
    for (int i = 0; i < 90; ++i)
        simulation.tick();
    REQUIRE(mover.destination == aside);
    simulation.toggle_mover(broken_down);
    simulation.tick();
    CHECK(mover.destination != aside);
    CHECK(makes_way(simulation, in_the_row));
    arrives(simulation, in_the_row, place_in_the_row);
    CHECK(simulation.motion().contact_ticks() == 0);
}

TEST_CASE("a mover whose place is taken on its way back stops for that one and gets home after it") {
    auto simulation = one_breaks_down_on_its_way_back({440, 560}, 0, 130);
    simulation.tick();
    const auto &mover = simulation.fleet().movers[in_the_row];
    CHECK(makes_way(simulation, in_the_row));
    CHECK(mover.destination != place_in_the_row);
    tick(simulation, 5);
    CHECK(kinetra::distance(mover.body.position, place_in_the_row) > 100);
    simulation.toggle_mover(broken_down);
    REQUIRE(simulation.move_to(broken_down, {840, 120}));
    arrives(simulation, in_the_row, place_in_the_row, 20);
    CHECK(simulation.motion().contact_ticks() == 0);
}

namespace {
const Vec2 before_the_crossing{500, 500};

Simulation leaves_the_crossing_free(Planning planning) {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    Blueprint floor;
    floor.name = "a crossing of two lanes";
    floor.dimension = {1400, 1000};
    floor.cell_size = {cell, cell};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    for (int x = 0; x < 7; ++x)
        for (int y = 0; y < 5; ++y)
            if (x != 3 && y != 2)
                floor.zones.push_back({"wall " + std::to_string(floor.zones.size()),
                                       {float(x) * cell, float(y) * cell},
                                       {cell, cell}});
    floor.movers = {{"passing", Model::apm4220, Vec2{100, 500} - half},
                    {"parked", Model::apm4220, before_the_crossing - half}};
    auto simulation = started(floor, motion_with(planning));
    REQUIRE(simulation.floor_plan().junction_count() == 1);
    REQUIRE(simulation.move_to(first, {1300, 500}));
    while (!makes_way(simulation, second)) {
        REQUIRE(simulation.time() < 15);
        simulation.tick();
    }
    return simulation;
}
}

TEST_CASE("a mover whose way back is forbidden while it drives brakes, and gets home by the rules of the "
          "crossing") {
    for (const auto planning : {Planning::off, Planning::on}) {
        CAPTURE(int(planning));
        auto simulation = leaves_the_crossing_free(planning);
        const auto &mover = simulation.fleet().movers[second];
        while (mover.destination != before_the_crossing) {
            REQUIRE(simulation.time() < 15);
            simulation.tick();
        }
        auto motion = simulation.motion_settings();
        motion.junction_traffic = true;
        simulation.configure_motion(motion);
        simulation.tick();
        CHECK(makes_way(simulation, second));
        CHECK(kinetra::distance(mover.destination, before_the_crossing) > cell / 2);
        arrives(simulation, second, before_the_crossing);
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}
