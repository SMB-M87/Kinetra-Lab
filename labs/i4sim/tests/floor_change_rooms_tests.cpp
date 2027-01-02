#include "i4sim/simulation/deletion_forecast.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/floor_changes.h"
#include "i4sim/testing/invariants.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/room_floor.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/physics.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace i4sim;

namespace {
std::string snapshot_of(const Simulation &run) {
    std::ostringstream out;
    store_snapshot(out, run);
    return out.str();
}
Simulation restored(const std::string &text) {
    std::istringstream in(text);
    return restored_snapshot(in);
}

bool finds_a_station(const Simulation &run, const Product &order, std::size_t mover, bool departs) {
    const auto &floor = run.floor_plan();
    const auto &movers = run.fleet().movers;
    const auto motion = detail::per_tick_settings(run.motion_settings(), run.blueprint().length_scale);
    const Vec2 room = movers[mover].body.half_extents + floor.clearance();
    return std::ranges::any_of(run.production().producers(), [&](const Producer &station) {
        if (station.blocked || station.queue.size() >= run.blueprint().producer_max_queue ||
            !supports(station.definition.model, recipe(order.kind)[order.step]))
            return false;
        const Vec2 stop = floor.processing_goal(station.definition.processing_position);
        const bool taken = std::ranges::any_of(movers, [&](const Mover &failed) {
            return failed.operator_held && kinetra::swept_box_overlaps(stop, stop, room, failed.body);
        });
        return !taken && !detail::plan_route(floor, run.fleet(), motion, mover, stop, departs).empty();
    });
}
bool could_go_on(const Simulation &run, const Product &order) {
    const auto &movers = run.fleet().movers;
    if (order.producer)
        return false;
    if (order.mover)
        return !movers[*order.mover].operator_held &&
               movers[*order.mover].goal_source != GoalKind::making_way &&
               finds_a_station(run, order, *order.mover, false);
    for (std::size_t i = 0; i < movers.size(); ++i)
        if (!movers[i].operator_held && !movers[i].product && movers[i].goal_source == GoalKind::automatic &&
            finds_a_station(run, order, i, true))
            return true;
    return false;
}

class RoomEditor {
  public:
    explicit RoomEditor(std::uint32_t seed) : random_(seed) {}

    std::size_t below(std::size_t count) { return std::size_t(random_()) % count; }

    Blueprint edit(Blueprint floor) {
        const auto edits = 1 + below(3);
        for (std::size_t i = 0; i < edits; ++i)
            edit_once(floor);
        return floor;
    }

  private:
    void edit_once(Blueprint &floor) {
        const auto kind = below(8);
        if (kind < 3)
            floor.zones.push_back({"new_" + std::to_string(++made_), corner(floor), floor.cell_size});
        else if (kind < 5 && !floor.zones.empty())
            floor.zones.erase(floor.zones.begin() + std::ptrdiff_t(below(floor.zones.size())));
        else if (kind == 5 && floor.movers.size() > 1)
            floor.movers.erase(floor.movers.begin() + std::ptrdiff_t(below(floor.movers.size())));
        else if (kind == 6 && floor.producers.size() > 1)
            floor.producers.erase(floor.producers.begin() + std::ptrdiff_t(below(floor.producers.size())));
        else if (kind == 7 && !floor.movers.empty()) {
            auto &mover = floor.movers[below(floor.movers.size())];
            mover.position = corner(floor) + floor.cell_size / 2 - mover_spec(mover.model).dimension / 2;
        }
    }
    Vec2 corner(const Blueprint &floor) {
        const auto columns = std::size_t(floor.dimension.x / floor.cell_size.x),
                   rows = std::size_t(floor.dimension.y / floor.cell_size.y);
        const auto cell = below(columns * rows), row = cell / columns;
        return {float(cell % columns) * floor.cell_size.x, float(row) * floor.cell_size.y};
    }

