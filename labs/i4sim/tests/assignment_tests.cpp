#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/deletion_forecast.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/floor_changes.h"
#include "i4sim/testing/invariants.h"
#include "i4sim/testing/walled_floor.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace i4sim;

namespace {
struct Cell {
    int column{}, row{};
};
constexpr float cell_mm = 200;

Vec2 center(Cell cell) {
    return {(float(cell.column) + 0.5f) * cell_mm, (float(cell.row) + 0.5f) * cell_mm};
}

Blueprint hall(Cell size, std::span<const Cell> movers, std::span<const Cell> stations,
               std::span<const Cell> walls = {}) {
    Blueprint floor;
    floor.name = "a hall with stations";
    floor.dimension = {float(size.column) * cell_mm, float(size.row) * cell_mm};
    floor.cell_size = {cell_mm, cell_mm};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 3;
    for (const auto cell : movers)
        floor.movers.push_back({"mover " + std::to_string(floor.movers.size()), Model::apm4220,
                                center(cell) - mover_spec(Model::apm4220).dimension / 2});
    for (const auto cell : stations)
        floor.producers.push_back({"station " + std::to_string(floor.producers.size()),
                                   Model::kuka,
                                   {-cell_mm, -cell_mm},
                                   center(cell) - Vec2{155, 155} / 2});
    for (const auto cell : walls)
        floor.zones.push_back({"wall " + std::to_string(floor.zones.size()),
                               center(cell) - Vec2{cell_mm, cell_mm} / 2,
                               {cell_mm, cell_mm}});
    check_blueprint(floor);
    return floor;
}

Simulation working(const Blueprint &floor, WorkAssignment assignment = WorkAssignment::together) {
    MotionSettings motion;
    motion.profile = SteeringProfile::reciprocal;
    motion.geometry.guaranteed_avoidance = true;
    motion.heatmap = false;
    motion.departure_check = true;
    motion.planning.assignment = assignment;
    Simulation simulation(floor);
    simulation.configure_motion(motion);
    simulation.set_workload(false);
    simulation.run();
    return simulation;
}

const Product &product(const Simulation &simulation, std::uint64_t id) {
    const auto &products = simulation.production().products();
    const auto at = std::ranges::find(products, id, &Product::id);
    REQUIRE(at != products.end());
    return *at;
}

std::optional<std::size_t> mover_of(const Simulation &simulation, std::uint64_t id) {
    return product(simulation, id).mover;
}

struct Pairing {
    std::size_t pairs{};
    double travel{};
};

Pairing best_pairing(const std::vector<std::vector<double>> &ways, std::size_t row,
                     std::vector<bool> &taken) {
    if (row == ways.size())
        return {};
    auto best = best_pairing(ways, row + 1, taken);
    for (std::size_t column = 0; column < taken.size(); ++column) {
        if (taken[column] || ways[row][column] == std::numeric_limits<double>::infinity())
            continue;
        taken[column] = true;
        auto next = best_pairing(ways, row + 1, taken);
        taken[column] = false;
        ++next.pairs;
        next.travel += ways[row][column];
        if (next.pairs > best.pairs || (next.pairs == best.pairs && next.travel < best.travel))
            best = next;
    }
    return best;
}
}

TEST_CASE("two products that open together do not send their movers past each other") {
    const std::vector<Cell> movers{{3, 1}, {8, 1}}, stations{{5, 1}, {1, 1}};
    for (const auto assignment : {WorkAssignment::nearest, WorkAssignment::together}) {
        auto simulation = working(hall({12, 3}, movers, stations), assignment);
        const auto first = simulation.add_product(ProductKind::trimmer);
        const auto second = simulation.add_product(ProductKind::trimmer);
        simulation.tick();
        REQUIRE(product(simulation, first).producer == 0U);
        REQUIRE(product(simulation, second).producer == 1U);
        const bool together = assignment == WorkAssignment::together;
        CHECK(mover_of(simulation, first) == (together ? 1U : 0U));
        CHECK(mover_of(simulation, second) == (together ? 0U : 1U));
    }
}

TEST_CASE("the mover with the shortest way gets the work, not the one closest in a straight line") {
    const std::vector<Cell> movers{{4, 0}, {10, 0}}, stations{{6, 0}}, walls{{5, 0}, {5, 1}, {5, 2}, {5, 3}};
    auto simulation = working(hall({12, 5}, movers, stations, walls));
    const auto id = simulation.add_product(ProductKind::trimmer);
    simulation.tick();
    CHECK(mover_of(simulation, id) == 1U);
}

TEST_CASE("work assigned together has the least total way of all pairings, on floors with walls") {
    std::mt19937 random(246);
    const Cell size{9, 6};
    std::size_t detours = 0, unreachable = 0;
    for (int round = 0; round < 60; ++round) {
        CAPTURE(round);
        std::vector<Cell> cells;
        for (int row = 0; row < size.row; ++row)
            for (int column = 0; column < size.column; ++column)
                cells.push_back({column, row});
        for (std::size_t i = cells.size() - 1; i > 0; --i)
            std::swap(cells[i], cells[random() % (i + 1)]);
        const std::span<const Cell> all(cells);
        const auto movers = all.subspan(0, 5), stations = all.subspan(5, 4), walls = all.subspan(9, 14);
        auto simulation = working(hall(size, movers, stations, walls));
        const auto step = detail::per_tick_settings(simulation.motion_settings());
        std::vector<std::vector<double>> ways;
        for (const auto station : stations) {
            auto &row = ways.emplace_back();
            for (std::size_t i = 0; i < movers.size(); ++i) {
                const auto route = detail::plan_route(simulation.floor_plan(), simulation.fleet(), step, i,
                                                      center(station), true);
                row.push_back(route.empty() ? std::numeric_limits<double>::infinity()
                                            : double(kinetra::polyline_length(center(movers[i]), route)));
                unreachable += route.empty() ? 1U : 0U;
                detours += row.back() > kinetra::distance(center(movers[i]), center(station)) + 1 ? 1U : 0U;
            }
        }
        std::vector<bool> taken(movers.size());
        std::vector<std::vector<double>> served;
        for (const auto &way : ways) {
            served.push_back(way);
            if (best_pairing(served, 0, taken).pairs < served.size())
                served.pop_back();
        }
        const auto best = best_pairing(served, 0, taken);
        for (std::size_t i = 0; i < stations.size(); ++i)
            simulation.add_product(ProductKind::trimmer);
        simulation.tick();
        Pairing given;
        for (const auto &open : simulation.production().products()) {
            if (!open.mover)
                continue;
            ++given.pairs;
            given.travel += ways.at(open.producer.value()).at(*open.mover);
        }
        CHECK(given.pairs == best.pairs);
        CHECK(given.travel == doctest::Approx(best.travel).epsilon(1e-6));
    }
    CHECK(detours > 100);
    CHECK(unreachable > 20);
}

