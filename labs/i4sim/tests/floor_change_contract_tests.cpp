#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/control/blueprint_session.h"
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/mover_steering.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/run_report.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/floor_changes.h"
#include "i4sim/testing/floors.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace i4sim;
using test::draft_of;
using test::edited;

namespace {
Simulation production_run(const std::string &name, MotionSettings motion = {}) {
    Simulation run(load_blueprint(test::blueprint_directory() / (name + ".json")), 11);
    run.configure_motion(motion);
    run.run();
    return run;
}
void tick(Simulation &run, int ticks) {
    for (int i = 0; i < ticks; ++i)
        run.tick();
}
std::string snapshot_of(const Simulation &run) {
    std::ostringstream out;
    store_snapshot(out, run);
    return out.str();
}
Simulation restored(const std::string &text) {
    std::istringstream in(text);
    return restored_snapshot(in);
}
Blueprint open_hall(int columns, int rows) {
    Blueprint floor;
    floor.name = "open hall";
    floor.cell_size = {200, 200};
    floor.dimension = {200.0f * float(columns), 200.0f * float(rows)};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    return floor;
}
MoverDefinition small_mover(std::string id, Vec2 center) {
    return {std::move(id), Model::apm4220, center - mover_spec(Model::apm4220).dimension / 2};
}
Simulation quiet_run(const Blueprint &floor, const MotionSettings &motion = {}) {
    Simulation run(floor, 11);
    run.configure_motion(motion);
    run.set_workload(false);
    run.run();
    return run;
}
std::vector<std::pair<std::string, MotionSettings>> guarantee_off_and_on() {
    MotionSettings guaranteed;
    guaranteed.profile = SteeringProfile::reciprocal;
    guaranteed.geometry.guaranteed_avoidance = true;
    auto planned = guaranteed;
    planned.heatmap = false;
    planned.parking_traffic = planned.make_way = planned.departure_check = true;
    planned.numerics.route_ties_by_travel = true;
    planned.planning = {.wait_for_graph = true,
                        .detour_clearance = true,
                        .assignment = WorkAssignment::together,
                        .reservations = true,
                        .demand_parking = true};
    return {{"without the guarantee", {}},
            {"with the guarantee", guaranteed},
            {"the new default of default.json", planned}};
}
Blueprint wall_at(Blueprint floor, int column, int row) {
    const Vec2 corner{floor.cell_size.x * float(column), floor.cell_size.y * float(row)};
    floor.zones.push_back({"wall " + std::to_string(floor.zones.size() + 1), corner, floor.cell_size});
    return floor;
}
Blueprint wider(const Simulation &run) {
    const auto &grid = run.floor_plan().grid();
    return edited(resize_floor(draft_of(run), grid.width() + 2, grid.height() + 1));
}
bool arrived(const Simulation &run, std::size_t mover, Vec2 place) {
    const auto &m = run.fleet().movers[mover];
    return !m.moving() && kinetra::distance(m.body.position, place) < 1;
}
}

TEST_CASE("a wall on any cell of an aisle that is still to be closed is refused") {
    auto floor = open_hall(12, 6);
    floor.movers = {small_mover("mover", {100, 100})};
    auto run = quiet_run(floor);
    const auto origin = run.floor_plan().grid().cell({1300, 1100});
    const auto cells = run.floor_plan().aisle_cells(origin);
    REQUIRE(cells.size() > 1);
    run.schedule({{{DisruptionKind::aisle_block, std::size_t(origin), true}, 5}});
    for (const int cell : cells) {
        CAPTURE(cell);
        CHECK_THROWS_WITH_AS(changed_floor(run, wall_at(floor, cell % 12, cell / 12)),
                             doctest::Contains("still to be closed"), std::invalid_argument);
    }
}

TEST_CASE("a mover on its way to a spot beside a new wall still ends its trip") {
    for (const auto &[name, motion] : guarantee_off_and_on()) {
        CAPTURE(name);
        auto floor = open_hall(12, 6);
        floor.movers = {small_mover("mover", {100, 100})};
        auto run = quiet_run(floor, motion);
        REQUIRE(run.move_to(0, {1590, 700}));
        tick(run, 100);
        REQUIRE(run.fleet().movers[0].moving());
        auto changed = changed_floor(run, wall_at(floor, 8, 3));
        CHECK(changed.fleet().movers[0].lifecycle != MoverLifecycle::unreachable);
        tick(changed, 4000);
        CHECK(changed.fleet().movers[0].lifecycle == MoverLifecycle::idle);
        CHECK(changed.motion().border_contact_ticks() == 0);
    }
}

TEST_CASE("a spot against a wall becomes the nearest one that the guarantee allows") {
    const auto floor = [] {
        auto hall = wall_at(open_hall(48, 6), 40, 3);
        hall.movers = {small_mover("mover", {7700, 700})};
        return hall;
    }();
    const auto stands_after = [&floor](const MotionSettings &motion, Vec2 spot) {
        auto run = quiet_run(floor, motion);
        REQUIRE(run.move_to(0, spot));
        tick(run, 600);
        const auto &mover = run.fleet().movers[0];
        CHECK(mover.lifecycle == MoverLifecycle::idle);
        CHECK(mover.body.position == mover.destination);
        CHECK(run.motion().border_contact_ticks() == 0);
        return mover.body.position;
    };
    const float half = mover_spec(Model::apm4220).dimension.x / 2, clearance = 2, rounding = 0.2f;
    const Vec2 beside{8000 - half, 700}, corner{7700, 1200 - half};
    for (const auto &[name, motion] : guarantee_off_and_on()) {
        CAPTURE(name);
        const Vec2 at_wall = stands_after(motion, beside), at_edge = stands_after(motion, corner);
        CHECK(at_wall.y == beside.y);
        CHECK(at_edge.x == corner.x);
        const float gaps[]{beside.x - at_wall.x, corner.y - at_edge.y};
        for (const float gap : gaps)
            if (guaranteed_avoidance(motion)) {
                CHECK(gap >= clearance);
                CHECK(gap <= clearance + rounding);
            } else {
                CHECK(gap == 0);
            }
    }
}