    std::mt19937 random_;
    std::size_t made_{};
};

void disturb(Simulation &run, RoomEditor &editor) {
    if (editor.below(3) == 0)
        run.toggle_mover(editor.below(run.fleet().movers.size()));
    if (editor.below(3) == 0)
        run.toggle_producer(editor.below(run.production().producers().size()));
    const auto &orders = run.production().products();
    if (editor.below(3) == 0 && !orders.empty())
        run.disrupt({DisruptionKind::rush_order, orders[editor.below(orders.size())].id, true});
}
bool goes_on_as_restored(Simulation run) {
    auto again = restored(snapshot_of(run));
    for (int i = 0; i < 200; ++i) {
        run.tick();
        again.tick();
    }
    return snapshot_of(again) == snapshot_of(run);
}

constexpr float cell = 200;
Vec2 middle(int column, int row) {
    return {(float(column) + 0.5f) * cell, (float(row) + 0.5f) * cell};
}
MoverDefinition mover_at(std::string id, Vec2 center) {
    return {std::move(id), Model::apm4220, center - mover_spec(Model::apm4220).dimension / 2};
}
ProducerDefinition kuka_at(std::string id, int column) {
    return {std::move(id), Model::kuka, middle(column, 0), middle(column, 1) - Vec2{155, 155} / 2};
}
Blueprint two_halves() {
    Blueprint floor;
    floor.name = "halves";
    floor.dimension = {11 * cell, 5 * cell};
    floor.cell_size = {cell, cell};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.movers = {mover_at("left", middle(1, 3)), mover_at("right", middle(9, 3))};
    floor.producers = {kuka_at("KUKA_LEFT", 2), kuka_at("KUKA_RIGHT", 8)};
    return floor;
}
Blueprint divided(Blueprint floor) {
    for (int row = 0; row < 5; ++row)
        floor.zones.push_back(
            {"wall_" + std::to_string(row), {5 * cell, float(row) * cell}, floor.cell_size});
    return floor;
}
Simulation started(const Blueprint &floor, const MotionSettings &motion = {}) {
    Simulation run(floor, 7);
    run.configure_motion(motion);
    run.set_workload(false);
    run.run();
    run.tick();
    return run;
}
void tick(Simulation &run, int ticks) {
    for (int i = 0; i < ticks; ++i)
        run.tick();
}
}

TEST_CASE("an order whose mover goes in one half of a divided floor is taken in the other half") {
    auto run = started(two_halves());
    run.toggle_producer(1);
    run.add_product(ProductKind::trimmer);
    run.tick();
    run.toggle_producer(1);
    REQUIRE(run.production().products().at(0).mover == 0);
    REQUIRE(run.production().products().at(0).producer == 0);
    auto wanted = divided(two_halves());
    wanted.movers.erase(wanted.movers.begin());
    auto changed = changed_floor(run, wanted);
    tick(changed, 2);
    const auto &order = changed.production().products().at(0);
    REQUIRE(order.mover == 0);
    CHECK(changed.fleet().movers[0].definition.id == "right");
    REQUIRE(order.producer == 1);
    CHECK(changed.production().producers()[0].queue.empty());
    CHECK(goes_on_as_restored(changed));
}

TEST_CASE("a station in a half without a free mover is tried again within half a second of a repair") {
    auto floor = two_halves();
    floor.producers.pop_back();
    auto changed = changed_floor(started(floor), divided(floor));
    changed.toggle_mover(0);
    changed.add_product(ProductKind::trimmer);
    tick(changed, 350);
    REQUIRE(changed.fleet().movers[1].definition.id == "right");
    REQUIRE_FALSE(changed.production().products().at(0).mover.has_value());
    CHECK(changed.production().producers()[0].queue.empty());
    CHECK(goes_on_as_restored(changed));
    changed.toggle_mover(0);
    const int half_a_second = int(changed.motion_settings().steps_per_second / 2);
    tick(changed, half_a_second + 1);
    CHECK(changed.production().products().at(0).mover == 0);
    CHECK(changed.production().products().at(0).producer == 0);
}

namespace {
Blueprint fine_floor(Vec2 far_stop) {
    const Vec2 corner = Vec2{235, 235} / 2;
    Blueprint floor;
    floor.name = "fine";
    floor.dimension = {2400, 1200};
    floor.cell_size = {100, 100};
    floor.mover_max_extent = 235;
    floor.producer_max_queue = 2;
    floor.movers = {{"carrier", Model::apm4330, Vec2{1050, 850} - mover_spec(Model::apm4330).dimension / 2}};
    floor.producers = {{"KUKA_NEAR", Model::kuka, {350, 1150}, Vec2{450, 850} - corner},
                       {"KUKA_FAR", Model::kuka, {2050, 1150}, far_stop - corner}};
    floor.zones = {{"ledge", {1600, 0}, {800, 500}}};
    return floor;
}
Blueprint without_the_near_station(Blueprint floor) {
    floor.zones.push_back({"wall", {700, 0}, {100, 1200}});
    return floor;
}
}

