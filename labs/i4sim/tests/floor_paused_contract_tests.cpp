#include "i4sim/control/floor_draft.h"
#include "i4sim/simulation/deletion_forecast.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/floor_changes.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace i4sim;

namespace {
const std::string there_now = "A mover is there now.", still_there = "A mover is still there.";

Blueprint hall(int columns = 12, int rows = 6) {
    Blueprint floor;
    floor.name = "hall";
    floor.dimension = {200.0f * float(columns), 200.0f * float(rows)};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    return floor;
}
Vec2 middle(int column, int row) {
    return {200.0f * float(column) + 100, 200.0f * float(row) + 100};
}
MoverDefinition small_mover(std::string id, Vec2 center) {
    return {std::move(id), Model::apm4220, center - mover_spec(Model::apm4220).dimension / 2};
}
Simulation idle_run(const Blueprint &floor) {
    Simulation run(floor, 7);
    run.set_workload(false);
    run.run();
    return run;
}
void send(Simulation &run, std::size_t mover, Vec2 goal) {
    REQUIRE(run.move_to(mover, goal));
    for (int i = 0; i < 3000 && run.fleet().movers[mover].moving(); ++i)
        run.tick();
    REQUIRE(kinetra::distance(run.fleet().movers[mover].body.position, goal) < 2);
}
FloorDraft paused(const Simulation &run) {
    FloorDraft draft(test::draft_of(run));
    draft.edit_run(std::make_shared<const Simulation>(run));
    return draft;
}
Simulation go_on(FloorDraft &draft) {
    auto run = changed_floor(*draft.run(), draft.recorded());
    draft.edit_run(std::make_shared<const Simulation>(run));
    return run;
}
void tap(FloorDraft &draft, Vec2 at) {
    draft.press(at);
    draft.release();
}
void put(FloorDraft &draft, FloorTool tool, Vec2 at) {
    draft.select(std::nullopt);
    if (draft.tool() != tool)
        draft.choose(tool);
    tap(draft, at);
}
void drag(FloorDraft &draft, Vec2 from, Vec2 to) {
    draft.press(from);
    draft.drag(to);
    draft.release();
}
std::string selected_name(const FloorDraft &draft) {
    return draft.selected() ? piece_id(draft.recorded(), *draft.selected()) : std::string();
}
Vec2 place_of(const Simulation &run, const std::string &id) {
    for (const auto &mover : run.fleet().movers)
        if (mover.definition.id == id)
            return mover.body.position;
    FAIL("no mover " << id);
    return {};
}
Vec2 shown_place(const FloorDraft &draft, const std::string &id) {
    const auto floor = draft.standing();
    for (const auto &mover : floor.movers)
        if (mover.id == id)
            return mover.position + mover_spec(mover.model).dimension / 2;
    FAIL("no mover " << id);
    return {};
}
bool near(Vec2 a, Vec2 b) {
    return kinetra::distance(a, b) < 0.01f;
}
Simulation between_two_cells() {
    auto floor = hall();
    floor.movers = {small_mover("between", middle(1, 1))};
    auto run = idle_run(floor);
    send(run, 0, {1000, 700});
    return run;
}
Simulation two_in_one_cell() {
    auto floor = hall();
    floor.movers = {small_mover("left", middle(1, 1)), small_mover("right", middle(9, 4))};
    auto run = idle_run(floor);
    send(run, 0, {900, 700});
    send(run, 1, {1040, 700});
    return run;
}
}

TEST_CASE("a mover between two cells keeps both free of walls, and no cell more than those and its parking") {
    const auto run = between_two_cells();
    for (int row = 0; row < 6; ++row)
        for (int column = 0; column < 12; ++column) {
            CAPTURE(column);
            CAPTURE(row);
            const bool touched = row == 3 && (column == 4 || column == 5);
            const bool parking = row == 1 && column == 1;
            auto draft = paused(run);
            put(draft, FloorTool::wall, middle(column, row));
            CHECK(draft.recorded().zones.size() == (touched || parking ? 0 : 1));
            auto walled = hall();
            walled.movers = run.blueprint().movers;
            walled.zones = {{"wall", {200.0f * float(column), 200.0f * float(row)}, {200, 200}}};
            const auto refusal = change_refusal(run, walled);
            REQUIRE(refusal.has_value() == (touched || parking));
            if (refusal)
                CHECK(*refusal ==
                      ChangeRefusal{touched ? FloorConflict::mover_there : FloorConflict::mover_parks,
                                    "between"});
        }
}

TEST_CASE("a mover is not in its own way: it goes to the middle of a cell it stands half in") {
    const auto run = between_two_cells();
    for (const bool to_the_right : {false, true}) {
        CAPTURE(to_the_right);
        const Vec2 from{to_the_right ? 980.0f : 1020.0f, 700}, to = middle(to_the_right ? 5 : 4, 3);
        auto draft = paused(run);
        drag(draft, from, to);
        CHECK(draft.message().empty());
        CHECK(near(place_of(go_on(draft), "between"), to));
    }
}