TEST_CASE("a spot where the guarantee leaves the mover no room beside the walls is refused") {
    auto floor = open_hall(12, 6);
    floor.cell_size = {115, 115};
    floor.movers = {small_mover("mover", {172.5f, 172.5f})};
    for (int row = 0; row < 5; ++row)
        floor = wall_at(wall_at(std::move(floor), 5, row), 7, row);
    for (const auto &[name, motion] : guarantee_off_and_on()) {
        CAPTURE(name);
        auto run = quiet_run(floor, motion);
        const auto result = run.move_to(0, {747.5f, 172.5f});
        if (guaranteed_avoidance(motion))
            CHECK(result.rejection == GoalRejection::no_room);
        else
            CHECK(result);
    }
}

TEST_CASE(
    "an order is made and its mover is home again when its stop touches a wall and it parks 1 mm from one") {
    auto floor = open_hall(12, 6);
    const Vec2 stop = Vec2{1, 1} * floor.mover_max_extent;
    floor = wall_at(wall_at(std::move(floor), 8, 3), 3, 0);
    floor.movers = {{"mover", Model::apm4330, {444, 20}}};
    floor.producers = {{"kuka", Model::kuka, {1500, 1100}, {1600 - stop.x, 700 - stop.y / 2}, false},
                       {"staubli", Model::staubli, {1100, 1100}, {1022, 822}, false},
                       {"viper", Model::viper, {700, 1100}, {622, 822}, false},
                       {"manuel", Model::manuel, {300, 1100}, {222, 822}, false}};
    for (const auto &[name, motion] : guarantee_off_and_on()) {
        CAPTURE(name);
        auto run = quiet_run(floor, motion);
        run.add_product(ProductKind::trimmer);
        tick(run, 9000);
        CHECK(run.production().completed_products().size() == 1);
        CHECK(run.fleet().movers[0].lifecycle == MoverLifecycle::idle);
        CHECK(run.motion().border_contact_ticks() == 0);
    }
}

namespace {
std::vector<std::pair<std::string, MotionSettings>> guarantee_on() {
    auto settings = guarantee_off_and_on();
    settings.erase(settings.begin());
    return settings;
}
Blueprint stop_and_parking_from_walls(float gap) {
    auto floor = open_hall(12, 6);
    const float extent = floor.mover_max_extent;
    floor = wall_at(wall_at(std::move(floor), 8, 3), 3, 0);
    floor.movers = {{"mover", Model::apm4330, {600 - mover_spec(Model::apm4330).dimension.x - gap, 20}}};
    floor.producers = {{"kuka", Model::kuka, {1500, 1100}, {1600 - extent - gap, 700 - extent / 2}, false},
                       {"staubli", Model::staubli, {1100, 1100}, {1022, 822}, false},
                       {"viper", Model::viper, {700, 1100}, {622, 822}, false},
                       {"manuel", Model::manuel, {300, 1100}, {222, 822}, false}};
    return floor;
}
}

TEST_CASE(
    "a mover sent to any side of a wall or into any corner ends there with the gap, and stays when sent "
    "again") {
    auto floor = wall_at(open_hall(7, 5), 3, 2);
    floor.movers = {small_mover("mover", {500, 300})};
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2, size = floor.dimension;
    const Vec2 low{600, 400}, high{800, 600}, middle{700, 500};
    const std::vector<Vec2> spots{{low.x - half.x, middle.y},
                                  {high.x + half.x, middle.y},
                                  {middle.x, low.y - half.y},
                                  {middle.x, high.y + half.y},
                                  half,
                                  {size.x - half.x, half.y},
                                  {half.x, size.y - half.y},
                                  size - half};
    for (const auto &[name, motion] : guarantee_on())
        for (const Vec2 spot : spots) {
            CAPTURE(name);
            CAPTURE(spot.x);
            CAPTURE(spot.y);
            auto run = quiet_run(floor, motion);
            REQUIRE(run.move_to(0, spot));
            tick(run, 900);
            const auto &mover = run.fleet().movers[0];
            CHECK_FALSE(mover.moving());
            const Vec2 stands = mover.body.position;
            const bool corner = spot.x != middle.x && spot.y != middle.y;
            const Vec2 off{std::abs(stands.x - spot.x), std::abs(stands.y - spot.y)};
            for (const auto &[moved, against] :
                 {std::pair{off.x, corner || spot.y == middle.y}, {off.y, corner || spot.x == middle.x}}) {
                CHECK(moved >= (against ? 2.f : 0.f));
                CHECK(moved <= (against ? 2.2f : 0.f));
            }
            REQUIRE(run.move_to(0, spot));
            tick(run, 200);
            CHECK_FALSE(mover.moving());
            CHECK(kinetra::distance(mover.body.position, stands) < 0.05f);
            CHECK(run.motion().border_contact_ticks() == 0);
        }
}

TEST_CASE("a trip to a spot at any distance from a wall ends, also 80 m from the floor's origin") {
    auto floor = open_hall(400, 3);
    floor.movers = {small_mover("mover", {79700, 300})};
    const float flush = floor.dimension.x - mover_spec(Model::apm4220).dimension.x / 2;
    for (const auto &[name, motion] : guarantee_on())
        for (const float gap : {0.f, 1.f, 1.95f, 2.f, 2.1f, 2.5f, 3.f, 4.f, 6.f}) {
            CAPTURE(name);
            CAPTURE(gap);
            auto run = quiet_run(floor, motion);
            REQUIRE(run.move_to(0, {flush - gap, 300}));
            tick(run, 400);
            CHECK_FALSE(run.fleet().movers[0].moving());
            CHECK(flush - run.fleet().movers[0].body.position.x >= std::max(gap, 2.f));
        }
}

