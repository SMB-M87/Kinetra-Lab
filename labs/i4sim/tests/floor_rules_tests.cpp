#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/blueprint/floor_problems.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/floors.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using namespace i4sim;

namespace {
constexpr Model all_models[]{Model::apm4220, Model::apm4221, Model::apm4230, Model::apm4330,
                             Model::apm4331, Model::apm4350, Model::apm4550, Model::kuka,
                             Model::staubli, Model::viper,   Model::manuel};

Blueprint empty_floor(Vec2 cell_size, int columns, int rows) {
    auto floor = starting_floor("empty");
    floor.movers.clear();
    floor.producers.clear();
    floor.mover_max_extent = 155;
    floor.cell_size = cell_size;
    floor.dimension = {float(columns) * cell_size.x, float(rows) * cell_size.y};
    return floor;
}
Blueprint edited(EditResult result) {
    REQUIRE(std::holds_alternative<Edit>(result));
    return std::get<Edit>(std::move(result)).floor;
}
int at(const Blueprint &floor, Vec2 position) {
    return floor_cell(floor, position).value();
}
int stop_cell(const Blueprint &floor, const ProducerDefinition &station) {
    return at(floor, station.processing_position + Vec2{floor.mover_max_extent, floor.mover_max_extent} / 2);
}
std::vector<std::string> ids(const Blueprint &floor) {
    std::vector<std::string> all;
    for (const auto &mover : floor.movers)
        all.push_back(mover.id);
    for (const auto &station : floor.producers)
        all.push_back(station.id);
    for (const auto &zone : floor.zones)
        all.push_back(zone.id);
    std::ranges::sort(all);
    return all;
}
bool blocks_a_mover(const Blueprint &floor) {
    return std::ranges::any_of(floor_problems(floor), [](const FloorProblem &problem) {
        return problem.kind == FloorProblemKind::mover_blocked;
    });
}
void check_floor_runs(const Blueprint &floor) {
    REQUIRE_NOTHROW(check_blueprint(floor));
    REQUIRE(parse_blueprint(format_blueprint(floor), "edited") == floor);
    REQUIRE_FALSE(blocks_a_mover(floor));
    REQUIRE_NOTHROW(Simulation(floor, 1));
    const auto all = ids(floor);
    REQUIRE(std::set(all.begin(), all.end()).size() == all.size());
    const auto blocked = test::blocked_cells(floor);
    std::set<int> stops;
    for (const auto &station : floor.producers) {
        const int stop = stop_cell(floor, station);
        REQUIRE(pieces_in(floor, stop).empty());
        REQUIRE_FALSE(std::ranges::binary_search(blocked, stop));
        REQUIRE(stops.insert(stop).second);
    }
}

class Walk {
  public:
    explicit Walk(std::uint32_t seed) : random_(seed) {}

    EditResult edit(const Blueprint &floor) {
        const int cells =
            int(floor.dimension.x / floor.cell_size.x) * int(floor.dimension.y / floor.cell_size.y);
        const int cell = below(cells);
        const Piece piece = any_piece(floor);
        switch (below(8)) {
        case 0:
            return place_wall(floor, cell);
        case 1:
            return move_piece(floor, piece, cell);
        case 2:
            return copy_piece(floor, piece, cell);
        case 3:
            return turn_station(floor, piece);
        case 4:
            return delete_piece(floor, piece);
        case 5: {
            const int columns = 3 + below(7);
            return resize_floor(floor, columns, 3 + below(7));
        }
        default:
            return place_unit(floor, all_models[below(int(std::size(all_models)))], cell);
        }
    }

  private:
    int below(int count) { return int(random_() % std::uint32_t(count)); }
    Piece any_piece(const Blueprint &floor) {
        const auto kind = static_cast<PieceKind>(below(3));
        const std::size_t count = kind == PieceKind::station ? floor.producers.size()
                                  : kind == PieceKind::mover ? floor.movers.size()
                                                             : floor.zones.size();
        return {kind, count == 0 ? 0 : std::size_t(below(int(count)))};
    }

    std::mt19937 random_;
};
void check_walk(const Blueprint &start, std::uint32_t seed) {
    CAPTURE(start.cell_size.x);
    CAPTURE(start.cell_size.y);
    CAPTURE(seed);
    Walk walk(seed);
    auto floor = start;
    int accepted = 0;
    for (int step = 0; step < 150; ++step) {
        CAPTURE(step);
        const auto result = walk.edit(floor);
        const auto *edit = std::get_if<Edit>(&result);
        if (edit == nullptr)
            continue;
        ++accepted;
        const auto before = ids(floor), after = ids(edit->floor);
        std::vector<std::string> gone;
        std::ranges::set_difference(before, after, std::back_inserter(gone));
        auto removed = edit->removed;
        std::ranges::sort(removed);
        CHECK(removed == gone);
        floor = edit->floor;
        check_floor_runs(floor);
    }
    CHECK(accepted > 40);
}
}

TEST_CASE("after any row of edits the simulation takes the floor and every stop is free") {
    for (std::uint32_t seed = 1; seed <= 12; ++seed) {
        check_walk(starting_floor("walk"), seed);
        check_walk(empty_floor({200, 200}, 6, 6), seed);
    }
}

TEST_CASE("after any row of edits in cells that are not square the simulation takes the floor") {
    for (std::uint32_t seed = 1; seed <= 12; ++seed) {
        check_walk(empty_floor({320, 160}, 6, 8), seed);
        check_walk(empty_floor({160, 320}, 8, 6), seed);
    }
}

