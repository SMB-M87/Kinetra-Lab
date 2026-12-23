#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/control/blueprint_session.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/run_report.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/floor_changes.h"
#include "i4sim/testing/floors.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace i4sim;
using test::draft_of;
using test::edited;

namespace {
Simulation production_run(const std::string &name, MotionSettings motion = {}) {
    Simulation run(load_blueprint(test::blueprint_directory() / (name + ".json")), 11);
    run.configure_motion(motion);
    run.run();
    return run;
}
void tick(Simulation &run, int ticks) {
    for (int i = 0; i < ticks; ++i)
        run.tick();
}
std::string snapshot_of(const Simulation &run) {
    std::ostringstream out;
    store_snapshot(out, run);
    return out.str();
}
Simulation restored(const std::string &text) {
    std::istringstream in(text);
    return restored_snapshot(in);
}
Blueprint open_hall(int columns, int rows) {
    Blueprint floor;
    floor.name = "open hall";
    floor.cell_size = {200, 200};
    floor.dimension = {200.0f * float(columns), 200.0f * float(rows)};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    return floor;
}
MoverDefinition small_mover(std::string id, Vec2 center) {
    return {std::move(id), Model::apm4220, center - mover_spec(Model::apm4220).dimension / 2};
}
Simulation quiet_run(const Blueprint &floor) {
    Simulation run(floor, 11);
    run.set_workload(false);
    run.run();
    return run;
}
Blueprint wall_at(Blueprint floor, int column, int row) {
    const Vec2 corner{floor.cell_size.x * float(column), floor.cell_size.y * float(row)};
    floor.zones.push_back({"wall " + std::to_string(floor.zones.size() + 1), corner, floor.cell_size});
    return floor;
}
Blueprint wider(const Simulation &run) {
    const auto &grid = run.floor_plan().grid();
    return edited(resize_floor(draft_of(run), grid.width() + 2, grid.height() + 1));
}
bool arrived(const Simulation &run, std::size_t mover, Vec2 place) {
    const auto &m = run.fleet().movers[mover];
    return !m.moving() && kinetra::distance(m.body.position, place) < 1;
}
}

TEST_CASE("a wall on any cell of an aisle that is still to be closed is refused") {
    auto floor = open_hall(12, 6);
    floor.movers = {small_mover("mover", {100, 100})};
    auto run = quiet_run(floor);
    const auto origin = run.floor_plan().grid().cell({1300, 1100});
    const auto cells = run.floor_plan().aisle_cells(origin);
    REQUIRE(cells.size() > 1);
    run.schedule({{{DisruptionKind::aisle_block, std::size_t(origin), true}, 5}});
    for (const int cell : cells) {
        CAPTURE(cell);
        CHECK_THROWS_WITH_AS(changed_floor(run, wall_at(floor, cell % 12, cell / 12)),
                             doctest::Contains("still to be closed"), std::invalid_argument);
    }
}

TEST_CASE("a mover on its way to a spot beside a new wall still ends its trip") {
    auto floor = open_hall(12, 6);
    floor.movers = {small_mover("mover", {100, 100})};
    auto run = quiet_run(floor);
    REQUIRE(run.move_to(0, {1590, 700}));
    tick(run, 100);
    REQUIRE(run.fleet().movers[0].moving());
    auto changed = changed_floor(run, wall_at(floor, 8, 3));
    CHECK(changed.fleet().movers[0].lifecycle != MoverLifecycle::unreachable);
    tick(changed, 4000);
    CHECK(changed.fleet().movers[0].lifecycle == MoverLifecycle::idle);
    CHECK(changed.motion().border_contact_ticks() == 0);
}