TEST_CASE("of two movers equally far the lowest id gets the work, wherever it stands in the list") {
    const std::vector<Cell> movers{{2, 1}, {10, 1}}, stations{{6, 1}};
    for (const std::size_t lowest : {0U, 1U}) {
        auto floor = hall({13, 3}, movers, stations);
        floor.movers[lowest].id = "a";
        floor.movers[1 - lowest].id = "b";
        auto simulation = working(floor);
        const auto id = simulation.add_product(ProductKind::trimmer);
        simulation.tick();
        CHECK(mover_of(simulation, id) == lowest);
    }
}

TEST_CASE("a mover that frees takes over the work of one that still stands on its place, not of one that "
          "left") {
    const std::vector<Cell> movers{{11, 0}, {14, 2}, {4, 2}}, stations{{1, 0}};
    auto simulation = working(hall({16, 3}, movers, stations));
    simulation.toggle_mover(2);
    const auto first = simulation.add_product(ProductKind::trimmer);
    const auto second = simulation.add_product(ProductKind::trimmer);
    simulation.tick();
    REQUIRE(mover_of(simulation, first) == 0U);
    REQUIRE(mover_of(simulation, second) == 1U);
    REQUIRE(simulation.fleet().movers[0].destination == center(stations[0]));
    REQUIRE(simulation.fleet().movers[1].destination == simulation.fleet().movers[1].parking);
    simulation.toggle_mover(2);
    simulation.tick();
    CHECK(mover_of(simulation, first) == 0U);
    CHECK(mover_of(simulation, second) == 2U);
    CHECK_FALSE(simulation.fleet().movers[1].product);
    CHECK(simulation.fleet().movers[2].product == second);
}

TEST_CASE("a broken mover keeps the work it was given, also while it still stands on its place") {
    const std::vector<Cell> movers{{11, 0}, {14, 2}, {4, 2}}, stations{{1, 0}};
    auto simulation = working(hall({16, 3}, movers, stations));
    simulation.toggle_mover(2);
    simulation.add_product(ProductKind::trimmer);
    const auto second = simulation.add_product(ProductKind::trimmer);
    simulation.tick();
    REQUIRE(mover_of(simulation, second) == 1U);
    simulation.toggle_mover(1);
    simulation.toggle_mover(2);
    for (int tick = 0; tick < 100; ++tick) {
        simulation.tick();
        REQUIRE(mover_of(simulation, second) == 1U);
        REQUIRE_FALSE(simulation.fleet().movers[2].product);
    }
}

TEST_CASE("a mover on its way to an operator's goal gets no work") {
    const std::vector<Cell> movers{{5, 0}, {14, 0}}, stations{{2, 0}};
    auto simulation = working(hall({16, 3}, movers, stations));
    REQUIRE(simulation.move_to(0, center({8, 2})));
    const auto id = simulation.add_product(ProductKind::trimmer);
    simulation.tick();
    CHECK(mover_of(simulation, id) == 1U);
}

TEST_CASE("at one station the nearest mover goes to the rushed product, which is ahead in the queue") {
    const std::vector<Cell> movers{{11, 0}, {4, 2}, {9, 2}}, stations{{1, 0}};
    for (const bool rushed : {false, true}) {
        CAPTURE(rushed);
        auto simulation = working(hall({16, 3}, movers, stations));
        simulation.toggle_mover(1);
        simulation.toggle_mover(2);
        const auto front = simulation.add_product(ProductKind::trimmer);
        const auto older = simulation.add_product(ProductKind::trimmer);
        const auto newer = simulation.add_product(ProductKind::trimmer);
        simulation.tick();
        REQUIRE(mover_of(simulation, front) == 0U);
        REQUIRE_FALSE(mover_of(simulation, older));
        REQUIRE_FALSE(mover_of(simulation, newer));
        if (rushed)
            REQUIRE(simulation.disrupt({DisruptionKind::rush_order, std::size_t(newer), true}));
        simulation.toggle_mover(1);
        simulation.toggle_mover(2);
        simulation.tick();
        const std::vector<std::uint64_t> queue = rushed ? std::vector<std::uint64_t>{newer, front, older}
                                                        : std::vector<std::uint64_t>{front, older, newer};
        REQUIRE(simulation.production().producers()[0].queue == queue);
        CHECK(mover_of(simulation, rushed ? newer : older) == 1U);
        CHECK(mover_of(simulation, rushed ? front : newer) == 2U);
        CHECK(mover_of(simulation, rushed ? older : front) == 0U);
    }
}

TEST_CASE("a mover that stands on a station's place gets its work, no other mover does") {
    const std::vector<Cell> movers{{2, 0}, {6, 0}}, stations{{6, 0}};
    for (const auto assignment : {WorkAssignment::nearest, WorkAssignment::together}) {
        CAPTURE(int(assignment));
        auto simulation = working(hall({9, 3}, movers, stations), assignment);
        const auto id = simulation.add_product(ProductKind::trimmer);
        simulation.tick();
        CHECK(mover_of(simulation, id) == 1U);
        auto held = working(hall({9, 3}, movers, stations), assignment);
        held.toggle_mover(1);
        const auto waiting = held.add_product(ProductKind::trimmer);
        held.tick();
        CHECK(mover_of(held, waiting) == std::nullopt);
    }
}

TEST_CASE("a mover that can reach only the newest work gets it while older work waits for a busy station") {
    const std::vector<Cell> movers{{6, 0}, {14, 2}, {12, 2}, {15, 0}}, stations{{1, 0}, {9, 0}};
    for (const auto assignment : {WorkAssignment::nearest, WorkAssignment::together}) {
        CAPTURE(int(assignment));
        auto simulation = working(hall({16, 3}, movers, stations), assignment);
        simulation.toggle_producer(1);
        simulation.toggle_mover(2);
        simulation.toggle_mover(3);
        const auto worked_on = simulation.add_product(ProductKind::trimmer);
        const auto next = simulation.add_product(ProductKind::trimmer);
        const auto last = simulation.add_product(ProductKind::trimmer);
        for (int tick = 0;
             tick < 4000 && (tick == 0 || product(simulation, worked_on).state != ProductState::processing);
             ++tick)
            simulation.tick();
        REQUIRE(product(simulation, worked_on).state == ProductState::processing);
        REQUIRE(mover_of(simulation, next) == 1U);
        REQUIRE_FALSE(mover_of(simulation, last));
        simulation.toggle_producer(1);
        simulation.toggle_mover(2);
        const auto newest = simulation.add_product(ProductKind::trimmer);
        simulation.tick();
        REQUIRE(product(simulation, newest).producer == 1U);
        for (std::uint64_t tick = 0; tick < steps_in(0.15, simulation.motion_settings()); ++tick)
            simulation.tick();
        CHECK(mover_of(simulation, newest).has_value());
        CHECK(mover_of(simulation, last) == std::nullopt);
    }
}