TEST_CASE("a station in cells that are not square never blocks the cell that a mover stands in") {
    const auto floor = empty_floor({320, 160}, 5, 8);
    const Vec2 station{800, 560}, below_it{800, 720}, far{160, 80};
    const auto occupied = edited(place_unit(floor, Model::apm4220, at(floor, below_it)));
    const auto placed = place_unit(occupied, Model::kuka, at(floor, station));
    if (const auto *edit = std::get_if<Edit>(&placed))
        CHECK_NOTHROW(Simulation(edit->floor, 1));
    const auto elsewhere = edited(place_unit(occupied, Model::kuka, at(floor, far)));
    const auto moved = move_piece(elsewhere, {PieceKind::station, 0}, at(floor, station));
    if (const auto *edit = std::get_if<Edit>(&moved))
        CHECK_NOTHROW(Simulation(edit->floor, 1));
}

TEST_CASE("a station in cells that are not square never blocks another station's stop") {
    auto floor = empty_floor({320, 160}, 5, 8);
    floor = edited(place_unit(floor, Model::kuka, at(floor, {480, 560})));
    floor = edited(turn_station(floor, {PieceKind::station, 0}));
    floor = edited(turn_station(floor, {PieceKind::station, 0}));
    const int stop = stop_cell(floor, floor.producers[0]);
    REQUIRE(stop == at(floor, {800, 560}));
    const auto placed = place_unit(floor, Model::viper, at(floor, {800, 400}));
    if (const auto *edit = std::get_if<Edit>(&placed))
        CHECK_FALSE(std::ranges::binary_search(test::blocked_cells(edit->floor), stop));
}

TEST_CASE("a larger floor keeps a station that sticks out beyond the floor") {
    auto floor = starting_floor("outside");
    floor.producers[0].position = {-120, 360};
    REQUIRE_NOTHROW(check_blueprint(floor));
    REQUIRE(floor_problems(floor).empty());
    const auto larger = std::get<Edit>(resize_floor(floor, 7, 6));
    CHECK(larger.removed.empty());
    CHECK(larger.floor.producers == floor.producers);
}

TEST_CASE("a floor takes every number of columns and rows within the limits, whatever its cell size") {
    for (const float size : {166.7f, 199.9f, 240.f, 333.3f}) {
        CAPTURE(size);
        const auto floor = empty_floor({size, size}, 2, 2);
        for (int count = 1; count <= 60; ++count) {
            CAPTURE(count);
            const auto resized = resize_floor(floor, count, count);
            REQUIRE(std::holds_alternative<Edit>(resized));
            const detail::FloorPlan plan(std::get<Edit>(resized).floor);
            CHECK(plan.grid().width() == count);
            CHECK(plan.grid().height() == count);
        }
    }
}

TEST_CASE("a wall in the last cell keeps a floor writable, whatever its cell size and length") {
    for (const auto &[size, count] :
         {std::pair{238.1f, 1101}, std::pair{199.9f, 1313}, std::pair{333.3f, 2999}, std::pair{240.f, 7}}) {
        CAPTURE(size);
        CAPTURE(count);
        const auto check_written = [](const Blueprint &floor) {
            REQUIRE_NOTHROW(parse_blueprint(format_blueprint(floor), "edited"));
            CHECK(parse_blueprint(format_blueprint(floor), "edited") == floor);
            CHECK(std::get<Edit>(open_floor(floor)).floor == floor);
        };
        for (const bool wide : {false, true}) {
            CAPTURE(wide);
            const int columns = wide ? count : 1, rows = wide ? 1 : count, last = count - 1;
            const auto small = empty_floor({size, size}, 2, 2);
            const auto resized = edited(resize_floor(small, columns, rows));
            const auto walled = edited(place_wall(resized, last));
            check_written(walled);
            CHECK(edited(resize_floor(walled, columns, rows)).zones.size() == 1);
            const auto larger = edited(resize_floor(walled, wide ? count + 1 : 1, wide ? 1 : count + 1));
            CHECK(larger.zones == walled.zones);
            CHECK(edited(resize_floor(larger, columns, rows)).zones == walled.zones);

            auto file = resized;
            file.dimension = {float(columns) * size, float(rows) * size};
            file.zones = {{"everywhere", {}, file.dimension}};
            const auto opened = edited(open_floor(file));
            CHECK(opened.zones.size() == test::blocked_cells(file).size());
            check_written(opened);
        }
    }
}

TEST_CASE("a stop as large as its cell keeps a floor writable in the last cell") {
    auto floor = empty_floor({238.1f, 238.1f}, 2, 2);
    floor.mover_max_extent = 238.1f;
    floor = edited(resize_floor(floor, 1101, 1));
    const auto placed = edited(place_unit(floor, Model::kuka, 1099));
    const auto turned = edited(turn_station(placed, {PieceKind::station, 0}));
    for (const auto &station : {placed, turned})
        CHECK(parse_blueprint(format_blueprint(station), "edited") == station);
    CHECK(stop_cell(placed, placed.producers[0]) != stop_cell(turned, turned.producers[0]));
}

TEST_CASE("a floor cut in two that finishes no order has a problem") {
    auto floor = starting_floor("halves");
    floor = edited(delete_piece(floor, {PieceKind::mover, 2}));
    floor = edited(move_piece(floor, {PieceKind::mover, 0}, at(floor, {840, 360})));
    floor = edited(move_piece(floor, {PieceKind::mover, 1}, at(floor, {840, 840})));
    for (int column = 0; column < 7; ++column)
        floor = edited(place_wall(floor, at(floor, {120 + 240 * float(column), 600})));
    Simulation simulation(floor, 1);
    simulation.run();
    for (int tick = 0; tick < 200 * 120; ++tick)
        simulation.tick();
    REQUIRE(simulation.production().completed() == 0);
    CHECK_FALSE(floor_problems(floor).empty());
}