TEST_CASE(
    "a mover on its way to a spot against a wall ends its trip when the guarantee goes on or off meanwhile") {
    auto floor = open_hall(12, 6);
    floor.movers = {small_mover("mover", {1500, 700})};
    const Vec2 spot{floor.dimension.x - mover_spec(Model::apm4220).dimension.x / 2, 700};
    const auto settings = guarantee_off_and_on();
    for (const auto &[name, motion] : guarantee_on())
        for (const bool goes_on : {true, false}) {
            CAPTURE(name);
            CAPTURE(goes_on);
            auto run = quiet_run(floor, goes_on ? settings.front().second : motion);
            REQUIRE(run.move_to(0, spot));
            tick(run, 100);
            REQUIRE(run.fleet().movers[0].moving());
            run.configure_motion(goes_on ? motion : settings.front().second);
            tick(run, 1000);
            CHECK_FALSE(run.fleet().movers[0].moving());
            CHECK(run.motion().border_contact_ticks() == 0);
        }
}

TEST_CASE("a mover sent back and forth between two walls keeps turning with the guarantee on") {
    auto floor = open_hall(5, 3);
    floor.movers = {small_mover("mover", {500, 300})};
    const float half = mover_spec(Model::apm4220).dimension.x / 2;
    for (const auto &[name, motion] : guarantee_on()) {
        CAPTURE(name);
        auto run = quiet_run(floor, motion);
        REQUIRE(run.move_to(0, {half, 300}));
        tick(run, 500);
        REQUIRE(run.shuttle(0, {floor.dimension.x - half, 300}));
        int turns = 0;
        Vec2 heading = run.fleet().movers[0].destination;
        for (int i = 0; i < 6000; ++i) {
            run.tick();
            turns += run.fleet().movers[0].destination != heading;
            heading = run.fleet().movers[0].destination;
        }
        CHECK(turns >= 3);
        CHECK(run.shuttle().contains(0));
    }
}

TEST_CASE("a mover that parks 1 mm from a wall makes way each time another needs its place") {
    auto floor = open_hall(7, 3);
    floor.zones = {{"north", {0, 0}, {1400, 200}},
                   {"southwest", {0, 400}, {600, 200}},
                   {"southeast", {800, 400}, {600, 200}}};
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    floor.movers = {small_mover("through", {300, 300}), small_mover("parked", {700, 201 + half.y})};
    for (auto [name, motion] : guarantee_off_and_on()) {
        CAPTURE(name);
        motion.profile = SteeringProfile::reciprocal;
        motion.make_way = true;
        auto run = quiet_run(floor, motion);
        for (const Vec2 to : {Vec2{1100, 300}, Vec2{300, 300}}) {
            CAPTURE(to.x);
            REQUIRE(run.move_to(0, to));
            tick(run, 2500);
            CHECK(arrived(run, 0, to));
            CHECK_FALSE(run.fleet().movers[1].moving());
        }
        CHECK(run.motion().collisions() == 0);
    }
}

namespace {
Blueprint passage_past_a_parked_mover(float gap) {
    auto floor = open_hall(7, 3);
    floor.zones = {{"north", {0, 0}, {1400, 200}},
                   {"southwest", {0, 400}, {600, 200}},
                   {"southeast", {800, 400}, {600, 200}}};
    const float half = mover_spec(Model::apm4220).dimension.y / 2;
    floor.movers = {small_mover("through", {300, 300}), small_mover("parked", {700, 200 + gap + half})};
    return floor;
}
}

TEST_CASE("a mover that parks 1 mm from a wall comes home from making way in as many trips as 5 mm from it") {
    const auto trips = [](const MotionSettings &motion, float gap) {
        auto run = quiet_run(passage_past_a_parked_mover(gap), motion);
        const auto &parked = run.fleet().movers[1];
        int started = 0;
        for (const Vec2 to : {Vec2{1100, 300}, Vec2{300, 300}}) {
            REQUIRE(run.move_to(0, to));
            for (int i = 0; i < 2500; ++i) {
                const bool drove = parked.moving();
                run.tick();
                started += parked.moving() && !drove;
            }
            CHECK(arrived(run, 0, to));
            CHECK(parked.goal_source == GoalKind::automatic);
        }
        CHECK(run.fleet().timers.stranded == 0);
        return started;
    };
    for (auto [name, motion] : guarantee_on())
        for (const bool parking_traffic : {false, true}) {
            CAPTURE(name);
            CAPTURE(parking_traffic);
            motion.make_way = true;
            motion.parking_traffic = parking_traffic;
            const int beside_the_wall = trips(motion, 1);
            CHECK(beside_the_wall >= 4);
            CHECK(beside_the_wall == trips(motion, 5));
        }
}

TEST_CASE("a mover parked beside a wall still makes way when the guarantee goes off or the wall goes away") {
    const auto floor = passage_past_a_parked_mover(1);
    for (const auto &[name, settings] : guarantee_on())
        for (const bool wall_goes : {false, true}) {
            CAPTURE(name);
            CAPTURE(wall_goes);
            auto motion = settings;
            motion.make_way = true;
            auto run = quiet_run(floor, motion);
            REQUIRE(run.move_to(0, {1100, 300}));
            tick(run, 2500);
            REQUIRE(arrived(run, 0, {1100, 300}));
            REQUIRE(run.fleet().movers[1].body.position != run.fleet().movers[1].parking);
            if (wall_goes) {
                auto open = floor;
                open.zones[0] = {"northwest", {0, 0}, {600, 200}};
                open.zones.push_back({"northeast", {800, 0}, {600, 200}});
                run = changed_floor(run, open);
            } else {
                motion.geometry.guaranteed_avoidance = motion.planning.reservations = false;
                run.configure_motion(motion);
            }
            REQUIRE(run.move_to(0, {300, 300}));
            tick(run, 2500);
            CHECK(arrived(run, 0, {300, 300}));
            CHECK(run.motion().collisions() == 0);
        }
}

TEST_CASE("a mover sent by hand to its own parking place 1 mm from a wall parks there and makes way") {
    const auto floor = passage_past_a_parked_mover(1);
    for (const auto &[name, settings] : guarantee_on())
        for (const float up : {0.f, 30.f}) {
            CAPTURE(name);
            CAPTURE(up);
            auto motion = settings;
            motion.make_way = true;
            auto run = quiet_run(floor, motion);
            REQUIRE(run.move_to(1, run.fleet().movers[1].parking - Vec2{0, up}));
            tick(run, 200);
            REQUIRE(run.fleet().movers[1].lifecycle == MoverLifecycle::idle);
            CHECK(run.fleet().movers[1].destination == run.fleet().movers[1].parking);
            REQUIRE(run.move_to(0, {1100, 300}));
            tick(run, 2500);
            CHECK(arrived(run, 0, {1100, 300}));
        }
}

