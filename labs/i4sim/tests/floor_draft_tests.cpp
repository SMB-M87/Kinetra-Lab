#include "i4sim/control/floor_draft.h"
#include "i4sim/controller.h"
#include "i4sim/simulation/run_report.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace i4sim;

namespace {
Vec2 cell(int column, int row) {
    return {float(column) * 240 + 120, float(row) * 240 + 120};
}
void tap(FloorDraft &draft, Vec2 at) {
    draft.press(at);
    draft.release();
}
void drag(FloorDraft &draft, std::initializer_list<Vec2> path) {
    draft.press(*path.begin());
    for (const Vec2 at : path)
        draft.drag(at);
    draft.release();
}
Blueprint empty_floor(int columns, int rows) {
    auto floor = starting_floor("empty");
    floor.producers.clear();
    floor.movers.clear();
    floor.dimension = {float(columns) * 240, float(rows) * 240};
    return floor;
}
FloorDraft fresh() {
    return FloorDraft(starting_floor("floor"));
}
FloorDraft selected(Vec2 at) {
    auto draft = fresh();
    tap(draft, at);
    REQUIRE(draft.selected().has_value());
    return draft;
}
std::string name_of(const FloorDraft &draft) {
    return draft.selected() ? piece_id(draft.recorded(), *draft.selected()) : std::string();
}
std::uint64_t finished_orders(const Blueprint &floor, std::uint32_t seed, int seconds) {
    Simulation simulation(floor, seed);
    simulation.run();
    while (simulation.time() < seconds)
        simulation.tick();
    return run_report(simulation).completed;
}
const Vec2 kuka = cell(1, 0), kuka_stop = cell(1, 1), viper = cell(5, 4), mover = cell(3, 2);
}

TEST_CASE("the floor of the editor finishes orders with a fixed seed") {
    const auto floor = starting_floor("MY FLOOR 1");
    CHECK(FloorDraft(floor).problems().empty());
    CHECK(finished_orders(floor, 42, 240) > 0);
    CHECK(finished_orders(floor, 42, 240) == finished_orders(floor, 42, 240));
}

TEST_CASE("the controller runs a floor from memory at once, and refuses a broken one with a reason") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.run(starting_floor("mine")));
    REQUIRE(controller.loaded());
    CHECK(controller.simulation().running());
    CHECK_FALSE(controller.awaiting_start());
    CHECK(controller.simulation().blueprint().name == "mine");
    auto broken = starting_floor("mine");
    broken.cell_size = {};
    FactoryController other(42, false, 200);
    CHECK_FALSE(other.run(broken));
    CHECK_FALSE(other.loaded());
    CHECK_FALSE(other.message().empty());
}

TEST_CASE("a floor with problems still runs") {
    auto stations_only = starting_floor("stations");
    stations_only.movers.clear();
    for (const auto &floor : {empty_floor(3, 2), stations_only}) {
        CAPTURE(floor.name);
        CHECK_FALSE(FloorDraft(floor).problems().empty());
        FactoryController controller(42, false, 200);
        REQUIRE(controller.run(floor));
        CHECK(finished_orders(floor, 42, 5) == 0);
    }
}

TEST_CASE("a tap on a piece selects it, and a tap beside it lets go") {
    auto draft = fresh();
    tap(draft, kuka);
    CHECK(name_of(draft) == "Kuka_1");
    tap(draft, cell(6, 2));
    CHECK_FALSE(draft.selected().has_value());
    CHECK(draft.message().empty());
    CHECK_FALSE(draft.can_undo());
    tap(draft, cell(6, 2));
    CHECK(draft.message() == "Choose a piece from the list first.");
    tap(draft, kuka);
    tap(draft, {-500, -500});
    CHECK_FALSE(draft.selected().has_value());
}

TEST_CASE("a tap with a piece from the list places it and selects it") {
    for (const auto tool : floor_tools) {
        CAPTURE(int(tool));
        auto draft = fresh();
        const auto before = draft.recorded();
        draft.choose(tool);
        tap(draft, cell(6, 2));
        REQUIRE(draft.selected().has_value());
        CHECK(draft.can_undo());
        CHECK(draft.tool() == tool);
        CHECK(pieces_in(draft.recorded(), floor_cell(draft.recorded(), cell(6, 2)).value()).size() == 1);
        draft.undo();
        CHECK(draft.recorded() == before);
        CHECK_FALSE(draft.selected().has_value());
        draft.redo();
        CHECK(draft.recorded() != before);
    }
    auto draft = fresh();
    draft.choose(FloorTool::wall);
    draft.choose(FloorTool::wall);
    CHECK_FALSE(draft.tool().has_value());
}