TEST_CASE("work and a mover kept apart by a closed aisle are matched within 0.15 s of its opening, a stored "
          "run in the same tick") {
    const std::vector<Cell> movers{{1, 0}}, stations{{14, 0}};
    auto simulation = working(hall({16, 1}, movers, stations));
    constexpr std::size_t aisle = 7;
    REQUIRE(simulation.disrupt({DisruptionKind::aisle_block, aisle, true}));
    const auto id = simulation.add_product(ProductKind::trimmer);
    const auto retry = steps_in(0.15, simulation.motion_settings());
    for (std::uint64_t tick = 0; tick < 2 * retry + retry / 2; ++tick) {
        simulation.tick();
        REQUIRE_FALSE(mover_of(simulation, id));
    }
    REQUIRE(simulation.disrupt({DisruptionKind::aisle_block, aisle, false}));
    std::stringstream stored;
    simulation.store(stored);
    auto restored = Simulation::restored(stored);
    std::uint64_t waited = 0;
    while (waited < 10 * retry && !mover_of(simulation, id)) {
        ++waited;
        simulation.tick();
        restored.tick();
        REQUIRE(mover_of(simulation, id) == mover_of(restored, id));
        REQUIRE(simulation.fingerprint() == restored.fingerprint());
    }
    CHECK(mover_of(simulation, id) == 0U);
    CHECK(waited == retry / 2 + 1);
}

TEST_CASE("work assigned together goes on at once on a full floor whose stations no mover reaches" *
          doctest::timeout(20)) {
    auto simulation = working(test::walled_floor(500, 337));
    simulation.set_workload(true);
    for (int tick = 0; tick < 50; ++tick)
        simulation.tick();
    REQUIRE(simulation.production().products().size() == 50);
    CHECK(std::ranges::none_of(simulation.production().products(),
                               [](const Product &product) { return product.mover.has_value(); }));
}

TEST_CASE("on a floor cut in two the movers of each part get the work of that part, however much is left "
          "over in the other" *
          doctest::timeout(20)) {
    constexpr int wall = 30, rows = 30;
    std::vector<Cell> movers, stations{{15, 13}, {21, 7}}, walls;
    for (int row = 0; row < rows; ++row)
        walls.push_back({wall, row});
    for (int row = 0; row < rows; row += 3)
        for (int column = 0; column < wall; column += 2)
            movers.push_back({column, row});
    movers.push_back({33, 1});
    movers.push_back({33, 27});
    for (int row = 2; row < rows; row += 3)
        for (int column = 36; column < 50; column += 3)
            stations.push_back({column, row});
    auto simulation = working(hall({51, rows}, movers, stations, walls));
    for (std::size_t i = 0; i < stations.size(); ++i)
        simulation.add_product(ProductKind::trimmer);
    const auto retry = steps_in(0.15, simulation.motion_settings());
    for (std::uint64_t tick = 0; tick < 20 * retry; ++tick) {
        simulation.tick();
        std::vector<std::uint64_t> served;
        for (const auto &p : simulation.production().products()) {
            REQUIRE(p.producer == std::size_t(p.id - 1));
            if (!p.mover)
                continue;
            served.push_back(p.id);
            REQUIRE((movers[*p.mover].column < wall) == (stations[*p.producer].column < wall));
        }
        REQUIRE(served == std::vector<std::uint64_t>{1, 2, 3, 4});
    }
}

TEST_CASE("a floor cut in three serves the stations each part serves alone, with the same total way") {
    constexpr int wall = 8, idle_part = 18;
    const Cell size{idle_part + 1, 6};
    std::mt19937 random(1734);
    std::size_t served_in_both = 0, left_over = 0;
    for (int round = 0; round < 60; ++round) {
        CAPTURE(round);
        std::vector<Cell> walls, movers, stations;
        for (int row = 0; row < size.row; ++row)
            for (const int column : {wall, idle_part - 1})
                walls.push_back({column, row});
        for (const int first : {0, wall + 1}) {
            std::vector<Cell> cells;
            for (int row = 0; row < size.row; ++row)
                for (int column = first; column < first + wall; ++column)
                    cells.push_back({column, row});
            for (std::size_t i = cells.size() - 1; i > 0; --i)
                std::swap(cells[i], cells[random() % (i + 1)]);
            const auto next = cells.begin();
            movers.insert(movers.end(), next, next + (first == 0 ? 2 : 4));
            stations.insert(stations.end(), next + 4, next + 7);
            walls.insert(walls.end(), next + 7, next + 17);
        }
        for (std::size_t i = stations.size() - 1; i > 0; --i)
            std::swap(stations[i], stations[random() % (i + 1)]);
        for (int row = 0; row < size.row; ++row)
            movers.push_back({idle_part, row});

        struct Served {
            std::vector<std::pair<int, int>> stations;
            double travel{};
        };
        const auto serve = [&](const auto &here) {
            std::vector<Cell> some_movers, some_stations;
            std::ranges::copy_if(movers, std::back_inserter(some_movers), here);
            std::ranges::copy_if(stations, std::back_inserter(some_stations), here);
            auto simulation = working(hall(size, some_movers, some_stations, walls));
            const auto before = simulation;
            for (std::size_t i = 0; i < some_stations.size(); ++i)
                simulation.add_product(ProductKind::trimmer);
            simulation.tick();
            Served served;
            for (const auto &p : simulation.production().products()) {
                REQUIRE(p.producer == std::size_t(p.id - 1));
                if (!p.mover)
                    continue;
                const Cell station = some_stations[*p.producer];
                const auto route = detail::plan_route(before.floor_plan(), before.fleet(),
                                                      detail::per_tick_settings(before.motion_settings()),
                                                      *p.mover, center(station), true);
                REQUIRE_FALSE(route.empty());
                served.stations.emplace_back(station.column, station.row);
                served.travel += kinetra::polyline_length(center(some_movers[*p.mover]), route);
            }
            std::ranges::sort(served.stations);
            return served;
        };
        const auto left = serve([](Cell cell) { return cell.column < wall || cell.column == idle_part; });
        const auto right = serve([](Cell cell) { return cell.column > wall; });
        const auto whole = serve([](Cell) { return true; });
        auto apart = left.stations;
        apart.insert(apart.end(), right.stations.begin(), right.stations.end());
        std::ranges::sort(apart);
        CHECK(whole.stations == apart);
        CHECK(whole.travel == doctest::Approx(left.travel + right.travel).epsilon(1e-6));
        served_in_both += !left.stations.empty() && !right.stations.empty() ? 1U : 0U;
        left_over += apart.size() < stations.size() ? 1U : 0U;
    }
    CHECK(served_in_both > 30);
    CHECK(left_over > 30);
}