TEST_CASE(
    "a mover sent back by hand to where it rested in the corner of its parking place parks there again") {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    for (const int columns : {7, 400})
        for (const bool right : {false, true})
            for (const bool bottom : {false, true})
                for (const float gap : {0.f, 1.f, 1.9f}) {
                    CAPTURE(columns);
                    CAPTURE(right);
                    CAPTURE(bottom);
                    CAPTURE(gap);
                    auto floor = open_hall(columns, 5);
                    const Vec2 near = half + Vec2{gap, gap}, far = floor.dimension - near;
                    const Vec2 place{right ? far.x : near.x, bottom ? far.y : near.y};
                    const Vec2 inward{right ? -1.f : 1.f, bottom ? -1.f : 1.f};
                    floor.movers = {small_mover("mover", place)};
                    auto run = quiet_run(floor, guarantee_on().front().second);
                    const auto &mover = run.fleet().movers[0];
                    const auto send = [&](Vec2 to) {
                        REQUIRE(run.move_to(0, to));
                        tick(run, 600);
                        REQUIRE(mover.lifecycle == MoverLifecycle::idle);
                    };
                    const Vec2 parking = mover.parking;
                    send(parking + inward * 300);
                    CHECK(mover.destination != parking);
                    send(parking);
                    CHECK(mover.destination == parking);
                    const Vec2 rests = mover.body.position;
                    REQUIRE(rests != parking);
                    send(parking + inward * 300);
                    send(rests);
                    CHECK(mover.destination == parking);
                    CHECK(mover.body.position == rests);
                    send(rests + Vec2{inward.x, 0});
                    CHECK(mover.destination != parking);
                }
}

TEST_CASE("a mover that rests beside a wall makes way the same after its run is stored and restored") {
    for (const auto &[name, settings] : guarantee_on()) {
        CAPTURE(name);
        auto motion = settings;
        motion.make_way = true;
        auto run = quiet_run(passage_past_a_parked_mover(1), motion);
        REQUIRE(run.move_to(0, {1100, 300}));
        tick(run, 2500);
        REQUIRE(run.fleet().movers[1].body.position != run.fleet().movers[1].parking);
        auto again = restored(snapshot_of(run));
        for (Simulation *each : {&run, &again}) {
            REQUIRE(each->move_to(0, {300, 300}));
            tick(*each, 2500);
            CHECK(arrived(*each, 0, {300, 300}));
            CHECK_FALSE(each->fleet().movers[1].moving());
        }
        CHECK(snapshot_of(run) == snapshot_of(again));
    }
}

TEST_CASE("a mover that shuttles from its parking place 1 mm from a wall keeps turning, then parks there") {
    auto floor = open_hall(7, 3);
    const Vec2 place{mover_spec(Model::apm4220).dimension.x / 2 + 1, 300};
    floor.movers = {small_mover("mover", place)};
    for (const auto &[name, motion] : guarantee_on()) {
        CAPTURE(name);
        auto run = quiet_run(floor, motion);
        const auto &mover = run.fleet().movers[0];
        const Vec2 parking = mover.parking;
        REQUIRE(run.shuttle(0, {1100, 300}));
        int homeward = 0;
        Vec2 heading = mover.destination;
        for (int i = 0; i < 6000; ++i) {
            run.tick();
            homeward += mover.destination != heading && mover.destination == parking;
            heading = mover.destination;
        }
        CHECK(homeward >= 2);
        CHECK(run.shuttle().contains(0));
        REQUIRE(run.move_to(0, parking));
        tick(run, 1500);
        CHECK_FALSE(run.shuttle().contains(0));
        CHECK(mover.lifecycle == MoverLifecycle::idle);
        CHECK(mover.destination == parking);
        CHECK(mover.goal_source == GoalKind::automatic);
    }
}

TEST_CASE("a mover that rests in a corner far from the floor's origin is at its parking place for the order "
          "of places") {
    auto floor = open_hall(48, 6);
    const Vec2 corner = floor.dimension - mover_spec(Model::apm4220).dimension / 2;
    floor.movers = {small_mover("mover", corner)};
    const auto run = quiet_run(floor, guarantee_on().back().second);
    const auto motion = detail::per_tick_settings(run.motion_settings());
    auto fleet = run.fleet();
    auto &mover = fleet.movers[0];
    mover.body.position = detail::trip_end(run.floor_plan(), motion, mover.body, mover.parking);
    REQUIRE(kinetra::distance(mover.body.position, mover.parking) > detail::waypoint_reach_mm);
    detail::Traffic traffic(run.floor_plan());
    detail::PredictivePassing passing;
    detail::EventLog log;
    const detail::Goals goals{run.floor_plan(), fleet, traffic, passing, log, motion, 0};
    CHECK(goals.approach(mover, mover.parking) == Vec2{});
}

TEST_CASE("with reservations every trip that ends beside a wall counts as an arrival") {
    const auto planned = guarantee_on().back().second;
    const auto arrivals = [&planned](float gap) {
        auto run = quiet_run(stop_and_parking_from_walls(gap), planned);
        run.add_product(ProductKind::trimmer);
        tick(run, 9000);
        REQUIRE(run.production().completed_products().size() == 1);
        return run.planning().counts().arrivals;
    };
    CHECK(arrivals(1) == arrivals(5));

    auto floor = open_hall(5, 3);
    floor.movers = {small_mover("mover", {500, 300})};
    auto run = quiet_run(floor, planned);
    REQUIRE(run.move_to(0, mover_spec(Model::apm4220).dimension / 2));
    tick(run, 600);
    REQUIRE_FALSE(run.fleet().movers[0].moving());
    CHECK(run.planning().counts().arrivals == 1);
}