TEST_CASE("a mover that stands at home can be dragged out and back again") {
    auto floor = hall();
    floor.movers = {small_mover("home", middle(1, 1))};
    auto draft = paused(idle_run(floor));
    drag(draft, middle(1, 1), middle(4, 3));
    CHECK(near(shown_place(draft, "home"), middle(4, 3)));
    drag(draft, middle(4, 3), middle(1, 1));
    CHECK(draft.message().empty());
    CHECK(draft.recorded().movers == floor.movers);
    CHECK(near(place_of(go_on(draft), "home"), middle(1, 1)));
}

TEST_CASE("the mover under the pointer is taken, also when the chosen one stands half in that cell") {
    const auto run = two_in_one_cell();
    SUBCASE("a drag moves the mover it began on") {
        auto draft = paused(run);
        draft.select(Piece{PieceKind::mover, 1});
        drag(draft, {900, 700}, middle(4, 0));
        CHECK(selected_name(draft) == "left");
        CHECK(near(shown_place(draft, "left"), middle(4, 0)));
        CHECK(near(shown_place(draft, "right"), place_of(run, "right")));
    }
    SUBCASE("a tap chooses the mover it is on") {
        auto draft = paused(run);
        tap(draft, {992, 700});
        CHECK(selected_name(draft) == "right");
    }
}

TEST_CASE("the empty parking place of a mover that is away chooses and drags nothing") {
    auto floor = hall();
    floor.movers = {small_mover("away", middle(1, 1))};
    auto run = idle_run(floor);
    send(run, 0, middle(7, 4));
    auto draft = paused(run);
    tap(draft, middle(1, 1));
    CHECK_FALSE(draft.selected());
    drag(draft, middle(1, 1), middle(3, 3));
    CHECK(draft.recorded().movers == floor.movers);
    CHECK_FALSE(draft.can_undo());
}

TEST_CASE(
    "a deleted mover leaves both its place and its parking free, and UNDO brings it back where it was") {
    auto floor = hall();
    floor.movers = {small_mover("away", middle(1, 1)), small_mover("other", middle(9, 1))};
    auto run = idle_run(floor);
    send(run, 0, middle(7, 4));
    auto draft = paused(run);
    tap(draft, middle(7, 4));
    draft.remove();
    put(draft, FloorTool::wall, middle(1, 1));
    put(draft, FloorTool::wall, middle(7, 4));
    REQUIRE(draft.recorded().zones.size() == 2);
    CHECK(changed_floor(run, draft.recorded()).fleet().movers.size() == 1);
    for (int i = 0; i < 3; ++i)
        draft.undo();
    CHECK(draft.recorded() == test::draft_of(run));
    CHECK(near(shown_place(draft, "away"), middle(7, 4)));
    CHECK(near(place_of(go_on(draft), "away"), middle(7, 4)));
}

TEST_CASE("a floor that loses columns is a smaller floor, also when it wins rows") {
    auto floor = hall();
    floor.movers = {small_mover("stays", middle(1, 1)), small_mover("edge", middle(10, 1))};
    auto draft = paused(idle_run(floor));
    const auto before = draft.recorded();
    draft.resize({9, 8});
    CHECK(draft.message() == still_there);
    CHECK(draft.recorded() == before);
    draft.resize({11, 8});
    CHECK(floor_size(draft.recorded()) == FloorSize{11, 8});
    CHECK(draft.recorded().movers.size() == 2);
    draft.resize({12, 1});
    CHECK(draft.message() == still_there);
    CHECK(floor_size(draft.recorded()) == FloorSize{11, 8});
}

TEST_CASE("a mover dragged out of the part that goes is no reason to refuse a smaller floor") {
    auto floor = hall();
    floor.movers = {small_mover("stays", middle(1, 1)), small_mover("edge", middle(10, 1))};
    auto draft = paused(idle_run(floor));
    drag(draft, middle(10, 1), middle(3, 3));
    draft.resize({9, 6});
    CHECK(floor_size(draft.recorded()) == FloorSize{9, 6});
    const auto after = go_on(draft);
    CHECK(after.fleet().movers.size() == 2);
    CHECK(near(place_of(after, "edge"), middle(3, 3)));
}

TEST_CASE("a copy never lands on the parking of a deleted mover that would come back under its name") {
    const std::string first = model_name(Model::apm4220) + "_1", second = model_name(Model::apm4220) + "_2";
    auto floor = hall();
    floor.movers = {small_mover(first, middle(1, 0)), small_mover(second, middle(0, 0))};
    floor.zones = {{"wall_1", {0, 200}, {400, 200}}};
    auto run = idle_run(floor);
    send(run, 0, middle(9, 4));
    auto draft = paused(run);
    tap(draft, middle(9, 4));
    draft.remove();
    tap(draft, middle(0, 0));
    REQUIRE(selected_name(draft) == second);
    draft.copy();
    REQUIRE(draft.message().empty());
    REQUIRE(selected_name(draft) == first);
    CHECK(near(shown_place(draft, first), middle(2, 0)));
    CHECK(near(place_of(go_on(draft), first), middle(2, 0)));
}

