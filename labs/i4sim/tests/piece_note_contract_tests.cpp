#include "i4sim/control/floor_draft.h"
#include "i4sim/control/piece_note.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/floor_changes.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace i4sim;

namespace {
const Vec2 half_mover = mover_spec(Model::apm4220).dimension / 2;
const PieceNote may_get{"No order now.", "It may still get an order of a piece you deleted.",
                        "It may still get an order of a piece you deleted.", false};

MoverDefinition mover(std::string id, Vec2 center) {
    return {std::move(id), Model::apm4220, center - half_mover};
}
ProducerDefinition kuka(std::string id, float x) {
    return {std::move(id), Model::kuka, {x, 100}, Vec2{x, 300} - Vec2{155, 155} / 2, false};
}
Blueprint hall() {
    Blueprint floor;
    floor.name = "hall";
    floor.dimension = {2400, 1200};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.movers = {mover("APM4220_1", {300, 700}), mover("APM4220_2", {700, 700})};
    floor.producers = {kuka("Kuka_1", 500), kuka("Kuka_2", 2100)};
    return floor;
}
Simulation one_order_at(const Blueprint &floor, std::size_t station) {
    Simulation run(floor, 7);
    run.set_workload(false);
    run.run();
    const auto switch_others = [&] {
        for (std::size_t i = 0; i < floor.producers.size(); ++i)
            if (i != station)
                run.toggle_producer(i);
    };
    switch_others();
    run.add_product(ProductKind::trimmer);
    for (int i = 0; i < 5; ++i)
        run.tick();
    switch_others();
    REQUIRE(run.production().products().front().producer == station);
    REQUIRE(run.production().products().front().mover.has_value());
    return run;
}
void edit(FloorDraft &draft, const Simulation &run) {
    draft.edit_run(std::make_shared<const Simulation>(run));
}
void select(FloorDraft &draft, PieceKind kind, const std::string &id) {
    const auto &floor = draft.recorded();
    const auto count = kind == PieceKind::mover ? floor.movers.size() : floor.producers.size();
    for (std::size_t i = 0; i < count; ++i)
        if (piece_id(floor, {kind, i}) == id) {
            draft.select(Piece{kind, i});
            return;
        }
    FAIL("no piece " << id);
}
std::optional<PieceNote> note_of(FloorDraft &draft, PieceKind kind, const std::string &id) {
    select(draft, kind, id);
    return piece_note(draft);
}
void remove(FloorDraft &draft, PieceKind kind, const std::string &id) {
    select(draft, kind, id);
    draft.remove();
    REQUIRE(draft.message().empty());
}
void place(FloorDraft &draft, FloorTool tool, Vec2 at, const std::string &expected) {
    draft.select(std::nullopt);
    draft.choose(std::nullopt);
    draft.choose(tool);
    draft.press(at);
    draft.release();
    REQUIRE(draft.selected().has_value());
    REQUIRE(piece_id(draft.recorded(), *draft.selected()) == expected);
}
std::string carrier_of(const Simulation &run) {
    return run.fleet().movers[*run.production().products().front().mover].definition.id;
}
std::string idle_of(const Simulation &run) {
    return carrier_of(run) == "APM4220_1" ? "APM4220_2" : "APM4220_1";
}
const std::string new_station = "Takes over from the deleted station.";
const std::string new_mover = "Takes over from the deleted mover.";
}

TEST_CASE("orders that go to two stations never read as going to one, however alike their names") {
    const std::string north = "Assembly_line_north_Kuka_1", south = "Assembly_line_south_Kuka_1";
    const auto two =
        note_about({PieceKind::station,
                    {{1, OrderNext::goes_to_station, north}, {2, OrderNext::goes_to_station, south}}});
    CAPTURE(two.detail);
    CHECK(two.detail.find("both go to Assembly") == std::string::npos);
    const auto three = note_about({PieceKind::station,
                                   {{1, OrderNext::goes_to_station, north},
                                    {2, OrderNext::goes_to_station, south},
                                    {3, OrderNext::waits_for_repair, ""}}});
    CAPTURE(three.detail);
    CHECK(three.detail.find("2 go to Assembly") == std::string::npos);
}

TEST_CASE("four orders for four stations are counted together, without a part for waiting") {
    const auto note = note_about({PieceKind::station,
                                  {{1, OrderNext::goes_to_station, "Kuka_2"},
                                   {2, OrderNext::goes_to_station, "Kuka_3"},
                                   {3, OrderNext::goes_to_station, "Kuka_4"},
                                   {4, OrderNext::goes_to_station, "Kuka_5"}}});
    CHECK(note.title == "Busy with 4 orders.");
    CHECK(note.detail == "Delete it and all 4 go to other stations.");
}

TEST_CASE("a name is shortened from 19 characters on, to its first 10 and its last 5") {
    CHECK(short_name("").empty());
    CHECK(short_name("ABCDEFGHIJKLMNOPQR") == "ABCDEFGHIJKLMNOPQR");
    CHECK(short_name("ABCDEFGHIJKLMNOPQRS") == "ABCDEFGHIJ...OPQRS");
}

