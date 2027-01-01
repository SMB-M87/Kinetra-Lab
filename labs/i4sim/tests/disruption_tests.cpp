#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/run_report.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/event_counts.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/policy_work.h"
#include "i4sim/testing/showcase.h"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace i4sim;
using kinetra::Vec2;

namespace {
Blueprint test_floor() {
    return load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
}

std::size_t busiest_aisle(const Simulation &s) {
    const auto &floor = s.floor_plan();
    std::size_t best = 0;
    std::uint64_t most = 0;
    for (int id = 0; id < floor.grid().width() * floor.grid().height(); ++id) {
        if (!floor.aisle_origin(id))
            continue;
        std::uint64_t visits = 0;
        for (const int cell : floor.aisle_cells(id))
            visits += floor.presence()[std::size_t(cell)];
        if (visits > most) {
            most = visits;
            best = std::size_t(id);
        }
    }
    return best;
}

std::size_t free_cell(const Simulation &s) {
    const auto &floor = s.floor_plan();
    const auto &grid = floor.grid();
    for (int id = grid.width() * (grid.height() / 2); id < grid.width() * grid.height(); ++id)
        if (floor.aisle_origin(id) && floor.aisle_cells(id).size() == 2 * detail::FloorPlan::aisle_reach + 1)
            return std::size_t(id);
    throw std::runtime_error("no free aisle on the test floor");
}

Simulation warmed(std::uint32_t seed, int ticks) {
    Simulation s(test_floor(), seed);
    s.run();
    for (int i = 0; i < ticks; ++i)
        s.tick();
    return s;
}

bool inside(const Simulation &s, std::size_t mover, std::size_t aisle) {
    const auto cells = s.floor_plan().aisle_cells(int(aisle));
    return std::ranges::find(cells, s.floor_plan().grid().cell(s.fleet().movers[mover].body.position)) !=
           cells.end();
}

Blueprint side_pocket() {
    Blueprint b;
    b.name = "side pocket";
    b.dimension = {1400, 600};
    b.cell_size = {200, 200};
    b.mover_max_extent = 155;
    b.producer_max_queue = 2;
    b.time_cap = 5000;
    b.zones = {{"north", {0, 0}, {1400, 200}},
               {"southwest", {0, 400}, {600, 200}},
               {"southeast", {1200, 400}, {200, 200}}};
    b.movers = {{"through", Model::apm4220, {243.5f, 243.5f}}, {"parked", Model::apm4220, {643.5f, 243.5f}}};
    return b;
}

Simulation pocket_run(bool closed) {
    Simulation s(side_pocket());
    s.set_workload(false);
    s.record_events(true);
    auto settings = s.motion_settings();
    settings.heatmap = false;
    settings.profile = SteeringProfile::reciprocal;
    settings.make_way = true;
    s.configure_motion(settings);
    const auto pocket = std::size_t(s.floor_plan().grid().cell({900, 500}));
    if (closed)
        REQUIRE(s.disrupt({DisruptionKind::aisle_block, pocket, true}));
    REQUIRE(s.move_to(0, {1100, 300}));
    s.run();
    return s;
}

bool in_closed_cell(const Simulation &s) {
    return std::ranges::any_of(s.fleet().movers, [&](const auto &m) {
        return s.floor_plan().closed_cell(s.floor_plan().grid().cell(m.body.position));
    });
}

std::optional<std::uint64_t> carried_product(const Simulation &s) {
    for (const auto &m : s.fleet().movers)
        if (m.product)
            return m.product;
    return std::nullopt;
}
}

TEST_CASE("an aisle is a strip of free cells along the lane through the tapped cell") {
    const Simulation s(test_floor(), 3);
    const auto &floor = s.floor_plan();
    const auto origin = int(free_cell(s));
    const auto cells = floor.aisle_cells(origin);
    REQUIRE(cells.size() == 2 * detail::FloorPlan::aisle_reach + 1);
    CHECK(std::ranges::find(cells, origin) != cells.end());
    const bool row = cells[1] - cells[0] == 1;
    for (std::size_t i = 1; i < cells.size(); ++i)
        CHECK(cells[i] - cells[i - 1] == (row ? 1 : floor.grid().width()));
    const auto box = floor.aisle_bounds(origin);
    const Vec2 center = floor.grid().center(origin);
    CHECK((box.min.x < center.x && center.x < box.max.x && box.min.y < center.y && center.y < box.max.y));
    int blocked = 0;
    while (blocked < floor.grid().width() * floor.grid().height() && !floor.grid().blocked(blocked))
        ++blocked;
    CHECK_FALSE(floor.aisle_origin(blocked));
    CHECK_FALSE(floor.aisle_origin(-1));
    CHECK_THROWS_AS(floor.aisle_cells(blocked), std::out_of_range);
}