TEST_CASE("a mover that the run does not have goes with a smaller floor") {
    auto floor = hall();
    floor.movers = {small_mover("deleted", middle(1, 1)), small_mover("stays", middle(2, 2))};
    auto draft = paused(idle_run(floor));
    tap(draft, middle(1, 1));
    draft.remove();
    put(draft, FloorTool::mover, middle(11, 3));
    REQUIRE(draft.recorded().movers.size() == 2);
    draft.resize({11, 6});
    CHECK(draft.message() == "1 piece did not fit. UNDO brings it back.");
    CHECK(floor_size(draft.recorded()) == FloorSize{11, 6});
    const auto after = go_on(draft);
    REQUIRE(after.fleet().movers.size() == 1);
    CHECK(after.fleet().movers[0].definition.id == "stays");
}

TEST_CASE("a refused UNDO keeps the choice and every step on both sides") {
    auto floor = hall();
    floor.movers = {small_mover("mover", middle(1, 1))};
    auto draft = paused(idle_run(floor));
    put(draft, FloorTool::wall, middle(5, 3));
    put(draft, FloorTool::wall, middle(8, 5));
    tap(draft, middle(5, 3));
    draft.remove();
    draft.undo();
    draft.redo();
    put(draft, FloorTool::wall, middle(10, 5));
    draft.undo();
    REQUIRE(draft.can_redo());
    auto run = go_on(draft);
    send(run, 0, middle(5, 3));
    draft.edit_run(std::make_shared<const Simulation>(run));
    draft.select(Piece{PieceKind::wall, 0});
    const auto before = draft.recorded();
    const auto changes = draft.changes();
    for (int i = 0; i < 3; ++i) {
        draft.undo();
        CHECK(draft.message() == there_now);
    }
    CHECK(draft.recorded() == before);
    CHECK(draft.changes() == changes);
    CHECK(draft.selected() == Piece{PieceKind::wall, 0});
    draft.redo();
    CHECK(draft.recorded().zones.size() == 2);
    draft.undo();
    send(run, 0, middle(1, 4));
    draft.edit_run(std::make_shared<const Simulation>(run));
    draft.undo();
    CHECK(draft.recorded().zones.size() == 2);
    CHECK(draft.message().empty());
}

TEST_CASE("without its run a draft follows the rules of an editor again") {
    auto floor = hall();
    floor.movers = {small_mover("away", middle(1, 1))};
    auto run = idle_run(floor);
    send(run, 0, middle(7, 4));
    auto draft = paused(run);
    draft.leave_run();
    CHECK(draft.standing() == draft.recorded());
    put(draft, FloorTool::wall, middle(1, 1));
    CHECK(selected_name(draft) == "away");
    CHECK(draft.recorded().zones.empty());
    put(draft, FloorTool::wall, middle(7, 4));
    CHECK(draft.recorded().zones.size() == 1);
    draft.resize({3, 6});
    CHECK(draft.recorded().zones.empty());
    CHECK(draft.recorded().movers.size() == 1);
}

TEST_CASE("the forecast goes the long way around a closed aisle, as the order does") {
    const auto station = [](std::string id, Model model, Vec2 center, Vec2 stop) {
        return ProducerDefinition{std::move(id), model, center, stop - Vec2{155, 155} / 2,
                                  model == Model::manuel};
    };
    auto floor = hall(16, 6);
    floor.movers = {small_mover("carrier", middle(1, 3))};
    floor.producers = {station("KUKA_1", Model::kuka, middle(2, 0), middle(2, 1)),
                       station("KUKA_2", Model::kuka, middle(14, 0), middle(14, 1)),
                       station("MANUEL_1", Model::manuel, middle(6, 5), middle(6, 4))};
    for (const int row : {0, 2, 3, 4})
        floor.zones.push_back({"wall_" + std::to_string(row), middle(8, row) - Vec2{100, 100}, {200, 200}});
    auto run = idle_run(floor);
    run.add_product(ProductKind::trimmer);
    for (int i = 0; i < 5; ++i)
        run.tick();
    REQUIRE(run.fleet().movers[0].product.has_value());
    REQUIRE(run.production().products().front().producer == 0);
    const auto aisle = run.floor_plan().grid().cell(middle(8, 1));
    bool closed = false;
    SUBCASE("while the aisle is open") {
    }
    SUBCASE("while the short way is closed") {
        closed = true;
    }
    if (closed)
        REQUIRE(run.disrupt({DisruptionKind::aisle_block, std::size_t(aisle), true}));
    auto draft = paused(run);
    draft.select(Piece{PieceKind::station, 0});
    const auto forecast = draft.forecast();
    REQUIRE(forecast.has_value());
    draft.remove();
    auto after = go_on(draft);
    after.tick();
    const auto &order = after.production().products().front();
    REQUIRE(order.producer.has_value());
    CHECK(after.production().producers()[*order.producer].definition.id == "KUKA_2");
    CHECK(forecast == std::vector<OrderForecast>{{order.id, OrderNext::goes_to_station, "KUKA_2"}});
}
