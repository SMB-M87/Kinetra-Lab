#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/floors.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using namespace i4sim;

namespace {
constexpr Model all_models[]{Model::apm4220, Model::apm4221, Model::apm4230, Model::apm4330,
                             Model::apm4331, Model::apm4350, Model::apm4550, Model::kuka,
                             Model::staubli, Model::viper,   Model::manuel};

Blueprint empty_floor(int columns = 5, int rows = 5) {
    auto floor = starting_floor("empty");
    floor.movers.clear();
    floor.producers.clear();
    floor.dimension = {float(columns) * 240, float(rows) * 240};
    return floor;
}
Edit done(EditResult result) {
    REQUIRE(std::holds_alternative<Edit>(result));
    auto edit = std::get<Edit>(std::move(result));
    CHECK_NOTHROW(check_blueprint(edit.floor));
    return edit;
}
void check_refused(const EditResult &result, EditRefusal refusal) {
    REQUIRE(std::holds_alternative<EditRefusal>(result));
    CHECK(std::get<EditRefusal>(result) == refusal);
}
int at(const Blueprint &floor, Vec2 position) {
    return floor_cell(floor, position).value();
}
Vec2 stop(const Blueprint &floor, std::size_t station = 0) {
    return floor.producers.at(station).processing_position +
           Vec2{floor.mover_max_extent, floor.mover_max_extent} / 2;
}
std::set<std::string> ids(const Blueprint &floor) {
    std::set<std::string> all;
    for (const auto &mover : floor.movers)
        all.insert(mover.id);
    for (const auto &station : floor.producers)
        all.insert(station.id);
    for (const auto &zone : floor.zones)
        all.insert(zone.id);
    return all;
}
constexpr Vec2 middle{600, 600};
}

TEST_CASE("every model and a wall stand in the middle of a cell of their own") {
    const auto floor = empty_floor();
    const int cell = at(floor, middle);
    for (const auto model : all_models) {
        CAPTURE(model_name(model));
        const auto edit = done(place_unit(floor, model, cell));
        REQUIRE(edit.piece);
        CHECK(edit.removed.empty());
        CHECK(pieces_in(edit.floor, cell) == std::vector<Piece>{*edit.piece});
        CHECK(piece_id(edit.floor, *edit.piece) == model_name(model) + "_1");
        if (model < Model::kuka) {
            CHECK(edit.piece->kind == PieceKind::mover);
            CHECK(edit.floor.movers.back().position + mover_spec(model).dimension / 2 == middle);
            CHECK(test::blocked_cells(edit.floor).empty());
        } else {
            CHECK(edit.piece->kind == PieceKind::station);
            CHECK(edit.floor.producers.back().position == middle);
            CHECK(stop(edit.floor) == Vec2{600, 840});
            CHECK(test::blocked_cells(edit.floor) == std::vector<int>{cell});
        }
    }
    const auto wall = done(place_wall(floor, cell));
    CHECK(wall.piece == Piece{PieceKind::wall, 0});
    CHECK(pieces_in(wall.floor, cell) == std::vector<Piece>{*wall.piece});
    CHECK(test::blocked_cells(wall.floor) == std::vector<int>{cell});
    CHECK(floor == empty_floor());
}

TEST_CASE("a cell holds one piece") {
    const auto floor = empty_floor();
    const int cell = at(floor, middle);
    for (const auto &taken : {done(place_unit(floor, Model::apm4220, cell)),
                              done(place_unit(floor, Model::kuka, cell)), done(place_wall(floor, cell))}) {
        check_refused(place_unit(taken.floor, Model::apm4220, cell), EditRefusal::cell_occupied);
        check_refused(place_unit(taken.floor, Model::kuka, cell), EditRefusal::cell_occupied);
        check_refused(place_wall(taken.floor, cell), EditRefusal::cell_occupied);
        check_refused(copy_piece(taken.floor, *taken.piece, cell), EditRefusal::cell_occupied);
        const auto other = done(place_unit(taken.floor, Model::apm4221, at(floor, {120, 120})));
        check_refused(move_piece(other.floor, *other.piece, cell), EditRefusal::cell_occupied);
    }
}