TEST_CASE("an aisle closes and opens at the next tick boundary and is recorded") {
    auto s = warmed(3, 10);
    const auto aisle = free_cell(s);
    CHECK(s.disrupt({DisruptionKind::aisle_block, aisle, true}));
    CHECK(s.disrupted(DisruptionKind::aisle_block, aisle));
    CHECK(s.floor_plan().aisle_closed(int(aisle)));
    CHECK_FALSE(s.disrupt({DisruptionKind::aisle_block, aisle, true}));
    REQUIRE(s.disruptions().size() == 1);
    CHECK(s.disruptions()[0].disruption == Disruption{DisruptionKind::aisle_block, aisle, true});
    CHECK(s.disruptions()[0].tick == 11);
    s.tick();
    CHECK(s.disrupt({DisruptionKind::aisle_block, aisle, false}));
    CHECK_FALSE(s.floor_plan().aisle_closed(int(aisle)));
    CHECK(s.disruptions()[1].tick == 12);
    const auto cells =
        std::size_t(s.floor_plan().grid().width()) * std::size_t(s.floor_plan().grid().height());
    CHECK_THROWS_AS(s.disrupt({DisruptionKind::aisle_block, cells, true}), std::out_of_range);
}

TEST_CASE("closing an aisle raises its routing cost and opening it restores the cost") {
    auto s = warmed(3, 0);
    const auto &floor = s.floor_plan();
    const auto aisle = free_cell(s);
    const auto cells = floor.aisle_cells(int(aisle));
    const auto overlapping = std::size_t(cells.back());
    const float before = floor.grid().weight(cells.back());
    s.disrupt({DisruptionKind::aisle_block, aisle, true});
    CHECK(floor.grid().weight(cells.back()) == doctest::Approx(before + detail::FloorPlan::closed_weight));
    s.disrupt({DisruptionKind::aisle_block, overlapping, true});
    CHECK(floor.grid().weight(cells.back()) == doctest::Approx(before + detail::FloorPlan::closed_weight));
    s.disrupt({DisruptionKind::aisle_block, aisle, false});
    CHECK(floor.closed_cell(cells.back()));
    CHECK_FALSE(floor.closed_cell(cells.front()));
    s.disrupt({DisruptionKind::aisle_block, overlapping, false});
    CHECK(floor.grid().weight(cells.back()) == doctest::Approx(before));
    CHECK_FALSE(floor.any_closed());
}

TEST_CASE("no mover enters a closed aisle, and one inside drives out by the nearer end") {
    auto s = warmed(5, 1500);
    const auto aisle = busiest_aisle(s);
    const auto box = s.floor_plan().aisle_bounds(int(aisle));
    std::vector<bool> was_inside(s.fleet().movers.size());
    const auto look = [&] {
        bool any = false;
        for (std::size_t i = 0; i < was_inside.size(); ++i) {
            was_inside[i] = inside(s, i, aisle);
            any = any || (was_inside[i] && s.fleet().movers[i].moving());
        }
        return any;
    };
    for (int tick = 0; tick < 5000 && !look(); ++tick)
        s.tick();
    REQUIRE(look());
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, aisle, true}));
    const bool vertical = box.max.y - box.min.y > box.max.x - box.min.x;
    const auto along = [vertical](Vec2 point) { return vertical ? point.y : point.x; };
    const float low = along(box.min), high = along(box.max);
    std::vector<bool> left(was_inside.size());
    std::vector<bool> nearer_low(was_inside.size());
    for (std::size_t i = 0; i < was_inside.size(); ++i) {
        const float at = along(s.fleet().movers[i].body.position);
        nearer_low[i] = at - low < high - at;
    }
    for (int tick = 0; tick < 3000; ++tick) {
        s.tick();
        for (std::size_t i = 0; i < was_inside.size(); ++i) {
            const bool now = inside(s, i, aisle);
            if (was_inside[i] && !left[i] && !now) {
                left[i] = true;
                INFO("mover " << i << " leaves at tick " << s.ticks());
                CHECK((along(s.fleet().movers[i].body.position) < (low + high) / 2) == nearer_low[i]);
            }
            INFO("mover " << i << " at tick " << s.ticks());
            if (!was_inside[i] || left[i])
                CHECK_FALSE(now);
        }
    }
    for (std::size_t i = 0; i < was_inside.size(); ++i)
        if (was_inside[i] && !s.fleet().movers[i].operator_held && s.fleet().movers[i].moving())
            CHECK_MESSAGE(left[i], "mover " << i << " stayed in the closed aisle");
}

TEST_CASE("a goal inside a closed aisle is unreachable until it opens") {
    auto s = warmed(3, 0);
    const auto aisle = free_cell(s);
    const Vec2 middle = s.floor_plan().grid().center(int(aisle));
    s.disrupt({DisruptionKind::aisle_block, aisle, true});
    std::size_t outside = 0;
    while (outside < s.fleet().movers.size() && inside(s, outside, aisle))
        ++outside;
    REQUIRE(outside < s.fleet().movers.size());
    CHECK(s.move_to(outside, middle).rejection == GoalRejection::aisle_closed);
    for (const int cell : s.floor_plan().aisle_cells(int(aisle))) {
        CAPTURE(cell);
        CHECK(s.move_to(outside, s.floor_plan().grid().center(cell)).rejection ==
              GoalRejection::aisle_closed);
    }
    s.disrupt({DisruptionKind::aisle_block, aisle, false});
    CHECK(s.move_to(outside, middle));
}