TEST_CASE("rushed work behind a wall takes no mover from the ordinary work on this side") {
    const std::vector<Cell> movers{{4, 0}, {8, 2}, {17, 0}, {17, 2}}, stations{{1, 0}, {15, 0}},
        walls{{12, 0}, {12, 1}, {12, 2}, {16, 0}, {16, 1}, {16, 2}};
    auto simulation = working(hall({18, 3}, movers, stations, walls));
    std::vector<std::uint64_t> here, behind;
    for (int pair = 0; pair < 2; ++pair) {
        here.push_back(simulation.add_product(ProductKind::trimmer));
        behind.push_back(simulation.add_product(ProductKind::trimmer));
    }
    simulation.tick();
    REQUIRE(simulation.production().producers()[0].queue == here);
    REQUIRE(simulation.production().producers()[1].queue == behind);
    REQUIRE(mover_of(simulation, here[0]) == 0U);
    REQUIRE(mover_of(simulation, here[1]) == 1U);
    REQUIRE(simulation.disrupt({DisruptionKind::rush_order, std::size_t(behind[1]), true}));
    const auto retry = steps_in(0.15, simulation.motion_settings());
    for (std::uint64_t tick = 0; tick < 3 * retry; ++tick) {
        simulation.tick();
        REQUIRE(mover_of(simulation, here[0]) == 0U);
        REQUIRE(mover_of(simulation, here[1]) == 1U);
        REQUIRE_FALSE(mover_of(simulation, behind[0]));
        REQUIRE_FALSE(mover_of(simulation, behind[1]));
    }
}

TEST_CASE("when movers are scarce an older product is not passed over for a nearer newer one, and one that "
          "cannot be served keeps no mover from a newer one") {
    const std::vector<Cell> movers{{5, 1}, {10, 0}, {11, 1}}, stations{{1, 1}, {7, 1}, {14, 1}},
        walls{{9, 0}, {9, 1}, {9, 2}};
    for (const bool rushed : {false, true})
        for (const bool reversed : {false, true}) {
            CAPTURE(rushed);
            CAPTURE(reversed);
            auto floor = hall({16, 3}, movers, stations, walls);
            if (reversed)
                std::ranges::reverse(floor.movers);
            auto simulation = working(floor);
            for (std::size_t i = 0; i < movers.size(); ++i)
                simulation.toggle_mover(i);
            const auto oldest = simulation.add_product(ProductKind::trimmer);
            const auto nearer = simulation.add_product(ProductKind::trimmer);
            const auto newest = simulation.add_product(ProductKind::trimmer);
            simulation.tick();
            REQUIRE(product(simulation, oldest).producer == 0U);
            REQUIRE(product(simulation, nearer).producer == 1U);
            REQUIRE(product(simulation, newest).producer == 2U);
            if (rushed)
                REQUIRE(simulation.disrupt({DisruptionKind::rush_order, std::size_t(nearer), true}));
            simulation.toggle_mover(0);
            simulation.toggle_mover(2);
            simulation.tick();
            const std::size_t left = reversed ? 2 : 0;
            CHECK(mover_of(simulation, rushed ? nearer : oldest) == left);
            CHECK(mover_of(simulation, rushed ? oldest : nearer) == std::nullopt);
            CHECK(mover_of(simulation, newest) == 2 - left);
        }
}

TEST_CASE(
    "the products served are, rushed first and then the oldest, each that still gets a mover of its own, "
    "at the least total way, in either list order") {
    std::mt19937 random(1571);
    const Cell size{9, 6};
    std::size_t scarce = 0, longer = 0;
    for (int round = 0; round < 80; ++round) {
        CAPTURE(round);
        std::vector<Cell> cells;
        for (int row = 0; row < size.row; ++row)
            for (int column = 0; column < size.column; ++column)
                cells.push_back({column, row});
        for (std::size_t i = cells.size() - 1; i > 0; --i)
            std::swap(cells[i], cells[random() % (i + 1)]);
        const std::span<const Cell> all(cells);
        const auto movers = all.subspan(0, 6), stations = all.subspan(6, 5), walls = all.subspan(11, 18);
        const std::size_t rushed = random() % stations.size();
        std::vector<std::optional<std::string>> served;
        for (const bool reversed : {false, true}) {
            CAPTURE(reversed);
            auto floor = hall(size, movers, stations, walls);
            if (reversed)
                std::ranges::reverse(floor.movers);
            auto simulation = working(floor);
            for (std::size_t i = 0; i < movers.size(); ++i)
                if (floor.movers[i].id == "mover 0" || floor.movers[i].id == "mover 1")
                    simulation.toggle_mover(i);
            const auto step = detail::per_tick_settings(simulation.motion_settings());
            std::vector<std::vector<double>> ways;
            for (const auto station : stations) {
                auto &row = ways.emplace_back();
                for (const auto &mover : simulation.fleet().movers) {
                    const auto route =
                        detail::plan_route(simulation.floor_plan(), simulation.fleet(), step,
                                           simulation.fleet().index(mover), center(station), true);
                    row.push_back(mover.operator_held || route.empty()
                                      ? std::numeric_limits<double>::infinity()
                                      : double(kinetra::polyline_length(mover.body.position, route)));
                }
            }
            std::vector<std::uint64_t> ids;
            for (std::size_t i = 0; i < stations.size(); ++i)
                ids.push_back(simulation.add_product(ProductKind::trimmer));
            REQUIRE(simulation.disrupt({DisruptionKind::rush_order, std::size_t(ids[rushed]), true}));
            simulation.tick();

            std::vector<std::size_t> order{rushed};
            for (std::size_t i = 0; i < ids.size(); ++i)
                if (i != rushed)
                    order.push_back(i);
            const auto pairing = [&](const std::vector<std::vector<double>> &rows) {
                std::vector<bool> taken(movers.size());
                return best_pairing(rows, 0, taken);
            };
            std::vector<std::vector<double>> chosen, reachable;
            double travel = 0;
            for (const auto i : order) {
                const auto open = product(simulation, ids[i]);
                const auto &way = ways.at(open.producer.value());
                chosen.push_back(way);
                const bool fits = pairing(chosen).pairs == chosen.size();
                if (!fits)
                    chosen.pop_back();
                if (std::ranges::any_of(
                        way, [](double cost) { return cost < std::numeric_limits<double>::infinity(); })) {
                    reachable.push_back(way);
                    scarce += fits ? 0U : 1U;
                }
                CHECK(open.mover.has_value() == fits);
                if (open.mover)
                    travel += way.at(*open.mover);
                const auto mover = open.mover ? std::optional(floor.movers[*open.mover].id) : std::nullopt;
                if (reversed) {
                    CHECK(served.front() == mover);
                    served.erase(served.begin());
                } else {
                    served.push_back(mover);
                }
            }
            const auto best = pairing(chosen), nearest = pairing(reachable);
            CHECK(travel == doctest::Approx(best.travel).epsilon(1e-6));
            CHECK(chosen.size() == nearest.pairs);
            longer += best.travel > nearest.travel + 1 ? 1U : 0U;
        }
    }
    CHECK(scarce > 40);
    CHECK(longer > 10);
}

