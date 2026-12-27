#include "i4sim/control/floor_draft.h"
#include "i4sim/control/piece_note.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/floor_changes.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace i4sim;

namespace {
MoverDefinition mover(std::string id, Vec2 center) {
    return {std::move(id), Model::apm4220, center - mover_spec(Model::apm4220).dimension / 2};
}
ProducerDefinition kuka(std::string id, float x) {
    return {std::move(id), Model::kuka, {x, 100}, Vec2{x, 300} - Vec2{155, 155} / 2, false};
}
Blueprint workshop() {
    Blueprint floor;
    floor.name = "workshop";
    floor.dimension = {2400, 1200};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.movers = {mover("APM4220_1", {300, 700}), mover("APM4220_2", {700, 700})};
    floor.producers = {kuka("KUKA_1", 500), kuka("KUKA_2", 2100)};
    return floor;
}
void tick(Simulation &run, int ticks) {
    for (int i = 0; i < ticks; ++i)
        run.tick();
}
Simulation busy(const Blueprint &floor, int orders, bool all_at_first = false) {
    Simulation run(floor, 7);
    run.set_workload(false);
    run.run();
    const auto switch_others = [&] {
        for (std::size_t i = 1; all_at_first && i < floor.producers.size(); ++i)
            run.toggle_producer(i);
    };
    switch_others();
    for (int i = 0; i < orders; ++i)
        run.add_product(ProductKind::trimmer);
    tick(run, 5);
    switch_others();
    return run;
}
FloorDraft paused(const Simulation &run) {
    FloorDraft draft(test::draft_of(run));
    draft.edit_run(std::make_shared<const Simulation>(run));
    return draft;
}
void select(FloorDraft &draft, const std::string &id) {
    const auto &floor = draft.recorded();
    draft.select(std::nullopt);
    for (std::size_t i = 0; i < floor.movers.size(); ++i)
        if (floor.movers[i].id == id)
            draft.select(Piece{PieceKind::mover, i});
    for (std::size_t i = 0; i < floor.producers.size(); ++i)
        if (floor.producers[i].id == id)
            draft.select(Piece{PieceKind::station, i});
    REQUIRE(draft.selected().has_value());
}
std::optional<PieceNote> note_of(FloorDraft &draft, const std::string &id) {
    select(draft, id);
    return piece_note(draft);
}
void remove(FloorDraft &draft, const std::string &id) {
    select(draft, id);
    draft.remove();
    REQUIRE(draft.message().empty());
}
void place(FloorDraft &draft, FloorTool tool, Vec2 at, const std::string &expected) {
    draft.select(std::nullopt);
    if (draft.tool() != tool)
        draft.choose(tool);
    draft.press(at);
    draft.release();
    REQUIRE(draft.selected().has_value());
    REQUIRE(piece_id(draft.recorded(), *draft.selected()) == expected);
}
std::size_t carrier(const Simulation &run, std::uint64_t id = 1) {
    return *std::ranges::find(run.production().products(), id, &Product::id)->mover;
}
std::string name_of(const Simulation &run, std::size_t mover) {
    return run.fleet().movers[mover].definition.id;
}
}

TEST_CASE("the card of a station says how many orders it has and where they go when you delete it") {
    auto one = paused(busy(workshop(), 1, true));
    CHECK(note_of(one, "KUKA_1") == PieceNote{"Busy with an order.",
                                              "Delete it and the order goes to KUKA_2.",
                                              "Delete it and the order goes to KUKA_2."});
    auto two = paused(busy(workshop(), 2, true));
    const auto note = note_of(two, "KUKA_1").value();
    CHECK(note.title == "Busy with 2 orders.");
    CHECK(note.detail == "Delete it and both go to KUKA_2.");
    CHECK(note.warns);
}