TEST_CASE("a mover that a closed aisle cuts off and that then fails goes on when it is repaired and open") {
    Blueprint floor;
    floor.name = "one lane";
    floor.cell_size = {200, 200};
    floor.dimension = {1600, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.movers = {{"mover", Model::apm4220, {40, 40}}};
    for (const bool opens_first : {true, false}) {
        CAPTURE(opens_first);
        Simulation s(floor, 3);
        s.set_workload(false);
        s.run();
        const Vec2 goal{1500, 100};
        const auto aisle = std::size_t(s.floor_plan().grid().cell({1100, 100}));
        REQUIRE(s.move_to(0, goal));
        for (int i = 0; i < 50; ++i)
            s.tick();
        s.disrupt({DisruptionKind::aisle_block, aisle, true});
        REQUIRE(s.fleet().movers[0].lifecycle == MoverLifecycle::unreachable);
        s.toggle_mover(0);
        const auto stopped = s.fleet().movers[0].body.position;
        if (!opens_first)
            s.toggle_mover(0);
        s.disrupt({DisruptionKind::aisle_block, aisle, false});
        if (opens_first) {
            for (int i = 0; i < 50; ++i)
                s.tick();
            CHECK(s.fleet().movers[0].body.position == stopped);
            s.toggle_mover(0);
        }
        for (int i = 0; i < 3000; ++i)
            s.tick();
        CHECK(kinetra::distance(s.fleet().movers[0].body.position, goal) < 1);
    }
}

TEST_CASE("a rushed product goes to the front of a queue, behind the product in process and earlier rushes") {
    auto s = warmed(5, 0);
    REQUIRE(s.production().producers().size() > 0);
    const auto first = s.add_product(ProductKind::trimmer);
    const auto second = s.add_product(ProductKind::trimmer);
    CHECK(s.disrupt({DisruptionKind::rush_order, second, true}));
    CHECK(s.disrupted(DisruptionKind::rush_order, second));
    CHECK_FALSE(s.disrupted(DisruptionKind::rush_order, first));
    CHECK_FALSE(s.disrupt({DisruptionKind::rush_order, second, true}));
    CHECK_FALSE(s.disrupt({DisruptionKind::rush_order, second, false}));
    CHECK_FALSE(s.disrupt({DisruptionKind::rush_order, 999999, true}));
    REQUIRE(s.disruptions().size() == 1);
    CHECK(s.disruptions()[0].disruption == Disruption{DisruptionKind::rush_order, second, true});
}

TEST_CASE("a rush moves a queued product ahead of the others in that queue") {
    auto s = warmed(5, 2500);
    const auto &producers = s.production().producers();
    std::optional<std::size_t> station;
    for (std::size_t i = 0; i < producers.size(); ++i)
        if (producers[i].queue.size() >= 2 && producers[i].product != producers[i].queue.back())
            station = i;
    for (int tick = 0; !station && tick < 20000; ++tick) {
        s.tick();
        for (std::size_t i = 0; i < producers.size(); ++i)
            if (producers[i].queue.size() >= 2 && producers[i].product != producers[i].queue.back())
                station = i;
    }
    REQUIRE(station);
    const auto queue = producers[*station].queue;
    const auto last = queue.back();
    REQUIRE(s.disrupt({DisruptionKind::rush_order, last, true}));
    const auto &now = producers[*station].queue;
    const auto at = std::size_t(std::ranges::find(now, last) - now.begin());
    CHECK(at <= 1);
    if (at == 1)
        CHECK(now[0] == producers[*station].product);
    CHECK(s.disruptions().back().delayed == queue.size() - 1 - at);
    CHECK(now.size() == queue.size());
}

TEST_CASE("a closed aisle and a rush repeat to the same fingerprint on one seed, and change the run") {
    const auto run = [](bool disrupted) {
        Simulation s(test_floor(), 7);
        s.run();
        for (int i = 0; i < 4000; ++i) {
            if (disrupted && s.ticks() == 400)
                s.disrupt({DisruptionKind::aisle_block, busiest_aisle(s), true});
            if (disrupted && s.ticks() == 600)
                if (const auto product = carried_product(s))
                    s.disrupt({DisruptionKind::rush_order, *product, true});
            if (disrupted && s.ticks() == 2500)
                s.disrupt({DisruptionKind::aisle_block, s.disruptions().front().disruption.target, false});
            s.tick();
        }
        return s.fingerprint();
    };
    CHECK(run(true) == run(true));
    CHECK(run(true) != run(false));
}

TEST_CASE("a closed aisle and a rush survive a snapshot and continue to the same fingerprint") {
    Simulation s(test_floor(), 7);
    s.run();
    for (int i = 0; i < 600; ++i)
        s.tick();
    const auto aisle = busiest_aisle(s);
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, aisle, true}));
    const auto product = carried_product(s);
    REQUIRE(product);
    REQUIRE(s.disrupt({DisruptionKind::rush_order, *product, true}));
    for (int i = 0; i < 50; ++i)
        s.tick();
    std::stringstream stored;
    s.store(stored);
    auto again = Simulation::restored(stored);
    CHECK(again.floor_plan().aisle_closed(int(aisle)));
    CHECK(again.floor_plan().closed_aisles() == s.floor_plan().closed_aisles());
    CHECK(again.disrupted(DisruptionKind::rush_order, *product) ==
          s.disrupted(DisruptionKind::rush_order, *product));
    CHECK(again.fingerprint() == s.fingerprint());
    for (int i = 0; i < 1500; ++i) {
        s.tick();
        again.tick();
    }
    CHECK(again.fingerprint() == s.fingerprint());
    std::stringstream snapshot;
    store_snapshot(snapshot, s);
    CHECK(restored_snapshot(snapshot).fingerprint() == s.fingerprint());
}