TEST_CASE(
    "a mover that failed before a change goes on after its repair, also past an aisle opened meanwhile") {
    auto floor = open_hall(8, 2);
    floor.movers = {small_mover("mover", {100, 100})};
    floor.zones = {{"below", {0, 200}, {1400, 200}}};
    auto run = quiet_run(floor);
    const Vec2 goal{1500, 100};
    const auto aisle = std::size_t(run.floor_plan().grid().cell({1100, 100}));
    REQUIRE(run.move_to(0, goal));
    tick(run, 50);
    REQUIRE(run.disrupt({DisruptionKind::mover_failure, 0, true}));
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, aisle, true}));
    auto changed = changed_floor(run, wall_at(floor, 7, 1));
    const auto arrives = [&](Simulation each) {
        tick(each, 20);
        REQUIRE(each.disrupt({DisruptionKind::aisle_block, aisle, false}));
        REQUIRE(each.disrupt({DisruptionKind::mover_failure, 0, false}));
        tick(each, 4000);
        return arrived(each, 0, goal);
    };
    REQUIRE(arrives(run));
    CHECK(arrives(changed));
}

TEST_CASE("a mover that leans against a wall is no different when its run was restored before the change") {
    auto floor = wall_at(open_hall(12, 6), 5, 3);
    floor.movers = {small_mover("leaning", {948, 700})};
    auto run = quiet_run(floor);
    run.toggle_mover(0);
    tick(run, 50);
    REQUIRE(run.motion().border_contact_ticks() > 0);
    const auto wanted = wall_at(wall_at(floor, 0, 0), 2, 1);
    auto direct = changed_floor(run, wanted);
    auto indirect = changed_floor(restored(snapshot_of(run)), wanted);
    tick(direct, 200);
    tick(indirect, 200);
    CHECK(direct.motion().border_contact_ticks() == 5 * run.motion().border_contact_ticks());
    CHECK(snapshot_of(indirect) == snapshot_of(direct));
}

TEST_CASE("the orders that come after a change are the ones the run would have had") {
    const auto kinds = [](const Simulation &run) {
        std::map<std::uint64_t, ProductKind> found;
        for (const auto &order : run.production().completed_products())
            found.emplace(order.id, order.kind);
        for (const auto &order : run.production().products())
            found.emplace(order.id, order.kind);
        return found;
    };
    auto run = production_run("1680x960+");
    tick(run, 4000);
    const auto opened = kinds(run).size();
    auto changed = changed_floor(run, wider(run));
    tick(run, 60000);
    tick(changed, 60000);
    const auto expected = kinds(run), actual = kinds(changed);
    const auto common = std::min(expected.size(), actual.size());
    REQUIRE(common > opened + 10);
    CHECK(std::equal(expected.begin(), std::next(expected.begin(), std::ptrdiff_t(common)), actual.begin()));
}

TEST_CASE("the report right after a change tells what it told before") {
    auto run = production_run("3840x2400");
    run.toggle_mover(1);
    run.toggle_producer(0);
    tick(run, 6000);
    REQUIRE(run.stalls().records().empty());
    const auto &grid = run.floor_plan().grid();
    const auto draft = draft_of(run);
    int checked = 0;
    for (int cell = 0; cell < grid.width() * grid.height() && checked < 5; ++cell) {
        auto result = place_wall(draft, cell);
        if (!std::holds_alternative<Edit>(result))
            continue;
        try {
            const auto changed = changed_floor(run, edited(std::move(result)));
            CHECK(changed.summary() == run.summary());
            CHECK(changed.shown_time() == run.shown_time());
            ++checked;
        } catch (const std::invalid_argument &) {
            continue;
        }
    }
    CHECK(checked == 5);
}

TEST_CASE("a step under way at a station ends at the tick it would have ended") {
    auto run = production_run("1680x960+");
    const auto busy = [&run] {
        const auto &stations = run.production().producers();
        return std::ranges::find_if(
                   stations,
                   [](const Producer &station) { return station.product && station.remaining > 100; }) -
               stations.begin();
    };
    while (busy() == std::ssize(run.production().producers()) && run.ticks() < 20000)
        run.tick();
    const auto station = std::size_t(busy());
    REQUIRE(station < run.production().producers().size());
    const auto done = run.production().producers()[station].interactions;
    const auto left = run.production().producers()[station].remaining;
    auto changed = changed_floor(run, wider(run));
    tick(changed, int(left) - 1);
    CHECK(changed.production().producers()[station].interactions == done);
    changed.tick();
    CHECK(changed.production().producers()[station].interactions == done + 1);
}

TEST_CASE("a disruption that is still to come happens once, at its own time and place on a larger floor") {
    auto run = production_run("1680x960+");
    const auto &old_grid = run.floor_plan().grid();
    int cell = -1;
    const auto wanted = wider(run);
    const detail::FloorPlan larger(wanted);
    for (int at = old_grid.width(); at < old_grid.width() * old_grid.height() && cell < 0; ++at) {
        const auto there = larger.grid().cell(old_grid.center(at));
        if (run.floor_plan().aisle_origin(at) &&
            run.floor_plan().aisle_cells(at).size() == larger.aisle_cells(there).size() && there != at)
            cell = at;
    }
    REQUIRE(cell >= 0);
    const Vec2 place = old_grid.center(cell);
    run.schedule({{{DisruptionKind::mover_failure, 0, true}, 1},
                  {{DisruptionKind::aisle_block, std::size_t(cell), true}, 10},
                  {{DisruptionKind::mover_failure, 0, false}, 11},
                  {{DisruptionKind::aisle_block, std::size_t(cell), false}, 12}});
    tick(run, 1000);
    auto changed = changed_floor(run, wanted);
    for (int i = 0; i < 2000; ++i) {
        run.tick();
        changed.tick();
        const auto there = changed.floor_plan().grid().cell(place);
        REQUIRE(changed.floor_plan().closed_cell(there) == run.floor_plan().closed_cell(cell));
        REQUIRE(changed.disrupted(DisruptionKind::mover_failure, 0) ==
                run.disrupted(DisruptionKind::mover_failure, 0));
    }
    REQUIRE(run.disruptions().size() == 4);
    REQUIRE(changed.disruptions().size() == 4);
    for (std::size_t i = 0; i < 4; ++i)
        CHECK(changed.disruptions()[i].tick == run.disruptions()[i].tick);
}