TEST_CASE("a carried order goes on to a stop in reach whose cell has no room for its mover at the centre") {
    for (const bool by_travel : {false, true})
        for (const float height : {590.f, 650.f}) {
            CAPTURE(by_travel);
            CAPTURE(height);
            const auto floor = fine_floor({2050, height});
            Simulation run(floor, 7);
            MotionSettings motion;
            motion.numerics.route_ties_by_travel = by_travel;
            run.configure_motion(motion);
            run.set_workload(false);
            run.run();
            run.add_product(ProductKind::trimmer);
            tick(run, 2);
            REQUIRE(run.production().products().at(0).producer == 0);
            auto changed = changed_floor(run, without_the_near_station(floor));
            tick(changed, 1);
            const auto &order = changed.production().products().at(0);
            REQUIRE(order.mover == 0);
            CHECK(order.producer == 1);
        }
}

namespace {
Blueprint floor_with_alcoves(int alcoves) {
    const int columns = 8 + 3 * alcoves;
    Blueprint floor;
    floor.name = "alcoves";
    floor.dimension = {float(columns) * cell, 6 * cell};
    floor.cell_size = {cell, cell};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.movers = {mover_at("carrier", middle(1, 2))};
    const auto station = [&](std::string id, Model model, Vec2 body, Vec2 stop) {
        floor.producers.push_back({std::move(id), model, body, stop - Vec2{155, 155} / 2});
    };
    station("KUKA_NEAR", Model::kuka, middle(0, 5), middle(4, 0));
    for (int i = 0; i < alcoves; ++i)
        station("KUKA_ALCOVE_" + std::to_string(i), Model::kuka, middle(5 + 3 * i, 5),
                middle(5 + 3 * i, 4) + Vec2{60, 0});
    station("KUKA_FAR", Model::kuka, middle(columns - 1, 5), middle(columns - 1, 0));
    station("STAUBLI", Model::staubli, middle(1, 5), middle(columns - 1, 1));
    station("MANUEL", Model::manuel, middle(2, 5), middle(columns - 1, 2));
    for (int column = 0; column < columns; ++column) {
        const int place = (column - 5) % 3, alcove = (column - 5) / 3;
        const bool inside = column >= 5 && alcove < alcoves;
        for (const auto &[row, wall] : {std::pair{3, !inside || place != 0}, {4, !inside || place == 2}})
            if (wall)
                floor.zones.push_back({"wall_" + std::to_string(row) + "_" + std::to_string(column),
                                       {float(column) * cell, float(row) * cell},
                                       floor.cell_size});
    }
    return floor;
}
Blueprint near_station_walled_in(Blueprint floor) {
    for (const Vec2 corner : {Vec2{3, 0}, {3, 1}, {4, 1}, {5, 1}, {5, 0}})
        floor.zones.push_back({"ring_" + std::to_string(floor.zones.size()), corner * cell, floor.cell_size});
    return floor;
}
void check_order_gets_past_the_alcoves(int alcoves) {
    const auto floor = floor_with_alcoves(alcoves);
    auto run = started(floor, test::with_ties_by_index());
    run.add_product(ProductKind::trimmer);
    tick(run, 1);
    REQUIRE(run.production().products().at(0).producer == 0);
    auto changed = changed_floor(run, near_station_walled_in(floor));

    const auto &plan = changed.floor_plan();
    const auto motion = detail::per_tick_settings(changed.motion_settings(), floor.length_scale);
    std::vector<Vec2> stops;
    for (int i = 1; i <= alcoves; ++i)
        stops.push_back(plan.processing_goal(floor.producers[std::size_t(i)].processing_position));
    const auto in_reach = detail::stops_in_reach(plan, changed.fleet().movers[0], motion, stops);
    for (std::size_t i = 0; i < stops.size(); ++i) {
        REQUIRE(in_reach[i]);
        REQUIRE(detail::plan_route(plan, changed.fleet(), motion, 0, stops[i]).empty());
    }

    tick(changed, 150);
    CHECK(goes_on_as_restored(changed));
    tick(changed, 20000);
    CHECK(changed.production().completed() == 1);
    CHECK(changed.production().producers()[std::size_t(alcoves) + 1].interactions > 0);
}
}

TEST_CASE("a carried order reaches the third station when the second in its choice has no route") {
    check_order_gets_past_the_alcoves(1);
}

TEST_CASE("a carried order gets past more stations without a route than one look can try") {
    check_order_gets_past_the_alcoves(12);
}

