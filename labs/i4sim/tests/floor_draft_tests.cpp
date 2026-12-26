#include "i4sim/control/floor_draft.h"
#include "i4sim/controller.h"
#include "i4sim/simulation/run_report.h"
#include "i4sim/testing/showcase.h"

#include <kinetra/simulation/random.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <optional>
#include <random>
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

TEST_CASE("without a run, tapping one cell goes through its movers and a drag takes the chosen one") {
    auto floor = empty_floor(3, 1);
    const auto size = mover_spec(Model::apm4220).dimension;
    const std::array corners{Vec2{0, 0}, Vec2{1, 0}, Vec2{0, 1}, Vec2{1, 1}};
    for (std::size_t i = 0; i < corners.size(); ++i)
        floor.movers.push_back({"mover_" + std::to_string(i),
                                Model::apm4220,
                                {corners[i].x * (size.x + 2), corners[i].y * (size.y + 2)}});
    FloorDraft draft(floor);
    const Vec2 first = size / 2;
    std::set<std::string> chosen;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        tap(draft, first);
        chosen.insert(name_of(draft));
    }
    CHECK(chosen.size() == corners.size());
    draft.select(Piece{PieceKind::mover, 3});
    drag(draft, {first, cell(2, 0)});
    CHECK(name_of(draft) == "mover_3");
    CHECK(draft.recorded().movers[3].position == cell(2, 0) - size / 2);
    CHECK(draft.recorded().movers[0] == floor.movers[0]);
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

TEST_CASE("each tool of the list places its own piece") {
    const auto placed = [](FloorTool tool) {
        auto draft = fresh();
        draft.choose(tool);
        tap(draft, cell(6, 2));
        return name_of(draft);
    };
    CHECK(placed(FloorTool::kuka) == "Kuka_2");
    CHECK(placed(FloorTool::staubli) == "Staubli_2");
    CHECK(placed(FloorTool::viper) == "Viper_2");
    CHECK(placed(FloorTool::manuel) == "Manuel_2");
    auto draft = fresh();
    draft.choose(FloorTool::mover);
    tap(draft, cell(6, 2));
    CHECK(draft.recorded().movers.size() == 4);
    draft.choose(FloorTool::wall);
    tap(draft, cell(6, 3));
    CHECK(draft.recorded().zones.size() == 1);
}

TEST_CASE("a press that slips into the next cell and comes back still places the piece") {
    auto draft = fresh();
    draft.choose(FloorTool::kuka);
    drag(draft, {cell(6, 2), cell(5, 2), cell(6, 2)});
    CHECK(draft.recorded().producers.size() == 5);
    CHECK(name_of(draft) == "Kuka_2");
    auto away = fresh();
    away.choose(FloorTool::kuka);
    drag(away, {cell(6, 2), cell(5, 2)});
    CHECK(away.recorded().producers.size() == 4);
}