namespace {
Blueprint with_last_station(Blueprint floor, Cell cell) {
    floor.producers.push_back(
        {"last", Model::manuel, {-cell_mm, -cell_mm}, center(cell) - Vec2{155, 155} / 2});
    check_blueprint(floor);
    return floor;
}

Blueprint without_station(Blueprint floor, std::size_t station) {
    floor.producers.erase(floor.producers.begin() + std::ptrdiff_t(station));
    return floor;
}

Simulation with_walls(const Simulation &simulation, std::span<const Cell> walls) {
    auto floor = simulation.blueprint();
    for (const auto cell : walls)
        floor.zones.push_back({"new wall " + std::to_string(floor.zones.size()),
                               center(cell) - Vec2{cell_mm, cell_mm} / 2,
                               {cell_mm, cell_mm}});
    return changed_floor(simulation, std::move(floor));
}

std::string stored(const Simulation &simulation) {
    std::ostringstream out;
    simulation.store(out);
    return out.str();
}

void finishes_its_work(Simulation simulation, std::uint64_t products) {
    std::istringstream in(stored(simulation));
    auto again = Simulation::restored(in);
    REQUIRE(stored(again) == stored(simulation));
    test::InvariantChecker checker(simulation.motion_settings(), simulation.blueprint().dimension);
    for (int tick = 0; tick < 40000 && simulation.production().completed() < products; ++tick) {
        simulation.tick();
        again.tick();
        checker.observe(simulation);
        REQUIRE(simulation.fingerprint() == again.fingerprint());
    }
    CHECK(stored(again) == stored(simulation));
    CHECK_MESSAGE(checker.violations() == 0, checker.first_violation());
    CHECK(simulation.production().completed() == products);
    CHECK(simulation.production().products().empty());
}
}

TEST_CASE("a wall that comes between work and its mover gives the work to another in the next tick") {
    const std::vector<Cell> movers{{4, 2}, {7, 0}, {9, 4}}, stations{{1, 2}};
    const std::vector<Cell> detour{{5, 0}, {5, 1}, {6, 1}, {7, 1}, {8, 1}, {9, 1}, {10, 1}},
        cut_off{{5, 0}, {6, 1}, {7, 1}, {8, 0}, {8, 1}};
    for (const auto &walls : {detour, cut_off}) {
        CAPTURE(walls.size());
        auto simulation = working(with_last_station(hall({13, 5}, movers, stations), {11, 2}));
        const auto first = simulation.add_product(ProductKind::trimmer);
        const auto second = simulation.add_product(ProductKind::trimmer);
        for (int tick = 0; tick < 100; ++tick)
            simulation.tick();
        REQUIRE(mover_of(simulation, first) == 0U);
        REQUIRE(mover_of(simulation, second) == 1U);
        REQUIRE(simulation.fleet().movers[1].destination == simulation.fleet().movers[1].parking);

        auto changed = with_walls(simulation, walls);
        const auto faults = test::faults_of_change(simulation, changed);
        CHECK_MESSAGE(faults.empty(), (faults.empty() ? "" : faults.front()));
        finishes_its_work(changed, 2);
        changed.tick();
        CHECK(mover_of(changed, first) == 0U);
        CHECK(mover_of(changed, second) == 2U);
        CHECK_FALSE(changed.fleet().movers[1].product);
        CHECK(product(changed, second).producer == 0U);
        CHECK(changed.production().producers()[0].queue == std::vector<std::uint64_t>{first, second});
        simulation.tick();
        CHECK(mover_of(simulation, second) == 1U);
    }
}

TEST_CASE("work behind a wall gets its mover within 0.15 s of the wall's removal") {
    const std::vector<Cell> movers{{2, 1}}, stations{{10, 1}}, walls{{6, 0}, {6, 1}, {6, 2}};
    for (const auto assignment : {WorkAssignment::nearest, WorkAssignment::together}) {
        CAPTURE(int(assignment));
        auto simulation =
            working(with_last_station(hall({13, 3}, movers, stations, walls), {0, 0}), assignment);
        const auto id = simulation.add_product(ProductKind::trimmer);
        const auto retry = steps_in(0.15, simulation.motion_settings());
        for (std::uint64_t tick = 0; tick < 2 * retry + retry / 2; ++tick) {
            simulation.tick();
            REQUIRE_FALSE(mover_of(simulation, id));
        }
        auto opened = simulation.blueprint();
        opened.zones.erase(opened.zones.begin() + 1);
        auto changed = changed_floor(simulation, std::move(opened));
        finishes_its_work(changed, 1);
        for (std::uint64_t tick = 0; tick < retry && !mover_of(changed, id); ++tick)
            changed.tick();
        CHECK(mover_of(changed, id) == 0U);
        simulation.tick();
        CHECK_FALSE(mover_of(simulation, id));
    }
}

TEST_CASE("a mover whose way to a holding place ends in a new wall keeps its work and its station") {
    const std::vector<Cell> movers{{0, 4}, {1, 4}, {0, 3}}, stations{{6, 0}};
    auto simulation = working(with_last_station(hall({12, 5}, movers, stations), {11, 4}));
    simulation.toggle_mover(0);
    simulation.toggle_mover(2);
    const auto first = simulation.add_product(ProductKind::trimmer);
    const auto second = simulation.add_product(ProductKind::trimmer);
    for (int tick = 0; tick < 200; ++tick)
        simulation.tick();
    REQUIRE(mover_of(simulation, first) == 1U);
    simulation.toggle_mover(0);
    simulation.tick();
    simulation.toggle_mover(2);
    const auto &grid = simulation.floor_plan().grid();
    const auto &waiting = simulation.fleet().movers[0];
    const Vec2 place = waiting.destination;
    REQUIRE(mover_of(simulation, second) == 0U);
    REQUIRE(grid.cell(place) != grid.cell(waiting.parking));
    REQUIRE(grid.cell(place) != grid.cell(center(stations[0])));
    for (int tick = 0; tick < 20; ++tick)
        simulation.tick();
    REQUIRE(waiting.moving());
    REQUIRE(waiting.destination == place);

    const int cell = grid.cell(place);
    auto changed = with_walls(simulation, std::vector<Cell>{{cell % grid.width(), cell / grid.width()}});
    const auto faults = test::faults_of_change(simulation, changed);
    CHECK_MESSAGE(faults.empty(), (faults.empty() ? "" : faults.front()));
    finishes_its_work(changed, 2);
    CHECK(changed.fleet().movers[0].moving());
    CHECK(grid.cell(changed.fleet().movers[0].destination) != cell);
    CHECK(grid.cell(changed.fleet().movers[0].destination) != grid.cell(waiting.parking));
    for (int tick = 0; tick < 40000 && product(changed, second).step == 0; ++tick) {
        changed.tick();
        REQUIRE(mover_of(changed, second) == 0U);
        REQUIRE(product(changed, second).producer == 0U);
    }
    CHECK(product(changed, second).step > 0);
}