TEST_CASE("a scheduled rush of a product that does not exist yet is skipped, not an error") {
    Simulation s(test_floor(), 3);
    s.schedule({{{DisruptionKind::rush_order, 999999, true}, 0.1},
                {{DisruptionKind::aisle_block, free_cell(s), true}, 0.1}});
    s.run();
    for (int i = 0; i < 100; ++i)
        s.tick();
    REQUIRE(s.disruptions().size() == 1);
    CHECK(s.disruptions()[0].disruption.kind == DisruptionKind::aisle_block);
}

TEST_CASE("the report names a closed aisle and measures a rushed product's lead time") {
    Simulation s(test_floor(), 7);
    s.run();
    for (int i = 0; i < 3000; ++i)
        s.tick();
    const auto aisle = free_cell(s);
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, aisle, true}));
    const auto product = carried_product(s);
    REQUIRE(product);
    REQUIRE(s.disrupt({DisruptionKind::rush_order, *product, true}));
    const auto finished = [&s, &product] {
        return std::ranges::any_of(s.production().completed_products(),
                                   [&product](const Product &p) { return p.id == *product; });
    };
    for (int i = 0; i < 20000 && !finished(); ++i)
        s.tick();
    const auto all = recoveries(s);
    REQUIRE(all.size() == 2);
    CHECK(all[0].target == target_id(s, {DisruptionKind::aisle_block, aisle, true}));
    CHECK(all[0].target.starts_with("AISLE "));
    CHECK_FALSE(all[0].lead_seconds);
    CHECK(all[1].target == "ORDER " + std::to_string(*product));
    REQUIRE(all[1].lead_seconds);
    CHECK(*all[1].lead_seconds > 0);
    CHECK(all[1].ended);
    const auto summary = nlohmann::json::parse(s.summary());
    REQUIRE(summary["disruptions"].size() == 2);
    CHECK(summary["disruptions"][0]["kind"] == "aisle_block");
    CHECK(summary["disruptions"][0]["target"] == all[0].target);
    CHECK(summary["disruptions"][0]["leadSeconds"].is_null());
    CHECK(summary["disruptions"][1]["kind"] == "rush_order");
    CHECK(summary["disruptions"][1]["leadSeconds"].get<double>() == doctest::Approx(*all[1].lead_seconds));
}

TEST_CASE("a scenario closes an aisle by position or cell and rushes a product by its number") {
    const auto dir = std::filesystem::temp_directory_path() / "kinetra-i4sim-aisle-rush";
    std::filesystem::create_directories(dir);
    const auto write = [&dir](const std::string &entries) {
        auto root = nlohmann::json::parse(std::ifstream(i4sim::test::fixture_blueprint("test-environment")));
        root["scenario"] = nlohmann::json::parse(R"({"disruptions": [)" + entries + "]}");
        const auto file = dir / "scenario.json";
        std::ofstream(file) << root.dump();
        return file;
    };
    const auto refused = [&write](const std::string &entry) {
        try {
            (void)load_scenario(write(entry));
        } catch (const std::runtime_error &e) {
            return std::string(e.what());
        }
        return std::string();
    };
    Simulation s(test_floor(), 3);
    const auto cell = free_cell(s);
    const auto center = s.floor_plan().grid().center(int(cell));
    const auto scenario =
        load_scenario(write(R"({"seconds": 1, "aisle": {"x": )" + std::to_string(center.x) + R"(, "y": )" +
                            std::to_string(center.y) + R"(}}, {"seconds": 2, "aisle": )" +
                            std::to_string(cell) + R"(, "repair": true}, {"seconds": 3, "product": 4})"));
    REQUIRE(scenario);
    apply_scenario(*scenario, s);
    REQUIRE(s.scheduled().size() == 3);
    CHECK(s.scheduled()[0].disruption == Disruption{DisruptionKind::aisle_block, cell, true});
    CHECK(s.scheduled()[1].disruption == Disruption{DisruptionKind::aisle_block, cell, false});
    CHECK(s.scheduled()[2].disruption == Disruption{DisruptionKind::rush_order, 4, true});
    CHECK(refused(R"({"seconds": 1, "product": 4, "repair": true})").find("cannot be repaired") !=
          std::string::npos);
    CHECK(refused(R"({"seconds": 1, "product": "4"})").find("a product number") != std::string::npos);
    CHECK(refused(R"({"seconds": 1, "aisle": "4"})").find("a cell number or a position") !=
          std::string::npos);
    CHECK(refused(R"({"seconds": 1, "aisle": {"x": 1}})").find('y') != std::string::npos);
    CHECK(refused(R"({"seconds": 1, "aisle": 4, "product": 4})").find("one of") != std::string::npos);
    CHECK_THROWS_WITH_AS(resolve_disruption(s, DisruptionKind::aisle_block, "-5,-5", false),
                         doctest::Contains("names no aisle on free floor"), std::runtime_error);
    std::filesystem::remove_all(dir);
}