TEST_CASE("a refused edit looks for no problems, and undo and redo each look once") {
    auto draft = fresh();
    const auto checks = draft.problem_checks();
    draft.choose(FloorTool::wall);
    tap(draft, cell(1, 1));
    CHECK(draft.message() == "A mover stops there for a station.");
    draft.choose(std::nullopt);
    drag(draft, {kuka, cell(5, 0)});
    CHECK(draft.message() == "Something already stands there.");
    CHECK(draft.problem_checks() == checks);
    tap(draft, viper);
    draft.remove();
    CHECK(draft.problem_checks() == checks + 1);
    draft.undo();
    CHECK(draft.problem_checks() == checks + 2);
    draft.redo();
    CHECK(draft.problem_checks() == checks + 3);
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

TEST_CASE("a stroke of wall also fills a cell whose corner it only just cuts") {
    FloorDraft draft(empty_floor(4, 4));
    draft.choose(FloorTool::wall);
    drag(draft, {{120, 120}, {365, 360}});
    CHECK(draft.recorded().zones.size() == 3);
    CHECK(std::ranges::any_of(draft.recorded().zones, [&](const auto &zone) {
        return floor_cell(draft.recorded(), zone.position + zone.dimension / 2) == 1;
    }));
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

TEST_CASE("a copy lands on a free cell nearby and is selected") {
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
    const std::vector refusals{EditRefusal::no_such_piece,      EditRefusal::outside_floor,
                               EditRefusal::cell_occupied,      EditRefusal::station_stop,
                               EditRefusal::too_large_for_cell, EditRefusal::no_free_side,
                               EditRefusal::not_a_station,      EditRefusal::floor_size,
                               EditRefusal::cell_size,          EditRefusal::too_many_units};
    CHECK(refusal_message(EditRefusal::no_such_piece) == "That piece is gone.");
    CHECK(refusal_message(EditRefusal::outside_floor) == "That is outside the floor.");
    CHECK(refusal_message(EditRefusal::cell_occupied) == "Something already stands there.");
    CHECK(refusal_message(EditRefusal::station_stop) == "A mover stops there for a station.");
    CHECK(refusal_message(EditRefusal::too_large_for_cell) == "That is too large for one cell.");
    CHECK(refusal_message(EditRefusal::no_free_side) == "No free cell beside it for a mover to stop.");
    CHECK(refusal_message(EditRefusal::not_a_station) == "Only a station can turn.");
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

namespace {
struct Steps {
    std::vector<Blueprint> floors;
    std::size_t at{};

    explicit Steps(const Blueprint &first) : floors{first} {}
    const Blueprint &now() const { return floors[at]; }
    void add(const Blueprint &floor) {
        floors.resize(at + 1);
        floors.push_back(floor);
        if (at == FloorDraft::undo_steps)
            floors.erase(floors.begin());
        else
            ++at;
    }
};

std::size_t count_of(const Blueprint &floor, PieceKind kind) {
    return kind == PieceKind::station ? floor.producers.size()
           : kind == PieceKind::mover ? floor.movers.size()
                                      : floor.zones.size();
}

void check_draft(const FloorDraft &draft, const Steps &steps) {
    REQUIRE(draft.recorded() == steps.now());
    CHECK(draft.can_undo() == (steps.at > 0));
    CHECK(draft.can_redo() == (steps.at + 1 < steps.floors.size()));
    CHECK(draft.problems() == floor_problems(draft.recorded()));
    CHECK_NOTHROW(check_blueprint(draft.shown()));
    for (const auto *floor : {&draft.recorded(), &draft.shown()})
        if (const auto piece = draft.selected())
            REQUIRE(piece->index < count_of(*floor, piece->kind));
}

float gap_to(Vec2 from, Vec2 to, Vec2 point) {
    const Vec2 along = to - from, reach = point - from;
    const float length = along.x * along.x + along.y * along.y;
    const float part =
        length > 0 ? std::clamp((reach.x * along.x + reach.y * along.y) / length, 0.f, 1.f) : 0.f;
    return kinetra::distance(from + along * part, point);
}
}

TEST_CASE("any row of edits undoes and redoes floor by floor, with the problems of the floor shown") {
    for (const std::uint32_t seed : {1u, 2u, 3u, 4u}) {
        CAPTURE(seed);
        std::mt19937 random(seed);
        const auto below = [&random](int bound) { return kinetra::uniform_index(random, bound); };
        auto draft = fresh();
        Steps steps(draft.recorded());
        const auto place = [&] {
            const auto size = floor_size(draft.recorded());
            const int column = below(size.columns + 2) - 1;
            return cell(column, below(size.rows + 2) - 1);
        };
        std::size_t most = 0;
        for (int turn = 0; turn < 500; ++turn) {
            CAPTURE(turn);
            const int action = below(20);
            CAPTURE(action);
            const auto before = draft.recorded();
            if (action < 2) {
                draft.undo();
                if (steps.at > 0)
                    --steps.at;
                check_draft(draft, steps);
                continue;
            }
            if (action == 2) {
                draft.redo();
                if (steps.at + 1 < steps.floors.size())
                    ++steps.at;
                check_draft(draft, steps);
                continue;
            }
            if (action < 6)
                draft.choose(floor_tools[std::size_t(below(int(floor_tools.size())))]);
            else if (action < 11)
                tap(draft, place());
            else if (action < 16) {
                draft.press(place());
                for (int move = below(5); move >= 0; --move) {
                    draft.drag(place());
                    check_draft(draft, steps);
                }
                if (below(4) == 0)
                    draft.cancel();
                if (below(4) == 0)
                    draft.turn();
                else
                    draft.release();
            } else if (action == 16)
                draft.turn();
            else if (action == 17)
                draft.copy();
            else if (action == 18)
                draft.remove();
            else {
                const auto size = floor_size(draft.recorded());
                const int columns = size.columns + below(3) - 1;
                draft.resize({columns, size.rows + below(3) - 1});
            }
            if (draft.recorded() != before)
                steps.add(draft.recorded());
            CHECK_FALSE(draft.dragging());
            check_draft(draft, steps);
            most = std::max(most, steps.at);
        }
        CHECK(most > 20);
    }
}

TEST_CASE("undo stops a hundred edits back, at the floor of that moment") {
    auto draft = fresh();
    std::vector<Blueprint> floors{draft.recorded()};
    for (int i = 0; i < 103; ++i) {
        draft.resize({8 + i, 5});
        floors.push_back(draft.recorded());
    }
    for (int i = 0; i < 110; ++i)
        draft.undo();
    CHECK(draft.recorded() == floors[3]);
    for (int i = 0; i < 110; ++i)
        draft.redo();
    CHECK(draft.recorded() == floors.back());
}

TEST_CASE("an edit that is refused or changes nothing keeps what redo brings back") {
    auto draft = fresh();
    draft.resize({9, 6});
    const auto larger = draft.recorded();
    draft.undo();
    draft.resize({0, 5});
    CHECK(draft.message() == refusal_message(EditRefusal::floor_size));
    draft.choose(FloorTool::viper);
    tap(draft, kuka_stop);
    drag(draft, {mover, kuka});
    drag(draft, {kuka, cell(3, 0), kuka});
    draft.press(viper);
    draft.drag(cell(6, 2));
    draft.cancel();
    draft.select(Piece{PieceKind::mover, 0});
    draft.turn();
    CHECK_FALSE(draft.can_undo());
    REQUIRE(draft.can_redo());
    draft.redo();
    CHECK(draft.recorded() == larger);
}

TEST_CASE("a new edit after undo leaves nothing to redo") {
    auto draft = fresh();
    draft.resize({9, 6});
    draft.undo();
    draft.choose(FloorTool::wall);
    tap(draft, cell(6, 2));
    const auto walled = draft.recorded();
    CHECK_FALSE(draft.can_redo());
    draft.redo();
    CHECK(draft.recorded() == walled);
}

TEST_CASE("a quick stroke of wall leaves no gap and closes no cell beside its line") {
    std::mt19937 random(7);
    const auto place = [&random] {
        const float x = kinetra::uniform_between(random, 0, 7199);
        return Vec2{x, kinetra::uniform_between(random, 0, 4799)};
    };
    for (int stroke = 0; stroke < 60; ++stroke) {
        CAPTURE(stroke);
        FloorDraft draft(empty_floor(30, 20));
        draft.choose(FloorTool::wall);
        const std::vector<Vec2> path{place(), place(), place()};
        const auto &floor = draft.recorded();
        if (floor_cell(floor, path[0]) == floor_cell(floor, path[1]))
            continue;
        drag(draft, {path[0], path[1], path[2]});
        std::set<int> walls;
        for (const auto &zone : draft.recorded().zones) {
            const Vec2 center = zone.position + zone.dimension / 2;
            walls.insert(floor_cell(draft.recorded(), center).value());
            CHECK(std::min(gap_to(path[0], path[1], center), gap_to(path[1], path[2], center)) <=
                  240 * 0.7072f);
        }
        CHECK(walls.size() == draft.recorded().zones.size());
        for (std::size_t part = 0; part + 1 < path.size(); ++part) {
            const int samples = 1 + int(kinetra::distance(path[part], path[part + 1]) / 2);
            int cell_now = -1, inside = 0;
            for (int i = 0; i <= samples; ++i) {
                const int crossed = floor_cell(draft.recorded(), kinetra::lerp(path[part], path[part + 1],
                                                                               float(i) / float(samples)))
                                        .value();
                inside = crossed == cell_now ? inside + 1 : 1;
                cell_now = crossed;
                if (inside * 2 >= 120)
                    CHECK_MESSAGE(walls.contains(crossed), "open cell " << crossed);
            }
        }
        draft.undo();
        CHECK(draft.recorded().zones.empty());
    }
}

TEST_CASE("a floor with a station and a wall added finishes orders after RUN") {
    auto draft = fresh();
    draft.choose(FloorTool::kuka);
    tap(draft, cell(3, 0));
    draft.choose(FloorTool::wall);
    drag(draft, {cell(0, 2), cell(1, 2)});
    REQUIRE(draft.recorded().producers.size() == 5);
    REQUIRE(draft.recorded().zones.size() == 2);
    CHECK(draft.problems().empty());
    FactoryController controller(42, false, 200);
    REQUIRE(controller.run(draft.recorded()));
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    kinetra::SyntheticInput input;
    for (int i = 0; i < 2400; ++i)
        controller.run_frame(0.1, input.next_frame(), camera, {});
    CHECK(controller.simulation().time() > 200);
    CHECK(run_report(controller.simulation()).completed > 0);
}

TEST_CASE("a floor from memory runs as the same floor from a file does") {
    const auto floor = starting_floor("mine");
    const auto file = std::filesystem::temp_directory_path() / "kinetra-i4sim-floor-from-memory.json";
    std::ofstream(file) << format_blueprint(floor);
    FactoryController memory(42, true, 200), loaded(42, true, 200);
    REQUIRE(memory.run(floor));
    REQUIRE(loaded.load(file));
    std::filesystem::remove(file);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    auto other = camera;
    kinetra::SyntheticInput input;
    for (int i = 0; i < 120; ++i) {
        const auto frame = input.next_frame();
        memory.run_frame(1.0 / 60, frame, camera, {});
        loaded.run_frame(1.0 / 60, frame, other, {});
    }
    CHECK(memory.simulation().ticks() > 0);
    CHECK(memory.simulation().ticks() == loaded.simulation().ticks());
    CHECK(memory.simulation().fingerprint() == loaded.simulation().fingerprint());
}

TEST_CASE("a floor from memory takes nothing from the scenario that ran before it, and restarts as itself") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(test::showcase_blueprint("corridor-passing")));
    REQUIRE_FALSE(controller.description().empty());
    const auto floor = starting_floor("mine");
    REQUIRE(controller.run(floor));
    CHECK(controller.description().empty());
    CHECK(controller.simulation().blueprint() == floor);
    CHECK(controller.simulation().ticks() == 0);
    FactoryController fresh_one(42, false, 200);
    REQUIRE(fresh_one.run(floor));
    CHECK(controller.simulation().fingerprint() == fresh_one.simulation().fingerprint());
    controller.restart();
    REQUIRE(controller.loaded());
    CHECK(controller.simulation().blueprint() == floor);
    CHECK(controller.description().empty());
}