TEST_CASE("a changed run with another step length ends at the time cap of the run") {
    auto floor = open_hall(8, 2);
    floor.time_cap = 20;
    floor.movers = {small_mover("mover", {100, 100})};
    auto run = quiet_run(floor);
    tick(run, 900);
    auto motion = run.motion_settings();
    motion.steps_per_second = 100;
    run.configure_motion(motion);
    tick(run, 50);
    auto changed = changed_floor(run, wall_at(floor, 6, 1));
    CHECK(changed.time() == run.time());
    for (auto *each : {&run, &changed})
        tick(*each, 5000);
    CHECK(run.state() == RunState::finished);
    CHECK(changed.state() == RunState::finished);
    CHECK(changed.ticks() == run.ticks());
    CHECK(changed.time() == doctest::Approx(20));

    const auto after_the_end = changed_floor(changed, floor);
    CHECK(after_the_end.state() == RunState::finished);
    CHECK(after_the_end.ticks() == run.ticks());
}

TEST_CASE("a system that is switched off stays off, each on its own") {
    const auto floor = [] {
        auto hall = open_hall(8, 2);
        hall.movers = {small_mover("mover", {100, 100})};
        return hall;
    }();
    for (std::size_t system = 0; system < detail::MotionPipeline::size; ++system) {
        CAPTURE(system);
        auto run = quiet_run(floor);
        run.switch_system(system, false);
        const auto changed = changed_floor(run, wall_at(floor, 6, 1));
        CHECK(changed.systems_off() == run.systems_off());
        CHECK_FALSE(changed.system_on(system));
    }
}

TEST_CASE("movers sent back and forth go on after a change, and stop when a wall takes an end") {
    auto floor = open_hall(12, 6);
    floor.movers = {small_mover("mover", {100, 100})};
    auto run = quiet_run(floor);
    const Vec2 end{1900, 100};
    REQUIRE(run.shuttle(0, end));
    tick(run, 200);
    const auto legs = [](Simulation &each, int ticks) {
        int turns = 0;
        Vec2 heading = each.fleet().movers[0].destination;
        for (int i = 0; i < ticks; ++i) {
            each.tick();
            turns += each.fleet().movers[0].destination != heading;
            heading = each.fleet().movers[0].destination;
        }
        return turns;
    };
    auto elsewhere = changed_floor(run, wall_at(floor, 5, 5));
    CHECK(legs(elsewhere, 12000) >= 2);
    auto taken = changed_floor(run, wall_at(floor, 9, 0));
    tick(taken, 12000);
    CHECK(arrived(taken, 0, taken.fleet().movers[0].parking));
    CHECK_FALSE(taken.shuttle().contains(0));
}

TEST_CASE("walls added and taken away in one change are both counted, and a silent run stays silent") {
    auto floor = open_hall(8, 3);
    floor.movers = {small_mover("mover", {100, 100})};
    const auto run = quiet_run(wall_at(wall_at(floor, 4, 1), 5, 1));
    const auto wanted = wall_at(wall_at(wall_at(wall_at(floor, 5, 1), 6, 1), 6, 2), 7, 2);
    const auto changed = changed_floor(run, wanted);
    REQUIRE(changed.floor_changes().size() == 1);
    CHECK(changed.floor_changes()[0] == FloorChange{0, 3, 0, 1});
    CHECK(changed.event_log().size() == 0);
    CHECK_FALSE(changed.event_log().recording());
}

TEST_CASE("a session keeps its pause, speed and motion through a change, and nothing moves on a refusal") {
    BlueprintSession session(7, true, 200);
    REQUIRE(session.load(test::blueprint_directory() / "1680x960+.json"));
    for (int i = 0; i < 700; ++i)
        session.simulation().tick();
    session.double_update_rate();
    session.motion_setter().set(test::every_switch());
    session.toggle_pause();
    REQUIRE(session.time().paused());
    const auto before = snapshot_of(session.simulation());
    const auto generation = session.generation();
    const auto refused = [&] {
        auto longer_queues = draft_of(session.simulation());
        ++longer_queues.producer_max_queue;
        return longer_queues;
    }();
    CHECK_FALSE(session.change_floor(refused));
    CHECK_FALSE(session.message().empty());
    CHECK(snapshot_of(session.simulation()) == before);
    CHECK(session.generation() == generation);

    const auto wanted = wider(session.simulation());
    REQUIRE(session.change_floor(wanted));
    CHECK(session.message().empty());
    CHECK(session.time().paused());
    CHECK(session.simulation().state() == RunState::paused);
    CHECK(session.simulation().updates_per_second() == 400);
    CHECK(session.simulation().motion_settings().profile == SteeringProfile::reciprocal);
    CHECK(session.simulation().motion_settings().departure_check);
    CHECK_FALSE(session.awaiting_start());
    session.toggle_pause();
    CHECK(session.simulation().running());

    const auto compared = session.build(MotionSettings{});
    CHECK(compared.ticks() == 0);
    CHECK(compared.blueprint().dimension == wanted.dimension);
    CHECK(compared.floor_changes().empty());
}

namespace {
constexpr int step_ticks = 5 * 200;
constexpr int ten_minutes = 10 * 60 * 200;

Blueprint with_unit(const Blueprint &floor, Model model, Vec2 place) {
    return edited(place_unit(floor, model, floor_cell(floor, place).value()));
}
Blueprint with_piece_at(const Blueprint &floor, Piece piece, Vec2 place) {
    return edited(move_piece(floor, piece, floor_cell(floor, place).value()));
}
Blueprint with_wall(const Blueprint &floor, Vec2 place) {
    return edited(place_wall(floor, floor_cell(floor, place).value()));
}
Simulation run_with_orders(const Blueprint &floor, int trimmers) {
    Simulation run(floor, 11);
    run.set_workload(false);
    run.run();
    for (int i = 0; i < trimmers; ++i)
        run.add_product(ProductKind::trimmer);
    return run;
}
template <class Reached> void tick_until(Simulation &run, const Reached &reached, int limit = ten_minutes) {
    for (int i = 0; i < limit && !reached(); ++i)
        run.tick();
    REQUIRE(reached());
}
const Product &open_order(const Simulation &run, std::uint64_t id) {
    const auto at = std::ranges::find(run.production().products(), id, &Product::id);
    REQUIRE(at != run.production().products().end());
    return *at;
}
std::uint64_t steps_done(const Simulation &run) {
    std::uint64_t steps = 0;
    for (const auto &station : run.production().producers())
        steps += station.interactions;
    return steps;
}
Blueprint factory_with_a_far_kuka() {
    auto floor = edited(resize_floor(starting_floor("factory"), 13, 5));
    const std::vector<std::pair<Piece, Vec2>> places{
        {{PieceKind::station, 1}, {2520, 120}},  {{PieceKind::station, 2}, {2520, 1080}},
        {{PieceKind::station, 3}, {1560, 1080}}, {{PieceKind::mover, 0}, {1800, 600}},
        {{PieceKind::mover, 1}, {2040, 600}},    {{PieceKind::mover, 2}, {2280, 600}}};
    for (const auto &[piece, place] : places)
        floor = with_piece_at(floor, piece, place);
    return with_unit(floor, Model::kuka, {1560, 120});
}
}

