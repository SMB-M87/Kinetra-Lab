#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/blueprint/floor_problems.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/floors.h"
#include "i4sim/testing/walled_floor.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <random>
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
bool routed(const detail::FloorPlan &plan, Model model, Vec2 start, Vec2 goal) {
    Mover mover;
    mover.definition.model = model;
    mover.body.half_extents = mover_spec(model).dimension / 2;
    mover.body.position = start;
    return !detail::clearance_route(plan, mover, goal, {}, true).empty();
}
std::vector<FloorProblem> route_problems(const Blueprint &floor) {
    const detail::FloorPlan plan(floor);
    const auto goal = [&](std::size_t station) {
        return plan.processing_goal(floor.producers[station].processing_position);
    };
    const auto arrives = [&](std::optional<Model> model, std::size_t station) {
        return std::ranges::any_of(floor.movers, [&](const MoverDefinition &mover) {
            return (!model || mover.model == *model) &&
                   routed(plan, mover.model, mover.position + mover_spec(mover.model).dimension / 2,
                          goal(station));
        });
    };
    std::vector<FloorProblem> problems;
    std::vector<std::size_t> reached;
    for (std::size_t i = 0; i < floor.producers.size(); ++i)
        if (arrives({}, i))
            reached.push_back(i);
        else
            problems.push_back({FloorProblemKind::stop_unreachable,
                                Piece{PieceKind::station, i},
                                floor_cell(floor, goal(i)),
                                {}});
    std::vector<Model> models;
    for (const auto &mover : floor.movers)
        if (std::ranges::find(models, mover.model) == models.end())
            models.push_back(mover.model);
    const auto stranded = [&](std::size_t station) -> std::optional<FloorProblem> {
        for (const std::size_t from : reached)
            if (supports(floor.producers[from].model, Interaction::place_housing))
                for (const Model model : models)
                    if (!routed(plan, model, goal(from), goal(station)) && arrives(model, from))
                        return FloorProblem{
                            FloorProblemKind::stations_apart, Piece{PieceKind::station, station},
                            plan.grid().cell(goal(station)), model, Piece{PieceKind::station, from}};
        return std::nullopt;
    };
    for (const std::size_t station : reached)
        if (const auto problem = stranded(station))
            problems.push_back(*problem);
    return problems;
}
Blueprint scattered(Vec2 cell_size, std::uint32_t seed) {
    std::mt19937 random(seed);
    const auto below = [&random](int count) { return int(random() % std::uint32_t(count)); };
    auto floor = starting_floor("scattered");
    const int columns = 6 + below(6), rows = 6 + below(6);
    floor.cell_size = cell_size;
    floor.dimension = {float(columns) * cell_size.x, float(rows) * cell_size.y};
    floor.mover_max_extent = 113;
    floor.movers.clear();
    floor.producers.clear();
    const auto somewhere = [&](Vec2 size) {
        const Vec2 room = floor.dimension - size;
        const Vec2 cell{float(below(columns)) + 0.5f, float(below(rows)) + 0.5f};
        const Vec2 centered = Vec2{cell.x * cell_size.x, cell.y * cell_size.y} - size / 2;
        const Vec2 loose{float(below(1000)) / 1000 * room.x, float(below(1000)) / 1000 * room.y};
        return below(2) == 0 && on_floor(floor, centered, size) ? centered : loose;
    };
    for (int wall = below(columns * rows / 2); wall > 0; --wall)
        floor.zones.push_back({"wall_" + std::to_string(wall),
                               {float(below(columns)) * cell_size.x, float(below(rows)) * cell_size.y},
                               cell_size});
    for (int i = 0; i < 6; ++i) {
        const Model station = i % 2 == 0 ? Model::kuka : Model::viper;
        floor.producers.push_back(
            {model_name(station) + "_" + std::to_string(i), station, somewhere({}), somewhere({113, 113})});
    }
    for (int i = 0; i < 5; ++i) {
        const auto model = static_cast<Model>(below(7));
        floor.movers.push_back(
            {model_name(model) + "_" + std::to_string(i), model, somewhere(mover_spec(model).dimension)});
    }
    return floor;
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

TEST_CASE("a stop is out of reach exactly when the simulation finds no route to it") {
    std::size_t unreachable = 0, apart = 0;
    const auto check = [&](Vec2 cell_size, std::uint32_t seed) {
        CAPTURE(cell_size.x);
        CAPTURE(cell_size.y);
        CAPTURE(seed);
        const auto floor = scattered(cell_size, seed);
        auto problems = floor_problems(floor);
        std::erase_if(problems, [](const FloorProblem &problem) {
            return problem.kind != FloorProblemKind::stop_unreachable &&
                   problem.kind != FloorProblemKind::stations_apart;
        });
        CHECK(problems == route_problems(floor));
        for (const auto &problem : problems)
            ++(problem.kind == FloorProblemKind::stations_apart ? apart : unreachable);
    };
    for (const Vec2 cell_size :
         {Vec2{240, 240}, {155, 155}, {120, 120}, {320, 160}, {80, 80}, {166.7f, 199.9f}})
        for (std::uint32_t seed = 1; seed <= 60; ++seed)
            check(cell_size, seed);
    check({155, 155}, 2222);
    check({80, 80}, 4094);
    check({127, 118}, 3358);
    CHECK(unreachable > 100);
    CHECK(apart > 50);
}

TEST_CASE("a full row of walls between the movers and the stations puts every stop out of reach") {
    const auto unreachable = [](const Blueprint &floor) {
        return std::ranges::count(floor_problems(floor), FloorProblemKind::stop_unreachable,
                                  &FloorProblem::kind);
    };
    CHECK(unreachable(test::walled_floor(12, 9)) == 9);
    CHECK(unreachable(test::walled_floor(12, 9, false)) == 0);
}

TEST_CASE("the largest floor cut in two is judged without a search per mover and stop" *
          doctest::timeout(10)) {
    auto floor = starting_floor("large");
    floor.movers.clear();
    floor.producers.clear();
    floor.dimension = {24000, 24000};
    for (int column = 0; column < 100; ++column)
        floor.zones.push_back({"wall_" + std::to_string(column), {240 * float(column), 12000}, {240, 240}});
    const Vec2 stop{2.5f, 2.5f};
    for (int i = 0; i < 40; ++i) {
        const Model model = i % 2 == 0 ? Model::kuka : Model::viper;
        const Vec2 cell{480 * float(i % 20 + 1), i < 20 ? 2400.f : 19200.f};
        floor.producers.push_back({model_name(model) + "_" + std::to_string(i), model, cell + Vec2{120, 120},
                                   cell + Vec2{0, 240} + stop});
    }
    for (int i = 0; i < 200; ++i) {
        const auto model = static_cast<Model>(i % 7);
        const int row = 20 + i / 50 * 2;
        const Vec2 center{240 * float(i % 50) + 120, 240 * float(row) + 120};
        floor.movers.push_back(
            {model_name(model) + "_" + std::to_string(i), model, center - mover_spec(model).dimension / 2});
    }
    CHECK(std::ranges::count(floor_problems(floor), FloorProblemKind::stop_unreachable,
                             &FloorProblem::kind) == 20);
}