TEST_CASE("three orders with one answer read as all 3") {
    auto floor = workshop();
    floor.producer_max_queue = 3;
    floor.movers.push_back(mover("APM4220_3", {1100, 700}));
    auto draft = paused(busy(floor, 3, true));
    const auto note = note_of(draft, "KUKA_1").value();
    CHECK(note.title == "Busy with 3 orders.");
    CHECK(note.detail == "Delete it and all 3 go to KUKA_2.");
}

TEST_CASE("orders with different answers each get their part, and a shorter line where there is no room") {
    auto floor = workshop();
    floor.producers.push_back(kuka("KUKA_3", 1700));
    floor.producer_max_queue = 3;
    floor.movers.push_back(mover("APM4220_3", {1100, 700}));
    auto run = busy(floor, 3, true);
    run.toggle_mover(carrier(run, 3));
    auto draft = paused(run);
    const auto note = note_of(draft, "KUKA_1").value();
    CHECK(note.title == "Busy with 3 orders.");
    CHECK(note.detail ==
          "Delete it: 1 goes to KUKA_3, 1 goes to KUKA_2, 1 waits until its mover is repaired.");
    CHECK(note.shorter == "Delete it: 2 go to other stations, 1 waits.");
}

TEST_CASE("an order without a place at another station waits until one can take it") {
    auto floor = workshop();
    auto run = busy(floor, 1, true);
    run.toggle_producer(1);
    auto draft = paused(run);
    CHECK(note_of(draft, "KUKA_1")->detail == "Delete it and the order waits until a station can take it.");
    CHECK(note_of(draft, name_of(run, carrier(run)))->detail == "Delete it and another mover takes it over.");
    auto both = busy(floor, 2, true);
    both.toggle_producer(1);
    auto more = paused(both);
    CHECK(note_of(more, "KUKA_1")->detail == "Delete it and both wait until a station can take them.");
}

TEST_CASE("the last station that can do the step makes its orders wait for a new one") {
    auto floor = workshop();
    floor.producers.pop_back();
    auto draft = paused(busy(floor, 1));
    CHECK(note_of(draft, "KUKA_1")->detail ==
          "Delete it and the order waits until you add a station for it.");
    auto two = paused(busy(floor, 2));
    CHECK(note_of(two, "KUKA_1")->detail == "Delete it and both wait until you add a station for them.");
}

TEST_CASE("an order whose mover finds no way to another station waits for a way") {
    auto draft = paused(busy(workshop(), 1, true));
    draft.choose(FloorTool::wall);
    for (const float y : {100.f, 300.f, 500.f, 700.f, 900.f, 1100.f}) {
        draft.press({1300, y});
        draft.release();
    }
    REQUIRE(draft.recorded().zones.size() == 6);
    CHECK(note_of(draft, "KUKA_1")->detail ==
          "Delete it and the order waits until there is a way to a station.");
}

TEST_CASE("an order on a failed mover waits for the repair") {
    auto run = busy(workshop(), 1, true);
    run.toggle_mover(carrier(run));
    auto draft = paused(run);
    CHECK(note_of(draft, "KUKA_1")->detail == "Delete it and the order waits until its mover is repaired.");
}

TEST_CASE("a mover says whether it carries an order and what becomes of it") {
    auto run = busy(workshop(), 1);
    const auto carries = carrier(run), other = 1 - carries;
    auto draft = paused(run);
    CHECK(note_of(draft, name_of(run, carries)) == PieceNote{"Carries an order.",
                                                             "Delete it and another mover takes it over.",
                                                             "Delete it and another mover takes it over."});
    CHECK_FALSE(note_of(draft, name_of(run, other)).has_value());
    run.toggle_mover(other);
    auto alone = paused(run);
    CHECK(note_of(alone, name_of(run, carries))->detail ==
          "Delete it and the order waits until there is a mover that works.");
}