TEST_CASE(
    "a mover that failed before a change goes on after its repair, also past an aisle opened meanwhile") {
    auto floor = open_hall(8, 2);
    floor.movers = {small_mover("mover", {100, 100})};
    floor.zones = {{"below", {0, 200}, {1400, 200}}};
    auto run = quiet_run(floor);
    const Vec2 goal{1500, 100};
    const auto aisle = std::size_t(run.floor_plan().grid().cell({1100, 100}));
    REQUIRE(run.move_to(0, goal));
    tick(run, 50);
    REQUIRE(run.disrupt({DisruptionKind::mover_failure, 0, true}));
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, aisle, true}));
    auto changed = changed_floor(run, wall_at(floor, 7, 1));
    const auto arrives = [&](Simulation each) {
        tick(each, 20);
        REQUIRE(each.disrupt({DisruptionKind::aisle_block, aisle, false}));
        REQUIRE(each.disrupt({DisruptionKind::mover_failure, 0, false}));
        tick(each, 4000);
        return arrived(each, 0, goal);
    };
    REQUIRE(arrives(run));
    CHECK(arrives(changed));
}

TEST_CASE("a change of a restored run is the same change as of the run itself") {
    for (const std::string name : {"1680x960+", "3840x2400"})
        for (const auto &motion : {MotionSettings{}, test::every_switch()}) {
            CAPTURE(name);
            auto run = production_run(name, motion);
            for (int round = 0; round < 4; ++round) {
                CAPTURE(round);
                tick(run, 1370);
                const auto wanted = wider(run);
                auto direct = changed_floor(run, wanted);
                auto indirect = changed_floor(restored(snapshot_of(run)), wanted);
                CHECK(snapshot_of(indirect) == snapshot_of(direct));
                tick(direct, 600);
                tick(indirect, 600);
                CHECK(snapshot_of(indirect) == snapshot_of(direct));
                run = std::move(direct);
            }
        }
}

TEST_CASE("a mover that leans against a wall is no different when its run was restored before the change") {
    auto floor = wall_at(open_hall(12, 6), 5, 3);
    floor.movers = {small_mover("leaning", {948, 700})};
    auto run = quiet_run(floor);
    run.toggle_mover(0);
    tick(run, 50);
    REQUIRE(run.motion().border_contact_ticks() > 0);
    const auto wanted = wall_at(wall_at(floor, 0, 0), 2, 1);
    auto direct = changed_floor(run, wanted);
    auto indirect = changed_floor(restored(snapshot_of(run)), wanted);
    tick(direct, 200);
    tick(indirect, 200);
    CHECK(direct.motion().border_contact_ticks() == 5 * run.motion().border_contact_ticks());
    CHECK(snapshot_of(indirect) == snapshot_of(direct));
}

TEST_CASE("the orders that come after a change are the ones the run would have had") {
    const auto kinds = [](const Simulation &run) {
        std::map<std::uint64_t, ProductKind> found;
        for (const auto &order : run.production().completed_products())
            found.emplace(order.id, order.kind);
        for (const auto &order : run.production().products())
            found.emplace(order.id, order.kind);
        return found;
    };
    auto run = production_run("1680x960+");
    tick(run, 4000);
    const auto opened = kinds(run).size();
    auto changed = changed_floor(run, wider(run));
    tick(run, 60000);
    tick(changed, 60000);
    const auto expected = kinds(run), actual = kinds(changed);
    const auto common = std::min(expected.size(), actual.size());
    REQUIRE(common > opened + 10);
    CHECK(std::equal(expected.begin(), std::next(expected.begin(), std::ptrdiff_t(common)), actual.begin()));
}

TEST_CASE("the report right after a change tells what it told before") {
    auto run = production_run("3840x2400");
    run.toggle_mover(1);
    run.toggle_producer(0);
    tick(run, 6000);
    REQUIRE(run.stalls().records().empty());
    const auto &grid = run.floor_plan().grid();
    const auto draft = draft_of(run);
    int checked = 0;
    for (int cell = 0; cell < grid.width() * grid.height() && checked < 5; ++cell) {
        auto result = place_wall(draft, cell);
        if (!std::holds_alternative<Edit>(result))
            continue;
        try {
            const auto changed = changed_floor(run, edited(std::move(result)));
            CHECK(changed.summary() == run.summary());
            CHECK(changed.shown_time() == run.shown_time());
            ++checked;
        } catch (const std::invalid_argument &) {
            continue;
        }
    }
    CHECK(checked == 5);
}