TEST_CASE("a mover inside a closed aisle cannot be sent to another cell of that aisle") {
    auto s = warmed(3, 0);
    const auto &floor = s.floor_plan();
    const auto &grid = floor.grid();
    std::optional<std::size_t> mover, aisle;
    for (std::size_t i = 0; i < s.fleet().movers.size() && !mover; ++i) {
        const int cell = grid.cell(s.fleet().movers[i].body.position);
        if (floor.aisle_origin(cell) && floor.aisle_cells(cell).size() > 1) {
            mover = i;
            aisle = std::size_t(cell);
        }
    }
    REQUIRE(mover);
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, *aisle, true}));
    REQUIRE(inside(s, *mover, *aisle));
    for (const int cell : floor.aisle_cells(int(*aisle))) {
        if (cell == int(*aisle))
            continue;
        CAPTURE(cell);
        CHECK(s.move_to(*mover, grid.center(cell)).rejection == GoalRejection::aisle_closed);
    }
}

TEST_CASE("a closed aisle keeps its routing cost from the first moment after a restore") {
    Simulation s(test_floor(), 7);
    s.run();
    for (int i = 0; i < 600; ++i)
        s.tick();
    const auto aisle = busiest_aisle(s);
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, aisle, true}));
    s.tick();
    std::stringstream stored;
    s.store(stored);
    auto again = Simulation::restored(stored);
    for (const int cell : s.floor_plan().aisle_cells(int(aisle))) {
        CAPTURE(cell);
        CHECK(again.floor_plan().grid().weight(cell) == doctest::Approx(s.floor_plan().grid().weight(cell)));
        CHECK(again.floor_plan().grid().weight(cell) >= detail::FloorPlan::closed_weight);
    }
}

TEST_CASE("an aisle closed, then opened, with another closed, restores to the same closed set") {
    auto s = warmed(3, 20);
    const auto first = free_cell(s);
    const auto cells = s.floor_plan().aisle_cells(int(first));
    std::optional<std::size_t> second;
    for (int id = 0; id < s.floor_plan().grid().width() * s.floor_plan().grid().height() && !second; ++id) {
        if (!s.floor_plan().aisle_origin(id))
            continue;
        const auto other = s.floor_plan().aisle_cells(id);
        if (std::ranges::none_of(other, [&](int c) { return std::ranges::find(cells, c) != cells.end(); }))
            second = std::size_t(id);
    }
    REQUIRE(second);
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, first, true}));
    s.tick();
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, *second, true}));
    s.tick();
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, first, false}));
    s.tick();
    std::stringstream stored;
    s.store(stored);
    const auto again = Simulation::restored(stored);
    CHECK(again.floor_plan().closed_aisles() == std::vector<int>{int(*second)});
    CHECK_FALSE(again.disrupted(DisruptionKind::aisle_block, first));
    for (const int cell : cells)
        CHECK_FALSE(again.floor_plan().closed_cell(cell));
}

TEST_CASE("a finished product cannot be rushed and nothing is recorded") {
    auto s = warmed(5, 0);
    for (int i = 0; i < 40000 && s.production().completed_products().empty(); ++i)
        s.tick();
    REQUIRE_FALSE(s.production().completed_products().empty());
    const auto done = s.production().completed_products().front().id;
    const auto before = s.disruptions().size();
    CHECK_FALSE(s.disrupt({DisruptionKind::rush_order, done, true}));
    CHECK(s.disruptions().size() == before);
}

TEST_CASE("the side pocket is one closed aisle of three cells beside the corridor") {
    const auto s = pocket_run(true);
    const auto &floor = s.floor_plan();
    const auto &grid = floor.grid();
    for (const Vec2 at : {Vec2{700, 500}, Vec2{900, 500}, Vec2{1100, 500}})
        CHECK(floor.closed_cell(grid.cell(at)));
    for (float x = 100; x < 1400; x += 200)
        CHECK_FALSE(floor.closed_cell(grid.cell({x, 300})));
}

TEST_CASE("a clearance route refuses to enter a closed aisle") {
    auto open = pocket_run(false);
    auto closed = pocket_run(true);
    const auto &mover = closed.fleet().movers[1];
    CHECK_FALSE(
        detail::clearance_route(open.floor_plan(), open.fleet().movers[1], {900, 500}, {}, true).empty());
    CHECK(detail::clearance_route(closed.floor_plan(), mover, {900, 500}, {}, true).empty());
    CHECK(detail::clearance_route(closed.floor_plan(), mover, {900, 500}, {}, false).empty());
}

TEST_CASE("make way plans no route through a closed aisle, and reports no way when only that would do") {
    auto open = pocket_run(false);
    auto closed = pocket_run(true);
    for (int tick = 0; tick < 1500; ++tick) {
        open.tick();
        closed.tick();
        REQUIRE_FALSE(in_closed_cell(closed));
    }
    CHECK(i4sim::test::count(open.event_log().events(), EventKind::make_way_started) == 1);
    CHECK(i4sim::test::count(closed.event_log().events(), EventKind::make_way_started) == 0);
    CHECK(i4sim::test::count(closed.event_log().events(), EventKind::make_way_unavailable) > 0);
    CHECK(closed.motion().collisions() == 0);
}