TEST_CASE("without a run, a choice or an order at the piece the card stays as it was") {
    const auto run = busy(workshop(), 1, true);
    auto draft = paused(run);
    CHECK_FALSE(piece_note(draft).has_value());
    CHECK_FALSE(note_of(draft, "KUKA_2").has_value());
    draft.choose(FloorTool::wall);
    draft.press({1300, 1100});
    draft.release();
    REQUIRE(draft.selected()->kind == PieceKind::wall);
    CHECK_FALSE(piece_note(draft).has_value());
    remove(draft, "KUKA_1");
    draft.select(Piece{PieceKind::wall, 0});
    CHECK_FALSE(piece_note(draft).has_value());
    draft.leave_run();
    CHECK_FALSE(note_of(draft, "KUKA_2").has_value());
}

TEST_CASE("after you deleted a busy piece, a free one says that an order may still come") {
    const auto run = busy(workshop(), 1, true);
    const PieceNote free{"No order now.", "It may still get an order of a piece you deleted.",
                         "It may still get an order of a piece you deleted.", false};
    const auto idle = name_of(run, 1 - carrier(run));
    auto draft = paused(run);
    remove(draft, idle);
    CHECK_FALSE(note_of(draft, "KUKA_2").has_value());
    draft.undo();
    remove(draft, "KUKA_1");
    CHECK(note_of(draft, "KUKA_2") == free);
    CHECK(note_of(draft, idle) == free);
    draft.undo();
    CHECK_FALSE(note_of(draft, "KUKA_2").has_value());
    remove(draft, name_of(run, carrier(run)));
    CHECK(note_of(draft, "KUKA_2") == free);
}

TEST_CASE("a new mover under a deleted mover's name says what it takes over") {
    auto run = busy(workshop(), 1);
    const auto carries = carrier(run), other = 1 - carries;
    const Vec2 corner{2300, 1100};
    const std::string title = "Takes over from the deleted mover.";
    auto draft = paused(run);
    remove(draft, name_of(run, carries));
    place(draft, FloorTool::mover, corner, name_of(run, carries));
    auto note = piece_note(draft).value();
    CHECK(note.title == title);
    CHECK(note.detail ==
          "Same name, so it gets the order and the counts. Delete it and another mover takes it over.");
    const auto after = changed_floor(run, draft.recorded());
    CHECK(name_of(after, carrier(after)) == name_of(run, carries));

    draft.undo();
    draft.undo();
    CHECK(note_of(draft, name_of(run, carries))->title == "Carries an order.");
    remove(draft, name_of(run, other));
    place(draft, FloorTool::mover, corner, name_of(run, other));
    note = piece_note(draft).value();
    CHECK(note.title == title);
    CHECK(note.detail == "Same name, so it gets the counts.");
    draft.copy();
    CHECK(piece_id(draft.recorded(), *draft.selected()) == "APM4220_3");
    CHECK_FALSE(piece_note(draft).has_value());
}

TEST_CASE("a new mover under the name of one that had failed has failed too") {
    auto run = busy(workshop(), 1);
    const auto carries = carrier(run), other = 1 - carries;
    for (const std::size_t failed : {carries, other}) {
        CAPTURE(failed == carries);
        run.toggle_mover(failed);
        auto draft = paused(run);
        remove(draft, name_of(run, failed));
        place(draft, FloorTool::mover, {2300, 1100}, name_of(run, failed));
        CHECK(piece_note(draft)->detail ==
              (failed == carries ? "Same name, so it gets the order and the counts. It has failed too. "
                                   "Delete it and another mover takes it over."
                                 : "Same name, so it gets the counts. It has failed too."));
        const auto after = changed_floor(run, draft.recorded());
        const auto &movers = after.fleet().movers;
        CHECK(std::ranges::any_of(movers, [&](const Mover &mover) {
            return mover.definition.id == name_of(run, failed) && mover.operator_held;
        }));
        run.toggle_mover(failed);
    }
}