TEST_CASE("cells outside the floor take nothing") {
    const auto floor = done(place_wall(empty_floor(), 0)).floor;
    CHECK_FALSE(floor_cell(floor, {-1, 10}));
    CHECK_FALSE(floor_cell(floor, {10, 1200}));
    CHECK(floor_cell(floor, {1199, 1199}) == 24);
    for (const int cell : {-1, 25}) {
        CHECK(pieces_in(floor, cell).empty());
        check_refused(place_unit(floor, Model::apm4220, cell), EditRefusal::outside_floor);
        check_refused(place_unit(floor, Model::kuka, cell), EditRefusal::outside_floor);
        check_refused(place_wall(floor, cell), EditRefusal::outside_floor);
        check_refused(move_piece(floor, {PieceKind::wall, 0}, cell), EditRefusal::outside_floor);
        check_refused(copy_piece(floor, {PieceKind::wall, 0}, cell), EditRefusal::outside_floor);
    }
}

TEST_CASE("a station's stop stays free of other pieces") {
    const auto floor = done(place_unit(empty_floor(), Model::kuka, at(empty_floor(), middle))).floor;
    const int stop_cell = at(floor, stop(floor));
    check_refused(place_wall(floor, stop_cell), EditRefusal::station_stop);
    check_refused(place_unit(floor, Model::apm4220, stop_cell), EditRefusal::station_stop);
    check_refused(place_unit(floor, Model::viper, stop_cell), EditRefusal::station_stop);
    CHECK(pieces_in(floor, stop_cell).empty());
}

TEST_CASE("two stations never share a stop") {
    auto floor = empty_floor();
    floor = done(place_unit(floor, Model::kuka, at(floor, {600, 360}))).floor;
    CHECK(stop(floor) == Vec2{600, 600});
    floor = done(place_unit(floor, Model::viper, at(floor, {600, 840}))).floor;
    CHECK(stop(floor, 1) == Vec2{600, 1080});
    floor = done(turn_station(floor, {PieceKind::station, 1})).floor;
    CHECK(stop(floor, 1) == Vec2{360, 840});
    floor = done(turn_station(floor, {PieceKind::station, 1})).floor;
    CHECK(stop(floor, 1) == Vec2{840, 840});
}

TEST_CASE("a station turns its stop clockwise to the next free side") {
    auto floor = done(place_unit(empty_floor(), Model::staubli, at(empty_floor(), middle))).floor;
    const Piece station{PieceKind::station, 0};
    for (const Vec2 side : {Vec2{360, 600}, Vec2{600, 360}, Vec2{840, 600}, Vec2{600, 840}}) {
        const auto edit = done(turn_station(floor, station));
        CHECK(edit.piece == station);
        floor = edit.floor;
        CHECK(stop(floor) == side);
        CHECK(floor.producers[0].position == middle);
    }
    floor = done(place_wall(floor, at(floor, {360, 600}))).floor;
    floor = done(place_unit(floor, Model::apm4220, at(floor, {600, 360}))).floor;
    floor = done(turn_station(floor, station)).floor;
    CHECK(stop(floor) == Vec2{840, 600});
    floor = done(place_wall(floor, at(floor, {600, 840}))).floor;
    check_refused(turn_station(floor, station), EditRefusal::no_free_side);
}

TEST_CASE("a station in cells that are not square never stops in a cell that it blocks itself") {
    auto floor = empty_floor();
    floor.cell_size = {240, 480};
    floor.dimension = {1200, 2400};
    floor = done(place_unit(floor, Model::kuka, at(floor, {600, 1200}))).floor;
    CHECK(test::blocked_cells(floor).size() == 2);
    std::set<int> stops;
    for (int turn = 0; turn < 4; ++turn) {
        floor = done(turn_station(floor, {PieceKind::station, 0})).floor;
        const int cell = at(floor, stop(floor));
        CHECK(std::ranges::count(test::blocked_cells(floor), cell) == 0);
        stops.insert(cell);
    }
    CHECK(stops.size() == 3);
}