TEST_CASE("a change that cuts off one station leaves its orders to another that can do the step") {
    const auto floor = factory_with_a_far_kuka();
    REQUIRE(floor.producers.front().model == Model::kuka);
    REQUIRE(floor.producers.back().model == Model::kuka);
    auto cut = floor;
    for (const float y : {120.f, 360.f, 600.f, 840.f, 1080.f})
        cut = with_wall(cut, {840, y});

    auto run = run_with_orders(floor, 0);
    tick(run, 100);
    auto changed = changed_floor(run, cut);
    Simulation fresh(cut, 11);
    fresh.run();
    for (auto *each : {&fresh, &changed}) {
        each->set_workload(true);
        tick(*each, 3 * 60 * 200);
        REQUIRE(each->production().producers().front().interactions == 0);
    }
    REQUIRE(fresh.production().completed() >= 3);
    CHECK(changed.production().producers().back().interactions > 0);
    CHECK(changed.production().completed() >= 3);
}

TEST_CASE("two carrying movers that change places both keep their order, and the old run stays as it was") {
    const auto floor = starting_floor("factory");
    auto run = run_with_orders(floor, 2);
    tick_until(run, [&] { return open_order(run, 1).mover && open_order(run, 2).mover; });
    tick(run, 100);
    const auto first = *open_order(run, 1).mover, second = *open_order(run, 2).mover;
    auto wanted = floor;
    std::swap(wanted.movers[first].position, wanted.movers[second].position);
    const auto kept = snapshot_of(run);
    auto changed = changed_floor(run, wanted);
    CHECK(snapshot_of(run) == kept);
    CHECK(changed.floor_changes().back() == FloorChange{run.ticks(), 0, 2, 0});
    CHECK(open_order(changed, 1).mover == first);
    CHECK(open_order(changed, 2).mover == second);
    CHECK(changed.fleet().movers[first].product == 1);
    CHECK(changed.fleet().movers[second].product == 2);
    CHECK(changed.fleet().movers[first].parking == run.fleet().movers[second].parking);
    CHECK(changed.fleet().movers[second].parking == run.fleet().movers[first].parking);
    tick(changed, ten_minutes);
    CHECK(changed.production().completed() == 2);
    CHECK(changed.motion().contact_ticks() == run.motion().contact_ticks());
}

TEST_CASE(
    "a mover on its way to a deleted station goes on when its goal is off the smaller floor or walled") {
    const auto floor = [] {
        auto wide = edited(resize_floor(starting_floor("factory"), 11, 5));
        wide = with_piece_at(wide, {PieceKind::station, 0}, {2280, 120});
        return wide;
    }();
    const auto kuka = floor.producers.front();
    REQUIRE(kuka.processing_position.x > 1920);
    auto run = run_with_orders(floor, 1);
    tick_until(run, [&] {
        const auto &order = open_order(run, 1);
        return order.mover && run.fleet().movers[*order.mover].moving();
    });
    tick(run, 50);
    REQUIRE(run.fleet().movers[*open_order(run, 1).mover].body.position.x < 1600);
    const auto elsewhere =
        edited(delete_piece(with_unit(floor, Model::kuka, {360, 120}), {PieceKind::station, 0}));
    REQUIRE(std::ranges::count(elsewhere.producers, kuka.id, &ProducerDefinition::id) == 0);
    for (const bool smaller : {true, false}) {
        CAPTURE(smaller);
        const auto wanted = smaller ? edited(resize_floor(elsewhere, 8, 5))
                                    : with_wall(elsewhere, kuka.processing_position + Vec2{60, 60});
        auto changed = changed_floor(run, wanted);
        CHECK(open_order(changed, 1).state == ProductState::waiting);
        const auto &grid = changed.floor_plan().grid();
        const int goal = grid.cell(changed.fleet().movers[*open_order(changed, 1).mover].destination);
        REQUIRE(goal >= 0);
        CHECK_FALSE(grid.blocked(goal));
        auto stored = restored(snapshot_of(changed));
        tick(changed, ten_minutes);
        tick(stored, ten_minutes);
        CHECK(changed.production().completed() == 1);
        CHECK(snapshot_of(stored) == snapshot_of(changed));
    }
}

TEST_CASE("another model under the name of a failed mover does not fail, and its own failure is its own") {
    const auto floor = starting_floor("factory");
    auto run = run_with_orders(floor, 1);
    tick_until(run, [&] { return open_order(run, 1).mover.has_value(); });
    const auto carrier = *open_order(run, 1).mover;
    const auto name = floor.movers[carrier].id;
    REQUIRE(run.disrupt({DisruptionKind::mover_failure, carrier, true}));
    tick(run, 100);
    auto wanted = floor;
    wanted.movers[carrier].model = Model::apm4221;
    auto changed = changed_floor(run, wanted);
    CHECK(changed.floor_changes().back() == FloorChange{run.ticks(), 1, 0, 1});
    const auto at = std::ranges::find_if(changed.fleet().movers,
                                         [&](const Mover &mover) { return mover.definition.id == name; });
    REQUIRE(at != changed.fleet().movers.end());
    CHECK_FALSE(at->operator_held);
    CHECK_FALSE(at->product.has_value());
    CHECK(at->distance == 0);
    const auto number = std::size_t(at - changed.fleet().movers.begin());
    CHECK_FALSE(changed.disrupted(DisruptionKind::mover_failure, number));
    tick(changed, 10);
    REQUIRE(changed.disrupt({DisruptionKind::mover_failure, number, true}));
    for (const auto &each : {changed, restored(snapshot_of(changed))}) {
        const auto found = recoveries(each);
        REQUIRE(found.size() == 2);
        CHECK(found[0].target == name);
        CHECK(found[0].ended == run.ticks() + 1);
        CHECK(found[1].target == name);
        CHECK_FALSE(found[1].ended.has_value());
    }
}