TEST_CASE("a drag of a piece is one step to undo, recorded when it is let go") {
    auto draft = fresh();
    const auto before = draft.recorded();
    const auto checks = draft.problem_checks();
    draft.press(kuka);
    for (const Vec2 at : {cell(2, 0), cell(3, 0), cell(3, 1), cell(3, 0)}) {
        draft.drag(at);
        CHECK(draft.recorded() == before);
        CHECK(draft.problem_checks() == checks);
    }
    CHECK(draft.dragging());
    CHECK(draft.shown().producers.front().position == cell(3, 0));
    draft.release();
    CHECK(draft.recorded().producers.front().position == cell(3, 0));
    CHECK(draft.problem_checks() == checks + 1);
    CHECK(name_of(draft) == "Kuka_1");
    const auto after = draft.recorded();
    draft.undo();
    CHECK(draft.recorded() == before);
    CHECK_FALSE(draft.can_undo());
    draft.redo();
    CHECK(draft.recorded() == after);
    CHECK(name_of(draft) == "Kuka_1");
}

TEST_CASE("a drag that ends where it began, or is canceled, changes nothing") {
    auto draft = fresh();
    const auto before = draft.recorded();
    drag(draft, {kuka, cell(3, 0), kuka});
    CHECK(draft.recorded() == before);
    CHECK_FALSE(draft.can_undo());
    draft.press(kuka);
    draft.drag(cell(3, 0));
    draft.cancel();
    CHECK(draft.shown() == before);
    draft.release();
    CHECK(draft.recorded() == before);
    CHECK_FALSE(draft.can_undo());
    draft.drag(cell(3, 0));
    draft.release();
    CHECK(draft.recorded() == before);
}

TEST_CASE("a refused drag shows its cell and says why") {
    auto draft = fresh();
    const auto before = draft.recorded();
    draft.press(mover);
    draft.drag(kuka);
    CHECK(draft.refused_cell() == floor_cell(before, kuka));
    CHECK(draft.shown() == before);
    draft.release();
    CHECK(draft.message() == refusal_message(EditRefusal::cell_occupied));
    CHECK_FALSE(draft.refused_cell().has_value());
    CHECK_FALSE(draft.can_undo());
    drag(draft, {mover, {-400, 100}});
    CHECK(draft.message() == refusal_message(EditRefusal::outside_floor));
    draft.choose(FloorTool::viper);
    tap(draft, kuka_stop);
    CHECK(draft.message() == refusal_message(EditRefusal::station_stop));
    CHECK(draft.recorded() == before);
}

TEST_CASE("a stroke of wall fills every cell it crosses, in one step to undo") {
    auto draft = fresh();
    const auto before = draft.recorded();
    const auto checks = draft.problem_checks();
    draft.choose(FloorTool::wall);
    draft.press(cell(0, 0));
    draft.drag(cell(0, 4));
    draft.drag(cell(0, 2));
    CHECK(draft.problem_checks() == checks);
    CHECK(draft.shown().zones.size() == 5);
    CHECK(draft.recorded() == before);
    draft.release();
    CHECK(draft.recorded().zones.size() == 5);
    CHECK(draft.problem_checks() == checks + 1);
    CHECK_FALSE(draft.selected().has_value());
    draft.undo();
    CHECK(draft.recorded() == before);
    CHECK_FALSE(draft.can_undo());
    draft.redo();
    CHECK(draft.recorded().zones.size() == 5);
}

TEST_CASE("a stroke of wall goes on past a cell that is taken, and says so") {
    auto draft = fresh();
    draft.choose(FloorTool::wall);
    drag(draft, {cell(0, 0), cell(3, 0)});
    CHECK(draft.recorded().zones.size() == 3);
    CHECK(draft.message() == refusal_message(EditRefusal::cell_occupied));
    const auto walls = draft.recorded();
    drag(draft, {cell(2, 0), cell(3, 0)});
    CHECK(draft.recorded() == walls);
    CHECK(draft.message().empty());
    draft.choose(std::nullopt);
    drag(draft, {cell(3, 0), cell(3, 1)});
    CHECK(draft.recorded().zones.size() == 3);
    CHECK_FALSE(draft.recorded() == walls);
}

TEST_CASE("turn, copy, delete and a new size each undo and redo") {
    const std::vector<std::pair<std::string, std::function<void(FloorDraft &)>>> edits{
        {"turn", [](FloorDraft &draft) { draft.turn(); }},
        {"copy", [](FloorDraft &draft) { draft.copy(); }},
        {"delete", [](FloorDraft &draft) { draft.remove(); }},
        {"size", [](FloorDraft &draft) { draft.resize({9, 6}); }},
    };
    for (const auto &[name, edit] : edits) {
        CAPTURE(name);
        auto draft = selected(kuka);
        const auto before = draft.recorded();
        edit(draft);
        const auto after = draft.recorded();
        CHECK(after != before);
        draft.undo();
        CHECK(draft.recorded() == before);
        CHECK_FALSE(draft.can_undo());
        draft.redo();
        CHECK(draft.recorded() == after);
        CHECK_FALSE(draft.can_redo());
    }
}