TEST_CASE("every cell that a station blocks must be free when it is placed, moved or copied") {
    auto floor = empty_floor(5, 8);
    floor.mover_max_extent = 155;
    floor.cell_size = {320, 160};
    floor.dimension = {1600, 1280};
    floor = done(place_unit(floor, Model::viper, at(floor, {160, 80}))).floor;
    const Piece station{PieceKind::station, 0};
    const int cell = at(floor, {800, 560});
    const auto check_all = [&](const Blueprint &taken, EditRefusal refusal) {
        check_refused(place_unit(taken, Model::kuka, cell), refusal);
        check_refused(move_piece(taken, station, cell), refusal);
        check_refused(copy_piece(taken, station, cell), refusal);
    };
    const int below = at(floor, {800, 720});
    check_all(done(place_unit(floor, Model::apm4220, below)).floor, EditRefusal::cell_occupied);
    check_all(done(place_wall(floor, below)).floor, EditRefusal::cell_occupied);
    check_all(done(place_unit(floor, Model::kuka, below)).floor, EditRefusal::cell_occupied);
    auto stopped = done(place_unit(floor, Model::kuka, at(floor, {480, 720}))).floor;
    for (int turn = 0; turn < 3 && at(stopped, stop(stopped, 1)) != below; ++turn)
        stopped = done(turn_station(stopped, {PieceKind::station, 1})).floor;
    REQUIRE(at(stopped, stop(stopped, 1)) == below);
    check_all(stopped, EditRefusal::station_stop);
    CHECK(test::blocked_cells(done(move_piece(floor, station, cell)).floor) == std::vector<int>{cell, below});
}

TEST_CASE("an edit that lets a hidden station block a mover or a stop is refused") {
    auto floor = empty_floor(5, 8);
    floor.mover_max_extent = 155;
    floor.cell_size = {320, 160};
    floor.dimension = {1600, 1280};
    floor.zones = {{"wall_1", {640, 480}, {320, 160}}};
    floor.producers = {{"Kuka_1", Model::kuka, {800, 560}, {82.5f, 82.5f}}};
    const Piece wall{PieceKind::wall, 0};
    CHECK(test::blocked_cells(floor).size() == 1);
    CHECK(test::blocked_cells(done(delete_piece(floor, wall)).floor).size() == 2);
    auto occupied = floor;
    occupied.movers = {{"APM4220_1", Model::apm4220, {743.5f, 663.5f}}};
    CHECK_NOTHROW(Simulation(occupied, 1));
    check_refused(delete_piece(occupied, wall), EditRefusal::cell_occupied);
    check_refused(move_piece(occupied, wall, at(occupied, {160, 1200})), EditRefusal::cell_occupied);
    floor.producers.push_back({"Viper_1", Model::viper, {1440, 720}, {722.5f, 642.5f}});
    check_refused(delete_piece(floor, wall), EditRefusal::station_stop);
}

TEST_CASE("an edit never lets a station block a cell that a mover's or a stop's body reaches into") {
    auto floor = empty_floor();
    floor.mover_max_extent = 155;
    floor.cell_size = {320, 160};
    floor.dimension = {1600, 1280};
    floor.zones = {{"wall_1", {640, 480}, {320, 160}}};
    floor.producers = {{"Kuka_1", Model::kuka, {800, 560}, {82.5f, 82.5f}}};
    const Piece wall{PieceKind::wall, 0};
    const auto check_both = [&](const Blueprint &covered, EditRefusal refusal) {
        check_refused(delete_piece(covered, wall), refusal);
        check_refused(move_piece(covered, wall, at(covered, {160, 1200})), refusal);
    };
    const auto with_mover = [&floor](Vec2 position) {
        auto occupied = floor;
        occupied.movers = {{"APM4220_1", Model::apm4220, position}};
        return occupied;
    };
    check_both(with_mover({743.5f, 760}), EditRefusal::cell_occupied);
    check_both(with_mover({560, 663.5f}), EditRefusal::cell_occupied);
    done(delete_piece(with_mover({743.5f, 800}), wall));
    done(delete_piece(with_mover({527, 663.5f}), wall));
    floor.producers.push_back({"Viper_1", Model::viper, {1440, 1200}, {722.5f, 740}});
    check_both(floor, EditRefusal::station_stop);
    floor.producers[1].processing_position.y = 800;
    done(delete_piece(floor, wall));
}

TEST_CASE("only a station turns, and only one that stands on the floor") {
    auto floor = done(place_wall(empty_floor(), 0)).floor;
    floor = done(place_unit(floor, Model::apm4220, 1)).floor;
    check_refused(turn_station(floor, {PieceKind::wall, 0}), EditRefusal::not_a_station);
    check_refused(turn_station(floor, {PieceKind::mover, 0}), EditRefusal::not_a_station);
    check_refused(turn_station(floor, {PieceKind::station, 0}), EditRefusal::no_such_piece);
    floor = done(place_unit(floor, Model::kuka, at(floor, middle))).floor;
    floor.producers[0].position = {-120, 120};
    check_refused(turn_station(floor, {PieceKind::station, 0}), EditRefusal::outside_floor);
}