TEST_CASE("a new station under a deleted station's name says what it takes over") {
    auto floor = workshop();
    floor.producers[0].id = "Kuka_1";
    auto run = busy(floor, 2, true);
    run.toggle_producer(0);
    auto draft = paused(run);
    remove(draft, "Kuka_1");
    place(draft, FloorTool::kuka, {1500, 1100}, "Kuka_1");
    const auto note = piece_note(draft).value();
    CHECK(note.title == "Takes over from the deleted station.");
    CHECK(note.detail == "Same name, so it gets the orders and the counts. It is stopped too. "
                         "Delete it and both go to KUKA_2.");
    const auto after = changed_floor(run, draft.recorded());
    const auto &stations = after.production().producers();
    CHECK(std::ranges::any_of(stations, [](const Producer &station) {
        return station.definition.id == "Kuka_1" && station.blocked;
    }));
}

TEST_CASE("a dragged piece is no new one, and a replaced one is the run's own after the next pause") {
    const auto run = busy(workshop(), 1);
    const auto carries = name_of(run, carrier(run));
    auto draft = paused(run);
    select(draft, carries);
    const auto from =
        draft.standing().movers[carrier(run)].position + mover_spec(Model::apm4220).dimension / 2;
    draft.press(from);
    draft.drag({2300, 1100});
    draft.release();
    REQUIRE(draft.message().empty());
    CHECK(piece_note(draft)->title == "Carries an order.");
    draft.undo();
    remove(draft, carries);
    place(draft, FloorTool::mover, {2300, 1100}, carries);
    REQUIRE(piece_note(draft)->title == "Takes over from the deleted mover.");
    draft.edit_run(std::make_shared<const Simulation>(changed_floor(run, draft.recorded())));
    CHECK(piece_note(draft)->title == "Carries an order.");
}

TEST_CASE("every answer of the forecast has its own words, for one order and for more") {
    std::set<std::string> lines;
    for (const auto next : {OrderNext::goes_to_station, OrderNext::waits_for_station, OrderNext::no_station,
                            OrderNext::no_station_in_reach, OrderNext::waits_for_repair,
                            OrderNext::makes_way_first, OrderNext::next_free_mover, OrderNext::no_mover})
        for (const std::size_t count : {1u, 2u, 3u}) {
            const std::vector<OrderForecast> orders(count, {1, next, "KUKA_2"});
            const auto note = note_about({PieceKind::station, orders});
            CAPTURE(note.detail);
            CHECK(lines.insert(note.detail).second);
            CHECK(note.detail == note.shorter);
            CHECK(note.detail.starts_with(count == 1   ? "Delete it and the order "
                                          : count == 2 ? "Delete it and both "
                                                       : "Delete it and all 3 "));
        }
    CHECK(note_about({PieceKind::station, {{1, OrderNext::makes_way_first, ""}}}).detail ==
          "Delete it and the order goes on once its mover has made way.");
    CHECK(note_about({PieceKind::station, {{1, OrderNext::next_free_mover, ""}}}).detail ==
          "Delete it and the order goes to the next free mover.");
}

TEST_CASE("more than three different answers become two numbers") {
    const auto note = note_about({PieceKind::station,
                                  {{1, OrderNext::goes_to_station, "KUKA_2"},
                                   {2, OrderNext::goes_to_station, "KUKA_3"},
                                   {3, OrderNext::waits_for_repair, ""},
                                   {4, OrderNext::makes_way_first, ""},
                                   {5, OrderNext::goes_to_station, "KUKA_2"}}});
    CHECK(note.title == "Busy with 5 orders.");
    CHECK(note.detail == "Delete it: 3 go to other stations, 2 wait.");
}

TEST_CASE("a long name of a station keeps its start and its end") {
    CHECK(short_name("KUKA_2") == "KUKA_2");
    CHECK(short_name(std::string(18, 'W')) == std::string(18, 'W'));
    CHECK(short_name("ASSEMBLY_LINE_NORTH_12") == "ASSEMBLY_L...TH_12");
    std::string umlauts;
    for (int i = 0; i < 100; ++i)
        umlauts += "\xC3\xBC";
    CHECK(short_name(umlauts) == umlauts.substr(0, 20) + "..." + umlauts.substr(0, 10));
    auto floor = workshop();
    floor.producers[1].id = std::string(98, 'W') + "_2";
    auto draft = paused(busy(floor, 1, true));
    CHECK(note_of(draft, "KUKA_1")->detail == "Delete it and the order goes to WWWWWWWWWW...WWW_2.");
}