TEST_CASE("a carried order gets past a station without a route while a failed mover holds its mover up") {
    auto floor = floor_with_alcoves(1);
    floor.movers.push_back(mover_at("failed", middle(0, 2)));
    auto run = started(floor);
    run.add_product(ProductKind::trimmer);
    tick(run, 160);
    REQUIRE(run.production().products().at(0).mover == 0);
    run.toggle_producer(2);
    auto changed = changed_floor(run, near_station_walled_in(floor));
    tick(changed, 5);
    REQUIRE(changed.move_to(1, middle(1, 2)));
    tick(changed, 100);
    changed.toggle_mover(1);
    tick(changed, 1000);
    const auto &carrier = changed.fleet().movers[0];
    const auto &order = changed.production().products().at(0);
    REQUIRE(!order.producer);
    REQUIRE(carrier.moving());
    REQUIRE(changed.fleet().progress[0].no_progress > 0);

    changed.toggle_producer(2);
    tick(changed, 1000);
    CHECK(order.producer == 2);
}

TEST_CASE("an order in reach of its station gets it behind more orders without a route than looks") {
    constexpr int cut_off = 14;
    auto floor = floor_with_alcoves(2);
    floor.producer_max_queue = cut_off + 1;
    std::erase_if(floor.producers, [](const auto &station) { return station.model != Model::kuka; });
    floor.movers.clear();
    for (int i = 0; i < cut_off; ++i)
        floor.movers.push_back(mover_at("cut_off_" + std::to_string(i), middle(i % 7, 1 + i / 7)));
    floor.movers.push_back(mover_at("in_reach", middle(13, 2)));
    Simulation run(floor, 7);
    MotionSettings motion;
    motion.steps_per_second = 20;
    run.configure_motion(motion);
    run.set_workload(false);
    run.run();
    for (const std::size_t station : {1u, 2u, 3u})
        run.toggle_producer(station);
    for (int i = 0; i <= cut_off; ++i)
        run.add_product(ProductKind::trimmer);
    tick(run, 2);
    auto after = floor;
    after.producers.erase(after.producers.begin());
    for (int row = 0; row < 3; ++row)
        after.zones.push_back(
            {"divide_" + std::to_string(row), Vec2{11, float(row)} * cell, floor.cell_size});
    auto changed = changed_floor(run, after);
    for (const std::size_t station : {0u, 1u, 2u})
        changed.toggle_producer(station);
    const auto &orders = changed.production().products();
    REQUIRE(orders.size() == cut_off + 1);
    REQUIRE(std::ranges::all_of(orders, [](const Product &order) { return order.mover && !order.producer; }));
    REQUIRE(orders.back().mover == cut_off);

    tick(changed, 20);
    CHECK(orders.back().producer == 2);
    CHECK(std::ranges::count_if(orders, [](const Product &order) { return !order.producer; }) == cut_off);
}

TEST_CASE("the forecast of a deletion sends a carried order to a stop beside a wall, as the run does") {
    auto floor = without_the_near_station(fine_floor({2050, 590}));
    floor.producers.insert(floor.producers.begin(),
                           {"KUKA_FIRST", Model::kuka, {1050, 1150}, Vec2{1050, 850} - Vec2{235, 235} / 2});
    auto run = started(floor);
    run.add_product(ProductKind::trimmer);
    tick(run, 1);
    REQUIRE(run.production().products().at(0).producer == 0);
    const auto forecast = deletion_forecast(run, floor, {PieceKind::station, 0}).value();
    REQUIRE(forecast.size() == 1);
    CHECK(forecast[0].next == OrderNext::goes_to_station);
    CHECK(forecast[0].station == "KUKA_FAR");
    auto wanted = floor;
    wanted.producers.erase(wanted.producers.begin());
    auto changed = changed_floor(run, wanted);
    tick(changed, 1);
    CHECK(changed.production().products().at(0).producer == 1);
}