TEST_CASE("a station without a free neighbouring cell is refused") {
    auto floor = empty_floor();
    for (const Vec2 cell : {Vec2{360, 120}, Vec2{120, 360}})
        floor = done(place_wall(floor, at(floor, cell))).floor;
    check_refused(place_unit(floor, Model::kuka, 0), EditRefusal::no_free_side);
    const auto elsewhere = done(place_unit(floor, Model::kuka, at(floor, middle)));
    check_refused(move_piece(elsewhere.floor, *elsewhere.piece, 0), EditRefusal::no_free_side);
    check_refused(copy_piece(elsewhere.floor, *elsewhere.piece, 0), EditRefusal::no_free_side);
}

TEST_CASE("a moved piece keeps its id, its place in the list and a station its side") {
    auto floor = empty_floor();
    for (const Model model : {Model::kuka, Model::viper, Model::apm4220, Model::apm4550})
        floor = done(place_unit(
                         floor, model,
                         at(floor, {120 + 240 * float(floor.producers.size() + floor.movers.size()), 360})))
                    .floor;
    floor = done(place_wall(floor, 24)).floor;
    floor = done(turn_station(floor, {PieceKind::station, 0})).floor;
    CHECK(stop(floor) == Vec2{120, 120});
    const int target = at(floor, {840, 840});
    for (const Piece piece :
         {Piece{PieceKind::station, 0}, Piece{PieceKind::mover, 0}, Piece{PieceKind::wall, 0}}) {
        const auto edit = done(move_piece(floor, piece, target));
        CHECK(edit.piece == piece);
        CHECK(piece_id(edit.floor, piece) == piece_id(floor, piece));
        CHECK(pieces_in(edit.floor, target) == std::vector<Piece>{piece});
        CHECK(ids(edit.floor) == ids(floor));
    }
    CHECK(stop(done(move_piece(floor, {PieceKind::station, 0}, target)).floor) == Vec2{840, 600});
    CHECK(done(move_piece(floor, {PieceKind::mover, 1}, at(floor, {840, 360}))).floor == floor);
}

TEST_CASE("a station moves onto its own stop") {
    const auto floor = done(place_unit(empty_floor(), Model::kuka, at(empty_floor(), middle))).floor;
    const auto moved = done(move_piece(floor, {PieceKind::station, 0}, at(floor, stop(floor)))).floor;
    CHECK(moved.producers[0].position == Vec2{600, 840});
    CHECK(stop(moved) == Vec2{600, 1080});
}

TEST_CASE("a copy has its own id and a station's side") {
    auto floor = done(place_unit(empty_floor(), Model::manuel, at(empty_floor(), middle))).floor;
    floor = done(turn_station(floor, {PieceKind::station, 0})).floor;
    const auto copy = done(copy_piece(floor, {PieceKind::station, 0}, at(floor, {1080, 1080})));
    CHECK(copy.piece == Piece{PieceKind::station, 1});
    CHECK(copy.floor.producers[1].id == "Manuel_2");
    CHECK(copy.floor.producers[1].rectangular);
    CHECK(stop(copy.floor, 1) == Vec2{840, 1080});
    CHECK(copy.floor.producers[0] == floor.producers[0]);
    floor = done(place_unit(floor, Model::apm4350, 0)).floor;
    CHECK(done(copy_piece(floor, {PieceKind::mover, 0}, 1)).floor.movers[1].id == "APM4350_2");
    floor = done(place_wall(floor, 4)).floor;
    CHECK(done(copy_piece(floor, {PieceKind::wall, 0}, 3)).floor.zones[1].id == "wall_2");
}

TEST_CASE("new ids stay unique after deleting and on a shipped floor") {
    auto floor = empty_floor();
    for (const int cell : {0, 1, 2})
        floor = done(place_unit(floor, Model::apm4220, cell)).floor;
    const auto deleted = done(delete_piece(floor, {PieceKind::mover, 1}));
    CHECK_FALSE(deleted.piece);
    CHECK(deleted.removed == std::vector<std::string>{"APM4220_2"});
    CHECK(pieces_in(deleted.floor, 1).empty());
    floor = done(place_unit(deleted.floor, Model::apm4220, 4)).floor;
    CHECK(ids(floor).size() == 3);
    for (const auto &file : test::shipped_floors()) {
        CAPTURE(file.string());
        auto shipped = done(open_floor(load_blueprint(file))).floor;
        const auto pieces = shipped.movers.size() + shipped.producers.size() + shipped.zones.size();
        CHECK(ids(shipped).size() == pieces);
        const auto larger = done(resize_floor(shipped, 60, 60)).floor;
        shipped = done(place_wall(larger, at(larger, larger.dimension - Vec2{1, 1}))).floor;
        shipped = done(place_unit(shipped, Model::kuka, at(shipped, shipped.dimension / 2 * 1.9f))).floor;
        CHECK(ids(shipped).size() == pieces + 2);
    }
}