TEST_CASE("stations whose shortened names are alike are counted without a name") {
    const std::string north = "Assembly_line_north_Kuka_1", south = "Assembly_line_south_Kuka_1";
    const auto words = [](const std::vector<OrderForecast> &orders, std::vector<std::string> stations = {}) {
        return note_about({PieceKind::station, orders, false, false, std::move(stations)}).detail;
    };
    const OrderForecast to_north{1, OrderNext::goes_to_station, north},
        to_south{2, OrderNext::goes_to_station, south}, to_kuka{3, OrderNext::goes_to_station, "Kuka_2"};
    CHECK(words({to_north, to_south}) == "Delete it and both go to other stations.");
    CHECK(words({to_north, to_south, to_kuka}) == "Delete it: 2 go to other stations, 1 goes to Kuka_2.");
    CHECK(words({to_north}, {north, "Kuka_2"}) == "Delete it and the order goes to Assembly_l...uka_1.");
    CHECK(words({to_north}, {north, south}) == "Delete it and the order goes to another station.");
    CHECK(words({to_north, to_north}, {north, south}) == "Delete it and both go to another station.");
    CHECK(words({to_kuka}, {north, south, "Kuka_2"}) == "Delete it and the order goes to Kuka_2.");
}

TEST_CASE("the card never sends an order to a name that also reads as the deleted station") {
    auto floor = workshop();
    floor.producers[0].id = "Assembly_line_north_Kuka_1";
    floor.producers[1].id = "Assembly_line_south_Kuka_1";
    auto draft = paused(busy(floor, 1, true));
    CHECK(note_of(draft, floor.producers[0].id)->detail ==
          "Delete it and the order goes to another station.");
}

TEST_CASE("the shorter text does not count an order for the next free mover as waiting") {
    const OrderForecast go{1, OrderNext::goes_to_station, "Assembly_line_12"},
        mover{2, OrderNext::next_free_mover, ""}, wait{3, OrderNext::waits_for_repair, ""};
    const auto three = note_about({PieceKind::station, {go, mover, wait}});
    CHECK(three.shorter == "Delete it: 1 goes to another station, 1 goes to a mover, 1 waits.");
    const auto alone = note_about({PieceKind::station, {mover}, true});
    CHECK(alone.shorter.ends_with("Delete it and the order goes to a mover."));
    const auto many =
        note_about({PieceKind::station, {go, mover, mover, wait, {4, OrderNext::no_station, ""}}});
    CHECK(many.detail == "Delete it: 1 goes to another station, 2 go to movers, 2 wait.");
}

TEST_CASE("the shorter text says other stations only for more than one, and is never the longer") {
    const OrderForecast go{1, OrderNext::goes_to_station, "Kuka_2"}, wait{2, OrderNext::waits_for_repair, ""},
        mover{3, OrderNext::next_free_mover, ""};
    CHECK(note_about({PieceKind::station, {go, go, wait}}).shorter ==
          "Delete it: 2 go to another station, 1 waits.");
    const auto note = note_about({PieceKind::station, {go, mover}});
    CHECK(note.detail == "Delete it: 1 goes to Kuka_2, 1 goes to the next free mover.");
    CHECK(note.shorter == "Delete it: 1 goes to another station, 1 goes to a mover.");
    const auto brief = note_about({PieceKind::station, {go, {4, OrderNext::goes_to_station, "Kuka_3"}, go}});
    CHECK(brief.shorter == "Delete it and all 3 go to other stations.");
    CHECK(note_about({PieceKind::station, {go}, true}).shorter ==
          "It gets the order and the counts. Delete it and the order goes to Kuka_2.");
}