TEST_CASE("work at a station that stops goes over to one that is added in the same tick, once each") {
    const std::vector<Cell> movers{{4, 2}, {7, 0}, {9, 4}}, stations{{1, 2}};
    auto simulation = working(with_last_station(hall({13, 5}, movers, stations), {11, 2}));
    const auto first = simulation.add_product(ProductKind::trimmer);
    const auto second = simulation.add_product(ProductKind::trimmer);
    for (int tick = 0; tick < 100; ++tick)
        simulation.tick();
    REQUIRE(product(simulation, first).producer == 0U);
    REQUIRE(product(simulation, second).producer == 0U);
    auto deleted = changed_floor(simulation, without_station(simulation.blueprint(), 0));
    const auto lost = test::faults_of_change(simulation, deleted);
    CHECK_MESSAGE(lost.empty(), (lost.empty() ? "" : lost.front()));
    CHECK_FALSE(product(deleted, first).producer);
    CHECK_FALSE(product(deleted, second).producer);
    simulation.toggle_producer(0);
    auto floor = simulation.blueprint();
    floor.producers.push_back(
        {"added", Model::kuka, {-cell_mm, -cell_mm}, center({7, 4}) - Vec2{155, 155} / 2});
    auto changed = changed_floor(simulation, std::move(floor));
    const auto faults = test::faults_of_change(simulation, changed);
    CHECK_MESSAGE(faults.empty(), (faults.empty() ? "" : faults.front()));
    finishes_its_work(changed, 2);
    changed.tick();
    changed.tick();
    CHECK(product(changed, first).producer == 2U);
    CHECK(product(changed, second).producer == 2U);
    CHECK(changed.production().producers()[0].queue.empty());
    CHECK(changed.production().producers()[2].queue == std::vector<std::uint64_t>{first, second});
}

TEST_CASE("work that comes after a floor change is assigned as on a floor that was never changed") {
    const std::vector<Cell> movers{{3, 1}, {8, 1}}, stations{{5, 1}, {1, 1}};
    for (const auto assignment : {WorkAssignment::nearest, WorkAssignment::together}) {
        CAPTURE(int(assignment));
        auto simulation = working(with_last_station(hall({12, 3}, movers, stations), {11, 1}), assignment);
        simulation.tick();
        auto changed = with_walls(simulation, std::vector<Cell>{{0, 0}});
        std::vector<std::uint64_t> ids;
        for (auto *run : {&simulation, &changed})
            ids = {run->add_product(ProductKind::trimmer), run->add_product(ProductKind::trimmer)};
        for (int tick = 0; tick < 5; ++tick) {
            simulation.tick();
            changed.tick();
            for (const auto id : ids) {
                CAPTURE(id);
                REQUIRE(mover_of(simulation, id).has_value());
                CHECK(mover_of(changed, id) == mover_of(simulation, id));
                CHECK(product(changed, id).producer == product(simulation, id).producer);
            }
        }
        CHECK(mover_of(changed, ids[0]) == (assignment == WorkAssignment::together ? 1U : 0U));
        finishes_its_work(changed, 2);
    }
}

TEST_CASE("after a floor change no order stands at a station without a mover, however few movers there are") {
    for (const auto assignment : {WorkAssignment::nearest, WorkAssignment::together}) {
        CAPTURE(int(assignment));
        const std::vector<Cell> movers{{3, 1}, {6, 1}, {8, 1}}, stations{{5, 1}, {1, 1}};
        auto simulation = working(with_last_station(hall({12, 3}, movers, stations), {11, 1}), assignment);
        auto changed = with_walls(simulation, std::vector<Cell>{{0, 0}});
        changed.toggle_mover(0);
        std::size_t waited = 0;
        for (int tick = 0; tick < 12000; ++tick) {
            CAPTURE(tick);
            if (tick == 6000)
                changed.toggle_mover(0);
            while (changed.production().products().size() < movers.size())
                changed.add_product(tick % 2 == 0 ? ProductKind::trimmer : ProductKind::personalized);
            changed.tick();
            std::vector<std::size_t> queued(changed.production().producers().size());
            for (const auto &order : changed.production().products()) {
                REQUIRE((!order.producer || order.mover));
                waited += !order.mover;
                if (order.producer)
                    ++queued[*order.producer];
            }
            for (std::size_t i = 0; i < queued.size(); ++i)
                REQUIRE(changed.production().producers()[i].queue.size() == queued[i]);
        }
        CHECK(waited > 100);
    }
}

TEST_CASE("work whose mover is deleted halfway its recipe is finished by another mover") {
    const std::vector<Cell> movers{{4, 2}, {9, 4}}, stations{{1, 2}};
    for (const auto assignment : {WorkAssignment::nearest, WorkAssignment::together}) {
        CAPTURE(int(assignment));
        auto simulation = working(with_last_station(hall({13, 5}, movers, stations), {11, 2}), assignment);
        const auto id = simulation.add_product(ProductKind::trimmer);
        for (int tick = 0; tick < 20000 && (product(simulation, id).step == 0 ||
                                            product(simulation, id).state != ProductState::transporting);
             ++tick)
            simulation.tick();
        REQUIRE(product(simulation, id).step > 0);
        REQUIRE(product(simulation, id).state == ProductState::transporting);
        auto floor = simulation.blueprint();
        floor.movers.erase(floor.movers.begin() + std::ptrdiff_t(mover_of(simulation, id).value()));
        auto changed = changed_floor(simulation, std::move(floor));
        const auto faults = test::faults_of_change(simulation, changed);
        CHECK_MESSAGE(faults.empty(), (faults.empty() ? "" : faults.front()));
        REQUIRE_FALSE(mover_of(changed, id));
        finishes_its_work(changed, 1);
        changed.tick();
        CHECK(mover_of(changed, id) == 0U);
        CHECK(product(changed, id).step == product(simulation, id).step);
    }
}