TEST_CASE("closing an aisle across a make-way route keeps the mover making way") {
    auto s = pocket_run(false);
    const auto &parked = s.fleet().movers[1];
    for (int tick = 0; tick < 1500 && parked.goal_source != GoalKind::making_way; ++tick)
        s.tick();
    REQUIRE(parked.goal_source == GoalKind::making_way);
    REQUIRE(parked.moving());
    const auto lane = std::size_t(s.floor_plan().grid().cell({900, 300}));
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, lane, true}));
    REQUIRE(s.disruptions().back().delayed > 0);
    CHECK(parked.goal_source == GoalKind::making_way);
}

TEST_CASE("an aisle on a blocked cell is refused when it is scheduled and when it is restored") {
    Simulation s(test_floor(), 3);
    const auto &grid = s.floor_plan().grid();
    std::optional<std::size_t> blocked;
    for (int id = 0; id < grid.width() * grid.height() && !blocked; ++id)
        if (grid.blocked(id))
            blocked = std::size_t(id);
    REQUIRE(blocked);
    const ScheduledDisruption wall{{DisruptionKind::aisle_block, *blocked, true}, 1};
    CHECK_THROWS_AS(s.schedule({wall}), std::out_of_range);
    const auto free = free_cell(s);
    s.schedule({{{DisruptionKind::aisle_block, free, true}, 1}});
    std::stringstream stored;
    s.store(stored);
    auto text = stored.str();
    const auto line = text.find("scheduled ");
    REQUIRE(line != std::string::npos);
    const auto target = text.find(" " + std::to_string(free) + " ", line);
    REQUIRE(target != std::string::npos);
    text.replace(target + 1, std::to_string(free).size(), std::to_string(*blocked));
    std::stringstream tampered(text);
    CHECK_THROWS_AS(Simulation::restored(tampered), std::runtime_error);
}

TEST_CASE("an aisle opens by any cell it covers, recorded at the cell it was closed at") {
    auto s = warmed(3, 20);
    const auto origin = free_cell(s);
    const auto cells = s.floor_plan().aisle_cells(int(origin));
    const auto other = std::ranges::find_if(cells, [&](int cell) { return cell != int(origin); });
    REQUIRE(other != cells.end());
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, origin, true}));
    s.tick();
    CHECK(s.disrupt({DisruptionKind::aisle_block, std::size_t(*other), false}));
    CHECK(s.disruptions().back().disruption == Disruption{DisruptionKind::aisle_block, origin, false});
    CHECK(s.floor_plan().closed_aisles().empty());
    CHECK_FALSE(s.disrupt({DisruptionKind::aisle_block, std::size_t(*other), false}));
}

namespace {
Simulation head_on_at_the_pocket(const MotionSettings &settings) {
    auto floor = side_pocket();
    floor.movers = {{"eastward", Model::apm4330, {22.5f, 222.5f}},
                    {"westward", Model::apm4330, {1222.5f, 222.5f}}};
    Simulation s(floor);
    s.set_workload(false);
    s.configure_motion(settings);
    REQUIRE(s.move_to(0, {1300, 300}));
    REQUIRE(s.move_to(1, {100, 300}));
    s.run();
    return s;
}

bool yields(const Simulation &s) {
    return s.fleet().yields_to_cycle(0) || s.fleet().yields_to_cycle(1);
}
}

TEST_CASE("a mover that yields to a cycle does not drive into an aisle that closes on its way") {
    auto s = head_on_at_the_pocket(i4sim::test::with_planner_off());
    while (!yields(s)) {
        REQUIRE(s.ticks() < 4000);
        s.tick();
    }
    REQUIRE_FALSE(in_closed_cell(s));
    const auto pocket = std::size_t(s.floor_plan().grid().cell({900, 500}));
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, pocket, true}));
    REQUIRE_FALSE(in_closed_cell(s));
    std::size_t entered = 0;
    for (int tick = 0; tick < 4000; ++tick) {
        s.tick();
        entered += in_closed_cell(s) ? 1U : 0U;
    }
    CHECK(entered == 0);
    CHECK(s.motion().collisions() == 0);
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, pocket, false}));
    for (int tick = 0; tick < 12000; ++tick)
        s.tick();
    CHECK_FALSE(s.fleet().movers[0].moving());
    CHECK_FALSE(s.fleet().movers[1].moving());
    CHECK(s.motion().collisions() == 0);
}

TEST_CASE("no mover yields to a cycle through an aisle that is closed already") {
    MotionSettings settings;
    settings.heatmap = false;
    settings.geometry.guaranteed_avoidance = settings.planning.wait_for_graph = true;
    auto s = head_on_at_the_pocket(settings);
    const auto pocket = std::size_t(s.floor_plan().grid().cell({900, 500}));
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, pocket, true}));
    for (int tick = 0; tick < 6000; ++tick) {
        s.tick();
        REQUIRE_FALSE(in_closed_cell(s));
    }
    REQUIRE(s.fleet().movers[0].body.position.x < s.fleet().movers[1].body.position.x);
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, pocket, false}));
    for (int tick = 0; tick < 12000; ++tick)
        s.tick();
    CHECK_FALSE(s.fleet().movers[0].moving());
    CHECK_FALSE(s.fleet().movers[1].moving());
    CHECK(s.motion().collisions() == 0);
}