TEST_CASE("a step under way at a station ends at the tick it would have ended") {
    auto run = production_run("1680x960+");
    const auto busy = [&run] {
        const auto &stations = run.production().producers();
        return std::ranges::find_if(
                   stations,
                   [](const Producer &station) { return station.product && station.remaining > 100; }) -
               stations.begin();
    };
    while (busy() == std::ssize(run.production().producers()) && run.ticks() < 20000)
        run.tick();
    const auto station = std::size_t(busy());
    REQUIRE(station < run.production().producers().size());
    const auto done = run.production().producers()[station].interactions;
    const auto left = run.production().producers()[station].remaining;
    auto changed = changed_floor(run, wider(run));
    tick(changed, int(left) - 1);
    CHECK(changed.production().producers()[station].interactions == done);
    changed.tick();
    CHECK(changed.production().producers()[station].interactions == done + 1);
}

TEST_CASE("a disruption that is still to come happens once, at its own time and place on a larger floor") {
    auto run = production_run("1680x960+");
    const auto &old_grid = run.floor_plan().grid();
    int cell = -1;
    const auto wanted = wider(run);
    const detail::FloorPlan larger(wanted);
    for (int at = old_grid.width(); at < old_grid.width() * old_grid.height() && cell < 0; ++at) {
        const auto there = larger.grid().cell(old_grid.center(at));
        if (run.floor_plan().aisle_origin(at) &&
            run.floor_plan().aisle_cells(at).size() == larger.aisle_cells(there).size() && there != at)
            cell = at;
    }
    REQUIRE(cell >= 0);
    const Vec2 place = old_grid.center(cell);
    run.schedule({{{DisruptionKind::mover_failure, 0, true}, 1},
                  {{DisruptionKind::aisle_block, std::size_t(cell), true}, 10},
                  {{DisruptionKind::mover_failure, 0, false}, 11},
                  {{DisruptionKind::aisle_block, std::size_t(cell), false}, 12}});
    tick(run, 1000);
    auto changed = changed_floor(run, wanted);
    for (int i = 0; i < 2000; ++i) {
        run.tick();
        changed.tick();
        const auto there = changed.floor_plan().grid().cell(place);
        REQUIRE(changed.floor_plan().closed_cell(there) == run.floor_plan().closed_cell(cell));
        REQUIRE(changed.disrupted(DisruptionKind::mover_failure, 0) ==
                run.disrupted(DisruptionKind::mover_failure, 0));
    }
    REQUIRE(run.disruptions().size() == 4);
    REQUIRE(changed.disruptions().size() == 4);
    for (std::size_t i = 0; i < 4; ++i)
        CHECK(changed.disruptions()[i].tick == run.disruptions()[i].tick);
}

TEST_CASE("a changed run with another step length ends at the time cap of the run") {
    auto floor = open_hall(8, 2);
    floor.time_cap = 20;
    floor.movers = {small_mover("mover", {100, 100})};
    auto run = quiet_run(floor);
    tick(run, 900);
    auto motion = run.motion_settings();
    motion.steps_per_second = 100;
    run.configure_motion(motion);
    tick(run, 50);
    auto changed = changed_floor(run, wall_at(floor, 6, 1));
    CHECK(changed.time() == run.time());
    for (auto *each : {&run, &changed})
        tick(*each, 5000);
    CHECK(run.state() == RunState::finished);
    CHECK(changed.state() == RunState::finished);
    CHECK(changed.ticks() == run.ticks());
    CHECK(changed.time() == doctest::Approx(20));

    const auto after_the_end = changed_floor(changed, floor);
    CHECK(after_the_end.state() == RunState::finished);
    CHECK(after_the_end.ticks() == run.ticks());
}

