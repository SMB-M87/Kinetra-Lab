#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/detail/parking.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/flow_metrics.h"
#include "i4sim/simulation/planning_metrics.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/event_counts.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/new_default.h"
#include "i4sim/testing/showcase.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/exact_text.h>
#include <kinetra/simulation/graph.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <random>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace i4sim;
using i4sim::test::new_default;
using kinetra::Vec2;

namespace {
constexpr float cell = 200;

Blueprint open_floor(Vec2 dimension, Model model, std::initializer_list<Vec2> centers) {
    Blueprint floor;
    floor.name = "goals by hand";
    floor.dimension = dimension;
    floor.cell_size = {cell, cell};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    for (const Vec2 center : centers)
        floor.movers.push_back(
            {std::to_string(floor.movers.size()), model, center - mover_spec(model).dimension / 2});
    return floor;
}

Blueprint shifted(Blueprint floor, unsigned start) {
    std::mt19937 random(start);
    if (start > 0)
        for (auto &mover : floor.movers)
            for (float *place : {&mover.position.x, &mover.position.y})
                *place += float(random() % 2001) / 1000 - 1;
    return floor;
}

Simulation by_hand(const Blueprint &floor, std::span<const std::optional<Vec2>> goals) {
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(new_default());
    simulation.record_events(true);
    for (std::size_t i = 0; i < goals.size(); ++i)
        if (goals[i])
            REQUIRE(simulation.move_to(i, *goals[i]));
    simulation.run();
    return simulation;
}

bool at_rest(const Mover &mover) {
    return !mover.moving() && mover.goal_source == GoalKind::automatic;
}

bool all_stand_on(const Simulation &simulation, std::span<const std::optional<Vec2>> goals) {
    for (std::size_t i = 0; i < goals.size(); ++i) {
        const auto &mover = simulation.fleet().movers[i];
        if (!at_rest(mover) || mover.body.position != goals[i].value_or(mover.parking))
            return false;
    }
    return true;
}

std::size_t trips(const Simulation &simulation) {
    return test::count(simulation.event_log().events(), EventKind::make_way_started);
}

void tick(Simulation &simulation, double seconds) {
    for (int i = 0; i < int(seconds * simulation.motion_settings().steps_per_second); ++i)
        simulation.tick();
}

void all_arrive_and_stay(const Blueprint &floor, std::span<const std::optional<Vec2>> goals) {
    for (unsigned start = 0; start < 10; ++start) {
        CAPTURE(start);
        auto simulation = by_hand(shifted(floor, start), goals);
        while (simulation.time() < 20 && !all_stand_on(simulation, goals))
            simulation.tick();
        CHECK(simulation.time() < 15);
        const auto made_room = trips(simulation);
        CHECK(made_room >= 1);
        tick(simulation, 2);
        CHECK(all_stand_on(simulation, goals));
        CHECK(trips(simulation) == made_room);
        CHECK(simulation.motion().collisions() == 0);
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}

Simulation passing_a_mover_at_its_goal() {
    auto floor = open_floor({2600, 400}, Model::apm4220, {{900, 100}, {100, 300}});
    for (const float x : {0.f, 200.f, 400.f, 600.f, 1000.f, 1200.f, 1400.f, 1800.f, 2000.f, 2200.f, 2400.f})
        floor.zones.push_back({"wall " + std::to_string(int(x)), {x, 0}, {cell, cell}});
    const std::vector<std::optional<Vec2>> goals{Vec2{1300, 300}, std::nullopt};
    auto simulation = by_hand(floor, goals);
    while (!all_stand_on(simulation, goals)) {
        REQUIRE(simulation.time() < 10);
        simulation.tick();
    }
    REQUIRE(simulation.move_to(1, {2500, 300}));
    return simulation;
}

Simulation on_the_way_to_its_refuge() {
    auto simulation = passing_a_mover_at_its_goal();
    while (simulation.fleet().movers[0].goal_source != GoalKind::making_way) {
        REQUIRE(simulation.time() < 20);
        simulation.tick();
    }
    tick(simulation, 0.2);
    REQUIRE(simulation.fleet().left_goal(0) == Vec2{1300, 300});
    return simulation;
}

class BehindIdleMovers {
  public:
    explicit BehindIdleMovers(const Simulation &simulation) : since_(simulation.fleet().movers.size()) {}

    void observe(const Simulation &simulation) {
        if (simulation.ticks() % 20 != 0)
            return;
        std::vector<bool> waits(since_.size());
        const auto &movers = simulation.fleet().movers;
        const auto graph = simulation.wait_graph();
        for (const auto &wait : graph.waits())
            if (const auto &holder = movers[wait.to];
                at_rest(holder) && !holder.product && holder.body.position != holder.parking)
                waits[wait.from] = true;
        for (std::size_t i = 0; i < waits.size(); ++i) {
            if (!waits[i])
                since_[i] = simulation.time();
            longest_ = std::max(longest_, simulation.time() - since_[i]);
        }
    }
    double longest() const { return longest_; }

  private:
    std::vector<double> since_;
    double longest_{};
};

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

Simulation two_movers_making_room() {
    constexpr float apart = 2800;
    auto floor = open_floor({apart + 2600, 400}, Model::apm4220,
                            {{900, 100}, {100, 300}, {apart + 900, 100}, {apart + 100, 300}});
    for (const float from : {0.f, apart})
        for (const float x :
             {0.f, 200.f, 400.f, 600.f, 1000.f, 1200.f, 1400.f, 1800.f, 2000.f, 2200.f, 2400.f})
            floor.zones.push_back({"wall " + std::to_string(int(from + x)), {from + x, 0}, {cell, cell}});
    floor.zones.push_back({"between", {2600, 0}, {cell, 2 * cell}});
    const std::vector<std::optional<Vec2>> goals{Vec2{1300, 300}, std::nullopt, Vec2{apart + 1300, 300},
                                                 std::nullopt};
    auto simulation = by_hand(floor, goals);
    while (!all_stand_on(simulation, goals)) {
        REQUIRE(simulation.time() < 10);
        simulation.tick();
    }
    REQUIRE(simulation.move_to(1, {2500, 300}));
    tick(simulation, 0.5);
    REQUIRE(simulation.move_to(3, {apart + 2500, 300}));
    while (!simulation.fleet().left_goal(0) || !simulation.fleet().left_goal(2)) {
        REQUIRE(simulation.time() < 20);
        simulation.tick();
    }
    return simulation;
}

std::string heading(const Simulation &simulation) {
    const auto text = stored(simulation);
    return text.substr(0, text.find('\n'));
}

void shuffle_places(std::vector<Vec2> &places, std::mt19937 &random) {
    for (std::size_t at = places.size() - 1; at > 0; --at)
        std::swap(places[at], places[std::size_t(random() * std::uint64_t(at + 1) >> 32U)]);
}

void rests_on(const Simulation &simulation, std::size_t mover, Vec2 place) {
    CHECK(simulation.fleet().movers[mover].body.position == place);
    CHECK(at_rest(simulation.fleet().movers[mover]));
}
}

TEST_CASE("two rows of movers pass one that stands at a goal given by hand, and all keep their goals") {
    const auto floor = open_floor({1200, 400}, Model::apm4330,
                                  {{1100, 300}, {900, 300}, {700, 300}, {900, 100}, {1100, 100}});
    const std::vector<std::optional<Vec2>> goals{Vec2{700, 300}, Vec2{500, 100}, Vec2{1100, 100},
                                                 Vec2{900, 100}, Vec2{100, 300}};
    all_arrive_and_stay(floor, goals);
}

TEST_CASE("a long mover passes one at a goal given by hand where no way leads through the cells' middles") {
    auto floor = load_blueprint(test::showcase_blueprint("corridor-recovery"));
    floor.dimension = {1400, 2200};
    for (auto &zone : floor.zones) {
        const auto low = zone.position, high = zone.position + zone.dimension;
        zone.position = {1400 - high.y, low.x};
        zone.dimension = {high.y - low.y, high.x - low.x};
    }
    floor.movers = {{"north", Model::apm4350, {622.5f, 782.5f}},
                    {"south", Model::apm4350, {622.5f, 1182.5f}}};
    const std::vector<std::optional<Vec2>> goals{Vec2{700, 2050}, Vec2{700, 300}};
    all_arrive_and_stay(floor, goals);
}

TEST_CASE("a mover at the end of a corridor makes room though every refuge beside the corridor is taken") {
    auto floor = load_blueprint(test::showcase_blueprint("corridor-recovery"));
    for (const Vec2 refuge : {Vec2{500, 500}, Vec2{500, 900}, Vec2{1700, 500}, Vec2{1700, 900}})
        floor.movers.push_back({"refuge " + std::to_string(floor.movers.size()), Model::apm4220,
                                refuge - mover_spec(Model::apm4220).dimension / 2});
    std::vector<std::optional<Vec2>> goals(floor.movers.size());
    goals[0] = Vec2{1900, 700};
    goals[1] = Vec2{300, 700};
    all_arrive_and_stay(floor, goals);
}

TEST_CASE("a mover sent to the goal of an idle one gets it, and neither makes room again") {
    auto simulation = passing_a_mover_at_its_goal();
    REQUIRE(simulation.move_to(1, {1300, 300}));
    tick(simulation, 20);
    const auto &movers = simulation.fleet().movers;
    CHECK(movers[1].body.position == Vec2{1300, 300});
    CHECK(kinetra::distance(movers[0].body.position, {1300, 300}) > 100);
    const auto made_room = trips(simulation);
    CHECK(made_room == 1);
    tick(simulation, 60);
    CHECK(at_rest(movers[0]));
    CHECK(at_rest(movers[1]));
    CHECK(movers[1].body.position == Vec2{1300, 300});
    CHECK(trips(simulation) == made_room);
    CHECK(simulation.motion().contact_ticks() == 0);
}

TEST_CASE("a mover shut in behind a goal given by hand gets home, and the two do not make room for ever") {
    struct Lane {
        int columns, parking, first_wall;
    };
    for (const auto &[columns, parking, first_wall] : {Lane{5, 2, 0}, Lane{8, 5, 3}}) {
        CAPTURE(columns);
        const float corner = (float(columns) - 0.5f) * cell;
        auto floor = open_floor({float(columns) * cell, 2 * cell}, Model::apm4220,
                                {{100, 100}, {(float(parking) + 0.5f) * cell, 100}});
        floor.zones = {
            {"wall", {float(first_wall) * cell, cell}, {float(columns - 1 - first_wall) * cell, cell}}};
        const std::vector<std::optional<Vec2>> goals{Vec2{corner, 100}};
        auto simulation = by_hand(floor, goals);
        const auto &movers = simulation.fleet().movers;
        while (!all_stand_on(simulation, goals)) {
            REQUIRE(simulation.time() < 10);
            simulation.tick();
        }
        tick(simulation, 30);
        const auto made_room = trips(simulation);
        CHECK(made_room == 2);
        CHECK(at_rest(movers[1]));
        CHECK(movers[1].body.position == movers[1].parking);
        CHECK(at_rest(movers[0]));
        tick(simulation, 60);
        CHECK(trips(simulation) == made_room);
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}

TEST_CASE(
    "a mover that makes room at its hand goal has that goal again after a store, a change or a switch") {
    const Vec2 goal{1300, 300};
    auto simulation = on_the_way_to_its_refuge();
    const auto comes_back = [&](Simulation &run) {
        tick(run, 20);
        const auto &movers = run.fleet().movers;
        CHECK(movers[0].body.position == goal);
        CHECK(at_rest(movers[0]));
        CHECK(movers[1].body.position == Vec2{2500, 300});
        CHECK(run.motion().contact_ticks() == 0);
    };
    SUBCASE("a stored run goes on as the run does") {
        auto again = restored(stored(simulation));
        CHECK(again.fingerprint() == simulation.fingerprint());
        CHECK(again.fleet().left_goal(0) == goal);
        for (int i = 0; i < 1000; ++i) {
            simulation.tick();
            again.tick();
        }
        CHECK(stored(again) == stored(simulation));
        comes_back(again);
    }
    SUBCASE("on a floor that changes") {
        auto floor = simulation.blueprint();
        floor.dimension.y += cell;
        auto changed = changed_floor(simulation, floor);
        CHECK(changed.fleet().movers[0].destination == goal);
        CHECK(changed.fleet().movers[0].goal_source == GoalKind::manual);
        comes_back(changed);
    }
    SUBCASE("when reservations go off") {
        auto without = new_default();
        without.planning.reservations = false;
        simulation.configure_motion(without);
        CHECK(simulation.fleet().movers[0].destination == goal);
        CHECK(simulation.fleet().movers[0].goal_source == GoalKind::manual);
        CHECK_FALSE(simulation.fleet().any_left_goal());
        CHECK_NOTHROW(restored(stored(simulation)));
    }
    SUBCASE("a stored goal that no mover can return to is refused") {
        const auto text = stored(simulation);
        const std::string kept = "\nleft_goals 2 1 " + kinetra::point_text(goal);
        for (const auto &wrong :
             {"\nleft_goals 2 1 " + kinetra::point_text({-9, 300}) + " 0",
              kept + " 1 " + kinetra::point_text(goal), std::string("\nleft_goals 1 0")}) {
            CAPTURE(wrong);
            CHECK_THROWS_WITH_AS(restored(replaced(text, kept + " 0", wrong)),
                                 doctest::Contains("i4sim state"), std::runtime_error);
        }
        CHECK_THROWS_WITH_AS(restored(replaced(text, "i4sim-state 16", "i4sim-state 17")),
                             doctest::Contains("version 11 to 16"), std::runtime_error);
    }
}

TEST_CASE("a mover that makes room is on its way to its hand goal whenever the reservations go off") {
    auto simulation = on_the_way_to_its_refuge();
    auto without = new_default();
    without.planning.reservations = false;
    int moments = 0;
    while (simulation.fleet().left_goal(0)) {
        REQUIRE(simulation.time() < 20);
        for (const auto &motion : {without, MotionSettings{}}) {
            auto run = simulation;
            run.configure_motion(motion);
            const auto &mover = run.fleet().movers[0];
            CAPTURE(motion.geometry.guaranteed_avoidance);
            CAPTURE(run.time());
            CAPTURE(mover.body.position.x);
            CAPTURE(mover.body.position.y);
            CHECK(mover.destination == Vec2{1300, 300});
            CHECK(mover.goal_source == GoalKind::manual);
            CHECK(mover.lifecycle == MoverLifecycle::moving);
        }
        ++moments;
        tick(simulation, 0.25);
    }
    CHECK(moments > 10);
}

TEST_CASE("with planning switched off a mover that made room goes back to its hand goal round the corner") {
    Simulation simulation(load_blueprint(test::showcase_blueprint("corridor-passing")));
    simulation.set_workload(false);
    simulation.configure_motion(new_default());
    const Vec2 goal{1100, 700};
    REQUIRE(simulation.move_to(0, goal));
    simulation.run();
    tick(simulation, 10);
    rests_on(simulation, 0, goal);
    REQUIRE(simulation.move_to(1, {300, 700}));
    const auto behind_a_wall = [&goal](const Simulation &run) {
        const auto &mover = run.fleet().movers[0];
        return !run.floor_plan().grid().clear(mover.body.position, goal, mover.body.half_extents,
                                              kinetra::RouteTies::travel);
    };
    while (!behind_a_wall(simulation)) {
        REQUIRE(simulation.time() < 30);
        simulation.tick();
    }
    REQUIRE(simulation.fleet().left_goal(0) == goal);
    simulation.configure_motion(test::with_planner_off());
    const auto &mover = simulation.fleet().movers[0];
    CHECK(mover.destination == goal);
    CHECK(mover.goal_source == GoalKind::manual);
    CHECK(mover.route.route().size() > 1);
    tick(simulation, 20);
    rests_on(simulation, 0, goal);
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("a mover that breaks down while it makes room goes back to its hand goal after the repair") {
    for (const double moment : {0.0, 1.0, 2.5}) {
        CAPTURE(moment);
        auto simulation = on_the_way_to_its_refuge();
        tick(simulation, moment);
        simulation.toggle_mover(0);
        const Vec2 broken = simulation.fleet().movers[0].body.position;
        tick(simulation, 8);
        CHECK(simulation.fleet().movers[0].body.position == broken);
        CHECK(simulation.fleet().left_goal(0) == Vec2{1300, 300});
        simulation.toggle_mover(0);
        tick(simulation, 12);
        rests_on(simulation, 0, {1300, 300});
        rests_on(simulation, 1, {2500, 300});
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}

TEST_CASE("a mover that makes room goes to the last goal given by hand, not to the one it left") {
    for (const double moment : {0.0, 1.0, 2.5}) {
        CAPTURE(moment);
        auto simulation = on_the_way_to_its_refuge();
        tick(simulation, moment);
        REQUIRE(simulation.move_to(0, {500, 300}));
        CHECK_FALSE(simulation.fleet().any_left_goal());
        tick(simulation, 12);
        rests_on(simulation, 0, {500, 300});
        rests_on(simulation, 1, {2500, 300});
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}

TEST_CASE("a mover whose hand goal is taken goes back when it is free within six seconds, and else stays") {
    const Vec2 goal{1300, 300}, refuge{1700, 100};
    for (const auto &[seconds, place] : {std::pair{4.5, goal}, std::pair{6.5, refuge}}) {
        CAPTURE(seconds);
        auto simulation = on_the_way_to_its_refuge();
        tick(simulation, 1);
        REQUIRE(simulation.move_to(1, goal));
        while (!at_rest(simulation.fleet().movers[1])) {
            REQUIRE(simulation.time() < 20);
            simulation.tick();
        }
        tick(simulation, seconds);
        CHECK(simulation.fleet().movers[0].body.position == refuge);
        REQUIRE(simulation.move_to(1, {500, 300}));
        tick(simulation, 15);
        rests_on(simulation, 0, place);
        rests_on(simulation, 1, {500, 300});
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}

TEST_CASE("a mover at a hand goal is not asked to make room while it is broken or reservations are off") {
    auto simulation = passing_a_mover_at_its_goal();
    SUBCASE("broken") {
        simulation.toggle_mover(0);
    }
    SUBCASE("reservations off") {
        auto without = new_default();
        without.planning.reservations = false;
        simulation.configure_motion(without);
    }
    for (int i = 0; i < 20 * 200; ++i) {
        simulation.tick();
        REQUIRE(simulation.fleet().movers[0].body.position == Vec2{1300, 300});
    }
    CHECK(trips(simulation) == 0);
    CHECK_FALSE(simulation.fleet().any_left_goal());
    CHECK(simulation.motion().contact_ticks() == 0);
}

TEST_CASE("a hand goal that a floor change covers with a wall sends the mover that left it to its parking") {
    auto simulation = on_the_way_to_its_refuge();
    tick(simulation, 1);
    auto floor = simulation.blueprint();
    floor.dimension.y += cell;
    floor.zones.push_back({"on the goal", {1200, 200}, {cell, cell}});
    auto changed = changed_floor(simulation, floor);
    CHECK_FALSE(changed.fleet().any_left_goal());
    CHECK(changed.fleet().movers[0].destination == Vec2{900, 100});
    CHECK(changed.fleet().movers[0].goal_source == GoalKind::automatic);
    tick(changed, 20);
    rests_on(changed, 0, {900, 100});
    rests_on(changed, 1, {2500, 300});
    CHECK(changed.motion().contact_ticks() == 0);
}

TEST_CASE("two movers that make room at the same time each go back to their own hand goal") {
    auto simulation = two_movers_making_room();
    const auto &movers = simulation.fleet().movers;
    CHECK(simulation.fleet().left_goal(0) == Vec2{1300, 300});
    CHECK(simulation.fleet().left_goal(2) == Vec2{4100, 300});
    SUBCASE("as the run goes on") {
        tick(simulation, 20);
        rests_on(simulation, 0, {1300, 300});
        rests_on(simulation, 1, {2500, 300});
        rests_on(simulation, 2, {4100, 300});
        rests_on(simulation, 3, {5300, 300});
    }
    SUBCASE("from a stored run") {
        auto again = restored(stored(simulation));
        CHECK(again.fleet().left_goal(0) == Vec2{1300, 300});
        CHECK(again.fleet().left_goal(2) == Vec2{4100, 300});
        CHECK(stored(again) == stored(simulation));
    }
    SUBCASE("on a floor without the first of them") {
        auto floor = simulation.blueprint();
        floor.movers.erase(floor.movers.begin());
        auto changed = changed_floor(simulation, floor);
        CHECK(changed.fleet().movers[0].destination == movers[1].destination);
        CHECK(changed.fleet().movers[1].destination == Vec2{4100, 300});
        tick(changed, 20);
        rests_on(changed, 0, {2500, 300});
        rests_on(changed, 1, {4100, 300});
        rests_on(changed, 2, {5300, 300});
        CHECK(changed.motion().contact_ticks() == 0);
    }
}

TEST_CASE("a mover at a hand goal that makes room for another leaves the place where it stands") {
    constexpr auto small = Model::apm4220, large = Model::apm4330;
    auto floor = open_floor({1000, 1600}, small,
                            {{300, 1500}, {100, 500}, {700, 1300}, {700, 1100}, {300, 500}, {300, 1100}});
    for (const std::size_t mover : {1U, 4U}) {
        floor.movers[mover].model = large;
        floor.movers[mover].position -= (mover_spec(large).dimension - mover_spec(small).dimension) / 2;
    }
    for (const Vec2 wall : {Vec2{600, 600}, Vec2{800, 1200}, Vec2{400, 400}, Vec2{600, 800}})
        floor.zones.push_back({"wall " + std::to_string(floor.zones.size()), wall, {cell, cell}});
    const std::vector<std::optional<Vec2>> goals{Vec2{900, 1100}, std::nullopt, Vec2{100, 100},
                                                 std::nullopt,    std::nullopt, Vec2{700, 300}};
    for (unsigned start = 0; start < 3; ++start) {
        CAPTURE(start);
        auto simulation = by_hand(shifted(floor, start), std::span(goals).first(1));
        const auto &movers = simulation.fleet().movers;
        while (simulation.time() < 20) {
            if (simulation.ticks() == 400)
                REQUIRE(simulation.move_to(2, *goals[2]));
            if (simulation.ticks() == 1200)
                REQUIRE(simulation.move_to(5, *goals[5]));
            const auto before = trips(simulation);
            simulation.tick();
            if (trips(simulation) == before)
                continue;
            for (const auto &event : simulation.event_log().events())
                if (event.kind == EventKind::make_way_started && event.tick + 1 >= simulation.ticks()) {
                    const auto &asked = movers[event.movers[1]];
                    CHECK(kinetra::distance(asked.body.position, asked.destination) > 100);
                }
        }
        CHECK(trips(simulation) >= 2);
        CHECK(all_stand_on(simulation, goals));
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}

TEST_CASE("two movers sent to places that overlap, the one a few mm short, do not hold each other for ever") {
    const Vec2 place{700, 500};
    const float apart = mover_spec(Model::apm4330).dimension.x + 2.5f;
    for (const float short_by : {3.f, 6.f, 9.f})
        for (const float beside : {0.f, 30.f, 69.f}) {
            CAPTURE(short_by);
            CAPTURE(beside);
            const Vec2 from = place + Vec2{short_by, 0};
            const auto floor = open_floor({1400, 1000}, Model::apm4330, {from, from + Vec2{-apart, beside}});
            const Vec2 across = place + Vec2{-61, beside};
            Simulation simulation(floor);
            simulation.set_workload(false);
            simulation.configure_motion(new_default());
            REQUIRE(simulation.move_to(1, across));
            REQUIRE(simulation.move_to(0, place));
            simulation.run();
            tick(simulation, 15);
            CHECK(at_rest(simulation.fleet().movers[0]));
            rests_on(simulation, 1, across);
            CHECK(simulation.motion().contact_ticks() == 0);
        }
}

TEST_CASE("no mover waits or parks on the hand goal that another left to make room") {
    const Vec2 left{900, 500}, refuge{1700, 100}, station{1390, 500};
    const auto blueprint = open_floor({1800, 1000}, Model::apm4220, {{100, 100}, {100, 900}, {1700, 900}});
    const detail::FloorPlan floor(blueprint);
    detail::Traffic traffic(floor);
    detail::PredictivePassing passing;
    detail::EventLog log;
    const auto motion = detail::per_tick_settings(new_default(), blueprint.length_scale);
    for (const bool returns : {true, false}) {
        CAPTURE(returns);
        auto fleet = Simulation(blueprint).fleet();
        detail::Goals goals{floor, fleet, traffic, passing, log, motion, 0};
        auto &movers = fleet.movers;
        movers[0].body.position = movers[0].destination = refuge;
        movers[0].goal_source = returns ? GoalKind::making_way : GoalKind::automatic;
        fleet.left_goals = {left, std::nullopt, std::nullopt};
        REQUIRE(fleet.left_goal(0).has_value() == returns);

        movers[1].product = 1;
        fleet.enclosed[1] = true;
        CHECK((goals.holding_position(movers[1], station) == left) != returns);

        movers[2].parking = left;
        detail::take_parking(goals, 1, {&left, 1});
        CHECK((movers[1].parking == left) != returns);
    }
}

TEST_CASE("a state has the heading for left goals only while a mover is away from its hand goal") {
    for (const bool demand_parking : {true, false}) {
        CAPTURE(demand_parking);
        auto motion = new_default();
        motion.planning.demand_parking = demand_parking;
        const std::string usual = demand_parking ? "i4sim-state 15" : "i4sim-state 14";
        auto simulation = passing_a_mover_at_its_goal();
        simulation.configure_motion(motion);
        int away = 0;
        for (int i = 0; i < 40; ++i) {
            const bool left = simulation.fleet().any_left_goal();
            away += left;
            CHECK(heading(simulation) == (left ? "i4sim-state 16" : usual));
            const auto again = restored(stored(simulation));
            CHECK(again.motion_settings().planning.demand_parking == demand_parking);
            CHECK(again.motion_settings().planning.reservations);
            CHECK(again.fingerprint() == simulation.fingerprint());
            CHECK(stored(again) == stored(simulation));
            tick(simulation, 0.4);
        }
        CHECK(away > 5);
        CHECK(heading(simulation) == usual);
        rests_on(simulation, 0, {1300, 300});
    }
}

TEST_CASE("a left goal is stored with every other thing that a run with reservations stores") {
    for (const bool changes : {false, true})
        for (const bool demand_parking : {false, true})
            for (const auto assignment : {WorkAssignment::nearest, WorkAssignment::together}) {
                CAPTURE(changes);
                CAPTURE(demand_parking);
                CAPTURE(int(assignment));
                auto simulation = passing_a_mover_at_its_goal();
                if (changes) {
                    auto floor = simulation.blueprint();
                    floor.dimension.x += cell;
                    simulation = changed_floor(simulation, floor);
                }
                auto motion = new_default();
                motion.planning.demand_parking = demand_parking;
                motion.planning.assignment = assignment;
                simulation.configure_motion(motion);
                while (!simulation.fleet().any_left_goal()) {
                    REQUIRE(simulation.time() < 20);
                    simulation.tick();
                }
                CHECK(simulation.floor_changes().size() == std::size_t(changes));
                CHECK(heading(simulation) == "i4sim-state 16");
                auto again = restored(stored(simulation));
                CHECK(again.fingerprint() == simulation.fingerprint());
                CHECK(again.floor_changes().size() == std::size_t(changes));
                CHECK(again.motion_settings().planning.demand_parking == demand_parking);
                CHECK(again.motion_settings().planning.assignment == assignment);
                CHECK(stored(again) == stored(simulation));
                tick(simulation, 5);
                tick(again, 5);
                CHECK(stored(again) == stored(simulation));
            }
}

TEST_CASE("a state 11 from before the numbers moved, when it meant a left goal, is refused") {
    auto text = stored(on_the_way_to_its_refuge());
    const auto at = text.find("\nmotion ") + 1;
    const auto line = text.substr(at, text.find('\n', at) - at);
    std::istringstream words(line);
    std::string older;
    int field = 0;
    for (std::string word; words >> word; ++field) {
        if (field == 1)
            word = std::to_string(std::stoi(word) + 2);
        if (field == 16)
            older += " 1";
        older += (field > 0 ? " " : "") + word;
    }
    REQUIRE(field == 20);
    text = replaced(replaced(text, line, older), "i4sim-state 16", "i4sim-state 11");
    CHECK_THROWS_WITH_AS(restored(text), doctest::Contains("'motion'"), std::runtime_error);
}

TEST_CASE("a state with a left goal is refused under every other heading, and every other state under its") {
    for (const bool demand_parking : {false, true})
        for (const auto assignment : {WorkAssignment::nearest, WorkAssignment::together}) {
            CAPTURE(demand_parking);
            CAPTURE(int(assignment));
            auto motion = new_default();
            motion.planning.demand_parking = demand_parking;
            motion.planning.assignment = assignment;
            auto simulation = passing_a_mover_at_its_goal();
            simulation.configure_motion(motion);
            const auto before = stored(simulation);
            while (!simulation.fleet().any_left_goal()) {
                REQUIRE(simulation.time() < 20);
                simulation.tick();
            }
            const auto away = stored(simulation);
            for (const std::string number : {"11", "12", "13", "14", "15"}) {
                CAPTURE(number);
                CHECK_THROWS_AS(restored(replaced(away, heading(simulation), "i4sim-state " + number)),
                                std::runtime_error);
            }
            CHECK_THROWS_AS(restored(replaced(before, before.substr(0, before.find('\n')), "i4sim-state 16")),
                            std::runtime_error);
        }
}

TEST_CASE("a state for left goals in which nobody left a goal is refused") {
    const auto text = stored(on_the_way_to_its_refuge());
    const std::string kept = "\nleft_goals 2 1 " + kinetra::point_text({1300, 300}) + " 0";
    CHECK_THROWS_WITH_AS(restored(replaced(text, kept, "\nleft_goals 2 0 0")),
                         doctest::Contains("left goals without one"), std::runtime_error);
}

TEST_CASE("a state with a left goal refuses a word too many or too few on any line, and a missing end") {
    const auto text = stored(on_the_way_to_its_refuge());
    std::size_t lines = 0;
    for (std::size_t start = 0; start < text.size(); ++lines) {
        const auto end = text.find('\n', start);
        REQUIRE(end != std::string::npos);
        const auto line = text.substr(start, end - start);
        CAPTURE(line);
        auto longer = text;
        CHECK_THROWS_AS(restored(longer.insert(end, " 0")), std::runtime_error);
        const auto space = line.rfind(' ');
        const auto kept = space == std::string::npos ? std::size_t{0} : space;
        auto shorter = text;
        CHECK_THROWS_AS(restored(shorter.erase(start + kept, line.size() - kept)), std::runtime_error);
        CHECK_THROWS_AS(restored(text.substr(0, start)), std::runtime_error);
        start = end + 1;
    }
    CHECK(lines > 30);
}

TEST_CASE("a snapshot keeps a left goal, and is refused when its left goal is another place") {
    auto simulation = on_the_way_to_its_refuge();
    std::ostringstream out;
    store_snapshot(out, simulation);
    const auto text = out.str();
    std::istringstream same(text);
    auto again = restored_snapshot(same);
    CHECK(again.fleet().left_goal(0) == Vec2{1300, 300});
    tick(again, 20);
    rests_on(again, 0, {1300, 300});
    const std::string kept = "\nleft_goals 2 1 ";
    std::istringstream other(
        replaced(text, kept + kinetra::point_text({1300, 300}), kept + kinetra::point_text({1100, 300})));
    CHECK_THROWS_AS(restored_snapshot(other), std::runtime_error);
}

TEST_CASE("a mover away from its hand goal goes back to it when planning, speed or steps change on the way") {
    using Change = void (*)(MotionSettings &);
    const std::vector<std::pair<std::string, Change>> changes{
        {"demand parking", [](MotionSettings &motion) { motion.planning.demand_parking = false; }},
        {"assignment", [](MotionSettings &motion) { motion.planning.assignment = WorkAssignment::nearest; }},
        {"detour clearance", [](MotionSettings &motion) { motion.planning.detour_clearance = false; }},
        {"ties by travel", [](MotionSettings &motion) { motion.numerics.route_ties_by_travel = false; }},
        {"right of way", [](MotionSettings &motion) { motion.right_of_way = true; }},
        {"speed", [](MotionSettings &motion) { motion.speed = 300; }},
        {"steps", [](MotionSettings &motion) { motion.steps_per_second = 100; }}};
    const auto away = on_the_way_to_its_refuge();
    for (const auto &[name, change] : changes) {
        CAPTURE(name);
        auto simulation = away;
        auto motion = new_default();
        change(motion);
        simulation.configure_motion(motion);
        CHECK(simulation.fleet().left_goal(0) == Vec2{1300, 300});
        CHECK(heading(simulation) == "i4sim-state 16");
        auto again = restored(stored(simulation));
        CHECK(stored(again) == stored(simulation));
        tick(simulation, 0.5);
        tick(again, 0.5);
        CHECK(stored(again) == stored(simulation));
        while (simulation.time() < 30 &&
               !(at_rest(simulation.fleet().movers[0]) && at_rest(simulation.fleet().movers[1])))
            simulation.tick();
        rests_on(simulation, 0, {1300, 300});
        rests_on(simulation, 1, {2500, 300});
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}

TEST_CASE("a mover away from its hand goal goes back to it once FORCE is back from a fall on the way") {
    const auto away = on_the_way_to_its_refuge();
    for (const double force : {1., 1e-40}) {
        CAPTURE(force);
        auto simulation = away;
        auto motion = new_default();
        motion.acceleration_limit = force;
        REQUIRE_NOTHROW(simulation.configure_motion(motion));
        auto again = restored(stored(simulation));
        REQUIRE_NOTHROW(tick(simulation, 1));
        REQUIRE_NOTHROW(tick(again, 1));
        CHECK(stored(again) == stored(simulation));
        CHECK(simulation.fleet().left_goal(0) == Vec2{1300, 300});
        simulation.configure_motion(new_default());
        while (simulation.time() < 40 &&
               !(at_rest(simulation.fleet().movers[0]) && at_rest(simulation.fleet().movers[1])))
            simulation.tick();
        rests_on(simulation, 0, {1300, 300});
        rests_on(simulation, 1, {2500, 300});
    }
}

TEST_CASE("a mover pressed against the edge of the floor at a low FORCE arrives once FORCE is back, whatever "
          "was planned again there") {
    for (const bool planned_again : {false, true})
        for (const double force : {100., 5., 1.}) {
            CAPTURE(planned_again);
            CAPTURE(force);
            const Vec2 goal{900, 61.5f};
            Simulation simulation(open_floor({2600, 800}, Model::apm4220, {{300, 700}}));
            simulation.set_workload(false);
            auto motion = new_default();
            simulation.configure_motion(motion);
            REQUIRE(simulation.move_to(0, goal));
            simulation.run();
            while (simulation.fleet().movers[0].body.position.y > 250) {
                REQUIRE(simulation.time() < 10);
                simulation.tick();
            }
            motion.acceleration_limit = force;
            simulation.configure_motion(motion);
            tick(simulation, 1.5);
            if (planned_again) {
                motion.heatmap = !motion.heatmap;
                simulation.configure_motion(motion);
            }
            CHECK(simulation.fleet().movers[0].moving());
            motion.acceleration_limit = new_default().acceleration_limit;
            simulation.configure_motion(motion);
            tick(simulation, 20);
            rests_on(simulation, 0, goal);
        }
}

TEST_CASE("two left goals are stored with a change of steps, a changed floor and a failure still to come") {
    auto simulation = two_movers_making_room();
    auto floor = simulation.blueprint();
    floor.dimension.x += cell;
    auto motion = new_default();
    motion.steps_per_second = 100;
    simulation = changed_floor(simulation, floor);
    simulation.configure_motion(motion);
    REQUIRE(simulation.move_to(1, {100, 300}));
    tick(simulation, 1);
    while (!all_stand_on(simulation, std::vector<std::optional<Vec2>>{Vec2{1300, 300}, Vec2{100, 300},
                                                                      Vec2{4100, 300}, Vec2{5300, 300}})) {
        REQUIRE(simulation.time() < 60);
        simulation.tick();
    }
    simulation.schedule({{{DisruptionKind::mover_failure, 2, true}, simulation.time() + 4}});
    REQUIRE(simulation.move_to(1, {2500, 300}));
    REQUIRE(simulation.move_to(3, {2900, 300}));
    while (!simulation.fleet().left_goal(0) || !simulation.fleet().left_goal(2)) {
        REQUIRE(simulation.time() < 90);
        simulation.tick();
    }
    CHECK(heading(simulation) == "i4sim-state 16");
    auto again = restored(stored(simulation));
    CHECK(again.fleet().left_goal(0) == Vec2{1300, 300});
    CHECK_FALSE(again.fleet().left_goal(1));
    CHECK(again.fleet().left_goal(2) == Vec2{4100, 300});
    CHECK_FALSE(again.fleet().left_goal(3));
    CHECK(stored(again) == stored(simulation));
    tick(simulation, 10);
    tick(again, 10);
    CHECK(simulation.disruptions().size() == 1);
    CHECK(stored(again) == stored(simulation));
}

TEST_CASE("a mover that makes room at its own parking place leaves no goal, and its state says so") {
    auto floor = open_floor({2600, 400}, Model::apm4220, {{1300, 300}, {100, 300}});
    for (const float x : {0.f, 200.f, 400.f, 600.f, 1000.f, 1200.f, 1400.f, 1800.f, 2000.f, 2200.f, 2400.f})
        floor.zones.push_back({"wall " + std::to_string(int(x)), {x, 0}, {cell, cell}});
    const std::vector<std::optional<Vec2>> goals{std::nullopt, Vec2{2500, 300}};
    auto simulation = by_hand(floor, goals);
    int moments = 0;
    while (!all_stand_on(simulation, goals)) {
        REQUIRE(simulation.time() < 20);
        simulation.tick();
        CHECK_FALSE(simulation.fleet().any_left_goal());
        if (simulation.fleet().movers[0].goal_source == GoalKind::making_way && ++moments % 50 == 1) {
            CHECK(heading(simulation) == "i4sim-state 15");
            CHECK(stored(restored(stored(simulation))) == stored(simulation));
        }
    }
    CHECK(moments > 50);
}

TEST_CASE("a factory without goals by hand has no long standstill and no contact" *
          doctest::test_suite("long")) {
    const auto floor = load_blueprint(test::blueprint_directory() / "1680x960+.json");
    for (std::uint32_t seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        Simulation simulation(floor, seed);
        simulation.configure_motion(new_default());
        simulation.run();
        FlowMetrics flow;
        PlanningMetrics planning;
        planning.start(simulation, flow.windows());
        BehindIdleMovers behind(simulation);
        while (simulation.time() < 300) {
            simulation.tick();
            flow.observe(simulation);
            planning.observe(simulation, flow.windows());
            behind.observe(simulation);
        }
        CHECK(simulation.motion().collisions() == 0);
        CHECK(simulation.motion().contact_ticks() == 0);
        CHECK(behind.longest() < 30);
        CHECK(planning.longest_standstill() < 10);
    }
}

TEST_CASE("movers sent around narrow floors make room a bounded number of times, without contact" *
          doctest::test_suite("long")) {
    constexpr int columns = 12, rows = 2;
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        CAPTURE(seed);
        std::mt19937 random(seed);
        std::vector<Vec2> places;
        for (int row = 0; row < rows; ++row)
            for (int column = 0; column < columns; ++column)
                places.push_back(Vec2{float(column), float(row)} * cell + Vec2{cell, cell} / 2);
        shuffle_places(places, random);
        auto floor = open_floor({columns * cell, rows * cell}, Model::apm4330,
                                {places[2], places[3], places[4], places[5], places[6]});
        for (const int wall : {0, 1})
            floor.zones.push_back({"wall " + std::to_string(wall),
                                   places[std::size_t(wall)] - Vec2{cell, cell} / 2,
                                   {cell, cell}});
        auto simulation = by_hand(floor, {});
        while (simulation.time() < 20) {
            if (simulation.ticks() % 400 == 0)
                static_cast<void>(
                    simulation.move_to(random() % 5, places[2 + random() % (places.size() - 2)]));
            simulation.tick();
        }
        tick(simulation, 60);
        CHECK(trips(simulation) <= 20);
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}