TEST_CASE("every stop that the route planner finds a way to is in the mover's reach") {
    constexpr int columns = 8, rows = 6, floors = 1200, stops_per_floor = 8;
    const Vec2 size = mover_spec(Model::apm4330).dimension, half = size / 2;
    std::mt19937 random(1719);
    const auto below = [&random](int count) { return int(random() % std::uint32_t(count)); };
    std::map<bool, std::size_t> reached, cut_off, in_vain;
    for (int each = 0; each < floors; ++each) {
        CAPTURE(each);
        Blueprint floor;
        floor.name = "random";
        floor.cell_size = each % 3 == 0 ? Vec2{100, 100} : each % 3 == 1 ? size : Vec2{240, 300};
        floor.dimension = {columns * floor.cell_size.x, rows * floor.cell_size.y};
        floor.mover_max_extent = 235;
        floor.producer_max_queue = 2;
        const auto corner = [&] {
            return Vec2{float(below(columns)) * floor.cell_size.x, float(below(rows)) * floor.cell_size.y};
        };
        for (int wall = 0; wall < 7; ++wall)
            floor.zones.push_back({"wall_" + std::to_string(wall), corner(), floor.cell_size});
        detail::FloorPlan plan(floor);
        const Vec2 offsets[]{floor.cell_size / 2, half, floor.cell_size - half, {}};
        const auto place = [&] {
            Vec2 at{};
            while (!plan.grid().clear(at, at, half))
                at = corner() + Vec2{offsets[below(4)].x, offsets[below(4)].y};
            return at;
        };
        floor.movers = {{"mover", Model::apm4330, place() - half}};
        const Simulation run(floor, 7);
        const auto &fleet = run.fleet();
        if (const int aisle = below(columns * rows); each % 5 == 0 && plan.aisle_origin(aisle))
            plan.close_aisle(aisle, true);
        MotionSettings settings;
        settings.path_planning = each % 7 != 0;
        const bool by_travel = settings.numerics.route_ties_by_travel = each % 2 == 1;
        const auto motion = detail::per_tick_settings(settings, floor.length_scale);
        std::vector<Vec2> stops;
        for (int stop = 0; stop < stops_per_floor; ++stop)
            stops.push_back(place());
        const auto in_reach = detail::stops_in_reach(plan, fleet.movers[0], motion, stops);
        for (std::size_t i = 0; i < stops.size(); ++i) {
            CAPTURE(i);
            const bool found = !detail::plan_route(plan, fleet, motion, 0, stops[i]).empty();
            CHECK((in_reach[i] || !found));
            ++(found ? reached : cut_off)[by_travel];
            in_vain[by_travel] += in_reach[i] && !found;
        }
    }
    for (const bool by_travel : {false, true}) {
        CHECK(reached[by_travel] >= 1000);
        CHECK(cut_off[by_travel] >= 500);
        CHECK(10 * in_vain[by_travel] < cut_off[by_travel]);
    }
}

TEST_CASE("a changed run leaves no order waiting for a station that it can reach, on floors cut into rooms" *
          doctest::test_suite("long")) {
    constexpr int ticks_between_looks = 25;
    std::size_t changes = 0, waiting = 0, finished = 0;
    for (std::uint32_t seed = 1; seed <= 24; ++seed) {
        CAPTURE(seed);
        RoomEditor editor(seed);
        Simulation run(test::busy_rooms(seed), seed);
        run.configure_motion(seed % 2 ? MotionSettings{} : test::every_switch());
        run.run();
        const int patience = int(run.motion_settings().steps_per_second) / ticks_between_looks;
        std::map<std::uint64_t, int> passed_over;
        std::optional<test::InvariantChecker> checker;
        std::uint64_t next = 100;
        while (run.ticks() < 8000) {
            run.tick();
            CAPTURE(run.ticks());
            if (checker) {
                checker->observe(run);
                REQUIRE_MESSAGE(checker->violations() == 0, checker->first_violation());
                if (run.ticks() % ticks_between_looks == 0)
                    for (const auto &order : run.production().products()) {
                        CAPTURE(order.id);
                        auto &looks = passed_over[order.id];
                        looks = could_go_on(run, order) ? looks + 1 : 0;
                        waiting += !order.producer;
                        REQUIRE(looks < patience);
                    }
            }
            if (run.ticks() < next)
                continue;
            next = run.ticks() + 100 + editor.below(1000);
            if (seed % 4 == 0)
                disturb(run, editor);
            const auto wanted = editor.edit(run.blueprint());
            if (change_refusal(run, wanted))
                continue;
            auto changed = changed_floor(run, wanted);
            if (changed.floor_changes().size() == run.floor_changes().size())
                continue;
            const auto faults = test::faults_of_change(run, changed);
            REQUIRE_MESSAGE(faults.empty(), (faults.empty() ? "" : faults.front()));
            run = std::move(changed);
            CHECK(goes_on_as_restored(run));
            ++changes;
            passed_over.clear();
            checker.emplace(run.motion_settings(), run.blueprint().dimension);
        }
        finished += run.production().completed();
    }
    CHECK(changes >= 150);
    CHECK(waiting >= 1000);
    CHECK(finished >= 5);
}