TEST_CASE("a system that is switched off stays off, each on its own") {
    const auto floor = [] {
        auto hall = open_hall(8, 2);
        hall.movers = {small_mover("mover", {100, 100})};
        return hall;
    }();
    for (std::size_t system = 0; system < detail::MotionPipeline::size; ++system) {
        CAPTURE(system);
        auto run = quiet_run(floor);
        run.switch_system(system, false);
        const auto changed = changed_floor(run, wall_at(floor, 6, 1));
        CHECK(changed.systems_off() == run.systems_off());
        CHECK_FALSE(changed.system_on(system));
    }
}

TEST_CASE("movers sent back and forth go on after a change, and stop when a wall takes an end") {
    auto floor = open_hall(12, 6);
    floor.movers = {small_mover("mover", {100, 100})};
    auto run = quiet_run(floor);
    const Vec2 end{1900, 100};
    REQUIRE(run.shuttle(0, end));
    tick(run, 200);
    const auto legs = [](Simulation &each, int ticks) {
        int turns = 0;
        Vec2 heading = each.fleet().movers[0].destination;
        for (int i = 0; i < ticks; ++i) {
            each.tick();
            turns += each.fleet().movers[0].destination != heading;
            heading = each.fleet().movers[0].destination;
        }
        return turns;
    };
    auto elsewhere = changed_floor(run, wall_at(floor, 5, 5));
    CHECK(legs(elsewhere, 12000) >= 2);
    auto taken = changed_floor(run, wall_at(floor, 9, 0));
    tick(taken, 12000);
    CHECK(arrived(taken, 0, taken.fleet().movers[0].parking));
    CHECK_FALSE(taken.shuttle().contains(0));
}

TEST_CASE("walls added and taken away in one change are both counted, and a silent run stays silent") {
    auto floor = open_hall(8, 3);
    floor.movers = {small_mover("mover", {100, 100})};
    const auto run = quiet_run(wall_at(wall_at(floor, 4, 1), 5, 1));
    const auto wanted = wall_at(wall_at(wall_at(wall_at(floor, 5, 1), 6, 1), 6, 2), 7, 2);
    const auto changed = changed_floor(run, wanted);
    REQUIRE(changed.floor_changes().size() == 1);
    CHECK(changed.floor_changes()[0] == FloorChange{0, 3, 0, 1});
    CHECK(changed.event_log().size() == 0);
    CHECK_FALSE(changed.event_log().recording());
}

TEST_CASE("a session keeps its pause, speed and motion through a change, and nothing moves on a refusal") {
    BlueprintSession session(7, true, 200);
    REQUIRE(session.load(test::blueprint_directory() / "1680x960+.json"));
    for (int i = 0; i < 700; ++i)
        session.simulation().tick();
    session.double_update_rate();
    session.motion_setter().set(test::every_switch());
    session.toggle_pause();
    REQUIRE(session.time().paused());
    const auto before = snapshot_of(session.simulation());
    const auto generation = session.generation();
    const auto refused = [&] {
        auto smaller = draft_of(session.simulation());
        smaller.dimension.x -= smaller.cell_size.x;
        return smaller;
    }();
    CHECK_FALSE(session.change_floor(refused));
    CHECK_FALSE(session.message().empty());
    CHECK(snapshot_of(session.simulation()) == before);
    CHECK(session.generation() == generation);

    const auto wanted = wider(session.simulation());
    REQUIRE(session.change_floor(wanted));
    CHECK(session.message().empty());
    CHECK(session.time().paused());
    CHECK(session.simulation().state() == RunState::paused);
    CHECK(session.simulation().updates_per_second() == 400);
    CHECK(session.simulation().motion_settings().profile == SteeringProfile::reciprocal);
    CHECK(session.simulation().motion_settings().departure_check);
    CHECK_FALSE(session.awaiting_start());
    session.toggle_pause();
    CHECK(session.simulation().running());

    const auto compared = session.build(MotionSettings{});
    CHECK(compared.ticks() == 0);
    CHECK(compared.blueprint().dimension == wanted.dimension);
    CHECK(compared.floor_changes().empty());
}