TEST_CASE("work that has not left goes to another mover when its station is deleted and its mover cut off") {
    const std::vector<Cell> movers{{4, 2}, {7, 0}, {11, 0}}, stations{{1, 2}, {11, 4}};
    for (const bool held : {false, true}) {
        CAPTURE(held);
        auto simulation = working(with_last_station(hall({13, 5}, movers, stations), {11, 2}));
        simulation.toggle_producer(1);
        const auto first = simulation.add_product(ProductKind::trimmer);
        const auto second = simulation.add_product(ProductKind::trimmer);
        for (int tick = 0; tick < 100; ++tick)
            simulation.tick();
        simulation.toggle_producer(1);
        REQUIRE(mover_of(simulation, first) == 0U);
        REQUIRE(product(simulation, second).producer == 0U);
        REQUIRE(mover_of(simulation, second) == 1U);
        const Vec2 home = simulation.fleet().movers[1].parking;
        REQUIRE(simulation.fleet().movers[1].destination == home);
        if (held)
            simulation.toggle_mover(1);
        auto floor = without_station(simulation.blueprint(), 0);
        for (int row = 0; row < 5; ++row)
            floor.zones.push_back({"new wall " + std::to_string(row),
                                   center({9, row}) - Vec2{cell_mm, cell_mm} / 2,
                                   {cell_mm, cell_mm}});
        auto changed = changed_floor(simulation, std::move(floor));
        const auto faults = test::faults_of_change(simulation, changed);
        CHECK_MESSAGE(faults.empty(), (faults.empty() ? "" : faults.front()));
        if (held)
            changed.toggle_mover(1);
        for (int tick = 0; tick < 200; ++tick)
            changed.tick();
        CHECK(mover_of(changed, second) == 2U);
        CHECK_FALSE(changed.fleet().movers[1].product);
        CHECK(changed.fleet().movers[1].destination == home);
        for (int tick = 0; tick < 40000 && changed.production().completed() == 0; ++tick)
            changed.tick();
        CHECK(changed.production().completed() == 1);
        CHECK(changed.motion().collisions() == 0);
    }
}

TEST_CASE("the forecast of a deletion says that work leaves a mover that is cut off, as the run does") {
    const std::vector<Cell> movers{{4, 2}, {7, 0}}, stations{{1, 2}, {11, 4}};
    const std::vector<Cell> cut_off{{5, 0}, {6, 1}, {7, 1}, {8, 0}, {8, 1}};
    auto simulation = working(with_last_station(hall({13, 5}, movers, stations), {11, 2}));
    simulation.toggle_producer(1);
    const auto first = simulation.add_product(ProductKind::trimmer);
    const auto second = simulation.add_product(ProductKind::trimmer);
    for (int tick = 0; tick < 100; ++tick)
        simulation.tick();
    REQUIRE(mover_of(simulation, first) == 0U);
    REQUIRE(mover_of(simulation, second) == 1U);
    simulation.toggle_producer(1);
    auto floor = simulation.blueprint();
    for (const auto cell : cut_off)
        floor.zones.push_back({"new wall " + std::to_string(floor.zones.size()),
                               center(cell) - Vec2{cell_mm, cell_mm} / 2,
                               {cell_mm, cell_mm}});
    CHECK(deletion_forecast(simulation, floor, {PieceKind::station, 0}) ==
          std::vector<OrderForecast>{{first, OrderNext::goes_to_station, "station 1"},
                                     {second, OrderNext::next_free_mover, ""}});
    auto changed = changed_floor(simulation, without_station(floor, 0));
    finishes_its_work(changed, 2);
    changed.tick();
    CHECK(mover_of(changed, first) == 0U);
    CHECK_FALSE(mover_of(changed, second));
    CHECK_FALSE(changed.fleet().movers[1].product);
}

TEST_CASE("the forecast of a deletion says it of every order whose mover is cut off at once") {
    const std::vector<Cell> movers{{4, 2}, {7, 0}, {7, 4}}, stations{{1, 2}, {11, 4}};
    const std::vector<Cell> cut_off{{5, 0}, {6, 1}, {7, 1}, {8, 0}, {8, 1},
                                    {5, 4}, {6, 3}, {7, 3}, {8, 3}, {8, 4}};
    auto simulation = working(with_last_station(hall({13, 5}, movers, stations), {11, 2}));
    simulation.toggle_producer(1);
    std::vector<std::uint64_t> orders;
    for (std::size_t i = 0; i < movers.size(); ++i)
        orders.push_back(simulation.add_product(ProductKind::trimmer));
    for (int tick = 0; tick < 100; ++tick)
        simulation.tick();
    REQUIRE(mover_of(simulation, orders[0]) == 0U);
    for (const std::size_t i : {1U, 2U}) {
        REQUIRE(mover_of(simulation, orders[i]).has_value());
        REQUIRE(simulation.fleet().movers[i].destination == simulation.fleet().movers[i].parking);
    }
    simulation.toggle_producer(1);
    auto floor = simulation.blueprint();
    for (const auto cell : cut_off)
        floor.zones.push_back({"new wall " + std::to_string(floor.zones.size()),
                               center(cell) - Vec2{cell_mm, cell_mm} / 2,
                               {cell_mm, cell_mm}});
    CHECK(deletion_forecast(simulation, floor, {PieceKind::station, 0}) ==
          std::vector<OrderForecast>{{orders[0], OrderNext::goes_to_station, "station 1"},
                                     {orders[1], OrderNext::next_free_mover, ""},
                                     {orders[2], OrderNext::next_free_mover, ""}});
    auto changed = changed_floor(simulation, without_station(floor, 0));
    finishes_its_work(changed, 3);
    for (std::size_t i = 0; i < orders.size(); ++i)
        changed.tick();
    CHECK(mover_of(changed, orders[0]) == 0U);
    CHECK_FALSE(mover_of(changed, orders[1]));
    CHECK_FALSE(mover_of(changed, orders[2]));
}