TEST_CASE("a mover held while it yields does not drive into an aisle that closed meanwhile") {
    auto s = head_on_at_the_pocket(i4sim::test::with_planner_off());
    while (!yields(s)) {
        REQUIRE(s.ticks() < 4000);
        s.tick();
    }
    const std::size_t yielding = s.fleet().yields_to_cycle(0) ? 0 : 1;
    const auto pocket = std::size_t(s.floor_plan().grid().cell({900, 500}));
    REQUIRE(s.disrupt({DisruptionKind::mover_failure, yielding, true}));
    s.tick();
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, pocket, true}));
    s.tick();
    REQUIRE(s.disrupt({DisruptionKind::mover_failure, yielding, false}));
    for (int tick = 0; tick < 4000; ++tick) {
        s.tick();
        REQUIRE_FALSE(in_closed_cell(s));
    }
    CHECK(s.motion().collisions() == 0);
}

TEST_CASE("a mover that yields passes no corner early when the next leg crosses a closed aisle") {
    for (const bool closed : {false, true}) {
        CAPTURE(closed);
        auto s = pocket_run(closed);
        auto fleet = s.fleet();
        const Vec2 corner{900, 300};
        fleet.movers[1].body.position = corner + Vec2{1, 0};
        fleet.controls.assign(fleet.movers.size(), std::nullopt);
        fleet.yields.assign(fleet.movers.size(), std::nullopt);
        fleet.yields[1].emplace().route.follow({corner, {900, 500}});
        detail::MakeWay::steer_yields(s.floor_plan(), fleet, detail::per_tick_settings(s.motion_settings()));
        REQUIRE(fleet.controls[1]);
        CHECK((fleet.controls[1]->target == corner) == closed);
    }
}

namespace {
MotionSettings guaranteed_motion(MotionSettings settings = {}) {
    settings.profile = SteeringProfile::reciprocal;
    settings.geometry.guaranteed_avoidance = true;
    settings.planning.wait_for_graph = settings.planning.detour_clearance = true;
    settings.planning.assignment = WorkAssignment::together;
    settings.heatmap = false;
    settings.route_recovery = settings.parking_traffic = settings.junction_traffic = true;
    settings.corridor_traffic = settings.predictive_passing = settings.make_way = true;
    settings.departure_check = settings.right_of_way = true;
    return settings;
}

Blueprint one_lane() {
    Blueprint floor;
    floor.name = "one lane";
    floor.cell_size = {200, 200};
    floor.dimension = {1600, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.movers = {{"mover", Model::apm4220, {40, 40}}};
    return floor;
}

void tick_until(Simulation &s, std::uint64_t ticks) {
    while (s.ticks() < ticks)
        s.tick();
}
}

TEST_CASE("a mover whose closed aisle opens again does not drive into a broken mover beside it (#1781)") {
    for (const auto &settings : {guaranteed_motion(), i4sim::test::with_planner_off(guaranteed_motion())}) {
        CAPTURE(settings.path_planning);
        Simulation s(test_floor(), 103);
        s.configure_motion(settings);
        REQUIRE(s.motion_settings().steps_per_second == 200);
        s.run();
        tick_until(s, 227);
        REQUIRE(s.disrupt({DisruptionKind::aisle_block, 16, true}));
        tick_until(s, 1550);
        REQUIRE(s.move_to(1, {600, 600}));
        tick_until(s, 1707);
        REQUIRE(s.disrupt({DisruptionKind::aisle_block, 21, true}));
        tick_until(s, 4947);
        s.toggle_mover(5);
        REQUIRE(s.fleet().movers[5].operator_held);
        tick_until(s, 5583);
        REQUIRE(s.fleet().movers[1].lifecycle == MoverLifecycle::unreachable);
        REQUIRE(s.disrupt({DisruptionKind::aisle_block, 21, false}));
        tick_until(s, 6000);
        CHECK(s.motion().collisions() == 0);
        CHECK(s.motion().contact_ticks() == 0);
        if (!settings.path_planning)
            CHECK(s.fleet().timers.route_recoveries > 0);
    }
}

TEST_CASE("a mover that a closed aisle cuts off stands still, and leaves from rest when it opens (#1781)") {
    Simulation s(one_lane(), 3);
    s.set_workload(false);
    s.configure_motion(guaranteed_motion());
    s.run();
    REQUIRE(s.move_to(0, {1500, 100}));
    tick_until(s, 50);
    const auto &mover = s.fleet().movers[0];
    REQUIRE(kinetra::length(mover.body.velocity) > 0);
    const auto aisle = std::size_t(s.floor_plan().grid().cell({1100, 100}));
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, aisle, true}));
    REQUIRE(mover.lifecycle == MoverLifecycle::unreachable);
    s.tick();
    CHECK(mover.body.velocity == Vec2{});
    CHECK(mover.body.acceleration == Vec2{});
    tick_until(s, 100);
    REQUIRE(s.disrupt({DisruptionKind::aisle_block, aisle, false}));
    REQUIRE(mover.moving());
    CHECK(mover.body.velocity == Vec2{});
    tick_until(s, 1200);
    CHECK_FALSE(mover.moving());
    CHECK(kinetra::distance(mover.body.position, Vec2{1500, 100}) < 1);
}