TEST_CASE("a copy lands on the nearest free cell and is selected") {
    auto draft = selected(viper);
    draft.copy();
    CHECK(draft.recorded().producers.size() == 5);
    CHECK(name_of(draft) == "Viper_2");
    CHECK(kinetra::distance(draft.recorded().producers.back().position, viper) < 480);
    draft.choose(FloorTool::wall);
    FloorDraft full(empty_floor(1, 1));
    full.choose(FloorTool::wall);
    tap(full, cell(0, 0));
    full.copy();
    CHECK(full.message() == "There is no room nearby for a copy.");
    CHECK(full.recorded().zones.size() == 1);
}

TEST_CASE("a smaller floor says what did not fit, and undo brings it back") {
    auto draft = selected(kuka);
    const auto before = draft.recorded();
    draft.resize({7, 4});
    CHECK(draft.message() == "2 pieces did not fit. UNDO brings them back.");
    CHECK(floor_size(draft.recorded()) == FloorSize{7, 4});
    CHECK(name_of(draft) == "Kuka_1");
    draft.undo();
    CHECK(draft.recorded() == before);
    CHECK(name_of(draft) == "Kuka_1");
    draft.resize({0, 4});
    CHECK(draft.message() == refusal_message(EditRefusal::floor_size));
    CHECK(draft.recorded() == before);
}

TEST_CASE("a selection follows its piece through undo and lets go of one that is gone") {
    auto draft = fresh();
    draft.choose(FloorTool::viper);
    tap(draft, cell(6, 1));
    CHECK(name_of(draft) == "Viper_2");
    draft.undo();
    CHECK_FALSE(draft.selected().has_value());
    tap(draft, mover);
    const auto name = name_of(draft);
    draft.redo();
    CHECK(name_of(draft) == name);
    draft.remove();
    CHECK_FALSE(draft.selected().has_value());
    draft.turn();
    draft.copy();
    draft.remove();
    CHECK(draft.recorded().movers.size() == 2);
}

TEST_CASE("the oldest step goes when there are more than it keeps") {
    auto draft = fresh();
    for (std::size_t i = 0; i < FloorDraft::undo_steps + 5; ++i)
        draft.resize({i % 2 == 0 ? 8 : 9, 5});
    std::size_t undone = 0;
    for (; draft.can_undo(); ++undone)
        draft.undo();
    CHECK(undone == FloorDraft::undo_steps);
}

TEST_CASE("every refusal has its own short line") {
    const std::vector refusals{
        EditRefusal::no_such_piece, EditRefusal::outside_floor,      EditRefusal::cell_occupied,
        EditRefusal::station_stop,  EditRefusal::too_large_for_cell, EditRefusal::no_free_side,
        EditRefusal::not_a_station, EditRefusal::floor_size,         EditRefusal::too_many_units};
    std::set<std::string> lines;
    for (const auto refusal : refusals) {
        const auto line = refusal_message(refusal);
        CHECK(line.size() <= 60);
        CHECK(line.ends_with('.'));
        lines.insert(line);
    }
    CHECK(lines.size() == refusals.size());
    auto draft = selected(mover);
    draft.turn();
    CHECK(draft.message() == refusal_message(EditRefusal::not_a_station));
}

TEST_CASE("every problem names its piece and says what it does to the orders") {
    auto draft = fresh();
    draft.choose(FloorTool::wall);
    drag(draft, {cell(0, 1), cell(0, 2), cell(2, 2)});
    drag(draft, {cell(2, 1), cell(2, 2)});
    const auto has = [&](std::string_view title, bool stops) {
        return std::ranges::any_of(draft.problems(), [&](const FloorProblem &problem) {
            const auto text = problem_text(draft.recorded(), problem);
            CHECK_FALSE(text.detail.empty());
            return text.title == title && text.stops == stops;
        });
    };
    tap(draft, viper);
    draft.remove();
    CHECK(has("There is no Viper.", false));
    draft.undo();
    CHECK_FALSE(has("There is no Viper.", false));
    draft.redo();
    for (int i = 0; i < 3; ++i) {
        draft.select(Piece{PieceKind::mover, 0});
        draft.remove();
    }
    CHECK(has("There are no movers.", false));
}

TEST_CASE("a walled-in stop is a problem of its station") {
    auto draft = fresh();
    draft.choose(FloorTool::wall);
    drag(draft, {cell(0, 0), cell(0, 2), cell(2, 2), cell(2, 0)});
    REQUIRE(draft.problems().size() == 1);
    CHECK(problem_text(draft.recorded(), draft.problems().front()).title == "No mover can reach Kuka_1.");
    CHECK(draft.problems().front().cell == floor_cell(draft.recorded(), kuka_stop));
}