namespace {
struct Queued {
    Simulation simulation;
    std::uint64_t first{}, second{}, last{};
};

Queued two_movers_for_three_products(WorkAssignment assignment) {
    const std::vector<Cell> movers{{4, 0}, {8, 2}, {12, 2}}, stations{{1, 0}};
    Queued queued{working(with_last_station(hall({16, 3}, movers, stations), {15, 0}), assignment)};
    auto &simulation = queued.simulation;
    simulation.toggle_mover(2);
    queued.first = simulation.add_product(ProductKind::trimmer);
    queued.second = simulation.add_product(ProductKind::trimmer);
    queued.last = simulation.add_product(ProductKind::trimmer);
    for (int tick = 0; tick < 20000 && product(simulation, queued.first).state != ProductState::processing;
         ++tick)
        simulation.tick();
    REQUIRE(product(simulation, queued.first).state == ProductState::processing);
    REQUIRE(mover_of(simulation, queued.first) == 0U);
    REQUIRE(mover_of(simulation, queued.second) == 1U);
    REQUIRE_FALSE(mover_of(simulation, queued.last));
    return queued;
}
}

TEST_CASE("rushed work without a mover takes over in the next tick the one that waits for ordinary work") {
    for (const auto assignment : {WorkAssignment::nearest, WorkAssignment::together}) {
        CAPTURE(int(assignment));
        auto [simulation, first, second, last] = two_movers_for_three_products(assignment);
        const auto rush = [](std::uint64_t id) {
            return Disruption{DisruptionKind::rush_order, std::size_t(id), true};
        };
        REQUIRE(simulation.disrupt(rush(last)));
        REQUIRE(simulation.production().producers()[0].queue ==
                std::vector<std::uint64_t>{first, last, second});
        finishes_its_work(simulation, 3);
        simulation.tick();
        const bool together = assignment == WorkAssignment::together;
        CHECK(mover_of(simulation, first) == 0U);
        CHECK(mover_of(simulation, together ? last : second) == 1U);
        CHECK_FALSE(mover_of(simulation, together ? second : last));
        CHECK(simulation.fleet().movers[1].product == (together ? last : second));
    }
}

TEST_CASE("a rush takes over a waiting mover after a floor change as on a floor that was never changed") {
    auto [simulation, first, second, last] = two_movers_for_three_products(WorkAssignment::together);
    auto changed = with_walls(simulation, std::vector<Cell>{{0, 2}});
    for (auto *run : {&simulation, &changed}) {
        REQUIRE(run->disrupt({DisruptionKind::rush_order, std::size_t(last), true}));
        for (int tick = 0; tick < 200; ++tick)
            run->tick();
        CHECK(mover_of(*run, first) == 0U);
        CHECK(mover_of(*run, last) == 1U);
        CHECK_FALSE(mover_of(*run, second));
    }
    finishes_its_work(changed, 3);
}

TEST_CASE("work whose waiting mover is deleted takes over the mover that waits for newer work") {
    const std::vector<Cell> movers{{4, 0}, {6, 0}, {7, 2}, {9, 2}}, stations{{1, 0}, {12, 0}};
    auto simulation = working(with_last_station(hall({16, 3}, movers, stations), {15, 2}));
    std::vector<std::uint64_t> orders;
    for (std::size_t i = 0; i < movers.size(); ++i)
        orders.push_back(simulation.add_product(ProductKind::trimmer));
    for (int tick = 0; tick < 100; ++tick)
        simulation.tick();
    const auto older = orders[2], newer = orders[3];
    REQUIRE(product(simulation, older).producer == 0U);
    REQUIRE(product(simulation, newer).producer == 1U);
    for (const auto id : {older, newer}) {
        const auto &mover = simulation.fleet().movers[mover_of(simulation, id).value()];
        REQUIRE(mover.destination == mover.parking);
    }
    auto floor = simulation.blueprint();
    floor.movers.erase(floor.movers.begin() + std::ptrdiff_t(mover_of(simulation, older).value()));
    auto changed = changed_floor(simulation, std::move(floor));
    REQUIRE_FALSE(mover_of(changed, older));
    const auto waiting = mover_of(changed, newer);
    REQUIRE(waiting.has_value());
    finishes_its_work(changed, orders.size());
    changed.tick();
    CHECK(mover_of(changed, older) == waiting);
    CHECK(product(changed, older).producer == 0U);
    CHECK_FALSE(mover_of(changed, newer));
    CHECK_FALSE(product(changed, newer).producer);
}

TEST_CASE("a rush of work whose mover has left leaves every mover with the work it has") {
    auto [simulation, first, second, last] = two_movers_for_three_products(WorkAssignment::together);
    REQUIRE(simulation.disrupt({DisruptionKind::rush_order, std::size_t(first), true}));
    finishes_its_work(simulation, 3);
    for (int tick = 0; tick < 100; ++tick) {
        simulation.tick();
        REQUIRE(mover_of(simulation, first) == 0U);
        REQUIRE(mover_of(simulation, second) == 1U);
        REQUIRE_FALSE(mover_of(simulation, last));
    }
}

TEST_CASE("a mover that waits for its turn at a station keeps its work when another mover frees") {
    auto [simulation, first, second, last] = two_movers_for_three_products(WorkAssignment::together);
    simulation.toggle_mover(2);
    simulation.tick();
    CHECK(mover_of(simulation, second) == 1U);
    CHECK(simulation.fleet().movers[1].product == second);
}

TEST_CASE("work that loses its mover to a rush starts a new wait for a free way with the next one") {
    const std::vector<Cell> movers{{3, 1}, {10, 0}, {5, 2}}, stations{{1, 1}};
    std::vector<Cell> walls;
    for (int column = 7; column < 12; ++column)
        for (int row = 1; row < 3; ++row)
            walls.push_back({column, row});
    auto simulation = working(hall({12, 3}, movers, stations, walls));
    REQUIRE(simulation.move_to(2, center({7, 0})));
    const auto first = simulation.add_product(ProductKind::trimmer);
    const auto second = simulation.add_product(ProductKind::trimmer);
    const auto last = simulation.add_product(ProductKind::trimmer);
    simulation.tick();
    REQUIRE(mover_of(simulation, first) == 0U);
    REQUIRE(mover_of(simulation, second) == 1U);
    for (int tick = 0; tick < 4000 && simulation.fleet().movers[2].moving(); ++tick)
        simulation.tick();
    simulation.toggle_mover(2);
    const auto waits = [&] {
        const auto text = stored(simulation);
        const auto start = text.find("\ndeparture_waits ") + 1;
        return text.substr(start, text.find('\n', start) - start);
    };
    for (int tick = 0; tick < 20000 && waits() == "departure_waits 0"; ++tick)
        simulation.tick();
    REQUIRE(waits().starts_with("departure_waits 1 " + std::to_string(second) + ' '));
    REQUIRE(mover_of(simulation, second) == 1U);
    REQUIRE(simulation.disrupt({DisruptionKind::rush_order, std::size_t(last), true}));
    simulation.tick();
    CHECK(mover_of(simulation, last) == 1U);
    CHECK_FALSE(mover_of(simulation, second));
    CHECK(waits().starts_with("departure_waits 1 " + std::to_string(last) + ' '));
}