TEST_CASE("a failed mover that is moved with its order stays failed there, and finishes it once repaired") {
    const auto floor = starting_floor("factory");
    auto run = run_with_orders(floor, 1);
    tick_until(run, [&] { return open_order(run, 1).state == ProductState::processing; });
    const auto carrier = *open_order(run, 1).mover;
    run.toggle_mover(carrier);
    auto changed = changed_floor(run, with_piece_at(floor, {PieceKind::mover, carrier}, {1560, 600}));
    const auto place = changed.fleet().movers[carrier].parking;
    REQUIRE(place != run.fleet().movers[carrier].parking);
    const auto done = steps_done(run);
    tick(changed, 3 * step_ticks);
    CHECK(changed.fleet().movers[carrier].body.position == place);
    CHECK(changed.disrupted(DisruptionKind::mover_failure, carrier));
    CHECK(open_order(changed, 1).mover == carrier);
    CHECK(steps_done(changed) == done);
    changed.toggle_mover(carrier);
    tick(changed, ten_minutes);
    CHECK(changed.production().completed() == 1);
    CHECK(steps_done(changed) == 4);
}

TEST_CASE("a stopped station that is moved stays stopped, and takes the whole step again once it starts") {
    const auto floor = starting_floor("factory");
    auto run = run_with_orders(floor, 1);
    tick_until(run, [&] { return run.production().producers()[0].remaining == 1; });
    run.toggle_producer(0);
    tick(run, 100);
    REQUIRE(run.production().producers()[0].remaining == 1);
    const auto done = run.production().producers()[0].interactions;
    auto changed = changed_floor(run, with_piece_at(floor, {PieceKind::station, 0}, {840, 120}));
    const auto &kuka = changed.production().producers()[0];
    REQUIRE(kuka.definition.id == floor.producers[0].id);
    tick(changed, 3 * step_ticks);
    CHECK(kuka.blocked);
    CHECK(kuka.interactions == done);
    changed.toggle_producer(0);
    tick_until(changed, [&] { return kuka.product.has_value(); });
    CHECK(kuka.remaining >= unsigned(step_ticks - 1));
    tick(changed, step_ticks - 2);
    CHECK(kuka.interactions == done);
    tick(changed, 2);
    CHECK(kuka.interactions == done + 1);
    tick(changed, ten_minutes);
    CHECK(changed.production().completed() == 1);
}

TEST_CASE("every step of an order is done once, however often its station or mover goes in between") {
    const auto floor = starting_floor("factory");
    auto run = run_with_orders(floor, 1);
    std::uint64_t gone = 0;
    for (std::size_t step = 0; step < 4; ++step) {
        CAPTURE(step);
        const auto working = [&] {
            const auto &orders = run.production().products();
            return orders.size() == 1 && orders[0].step == step &&
                   orders[0].state == ProductState::processing;
        };
        tick_until(run, working);
        const auto &order = open_order(run, 1);
        const auto now = run.blueprint();
        if (step % 2 == 0) {
            const auto station = *order.producer;
            gone += run.production().producers()[station].interactions;
            auto wanted = now;
            wanted.producers[station].id += " again";
            run = changed_floor(run, wanted);
        } else {
            run = changed_floor(run, edited(delete_piece(now, {PieceKind::mover, *order.mover})));
        }
        CHECK(open_order(run, 1).step == step);
        CHECK(open_order(run, 1).state == ProductState::waiting);
    }
    REQUIRE(run.fleet().movers.size() == 1);
    tick(run, ten_minutes);
    REQUIRE(run.production().completed() == 1);
    CHECK(gone + steps_done(run) == 4);
    CHECK(run.production().completed_products().front().processing_ticks >= std::uint64_t(4 * step_ticks));
}

TEST_CASE("a piece deleted in one change and placed again in the next is a new one, and the totals stay") {
    auto run = production_run("1680x960+");
    tick(run, 3 * 60 * 200);
    const auto whole = run.blueprint();
    const auto report = run_report(run);
    REQUIRE(report.movers.front().distance > 0);
    REQUIRE(run.production().producers().front().interactions > 0);
    auto less = edited(delete_piece(whole, {PieceKind::mover, 0}));
    less = edited(delete_piece(less, {PieceKind::station, 0}));
    const auto back = changed_floor(changed_floor(run, less), whole);
    CHECK(back.floor_changes().size() == 2);
    const auto &movers = back.fleet().movers;
    const auto mover = std::ranges::find_if(
        movers, [&](const Mover &each) { return each.definition.id == whole.movers.front().id; });
    REQUIRE(mover != movers.end());
    CHECK(mover->distance == 0);
    CHECK_FALSE(mover->product.has_value());
    CHECK(back.waiting(std::size_t(mover - movers.begin())).total == 0);
    const auto &stations = back.production().producers();
    const auto station = std::ranges::find_if(
        stations, [&](const Producer &each) { return each.definition.id == whole.producers.front().id; });
    REQUIRE(station != stations.end());
    CHECK(station->queue.empty());
    CHECK(station->interactions == 0);
    const auto after = run_report(back);
    CHECK(after.distance == doctest::Approx(report.distance).epsilon(1e-9));
    CHECK(after.waiting_share == doctest::Approx(report.waiting_share).epsilon(1e-9));
    CHECK(after.completed == report.completed);
    CHECK(after.contact_ticks == report.contact_ticks);
}