TEST_CASE("a piece that does not exist is refused") {
    const auto floor = empty_floor();
    for (const auto kind : {PieceKind::station, PieceKind::mover, PieceKind::wall}) {
        const Piece none{kind, 0};
        check_refused(move_piece(floor, none, 0), EditRefusal::no_such_piece);
        check_refused(copy_piece(floor, none, 0), EditRefusal::no_such_piece);
        check_refused(turn_station(floor, none), EditRefusal::no_such_piece);
        check_refused(delete_piece(floor, none), EditRefusal::no_such_piece);
        CHECK_THROWS_AS(static_cast<void>(piece_id(floor, none)), std::out_of_range);
    }
}

TEST_CASE("a unit larger than the floor's cells is refused") {
    auto floor = empty_floor();
    floor.cell_size = {200, 200};
    floor.dimension = {1000, 1000};
    check_refused(place_unit(floor, Model::apm4550, 0), EditRefusal::too_large_for_cell);
    check_refused(place_unit(floor, Model::kuka, 0), EditRefusal::too_large_for_cell);
    floor.mover_max_extent = 155;
    static_cast<void>(done(place_unit(floor, Model::kuka, 0)));
    static_cast<void>(done(place_unit(floor, Model::apm4330, 0)));
}

TEST_CASE("a floor holds no more units than a blueprint file") {
    auto floor = empty_floor();
    for (int i = 0; i < 10000; ++i)
        floor.movers.push_back({"APM4220_" + std::to_string(i + 1), Model::apm4220, {0, 0}});
    check_refused(place_unit(floor, Model::apm4221, 24), EditRefusal::too_many_units);
    check_refused(copy_piece(floor, {PieceKind::mover, 0}, 24), EditRefusal::too_many_units);
    static_cast<void>(done(place_unit(floor, Model::kuka, 12)));
}

TEST_CASE("a piece off the grid stays put until it is moved") {
    auto floor = empty_floor();
    floor.movers.push_back({"APM4220_1", Model::apm4220, {400, 100}});
    floor.producers.push_back({"Kuka_1", Model::kuka, {610, 590}, {482, 722}, false});
    floor.zones.push_back({"wall_1", {960, 960}, {240, 240}});
    const auto opened = done(open_floor(floor)).floor;
    CHECK(opened == floor);
    CHECK(pieces_in(opened, 1) == std::vector<Piece>{{PieceKind::mover, 0}});
    CHECK(pieces_in(opened, 2) == std::vector<Piece>{{PieceKind::mover, 0}});
    check_refused(place_wall(opened, 2), EditRefusal::cell_occupied);
    const auto other = done(place_unit(opened, Model::apm4220, 20)).floor;
    CHECK(other.movers[0] == floor.movers[0]);
    CHECK(other.producers == floor.producers);
    const auto snapped = done(move_piece(other, {PieceKind::mover, 0}, 1)).floor;
    CHECK(snapped.movers[0].position == Vec2{303.5f, 63.5f});
    CHECK(pieces_in(snapped, 2).empty());
    const auto turned = done(turn_station(other, {PieceKind::station, 0})).floor;
    CHECK(turned.producers[0].position == Vec2{610, 590});
    CHECK(stop(turned) == Vec2{360, 600});
}

TEST_CASE("the piece that stands in a cell comes before one that reaches into it") {
    auto floor = empty_floor();
    floor.movers.push_back({"APM4220_1", Model::apm4220, {400, 60}});
    floor.movers.push_back({"APM4220_2", Model::apm4220, {520, 60}});
    CHECK(pieces_in(floor, 2) == std::vector<Piece>{{PieceKind::mover, 1}, {PieceKind::mover, 0}});
}

