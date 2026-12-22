#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/blueprint/floor_problems.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/floors.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using namespace i4sim;

namespace {
Blueprint edited(EditResult result) {
    return std::get<Edit>(std::move(result)).floor;
}
int at(const Blueprint &floor, Vec2 position) {
    return floor_cell(floor, position).value();
}
Blueprint walled(Blueprint floor, std::initializer_list<Vec2> cells) {
    for (const Vec2 cell : cells)
        floor = edited(place_wall(floor, at(floor, cell)));
    return floor;
}
FloorProblem apart(const Blueprint &floor, std::size_t station, std::size_t from, Model mover) {
    const Vec2 half{floor.mover_max_extent / 2, floor.mover_max_extent / 2};
    return {FloorProblemKind::stations_apart, Piece{PieceKind::station, station},
            at(floor, floor.producers.at(station).processing_position + half), mover,
            Piece{PieceKind::station, from}};
}
}

TEST_CASE("the shipped floors that run a factory have no problem") {
    for (const auto &file : discover_blueprints(test::blueprint_directory())) {
        CAPTURE(file.string());
        const auto floor = load_blueprint(file);
        CHECK(floor_problems(floor).empty());
        CHECK(floor_problems(edited(open_floor(floor))).empty());
    }
    CHECK(floor_problems(starting_floor("new")).empty());
}

TEST_CASE("a showcase scene misses only its stations") {
    for (const auto &file : discover_blueprints(test::blueprint_directory() / "showcase")) {
        CAPTURE(file.string());
        const auto problems = floor_problems(load_blueprint(file));
        REQUIRE(problems.size() == 4);
        const Model models[]{Model::kuka, Model::staubli, Model::viper, Model::manuel};
        for (std::size_t i = 0; i < 4; ++i)
            CHECK(problems[i] == FloorProblem{FloorProblemKind::station_missing, {}, {}, models[i]});
    }
}

TEST_CASE("a floor without movers says so once") {
    auto floor = starting_floor("new");
    floor.movers.clear();
    CHECK(floor_problems(floor) == std::vector<FloorProblem>{{FloorProblemKind::no_movers, {}, {}, {}}});
}

TEST_CASE("each kind of station that the recipes need is missed") {
    const auto floor = starting_floor("new");
    for (std::size_t i = 0; i < floor.producers.size(); ++i) {
        const auto without = edited(delete_piece(floor, {PieceKind::station, i}));
        CHECK(
            floor_problems(without) ==
            std::vector<FloorProblem>{{FloorProblemKind::station_missing, {}, {}, floor.producers[i].model}});
    }
}

TEST_CASE("a second station of a kind takes the place of a missing one") {
    auto floor = starting_floor("new");
    floor = edited(copy_piece(floor, {PieceKind::station, 0}, at(floor, {840, 120})));
    CHECK(floor_problems(edited(delete_piece(floor, {PieceKind::station, 0}))).empty());
}

TEST_CASE("a mover that starts in a blocked cell is a problem, as the simulation refuses it") {
    auto floor = starting_floor("new");
    const int cell = at(floor, {600, 600});
    floor.zones.push_back({"wall_1", {480, 480}, {240, 240}});
    CHECK(floor_problems(floor) ==
          std::vector<FloorProblem>{{FloorProblemKind::mover_blocked, Piece{PieceKind::mover, 0}, cell, {}}});
    CHECK_THROWS_AS(Simulation(floor, 1), std::runtime_error);
}

TEST_CASE("a mover beyond the last whole cell is a problem without a cell") {
    auto floor = starting_floor("new");
    floor.dimension.x += 200;
    floor.movers[0].position = {1700, 600};
    CHECK(floor_problems(floor) ==
          std::vector<FloorProblem>{
              {FloorProblemKind::mover_blocked, Piece{PieceKind::mover, 0}, std::nullopt, {}}});
}

TEST_CASE("a stop that walls close off is unreachable") {
    const auto floor = starting_floor("new");
    const auto closed = walled(floor, {{120, 360}, {360, 600}, {600, 360}});
    const FloorProblem unreachable{
        FloorProblemKind::stop_unreachable, Piece{PieceKind::station, 0}, at(floor, {360, 360}), {}};
    CHECK(floor_problems(closed) == std::vector<FloorProblem>{unreachable});
    const auto open = edited(delete_piece(closed, {PieceKind::wall, 1}));
    CHECK(floor_problems(open).empty());
}