TEST_CASE("a new piece keeps saying that it takes over while you drag, turn, UNDO and REDO") {
    const auto run = one_order_at(hall(), 0);
    FloorDraft draft(test::draft_of(run));
    edit(draft, run);
    remove(draft, PieceKind::station, "Kuka_1");
    place(draft, FloorTool::kuka, {1500, 1100}, "Kuka_1");
    REQUIRE(piece_note(draft)->title == new_station);
    draft.press({1500, 1100});
    draft.drag({1500, 700});
    CHECK(piece_note(draft)->title == new_station);
    draft.release();
    REQUIRE(draft.message().empty());
    CHECK(piece_note(draft)->title == new_station);
    draft.turn();
    REQUIRE(draft.message().empty());
    CHECK(piece_note(draft)->title == new_station);
    while (draft.can_undo())
        draft.undo();
    CHECK(note_of(draft, PieceKind::station, "Kuka_1")->title == "Busy with an order.");
    while (draft.can_redo())
        draft.redo();
    CHECK(note_of(draft, PieceKind::station, "Kuka_1")->title == new_station);
}

TEST_CASE("a copy that gets the deleted piece's name takes over, and no free piece waits for the order") {
    const auto run = one_order_at(hall(), 0);
    FloorDraft draft(test::draft_of(run));
    edit(draft, run);
    remove(draft, PieceKind::station, "Kuka_1");
    REQUIRE(note_of(draft, PieceKind::station, "Kuka_2") == may_get);
    draft.copy();
    REQUIRE(piece_id(draft.recorded(), draft.selected().value()) == "Kuka_1");
    const auto note = piece_note(draft).value();
    CHECK(note.title == new_station);
    CHECK(note.detail ==
          "Same name, so it gets the order and the counts. Delete it and the order goes to Kuka_2.");
    CHECK_FALSE(note_of(draft, PieceKind::station, "Kuka_2").has_value());
    CHECK_FALSE(note_of(draft, PieceKind::mover, idle_of(run)).has_value());
}

TEST_CASE("a smaller floor that drops a busy station counts as deleting it") {
    const auto run = one_order_at(hall(), 1);
    FloorDraft draft(test::draft_of(run));
    edit(draft, run);
    select(draft, PieceKind::station, "Kuka_1");
    CHECK_FALSE(piece_note(draft).has_value());
    draft.resize({9, 6});
    REQUIRE(draft.recorded().producers.size() == 1);
    CHECK(piece_note(draft) == may_get);
    draft.undo();
    CHECK_FALSE(piece_note(draft).has_value());
}

TEST_CASE("a station whose order lost its mover says that the next free mover takes it") {
    const auto run = one_order_at(hall(), 0);
    FloorDraft draft(test::draft_of(run));
    edit(draft, run);
    remove(draft, PieceKind::mover, carrier_of(run));
    const auto note = note_of(draft, PieceKind::station, "Kuka_1").value();
    CHECK(note.title == "Busy with an order.");
    CHECK(note.detail == "Delete it and the order goes to the next free mover.");
    remove(draft, PieceKind::station, "Kuka_1");
    auto after = changed_floor(run, draft.recorded());
    after.run();
    for (int i = 0; i < 2000 && !after.production().products().front().mover; ++i)
        after.tick();
    const auto &order = after.production().products().front();
    REQUIRE(order.mover.has_value());
    CHECK(after.fleet().movers[*order.mover].definition.id == idle_of(run));
}

TEST_CASE("a piece placed before EDIT is the run's own, also after deleting it and UNDO") {
    FloorDraft draft(test::draft_of(Simulation(hall(), 7)));
    remove(draft, PieceKind::mover, "APM4220_2");
    place(draft, FloorTool::mover, {1100, 700}, "APM4220_2");
    const auto run = one_order_at(draft.recorded(), 0);
    edit(draft, run);
    const auto title = [&](const std::string &id) {
        const auto note = note_of(draft, PieceKind::mover, id);
        return note ? note->title : std::string{};
    };
    const std::string expected = carrier_of(run) == "APM4220_2" ? "Carries an order." : "";
    CHECK(title("APM4220_2") == expected);
    remove(draft, PieceKind::mover, "APM4220_2");
    draft.undo();
    CHECK(title("APM4220_2") == expected);
    remove(draft, PieceKind::mover, "APM4220_2");
    place(draft, FloorTool::mover, {2300, 1100}, "APM4220_2");
    CHECK(title("APM4220_2") == new_mover);
}

TEST_CASE("UNDO after CONTINUE brings a deleted station back without orders of the run") {
    const auto run = one_order_at(hall(), 0);
    FloorDraft draft(test::draft_of(run));
    edit(draft, run);
    remove(draft, PieceKind::station, "Kuka_1");
    auto after = changed_floor(run, draft.recorded());
    after.run();
    for (int i = 0; i < 5; ++i)
        after.tick();
    edit(draft, after);
    CHECK(note_of(draft, PieceKind::station, "Kuka_2")->title == "Busy with an order.");
    draft.undo();
    CHECK_FALSE(note_of(draft, PieceKind::station, "Kuka_1").has_value());
    CHECK(note_of(draft, PieceKind::station, "Kuka_2")->detail == "Delete it and the order goes to Kuka_1.");
}