TEST_CASE("opening a floor keeps its units, its blocked cells and its walls for the simulation") {
    for (const auto &file : test::all_floors()) {
        CAPTURE(file.string());
        const auto floor = load_blueprint(file);
        const auto opened = done(open_floor(floor)).floor;
        CHECK(opened.movers == floor.movers);
        CHECK(opened.producers == floor.producers);
        CHECK(test::blocked_cells(opened) == test::blocked_cells(floor));
        for (const auto &zone : opened.zones)
            CHECK(zone.dimension == floor.cell_size);
        const detail::FloorPlan before(floor), after(opened);
        CHECK(after.border_boxes().size() == before.border_boxes().size());
        CHECK(after.junction_count() == before.junction_count());
        CHECK(after.corridor_count() == before.corridor_count());
        CHECK(done(open_floor(opened)).floor == opened);
        CHECK(parse_blueprint(format_blueprint(opened), "opened") == opened);
        Simulation original(floor, 7), copy(opened, 7);
        original.run();
        copy.run();
        for (int tick = 0; tick < 400; ++tick) {
            original.tick();
            copy.tick();
        }
        CHECK(copy.fingerprint() == original.fingerprint());
    }
}

TEST_CASE("a zone that covers part of a cell opens as the cells that the simulation blocks") {
    auto floor = empty_floor();
    floor.zones = {{"strip", {250, 0}, {300, 1200}}, {"strip", {300, 0}, {10, 10}}};
    const auto opened = done(open_floor(floor)).floor;
    CHECK(opened.zones.size() == test::blocked_cells(floor).size());
    CHECK(test::blocked_cells(opened) == test::blocked_cells(floor));
    CHECK(ids(opened).size() == opened.zones.size());
}

TEST_CASE("a floor of too many cells or that breaks a rule does not open") {
    auto floor = empty_floor(101, 100);
    check_refused(open_floor(floor), EditRefusal::floor_size);
    static_cast<void>(done(open_floor(empty_floor(100, 100))));
    floor.name.clear();
    CHECK_THROWS_AS(static_cast<void>(open_floor(floor)), std::runtime_error);
}

TEST_CASE("a larger floor keeps every piece where it is") {
    const auto floor = starting_floor("new");
    const auto larger = done(resize_floor(floor, 12, 9));
    CHECK(larger.removed.empty());
    CHECK(larger.floor.dimension == Vec2{2880, 2160});
    CHECK(larger.floor.movers == floor.movers);
    CHECK(larger.floor.producers == floor.producers);
    CHECK(done(resize_floor(larger.floor, 7, 5)).floor == floor);
}

TEST_CASE("pieces that fall off a smaller floor are removed and named") {
    auto floor = starting_floor("new");
    floor = done(place_wall(floor, at(floor, {1560, 600}))).floor;
    const auto smaller = done(resize_floor(floor, 4, 5));
    CHECK(smaller.removed == std::vector<std::string>{"APM4220_3", "wall_1", "Staubli_1", "Viper_1"});
    CHECK(smaller.floor.movers.size() == 2);
    CHECK(smaller.floor.producers.size() == 2);
    CHECK(smaller.floor.zones.empty());
}

TEST_CASE("a station whose stop falls off turns it, or goes when no side is free") {
    auto floor = done(place_unit(empty_floor(), Model::kuka, at(empty_floor(), middle))).floor;
    const auto turned = done(resize_floor(floor, 5, 3));
    CHECK(turned.removed.empty());
    CHECK(turned.floor.producers[0].position == middle);
    CHECK(stop(turned.floor) == Vec2{360, 600});
    for (const Vec2 cell : {Vec2{360, 600}, Vec2{840, 600}, Vec2{600, 360}})
        floor = done(place_wall(floor, at(floor, cell))).floor;
    const auto gone = done(resize_floor(floor, 5, 3));
    CHECK(gone.removed == std::vector<std::string>{"Kuka_1"});
    CHECK(gone.floor.producers.empty());
}

TEST_CASE("a station beside the floor stays while its stop and the file's limits allow it") {
    auto floor = done(place_unit(empty_floor(), Model::kuka, at(empty_floor(), middle))).floor;
    floor.producers[0].position = {1800, 600};
    const auto smaller = done(resize_floor(floor, 4, 4));
    CHECK(smaller.removed.empty());
    CHECK(smaller.floor.producers == floor.producers);
    const auto larger = done(resize_floor(floor, 8, 5));
    CHECK(larger.removed.empty());
    CHECK(larger.floor.producers == floor.producers);
    CHECK(test::blocked_cells(larger.floor) == std::vector<int>{at(larger.floor, {1800, 600})});
    CHECK(done(resize_floor(floor, 3, 5)).removed == std::vector<std::string>{"Kuka_1"});
    CHECK(done(resize_floor(floor, 5, 3)).removed == std::vector<std::string>{"Kuka_1"});
}