TEST_CASE("a stop in a blocked cell is unreachable, also on a floor without movers") {
    auto floor = starting_floor("new");
    floor.zones.push_back({"wall_1", {240, 240}, {240, 240}});
    const FloorProblem unreachable{
        FloorProblemKind::stop_unreachable, Piece{PieceKind::station, 0}, at(floor, {360, 360}), {}};
    CHECK(floor_problems(floor) == std::vector<FloorProblem>{unreachable});
    floor.movers.clear();
    CHECK(floor_problems(floor) ==
          std::vector<FloorProblem>{{FloorProblemKind::no_movers, {}, {}, {}}, unreachable});
}

TEST_CASE("one mover that reaches a stop is enough for that stop, not for the stations after it") {
    auto floor = starting_floor("new");
    floor = walled(floor, {{120, 360}, {360, 600}, {600, 360}});
    floor = edited(delete_piece(floor, {PieceKind::station, 1}));
    const auto problems = floor_problems(floor);
    REQUIRE(problems.size() == 2);
    floor.movers.push_back({"APM4220_inside", Model::apm4220, {303.5f, 303.5f}});
    CHECK(floor_problems(floor) ==
          std::vector<FloorProblem>{{FloorProblemKind::station_missing, {}, {}, Model::staubli},
                                    apart(floor, 1, 0, Model::apm4220),
                                    apart(floor, 2, 0, Model::apm4220)});
}

TEST_CASE("walls between the stations of an order name each station that cannot be reached, and from where") {
    auto floor = starting_floor("new");
    floor = edited(move_piece(floor, {PieceKind::mover, 0}, at(floor, {840, 360})));
    floor = edited(move_piece(floor, {PieceKind::mover, 1}, at(floor, {840, 840})));
    floor = edited(delete_piece(floor, {PieceKind::mover, 2}));
    for (int column = 0; column < 7; ++column)
        floor = edited(place_wall(floor, at(floor, {120 + 240 * float(column), 600})));
    CHECK(floor_problems(floor) ==
          std::vector<FloorProblem>{apart(floor, 2, 0, Model::apm4220), apart(floor, 3, 0, Model::apm4220)});
    CHECK(floor_problems(edited(delete_piece(floor, {PieceKind::wall, 0}))).empty());
}

TEST_CASE("two complete floors in one name each station once, from the first place an order starts") {
    auto floor = edited(resize_floor(starting_floor("two"), 7, 11));
    for (int column = 0; column < 7; ++column)
        floor = edited(place_wall(floor, at(floor, {120 + 240 * float(column), 1320})));
    const Vec2 places[]{{360, 1560}, {1320, 1560}, {1320, 2520}, {360, 2520}};
    for (std::size_t i = 0; i < 4; ++i)
        floor = edited(copy_piece(floor, {PieceKind::station, i}, at(floor, places[i])));
    std::vector<FloorProblem> expected;
    for (std::size_t i = 4; i < 8; ++i)
        expected.push_back({FloorProblemKind::stop_unreachable,
                            Piece{PieceKind::station, i},
                            apart(floor, i, 0, Model::apm4220).cell,
                            {}});
    CHECK(floor_problems(floor) == expected);
    floor = edited(place_unit(floor, Model::apm4221, at(floor, {840, 2040})));
    expected.clear();
    for (std::size_t i = 0; i < 4; ++i)
        expected.push_back(apart(floor, i, 4, Model::apm4221));
    for (std::size_t i = 4; i < 8; ++i)
        expected.push_back(apart(floor, i, 0, Model::apm4220));
    CHECK(floor_problems(floor) == expected);
}

TEST_CASE("a gap that only small movers fit through names the mover that is too large") {
    auto floor = starting_floor("gap");
    floor.cell_size = {120, 120};
    floor.dimension = {1440, 600};
    floor.mover_max_extent = 113;
    floor.movers = {{"APM4220_1", Model::apm4220, {603.5f, 243.5f}}};
    floor.producers = {{"Kuka_1", Model::kuka, {180, 60}, {123.5f, 243.5f}},
                       {"Viper_1", Model::viper, {1260, 60}, {1203.5f, 243.5f}}};
    for (const float y : {0.f, 120.f, 360.f, 480.f})
        floor.zones.push_back({"wall_" + std::to_string(floor.zones.size()), {720, y}, {120, 120}});
    std::vector<FloorProblem> expected{{FloorProblemKind::station_missing, {}, {}, Model::staubli},
                                       {FloorProblemKind::station_missing, {}, {}, Model::manuel}};
    CHECK(floor_problems(floor) == expected);
    floor.movers.push_back({"APM4550_1", Model::apm4550, {362.5f, 182.5f}});
    expected.push_back(apart(floor, 1, 0, Model::apm4550));
    CHECK(floor_problems(floor) == expected);
}