namespace {
Simulation driving_down_the_lane(const MotionSettings &settings) {
    Simulation s(one_lane(), 3);
    s.set_workload(false);
    s.configure_motion(settings);
    s.run();
    REQUIRE(s.move_to(0, {1500, 100}));
    tick_until(s, 50);
    REQUIRE(kinetra::length(s.fleet().movers[0].body.velocity) > acceleration_limit_per_step(settings));
    return s;
}

void open_every_aisle(Simulation &s) {
    const auto &floor = s.floor_plan();
    for (int cell = 0; cell < floor.grid().width() * floor.grid().height(); ++cell)
        if (floor.aisle_origin(cell) && floor.aisle_closed(cell))
            REQUIRE(s.disrupt({DisruptionKind::aisle_block, std::size_t(cell), false}));
}

void close_aisles_ahead(Simulation &s) {
    const auto &floor = s.floor_plan();
    for (const auto &mover : s.fleet().movers) {
        const auto route = mover.route.route();
        const int ahead = mover.moving() && !route.empty() ? floor.grid().cell(route.front()) : -1;
        if (ahead >= 0 && floor.aisle_origin(ahead))
            s.disrupt({DisruptionKind::aisle_block, std::size_t(ahead), true});
    }
}
}

TEST_CASE("a mover that stood without a route leaves from rest for a new goal by hand (#1781)") {
    for (const auto &settings : {MotionSettings{}, guaranteed_motion()}) {
        CAPTURE(int(settings.profile));
        auto s = driving_down_the_lane(settings);
        const auto aisle = std::size_t(s.floor_plan().grid().cell({1100, 100}));
        REQUIRE(s.disrupt({DisruptionKind::aisle_block, aisle, true}));
        const auto &mover = s.fleet().movers[0];
        REQUIRE(mover.lifecycle == MoverLifecycle::unreachable);
        const Vec2 lost_at = mover.body.position;
        tick_until(s, 60);
        CHECK(mover.body.position == lost_at);
        REQUIRE(s.move_to(0, {500, 100}));
        s.tick();
        CHECK(kinetra::length(mover.body.velocity) <= acceleration_limit_per_step(settings) * 1.001f);
        tick_until(s, 1200);
        CHECK_FALSE(mover.moving());
        CHECK(kinetra::distance(mover.body.position, Vec2{500, 100}) < 1);
    }
}

TEST_CASE("a mover whose route is lost and found between two ticks drives on as if nothing closed (#1781)") {
    for (const auto &settings : {MotionSettings{}, guaranteed_motion()}) {
        CAPTURE(int(settings.profile));
        auto undisturbed = driving_down_the_lane(settings), s = driving_down_the_lane(settings);
        const auto aisle = std::size_t(s.floor_plan().grid().cell({1100, 100}));
        REQUIRE(s.disrupt({DisruptionKind::aisle_block, aisle, true}));
        REQUIRE(s.fleet().movers[0].lifecycle == MoverLifecycle::unreachable);
        REQUIRE(s.disrupt({DisruptionKind::aisle_block, aisle, false}));
        for (int tick = 0; tick < 100; ++tick) {
            undisturbed.tick();
            s.tick();
        }
        CHECK(s.fleet().movers[0].body.position == undisturbed.fleet().movers[0].body.position);
        CHECK(s.fleet().movers[0].body.velocity == undisturbed.fleet().movers[0].body.velocity);
    }
}

TEST_CASE(
    "every mover that stands without a route has no speed, and starts within its acceleration (#1781)") {
    const auto today = i4sim::test::with_plain_reciprocal();
    i4sim::test::PolicyWork work;
    for (const auto &settings : {today, guaranteed_motion(today)}) {
        CAPTURE(int(settings.profile));
        Simulation s(test_floor(), 5);
        s.configure_motion(settings);
        s.run();
        const auto &movers = s.fleet().movers;
        const float limit = acceleration_limit_per_step(settings) * 1.001f;
        std::vector<bool> stood(movers.size());
        int cut_off_at_speed = 0, departures = 0, standing_with_speed = 0, too_fast = 0;
        while (s.ticks() < 8000) {
            std::vector<bool> drove(movers.size()), cut_off(movers.size());
            for (std::size_t i = 0; i < movers.size(); ++i)
                drove[i] = kinetra::length(movers[i].body.velocity) > limit;
            if (s.ticks() % 200 == 100)
                close_aisles_ahead(s);
            else if (s.ticks() % 200 == 0)
                open_every_aisle(s);
            for (std::size_t i = 0; i < movers.size(); ++i) {
                cut_off[i] = movers[i].lifecycle == MoverLifecycle::unreachable;
                cut_off_at_speed += cut_off[i] && !stood[i] && drove[i];
            }
            s.tick();
            work.observe(s);
            for (std::size_t i = 0; i < movers.size(); ++i) {
                const auto &m = movers[i];
                const float speed = kinetra::length(m.body.velocity);
                const bool stands = m.body.position == m.previous_position;
                if (stood[i] && !stands) {
                    ++departures;
                    too_fast += speed > limit;
                }
                stood[i] = cut_off[i] && stands;
                standing_with_speed += stood[i] && m.lifecycle == MoverLifecycle::unreachable && speed > 0;
            }
        }
        REQUIRE(cut_off_at_speed > 0);
        REQUIRE(departures > 0);
        CHECK(standing_with_speed == 0);
        CHECK(too_fast == 0);
    }
    CHECK(work.passing > 0);
}