TEST_CASE("one row takes its columns up to the most cells in cells that are no whole number wide") {
    auto floor = empty_floor(1, 1);
    floor.mover_max_extent = 113;
    for (const float size : {166.7f, 199.9f}) {
        CAPTURE(size);
        floor.cell_size = floor.dimension = {size, size};
        for (int columns = 1; columns <= most_floor_cells; columns += 303) {
            CAPTURE(columns);
            const auto result = resize_floor(floor, columns, 1);
            REQUIRE(std::holds_alternative<Edit>(result));
            const auto &wide = std::get<Edit>(result).floor;
            REQUIRE(floor_cell(wide, {(float(columns) - 0.5f) * size, size / 2}) == columns - 1);
        }
    }
}

TEST_CASE("a floor keeps a strip beside its last whole cell when that side does not change") {
    auto floor = empty_floor();
    floor.dimension.x += 100;
    CHECK(done(resize_floor(floor, 5, 5)).floor == floor);
    CHECK(done(resize_floor(floor, 5, 6)).floor.dimension == Vec2{1300, 1440});
}

TEST_CASE("a floor size outside the limits is refused") {
    const auto floor = empty_floor();
    for (const auto &[columns, rows] :
         {std::pair{0, 5}, std::pair{5, 0}, std::pair{-1, -1}, std::pair{101, 100}, std::pair{2000000000, 2}})
        check_refused(resize_floor(floor, columns, rows), EditRefusal::floor_size);
    static_cast<void>(done(resize_floor(floor, 100, 100)));
    static_cast<void>(done(resize_floor(floor, 1, 1)));
}

TEST_CASE("the starting floor finishes orders") {
    const auto floor = starting_floor("new");
    CHECK(floor.name == "new");
    CHECK(floor.producers.size() == 4);
    CHECK_THROWS_AS(static_cast<void>(starting_floor("")), std::runtime_error);
    Simulation simulation(floor, 1);
    simulation.run();
    for (int tick = 0; tick < 200 * 120; ++tick)
        simulation.tick();
    CHECK(simulation.production().completed() >= 3);
}

TEST_CASE("a floor of uneven cells keeps its size when it opens and when its last cell is filled") {
    std::size_t uneven = 0;
    const auto check_cells = [&uneven](int columns, int rows, float side) {
        CAPTURE(side);
        auto floor = empty_floor(columns, rows);
        floor.cell_size = {side, side};
        floor.dimension = {float(double(columns) * side), float(double(rows) * side)};
        floor.mover_max_extent = std::min(side, 235.f);
        const auto last = columns * rows - 1;
        const Vec2 corner{side * float(columns - 2), side * float(rows - 2)};
        uneven += corner.x + 2 * side > floor.dimension.x || corner.y + 2 * side > floor.dimension.y;
        auto thick = floor;
        thick.zones.push_back({"block", corner, {side * 1.99f, side * 1.99f}});
        const auto opened = done(open_floor(thick)).floor;
        CHECK(opened.dimension == floor.dimension);
        CHECK(opened.zones.size() == 4);
        CHECK(test::blocked_cells(opened) == test::blocked_cells(thick));
        CHECK(done(open_floor(opened)).floor == opened);
        CHECK(done(place_wall(floor, last)).floor.dimension == floor.dimension);
        CHECK(done(place_unit(floor, Model::apm4220, last)).floor.dimension == floor.dimension);
        const auto beside = done(place_unit(floor, Model::kuka, last - 1)).floor;
        const auto turned = done(turn_station(beside, {PieceKind::station, 0})).floor;
        CHECK(beside.dimension == floor.dimension);
        CHECK(turned.dimension == floor.dimension);
    };
    for (int tenths = 2000; tenths < 3600; tenths += 37)
        check_cells(9, 8, float(tenths) / 10);
    for (const float side : {9999.9f, 9876.5f, 3333.3f})
        check_cells(1501, 2, side);
    CHECK(uneven > 0);
}
