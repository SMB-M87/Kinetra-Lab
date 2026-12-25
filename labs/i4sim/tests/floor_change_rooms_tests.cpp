#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/floor_changes.h"
#include "i4sim/testing/invariants.h"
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
Simulation started(const Blueprint &floor) {
    Simulation run(floor, 7);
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
