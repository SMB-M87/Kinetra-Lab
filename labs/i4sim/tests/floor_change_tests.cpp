#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/control/blueprint_session.h"
#include "i4sim/simulation/detail/motion_step.h"
#include "i4sim/simulation/detail/planning.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/event_log_entry.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/run_report.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/event_counts.h"
#include "i4sim/testing/floor_changes.h"
#include "i4sim/testing/floors.h"
#include "i4sim/testing/invariants.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/new_default.h"
#include "i4sim/testing/showcase.h"
#include "i4sim/testing/walled_floor.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <ranges>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace i4sim;
using test::draft_of;
using test::edited;

namespace {
constexpr int minute = 60 * 200;

Simulation factory(const std::string &name = "1680x960+", MotionSettings motion = {}) {
    Simulation run(load_blueprint(test::blueprint_directory() / (name + ".json")), 7);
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
std::ptrdiff_t carried_orders(const Simulation &run) {
    return std::ranges::count_if(run.production().products(),
                                 [](const Product &order) { return order.mover.has_value(); });
}
int cell_at(const Blueprint &floor, Vec2 position) {
    return floor_cell(floor, position).value();
}
Blueprint walled(const Blueprint &floor, Vec2 position) {
    return edited(place_wall(floor, cell_at(floor, position)));
}
Blueprint walled_anyway(Blueprint floor, Vec2 position) {
    const Vec2 corner = position - floor.cell_size / 2;
    floor.zones.push_back({"wall anyway", corner, floor.cell_size});
    return floor;
}

Blueprint with_far_wall(const Simulation &run) {
    const auto draft = draft_of(run);
    const auto &grid = run.floor_plan().grid();
    std::optional<Blueprint> best;
    float farthest = 0;
    for (int cell = 0; cell < grid.width() * grid.height(); ++cell) {
        float nearest = std::numeric_limits<float>::infinity();
        for (const auto &mover : run.fleet().movers)
            for (const Vec2 place : {mover.body.position, mover.parking, mover.destination})
                nearest = std::min(nearest, kinetra::distance(place, grid.center(cell)));
        auto result = place_wall(draft, cell);
        if (nearest > farthest && std::holds_alternative<Edit>(result)) {
            farthest = nearest;
            best = edited(std::move(result));
        }
    }
    return best.value();
}

Blueprint hall(Vec2 dimension = {2400, 1200}) {
    Blueprint floor;
    floor.name = "hall";
    floor.dimension = dimension;
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    return floor;
}
Simulation hall_run(const Blueprint &floor) {
    Simulation run(floor, 7);
    run.set_workload(false);
    run.run();
    return run;
}
std::string refusal(const Simulation &run, const Blueprint &wanted) {
    try {
        static_cast<void>(changed_floor(run, wanted));
    } catch (const std::invalid_argument &error) {
        return error.what();
    }
    return {};
}
void check_refused(const Simulation &run, const Blueprint &wanted, const std::string &why) {
    CHECK_MESSAGE(refusal(run, wanted).find(why) != std::string::npos, refusal(run, wanted));
}
}

TEST_CASE("a run with one far wall added goes on under every invariant and loses nothing") {
    for (const std::string name : {"1680x960+", "3840x2400"})
        for (const auto &motion :
             {MotionSettings{}, test::every_switch(), test::with_planner_off(test::every_switch())}) {
            CAPTURE(name);
            auto run = factory(name, motion);
            tick(run, 7000);
            const auto text = snapshot_of(run);
            auto changed = changed_floor(run, with_far_wall(run));
            CHECK(snapshot_of(run) == text);
            const auto faults = test::faults_of_change(run, changed);
            CHECK_MESSAGE(faults.empty(), (faults.empty() ? "" : faults.front()));
            REQUIRE(changed.floor_changes().size() == 1);
            CHECK(changed.floor_changes()[0] == FloorChange{7000, 1, 0, 0});
            test::InvariantChecker checker(motion, changed.blueprint().dimension);
            checker.observe(changed);
            const auto before = changed.production().completed();
            test::PolicyWork work;
            for (int i = 0; i < minute; ++i) {
                changed.tick();
                work.observe(changed);
                checker.observe(changed);
            }
            if (!motion.path_planning)
                CHECK(work.route_recoveries > 0);
            CHECK_MESSAGE(checker.violations() == 0, checker.first_violation());
            CHECK(changed.production().completed() > before);
            CHECK(std::ranges::none_of(changed.fleet().movers, [](const Mover &mover) {
                return mover.lifecycle == MoverLifecycle::unreachable;
            }));
        }
}

TEST_CASE("the same change at the same tick gives the same run, and leaves the old run as it was") {
    for (const auto &motion : {test::every_switch(), test::with_planner_off(test::every_switch())}) {
        CAPTURE(motion.path_planning);
        const auto changed_run = [&motion] {
            auto run = factory("1680x960+", motion);
            tick(run, 3000);
            return changed_floor(run, with_far_wall(run));
        };
        auto one = changed_run(), other = changed_run();
        test::PolicyWork work;
        for (int i = 0; i < minute; ++i) {
            REQUIRE(one.fingerprint() == other.fingerprint());
            one.tick();
            other.tick();
            work.observe(one);
        }
        CHECK(snapshot_of(one) == snapshot_of(other));
        if (!motion.path_planning)
            CHECK(work.route_recoveries > 0);
    }
}

TEST_CASE("the order of the edits does not matter") {
    auto run = factory();
    tick(run, 2500);
    using Step = std::function<Blueprint(const Blueprint &)>;
    const auto unit = [](Model model, Vec2 position) -> Step {
        return [model, position](const Blueprint &floor) {
            return edited(place_unit(floor, model, cell_at(floor, position)));
        };
    };
    const std::vector<Step> steps{[](const Blueprint &floor) { return walled(floor, {360, 1320}); },
                                  unit(Model::kuka, {1800, 120}), unit(Model::manuel, {1800, 1080}),
                                  unit(Model::apm4330, {2040, 600}), unit(Model::apm4221, {1800, 600})};
    const auto larger = edited(resize_floor(draft_of(run), 10, 6));
    auto forward = larger, backward = larger;
    for (const auto &step : steps)
        forward = step(forward);
    for (const auto &step : std::views::reverse(steps))
        backward = step(backward);
    REQUIRE(forward != backward);
    auto one = changed_floor(run, forward), other = changed_floor(run, backward);
    CHECK(snapshot_of(one) == snapshot_of(other));
    CHECK(one.floor_changes().back() == FloorChange{2500, 5, 0, 0});
    for (int i = 0; i < 4000; ++i) {
        one.tick();
        other.tick();
        REQUIRE(one.fingerprint() == other.fingerprint());
    }
}

TEST_CASE("a floor without a net change keeps the run, also when its walls got other names") {
    auto run = factory("8640x4800");
    tick(run, 300);
    auto draft = draft_of(run);
    REQUIRE(draft.zones != run.blueprint().zones);
    draft.name = "My floor";
    auto same = changed_floor(run, draft);
    CHECK(same.blueprint().name == "My floor");
    CHECK(same.floor_changes().empty());
    for (int i = 0; i < 300; ++i) {
        REQUIRE(same.fingerprint() == run.fingerprint());
        same.tick();
        run.tick();
    }
}

TEST_CASE("added stations and movers take part, and the pieces that were there keep their place") {
    auto run = factory();
    tick(run, 4000);
    const auto movers = run.fleet().movers.size(), stations = run.production().producers().size();
    auto floor = edited(resize_floor(draft_of(run), 10, 4));
    const std::vector<std::pair<Model, Vec2>> units{{Model::kuka, {1800, 120}},
                                                    {Model::staubli, {2280, 120}},
                                                    {Model::apm4330, {2280, 840}},
                                                    {Model::apm4220, {1800, 840}}};
    for (const auto &[model, position] : units)
        floor = edited(place_unit(floor, model, cell_at(floor, position)));
    std::ranges::reverse(floor.movers);
    std::ranges::reverse(floor.producers);
    auto changed = changed_floor(run, floor);
    CHECK(test::faults_of_change(run, changed).empty());
    REQUIRE(changed.fleet().movers.size() == movers + 2);
    REQUIRE(changed.production().producers().size() == stations + 2);
    CHECK(changed.floor_changes().back() == FloorChange{4000, 4, 0, 0});
    tick(changed, 3 * minute);
    CHECK(changed.production().products().size() == movers + 2);
    CHECK(changed.motion().contact_ticks() == run.motion().contact_ticks());
    for (std::size_t i = movers; i < movers + 2; ++i)
        CHECK(changed.fleet().movers[i].interactions > 0);
    std::uint64_t used = 0;
    for (std::size_t i = stations; i < stations + 2; ++i)
        used += changed.production().producers()[i].interactions;
    CHECK(used > 0);
}

TEST_CASE("an order that found no station takes the one that is added") {
    const auto whole = starting_floor("My floor");
    const auto kuka = whole.producers.front();
    REQUIRE(kuka.model == Model::kuka);
    Simulation run(edited(delete_piece(whole, {PieceKind::station, 0})), 7);
    run.run();
    tick(run, 500);
    REQUIRE_FALSE(run.production().products().empty());
    REQUIRE(std::ranges::none_of(run.production().products(),
                                 [](const Product &order) { return order.producer.has_value(); }));
    auto changed = changed_floor(run, whole);
    CHECK(changed.production().producers().back().definition == kuka);
    changed.tick();
    CHECK(changed.production().producers().back().queue.size() == whole.producer_max_queue);
    tick(changed, minute);
    CHECK(changed.production().producers().back().interactions > 0);
}

TEST_CASE("orders that wait behind a wall are carried once a change takes one of its cells away") {
    const auto floor = test::walled_floor(12, 9);
    Simulation run(floor, 7);
    run.run();
    tick(run, 20);
    REQUIRE(run.production().products().size() == 12);
    REQUIRE(carried_orders(run) == 0);
    auto open = changed_floor(run, edited(delete_piece(floor, {PieceKind::wall, 0})));
    REQUIRE(open.floor_changes().back() == FloorChange{20, 0, 0, 1});
    auto again = restored(snapshot_of(open));
    tick(open, 1);
    CHECK(carried_orders(open) > 0);
    tick(open, 200);
    tick(again, 201);
    CHECK(snapshot_of(again) == snapshot_of(open));
    tick(run, 1);
    CHECK(carried_orders(run) == 0);
}

TEST_CASE("orders that come after a change shuts the stations off wait") {
    const auto floor = test::walled_floor(12, 9, false);
    Simulation run(floor, 7);
    run.run();
    auto shut = changed_floor(run, test::walled_floor(12, 9));
    tick(run, 20);
    CHECK(carried_orders(run) > 0);
    tick(shut, 20);
    CHECK(shut.production().products().size() == 12);
    CHECK(carried_orders(shut) == 0);
}

TEST_CASE("an order that waits behind a wall takes the mover that a change adds on its side") {
    const auto floor = test::walled_floor(12, 9);
    Simulation run(floor, 7);
    run.run();
    tick(run, 20);
    REQUIRE(carried_orders(run) == 0);
    auto wanted = floor;
    const Vec2 corner{120, floor.dimension.y - 120};
    wanted.movers.push_back({"added", Model::apm4220, corner - mover_spec(Model::apm4220).dimension / 2});
    auto changed = changed_floor(run, wanted);
    REQUIRE(changed.fleet().movers.size() == 13);
    tick(changed, 1);
    REQUIRE(carried_orders(changed) == 1);
    CHECK(changed.fleet().movers[12].product.has_value());
}

TEST_CASE("orders that wait after a change do not each look through the stations again in every tick") {
    constexpr int stations = 60, half_a_second = 100;
    constexpr std::size_t kinds_of_order = 2;
    for (const int movers : {40, 240}) {
        const auto floor = test::walled_floor(movers, stations);
        Simulation run(floor, 7);
        run.run();
        tick(run, movers);
        auto changed = changed_floor(run, edited(delete_piece(floor, {PieceKind::mover, 0})));
        const auto most_looks_in_a_tick = [&] {
            std::size_t most = 0;
            for (int i = 0; i < 3 * half_a_second; ++i) {
                changed.tick();
                REQUIRE(carried_orders(changed) == 0);
                most = std::max(most, changed.production().stations_looked_at());
            }
            return most;
        };
        CAPTURE(movers);
        REQUIRE(changed.production().products().size() == std::size_t(movers));
        CHECK(most_looks_in_a_tick() <= 2 * kinds_of_order * stations);
        for (std::size_t i = 0; i < changed.fleet().movers.size(); ++i)
            changed.toggle_mover(i);
        tick(changed, half_a_second);
        CHECK(most_looks_in_a_tick() <= 2 * kinds_of_order * stations);
    }
}

TEST_CASE("other cells, scale, queues or time cap are refused") {
    auto run = factory();
    tick(run, 100);
    const auto draft = draft_of(run);
    auto queue = draft, cap = draft, scale = draft;
    ++queue.producer_max_queue;
    cap.time_cap += 1;
    scale.length_scale *= 2;
    for (const auto &wanted : {queue, cap, scale})
        check_refused(run, wanted, "stay as they are");
}

TEST_CASE("a wall, station or mover is refused where a mover is or parks, a stop or a closed aisle") {
    auto floor = hall();
    floor.movers = {{"near", Model::apm4220, {240, 240}}, {"far", Model::apm4220, {1640, 640}}};
    floor.producers = {{"KUKA_1", Model::kuka, {1100, 100}, {1022.5f, 222.5f}, false}};
    auto run = hall_run(floor);
    REQUIRE(run.move_to(0, {900, 900}));
    tick(run, 1500);
    REQUIRE_FALSE(run.fleet().movers[0].moving());
    const auto wall = [](Blueprint wanted, Vec2 position) {
        wanted.zones.push_back({"wall_1", position, {200, 200}});
        return wanted;
    };
    check_refused(run, wall(floor, {800, 800}), "near is there now");
    check_refused(run, wall(floor, {200, 200}), "near parks there");
    check_refused(run, wall(floor, {1000, 200}), "a station's stop is there");
    auto on_mover = floor;
    on_mover.movers.push_back({"new", Model::apm4220, {860, 860}});
    check_refused(run, on_mover, "near is there now");
    auto station = floor;
    station.producers.push_back({"KUKA_2", Model::kuka, {900, 900}, {622.5f, 822.5f}, false});
    check_refused(run, station, "near is there now");

    const auto aisle = std::size_t(run.floor_plan().grid().cell({1300, 1100}));
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, aisle, true}));
    check_refused(run, wall(floor, {1400, 1000}), "aisle that is closed");
    CHECK(refusal(run, wall(floor, {0, 0})).empty());
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, aisle, false}));
    CHECK(refusal(run, wall(floor, {1400, 1000})).empty());

    run.schedule({{{DisruptionKind::aisle_block, aisle, true}, run.time() + 1}});
    check_refused(run, wall(floor, {1200, 1000}), "still to be closed");
}

TEST_CASE("a wall may stand right beside a mover's own cell") {
    auto floor = hall();
    floor.movers = {{"mover", Model::apm4350, {282.5f, 242.5f}}};
    floor.cell_size = {240, 240};
    floor.mover_max_extent = 235;
    auto run = hall_run(floor);
    auto wanted = floor;
    wanted.zones = {{"wall_1", {480, 240}, {240, 240}}, {"wall_2", {240, 480}, {240, 240}}};
    auto changed = changed_floor(run, wanted);
    REQUIRE(changed.move_to(0, {360, 120}));
    tick(changed, 1000);
    CHECK_FALSE(changed.fleet().movers[0].moving());
    CHECK(changed.motion().contact_ticks() == 0);
}

TEST_CASE("a larger floor keeps closed aisles, failures and busy places at their column and row") {
    auto run = factory("3840x2400");
    tick(run, 3000);
    const auto old_grid = run.floor_plan().grid();
    int aisle = -1;
    const auto wider = edited(resize_floor(draft_of(run), old_grid.width() + 3, old_grid.height() + 2));
    for (int cell = 0; cell < old_grid.width() * old_grid.height() && aisle < 0; ++cell) {
        if (!run.floor_plan().aisle_origin(cell))
            continue;
        auto attempt = run;
        attempt.disrupt({DisruptionKind::aisle_block, std::size_t(cell), true});
        if (refusal(attempt, wider).empty() && cell / old_grid.width() > 0)
            aisle = cell;
    }
    REQUIRE(aisle >= 0);
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, std::size_t(aisle), true}));
    run.toggle_mover(1);
    run.toggle_producer(2);
    tick(run, 500);
    const auto closed_at = old_grid.center(aisle);
    auto changed = changed_floor(run, wider);
    const auto &grid = changed.floor_plan().grid();
    REQUIRE(grid.width() == old_grid.width() + 3);
    const auto now = std::size_t(grid.cell(closed_at));
    CHECK(now != std::size_t(aisle));
    CHECK(changed.disrupted(DisruptionKind::aisle_block, now));
    CHECK(changed.disrupted(DisruptionKind::mover_failure, 1));
    CHECK(changed.disrupted(DisruptionKind::producer_stop, 2));
    CHECK(run_report(changed).disruptions.front().target == run_report(run).disruptions.front().target);
    for (int cell = 0; cell < old_grid.width() * old_grid.height(); ++cell) {
        const auto there = grid.cell(old_grid.center(cell));
        REQUIRE(changed.floor_plan().presence()[std::size_t(there)] ==
                run.floor_plan().presence()[std::size_t(cell)]);
        REQUIRE(changed.floor_plan().closed_cell(there) == run.floor_plan().closed_cell(cell));
    }
    CHECK(changed.floor_changes().back() == FloorChange{3500, 0, 0, 0});
    REQUIRE(changed.disrupt({DisruptionKind::aisle_block, now, false}));
    CHECK_FALSE(changed.floor_plan().any_closed());
    auto again = restored(snapshot_of(changed));
    tick(changed, 400);
    tick(again, 400);
    CHECK(snapshot_of(again) == snapshot_of(changed));
}

TEST_CASE("a mover that a wall cuts off is unreachable, and goes on once the wall is gone") {
    auto floor = hall({1000, 200});
    floor.movers = {{"mover", Model::apm4220, {40, 40}}};
    auto run = hall_run(floor);
    REQUIRE(run.move_to(0, {900, 100}));
    tick(run, 50);
    REQUIRE(run.fleet().movers[0].moving());
    auto cut = changed_floor(run, walled(floor, {700, 100}));
    CHECK(cut.fleet().movers[0].lifecycle == MoverLifecycle::unreachable);
    tick(cut, 400);
    CHECK(cut.fleet().movers[0].body.position == run.fleet().movers[0].body.position);
    auto open = changed_floor(cut, floor);
    CHECK(open.floor_changes().back() == FloorChange{450, 0, 0, 1});
    CHECK(open.fleet().movers[0].goal_source == GoalKind::manual);
    tick(open, 2000);
    CHECK(kinetra::distance(open.fleet().movers[0].body.position, {900, 100}) < 1);
}

TEST_CASE("a mover sent to a place that becomes a wall goes home") {
    auto floor = hall();
    floor.movers = {{"mover", Model::apm4220, {40, 40}}};
    auto run = hall_run(floor);
    REQUIRE(run.move_to(0, {2300, 1100}));
    tick(run, 100);
    auto changed = changed_floor(run, walled(floor, {2300, 1100}));
    CHECK(changed.fleet().movers[0].goal_source == GoalKind::automatic);
    tick(changed, 3000);
    CHECK_FALSE(changed.fleet().movers[0].moving());
    CHECK(kinetra::distance(changed.fleet().movers[0].body.position, changed.fleet().movers[0].parking) < 1);
}

TEST_CASE("a mover halfway a bend of a one-lane way goes on after a change elsewhere") {
    auto floor = hall({1400, 1400});
    floor.movers = {{"mover", Model::apm4330, {222.5f, 22.5f}}};
    floor.zones = {
        {"left", {0, 0}, {200, 800}}, {"right", {400, 0}, {600, 400}}, {"below", {200, 600}, {800, 200}}};
    int bends = 0;
    for (int ticks = 5; ticks < 400; ticks += 3) {
        CAPTURE(ticks);
        auto run = hall_run(floor);
        REQUIRE(run.move_to(0, {1300, 500}));
        tick(run, ticks);
        const auto &mover = run.fleet().movers[0];
        if (!mover.moving())
            break;
        const auto &grid = run.floor_plan().grid();
        bends += grid.path(mover.body.position, mover.destination, mover.body.half_extents).empty();
        auto changed = changed_floor(run, walled(floor, {1300, 1300}));
        CHECK(changed.fleet().movers[0].moving());
        tick(changed, 2500);
        CHECK(kinetra::distance(changed.fleet().movers[0].body.position, {1300, 500}) < 1);
        CHECK(changed.motion().contact_ticks() == 0);
    }
    CHECK(bends > 0);
}

TEST_CASE(
    "a change that makes an aisle longer or shorter is refused while it is still to be closed or opened") {
    auto floor = hall({2400, 1200});
    floor.zones = {{"end", {1200, 600}, {200, 200}}};
    floor.movers = {{"mover", Model::apm4220, {40, 40}}};
    const auto origin = [](const Simulation &run) {
        return std::size_t(run.floor_plan().grid().cell({1300, 1100}));
    };
    for (const bool closing : {true, false}) {
        CAPTURE(closing);
        auto run = hall_run(floor);
        const auto aisle = origin(run);
        const auto cells = run.floor_plan().aisle_cells(int(aisle));
        run.schedule({{{DisruptionKind::aisle_block, aisle, closing}, 1}});
        const std::string why = "still to be closed or opened";
        auto station = floor;
        station.producers = {{"KUKA_1", Model::kuka, {900, 1100}, {822.5f, 822.5f}, false}};
        const auto &grid = run.floor_plan().grid();
        const Vec2 end = grid.center(cells.front() == int(aisle) ? cells.back() : cells.front());
        check_refused(run, walled(floor, end), why);
        REQUIRE(std::ranges::count(cells, grid.cell({900, 1100})) == 1);
        check_refused(run, station, why);
        auto changed = changed_floor(run, walled(floor, {100, 1100}));
        tick(changed, 300);
        CHECK(changed.floor_plan().any_closed() == closing);
        if (closing)
            CHECK(changed.floor_plan().aisle_cells(int(aisle)) == cells);
    }
}

TEST_CASE("a wall that makes room for a longer aisle by going away is refused before that aisle closes") {
    auto floor = hall({2400, 200});
    floor.zones = {{"end", {1600, 0}, {200, 200}}};
    floor.movers = {{"mover", Model::apm4220, {40, 40}}};
    auto run = hall_run(floor);
    const auto aisle = std::size_t(run.floor_plan().grid().cell({1300, 100}));
    REQUIRE(run.floor_plan().aisle_cells(int(aisle)).size() == 4);
    run.schedule({{{DisruptionKind::aisle_block, aisle, true}, 1}});
    auto open = floor;
    open.zones.clear();
    check_refused(run, open, "still to be closed");
}

TEST_CASE("a wall is refused where a mover at a station's stop would stand partly") {
    auto floor = hall();
    floor.movers = {{"mover", Model::apm4330, {22.5f, 22.5f}}};
    floor.producers = {{"KUKA_1", Model::kuka, {1100, 100}, {1080, 222.5f}, false}};
    auto run = hall_run(floor);
    check_refused(run, walled_anyway(floor, {1300, 300}), "a station's stop is there");
    CHECK(refusal(run, walled_anyway(floor, {900, 300})).empty());
}

TEST_CASE("a mover on its way to a spot beside a new wall ends its trip in the same cell, on every side") {
    auto floor = hall();
    floor.movers = {{"mover", Model::apm4220, {40, 40}}};
    const Vec2 center{1500, 700};
    for (const auto &motion :
         {test::with_plain_reciprocal(), test::every_switch(test::with_plain_reciprocal())})
        for (const Vec2 side : {Vec2{-1, 0}, Vec2{1, 0}, Vec2{0, -1}, Vec2{0, 1}, Vec2{1, 1}, Vec2{-1, 1}}) {
            CAPTURE(side.x);
            CAPTURE(side.y);
            auto run = hall_run(floor);
            run.configure_motion(motion);
            const Vec2 goal = center + side * 90;
            REQUIRE(run.move_to(0, goal));
            tick(run, 100);
            REQUIRE(run.fleet().movers[0].moving());
            REQUIRE(run.fleet().movers[0].destination == goal);
            auto elsewhere = changed_floor(run, walled(floor, {500, 1100}));
            CHECK(elsewhere.fleet().movers[0].destination == goal);
            auto changed = changed_floor(run, walled(floor, center + side * 200));
            const auto &mover = changed.fleet().movers[0];
            CHECK(mover.goal_source == GoalKind::manual);
            CHECK(changed.floor_plan().grid().cell(mover.destination) ==
                  changed.floor_plan().grid().cell(center));
            const auto end = mover.destination;
            tick(changed, 3000);
            CHECK(mover.lifecycle == MoverLifecycle::idle);
            CHECK(kinetra::distance(mover.body.position, end) < 1);
            CHECK(changed.motion().border_contact_ticks() == 0);
        }
}

TEST_CASE("under the guarantee a mover on its way to a spot beside a new wall rests in the same cell, 2 mm "
          "further from the wall") {
    auto floor = hall();
    floor.movers = {{"mover", Model::apm4220, {40, 40}}};
    const Vec2 center{1500, 700};
    const auto motion = test::new_default();
    std::size_t moved_off = 0;
    for (const Vec2 side : {Vec2{-1, 0}, Vec2{1, 0}, Vec2{0, -1}, Vec2{0, 1}, Vec2{1, 1}, Vec2{-1, 1}}) {
        CAPTURE(side.x);
        CAPTURE(side.y);
        auto run = hall_run(floor);
        run.configure_motion(motion);
        REQUIRE(run.move_to(0, center + side * 90));
        tick(run, 100);
        REQUIRE(run.fleet().movers[0].moving());
        auto changed = changed_floor(run, walled(floor, center + side * 200));
        const auto &mover = changed.fleet().movers[0];
        const Vec2 flush = mover.destination;
        tick(changed, 3000);
        CHECK(mover.lifecycle == MoverLifecycle::idle);
        CHECK(changed.floor_plan().grid().cell(mover.body.position) ==
              changed.floor_plan().grid().cell(center));
        const Vec2 off = mover.body.position - flush;
        CAPTURE(off.x);
        CAPTURE(off.y);
        const Vec2 away = side.y == 0 ? side * -2.03f : Vec2{0, side.y * -2.03f};
        CHECK(kinetra::distance(off, away) < 0.05f);
        moved_off += kinetra::length(off) > 1;
        CHECK(changed.motion().border_contact_ticks() == 0);
    }
    CHECK(moved_off == 6);
}

TEST_CASE("a mover sent back and forth keeps both ends when a wall comes beside one") {
    auto floor = hall();
    floor.movers = {{"mover", Model::apm4220, {40, 40}}};
    auto run = hall_run(floor);
    REQUIRE(run.shuttle(0, {1590, 100}));
    tick(run, 200);
    auto changed = changed_floor(run, walled(floor, {1700, 100}));
    int turns = 0;
    Vec2 heading = changed.fleet().movers[0].destination;
    for (int i = 0; i < 12000; ++i) {
        changed.tick();
        turns += changed.fleet().movers[0].destination != heading;
        heading = changed.fleet().movers[0].destination;
    }
    CHECK(turns >= 3);
    CHECK(changed.shuttle().contains(0));
    CHECK(changed.motion().border_contact_ticks() == 0);
}

TEST_CASE("a mover cut off by a closed aisle at a change goes on when it opens, failed or halfway a bend") {
    auto floor = hall({1400, 1400});
    floor.movers = {{"mover", Model::apm4330, {222.5f, 22.5f}}};
    floor.zones = {
        {"left", {0, 0}, {200, 800}}, {"right", {400, 0}, {600, 400}}, {"below", {200, 600}, {800, 200}}};
    const Vec2 goal{1300, 500};
    int bends = 0;
    for (int ticks = 5; ticks < 300; ticks += 5)
        for (const int fails : {0, 1, 2}) {
            CAPTURE(ticks);
            CAPTURE(fails);
            auto run = hall_run(floor);
            const auto aisle = std::size_t(run.floor_plan().grid().cell({1100, 300}));
            REQUIRE(run.move_to(0, goal));
            tick(run, ticks);
            const auto &mover = run.fleet().movers[0];
            if (run.floor_plan().grid().center(run.floor_plan().grid().cell(mover.body.position)).x > 900)
                break;
            bends += run.floor_plan()
                         .grid()
                         .path(mover.body.position, mover.destination, mover.body.half_extents)
                         .empty();
            if (fails == 1)
                run.toggle_mover(0);
            REQUIRE(run.disrupt({DisruptionKind::aisle_block, aisle, true}));
            auto changed = changed_floor(run, walled(floor, {1300, 1300}));
            CHECK(changed.fleet().movers[0].lifecycle == MoverLifecycle::unreachable);
            if (fails == 2)
                changed.toggle_mover(0);
            tick(changed, 20);
            REQUIRE(changed.disrupt({DisruptionKind::aisle_block, aisle, false}));
            if (fails > 0) {
                tick(changed, 20);
                CHECK(changed.fleet().movers[0].body.position == mover.body.position);
                changed.toggle_mover(0);
            }
            tick(changed, 2500);
            CHECK(kinetra::distance(changed.fleet().movers[0].body.position, goal) < 1);
            CHECK(changed.motion().contact_ticks() == 0);
        }
    CHECK(bends > 0);
}

namespace {
Simulation scene(const std::string &name, bool every_switch) {
    const auto path = test::showcase_blueprint(name);
    Simulation run(load_blueprint(path), 7);
    apply_scenario(load_scenario(path).value(), run);
    if (every_switch)
        run.configure_motion(test::every_switch());
    run.run();
    return run;
}
Simulation scene_on_the_new_default(const std::string &name) {
    const auto path = test::showcase_blueprint(name);
    auto scenario = load_scenario(path).value();
    REQUIRE_FALSE(scenario.motion.path_planning);
    scenario.motion = test::with_planner_off(scenario.motion);
    Simulation run(load_blueprint(path), 7);
    apply_scenario(scenario, run);
    run.run();
    return run;
}
Blueprint one_column_more(const Simulation &run) {
    const auto &grid = run.floor_plan().grid();
    return edited(resize_floor(draft_of(run), grid.width() + 1, grid.height()));
}
std::ptrdiff_t left_behind(Simulation run) {
    std::vector<bool> arrived(run.fleet().movers.size());
    for (int i = 0; i < 6000 && std::ranges::count(arrived, false) > 0; ++i) {
        run.tick();
        for (std::size_t mover = 0; mover < arrived.size(); ++mover)
            if (run.fleet().movers[mover].lifecycle == MoverLifecycle::idle)
                arrived[mover] = true;
    }
    CHECK(run.motion().contact_ticks() == 0);
    return std::ranges::count(arrived, false);
}
}

TEST_CASE("a change in the middle of a passing or a retreat leaves no mover behind") {
    const std::vector<std::pair<std::string, bool>> scenes{
        {"corridor-passing", true},    {"corridor-recovery", false}, {"corridor-recovery", true},
        {"h-crossing", false},         {"junction-crossing", false}, {"junction-crossing", true},
        {"predictive-passing", false}, {"predictive-passing", true}};
    for (const auto &[name, every_switch] : scenes) {
        CAPTURE(name);
        CAPTURE(every_switch);
        auto run = every_switch ? scene(name, true) : scene_on_the_new_default(name);
        for (int at = 60; at <= 1200; at += 60) {
            CAPTURE(at);
            tick(run, 60);
            CHECK(left_behind(changed_floor(run, one_column_more(run))) == 0);
        }
    }
}

TEST_CASE("a mover that makes way at a change goes on to its bay and comes home") {
    auto run = scene("make-way", false);
    run.record_events(true);
    const auto yields = [](const Simulation &at) {
        return at.fleet().movers[1].goal_source == GoalKind::making_way;
    };
    while (!yields(run) && run.ticks() < 2000)
        run.tick();
    REQUIRE(yields(run));
    tick(run, 10);
    const auto bay = run.fleet().movers[1].destination;
    auto changed = changed_floor(run, one_column_more(run));
    CHECK(changed.fleet().movers[1].destination == bay);
    auto again = restored(snapshot_of(changed));
    bool in_bay = false, home = false;
    for (int i = 0; i < 3000 && !home; ++i) {
        changed.tick();
        again.tick();
        const auto &mover = changed.fleet().movers[1];
        in_bay = in_bay || kinetra::distance(mover.body.position, bay) < 1;
        home = in_bay && !yields(changed) && kinetra::distance(mover.body.position, mover.parking) < 1;
    }
    CHECK(in_bay);
    CHECK(home);
    CHECK(snapshot_of(again) == snapshot_of(changed));
}

TEST_CASE("a snapshot just after a change restores the run, which goes on with the same fingerprints") {
    for (const auto &motion : {MotionSettings{}, test::every_switch()}) {
        auto run = factory("1680x960+", motion);
        run.record_events(true);
        tick(run, 5000);
        auto changed = changed_floor(run, with_far_wall(run));
        const auto text = snapshot_of(changed);
        CHECK(text.starts_with("kinetra-snapshot 1 i4sim 8 tick 5000 "));
        CHECK(text.find("\ni4sim-state 12\n") != std::string::npos);
        auto again = restored(text);
        CHECK(snapshot_of(again) == text);
        CHECK(again.floor_changes() == changed.floor_changes());
        for (int i = 0; i < minute; ++i) {
            changed.tick();
            again.tick();
            REQUIRE(again.fingerprint() == changed.fingerprint());
        }
        CHECK(snapshot_of(again) == snapshot_of(changed));
    }
}

TEST_CASE(
    "a mover standing still against a border touches the same border after the borders are renumbered") {
    auto floor = hall();
    floor.zones = {{"wall_1", {1000, 600}, {200, 200}}};
    floor.movers = {{"touching", Model::apm4220, {892, 640}}};
    auto run = hall_run(floor);
    run.toggle_mover(0);
    tick(run, 50);
    REQUIRE(run.motion().border_contact_ticks() > 0);
    const auto per_tick = run.motion().border_contact_ticks() / run.ticks();
    auto changed = changed_floor(run, walled(walled(floor, {100, 100}), {500, 300}));
    CHECK(changed.motion().border_contact_ticks() == run.motion().border_contact_ticks());
    CHECK(changed.motion().collisions() == run.motion().collisions());
    auto again = restored(snapshot_of(changed));
    for (int i = 0; i < 200; ++i) {
        changed.tick();
        again.tick();
        REQUIRE(snapshot_of(again) == snapshot_of(changed));
    }
    CHECK(changed.motion().border_contact_ticks() == run.motion().border_contact_ticks() + 200 * per_tick);

    auto open = floor;
    open.zones.clear();
    auto freed = changed_floor(run, open);
    tick(freed, 200);
    CHECK(freed.motion().border_contact_ticks() == run.motion().border_contact_ticks());
}

TEST_CASE("a snapshot keeps a reopened aisle that a wall covers since the change") {
    auto floor = hall();
    floor.movers = {{"mover", Model::apm4220, {40, 40}}};
    auto run = hall_run(floor);
    const auto aisle = std::size_t(run.floor_plan().grid().cell({1300, 1100}));
    tick(run, 10);
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, aisle, true}));
    tick(run, 10);
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, aisle, false}));
    auto changed = changed_floor(run, walled(floor, {1300, 1100}));
    auto again = restored(snapshot_of(changed));
    CHECK(again.disruptions() == changed.disruptions());
    CHECK(run_report(again).disruptions.front().target == run_report(run).disruptions.front().target);
    CHECK(snapshot_of(again) == snapshot_of(changed));
}

TEST_CASE("a snapshot of a changed run refuses a version, count or tick that does not fit") {
    auto run = factory();
    tick(run, 100);
    const auto unchanged = snapshot_of(run);
    CHECK(unchanged.starts_with("kinetra-snapshot 1 i4sim 7 "));
    const auto text = snapshot_of(changed_floor(run, with_far_wall(run)));
    const auto replaced = [](std::string where, const std::string &old, const std::string &now) {
        const auto at = where.find(old);
        REQUIRE(at != std::string::npos);
        return where.replace(at, old.size(), now);
    };
    CHECK_THROWS_WITH_AS(restored(replaced(text, " i4sim 8 ", " i4sim 7 ")),
                         doctest::Contains("does not match its state"), std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced(unchanged, " i4sim 7 ", " i4sim 8 ")),
                         doctest::Contains("does not match its state"), std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced(text, "\nfloor_change 100 ", "\nfloor_change 101 ")),
                         doctest::Contains("invalid floor change tick"), std::runtime_error);
    CHECK_THROWS_AS(restored(replaced(text, "\nfloor_change 100 1 ", "\nfloor_change 100 2 ")),
                    std::runtime_error);
    CHECK_THROWS_AS(restored(replaced(text, "\nfloor_changes 1\n", "\nfloor_changes 0\n")),
                    std::runtime_error);
    CHECK_THROWS_AS(restored(replaced(text, "\ni4sim-state 12\n", "\ni4sim-state 11\n")), std::runtime_error);
}

TEST_CASE("a change is one event with its counts, and the events before it stay") {
    auto run = factory();
    run.record_events(true);
    tick(run, 4000);
    const auto events = run.event_log().size();
    const auto changed = changed_floor(run, with_far_wall(run));
    REQUIRE(changed.event_log().recording());
    REQUIRE(changed.event_log().size() == events + 1);
    const auto &event = changed.event_log().events().back();
    CHECK(event.kind == EventKind::floor_changed);
    CHECK(event.tick == 4000);
    CHECK(event.floor_change == FloorChange{4000, 1, 0, 0});
    const auto entry = log_entry(event);
    CHECK(entry.message == "floor_changed");
    REQUIRE(entry.fields.size() == 3);
    CHECK(entry.fields[0].key == "added");
}

TEST_CASE("a stall under way at a change ends there and keeps its place in the report") {
    auto floor = hall({1400, 200});
    floor.movers = {{"held", Model::apm4220, {640, 40}}, {"behind", Model::apm4220, {40, 40}}};
    auto run = hall_run(floor);
    run.toggle_mover(0);
    REQUIRE(run.move_to(1, {1300, 100}));
    const auto stalling = [&run] {
        return !run.stalls().records().empty() && !run.stalls().records().back().ended;
    };
    while (!stalling() && run.ticks() < 3000)
        run.tick();
    tick(run, 10);
    REQUIRE(stalling());
    const auto at = run.ticks();
    const auto stalls = run.stalls().stall_count();
    auto changed = changed_floor(run, edited(resize_floor(draft_of(run), 8, 1)));
    CHECK(changed.stalls().records()[run.stalls().records().size() - 1].ended == at);
    tick(changed, 1000);
    CHECK(changed.stalls().stall_count() > stalls);
    CHECK_FALSE(run_report(changed).stalls.empty());
}

TEST_CASE("what a change cuts off ends in the event log before the change, and starts anew after it") {
    const auto cut = [](Simulation run, EventKind start, EventKind end, int ticks_after) {
        run.configure_motion(test::with_planner_off(run.motion_settings()));
        run.record_events(true);
        const auto open = [&run] { return test::open_spells(run.event_log().events()).open; };
        const auto last = [&run] {
            return run.event_log().empty() ? EventKind::contact : run.event_log().events().back().kind;
        };
        while (last() != start && run.ticks() < 13000)
            run.tick();
        REQUIRE(last() == start);
        REQUIRE_FALSE(open().empty());
        const auto events = run.event_log().size();
        auto changed = changed_floor(run, one_column_more(run));
        const auto faults = test::faults_of_change(run, changed);
        CHECK_MESSAGE(faults.empty(), (faults.empty() ? "" : faults.front()));
        const auto added = changed.event_log().events().subspan(events);
        CHECK(std::ranges::count(added, end, &SimulationEvent::kind) > 0);
        CHECK(run.event_log().size() == events);

        auto silent = run;
        silent.record_events(false);
        silent.clear_events();
        auto other = changed_floor(silent, one_column_more(run));
        CHECK(other.event_log().empty());
        CHECK(snapshot_of(other) == snapshot_of(changed));
        tick(changed, ticks_after);
        const auto spells = test::open_spells(changed.event_log().events());
        CHECK_MESSAGE(spells.faults.empty(), (spells.faults.empty() ? "" : spells.faults.front()));
        return changed;
    };
    const auto ended = [](const Simulation &run, EventKind kind) {
        const auto events = run.event_log().events();
        const auto at = std::ranges::find_if(events, [kind, &run](const SimulationEvent &event) {
            return event.kind == kind && event.tick == run.floor_changes()[0].tick;
        });
        REQUIRE(at != events.end());
        return *at;
    };
    const auto passing =
        cut(scene("predictive-passing", false), EventKind::passing_formed, EventKind::passing_ended, 6000);
    CHECK(ended(passing, EventKind::passing_ended).end == PassingEnd::goal_changed);
    CHECK(test::count(passing.event_log().events(), EventKind::passing_formed) > 1);

    const auto way =
        cut(scene("make-way", false), EventKind::make_way_started, EventKind::make_way_ended, 3000);
    CHECK(ended(way, EventKind::make_way_ended).make_way_end == MakeWayEnd::cancelled);

    auto floor = hall({1400, 200});
    floor.movers = {{"held", Model::apm4220, {640, 40}}, {"behind", Model::apm4220, {40, 40}}};
    auto row = hall_run(floor);
    row.toggle_mover(0);
    REQUIRE(row.move_to(1, {1300, 100}));
    const auto stall = cut(row, EventKind::stall_started, EventKind::stall_ended, 1000);
    CHECK(ended(stall, EventKind::stall_ended).movers[0] == 1);
    CHECK(ended(stall, EventKind::stall_ended).stall.has_value());
    CHECK(test::count(stall.event_log().events(), EventKind::stall_started) >= 2);

    MotionSettings relief;
    relief.profile = SteeringProfile::reciprocal;
    relief.route_recovery = relief.make_way = relief.right_of_way = true;
    Simulation crowded(load_blueprint(test::blueprint_directory() / "4320x2400.json"), 139);
    crowded.configure_motion(relief);
    crowded.run();
    static_cast<void>(cut(crowded, EventKind::right_of_way_granted, EventKind::right_of_way_ended, 1000));
}

TEST_CASE("a make-way that ended before a change does not end again, and an unchanged floor ends nothing") {
    auto run = scene("make-way", false);
    run.record_events(true);
    const auto ends = [](const Simulation &at) {
        return test::count(at.event_log().events(), EventKind::make_way_ended);
    };
    while (ends(run) == 0 && run.ticks() < 6000)
        run.tick();
    REQUIRE(ends(run) == 1);
    REQUIRE(run.fleet().movers[1].goal_source == GoalKind::making_way);
    const auto changed = changed_floor(run, one_column_more(run));
    CHECK(ends(changed) == 1);
    CHECK(test::faults_of_change(run, changed).empty());

    auto stalling = scene("make-way", false);
    stalling.record_events(true);
    while (test::open_spells(stalling.event_log().events()).open.empty() && stalling.ticks() < 6000)
        stalling.tick();
    const auto same = changed_floor(stalling, draft_of(stalling));
    CHECK(same.floor_changes().empty());
    CHECK(same.event_log().size() == stalling.event_log().size());
}

TEST_CASE("a session changes the floor of its run and raises the generation once") {
    BlueprintSession session(7, true, 200);
    REQUIRE(session.load(test::blueprint_directory() / "1680x960+.json"));
    for (int i = 0; i < 500; ++i)
        session.simulation().tick();
    const auto generation = session.generation();
    REQUIRE(session.change_floor(draft_of(session.simulation())));
    CHECK(session.generation() == generation);
    const auto wanted = with_far_wall(session.simulation());
    REQUIRE(session.change_floor(wanted));
    CHECK(session.generation() == generation + 1);
    CHECK(session.simulation().ticks() == 500);
    auto queue = wanted;
    ++queue.producer_max_queue;
    CHECK_FALSE(session.change_floor(queue));
    CHECK(session.message().find("stay as they are") != std::string::npos);
    CHECK(session.generation() == generation + 1);
    session.restart();
    CHECK(session.simulation().ticks() == 0);
    CHECK(session.simulation().floor_changes().empty());
    CHECK(session.simulation().blueprint().zones.size() == 1);

    REQUIRE(session.load(test::showcase_blueprint("corridor-passing")));
    CHECK_FALSE(session.change_floor(draft_of(session.simulation())));
}

namespace {
std::vector<std::pair<std::string, double>> counts_of(const Simulation &run) {
    const auto &motion = run.motion();
    const auto counted = [&run](EventKind kind) {
        return double(test::count(run.event_log().events(), kind));
    };
    std::vector<std::pair<std::string, double>> counts{
        {"contacts", double(motion.collisions())},
        {"contact events", counted(EventKind::contact)},
        {"contact ticks", double(motion.contact_ticks())},
        {"contact seconds", motion.contact_seconds()},
        {"border contact ticks", double(motion.border_contact_ticks())},
        {"safety stops", double(motion.safety_stops())},
        {"safety stop events", counted(EventKind::safety_stop)},
        {"safety stop ticks", double(motion.safety_stop_ticks())},
        {"border safety stop ticks", double(motion.border_safety_stop_ticks())},
        {"infeasible safety stop ticks", double(motion.infeasible_safety_stop_ticks())},
        {"safety cuts", double(motion.safety_cuts())},
        {"negligible safety cuts", double(motion.negligible_safety_cuts())},
        {"avoidance limited", double(motion.avoidance_limited())},
        {"infeasible solves", double(motion.infeasible_solves())},
        {"unguarded solves", double(motion.unguarded_solves())},
        {"stalls", double(run.stalls().stall_count())},
        {"stall events", counted(EventKind::stall_started)},
        {"orders", double(run.production().products().size())},
        {"completed orders", double(run.production().completed())}};
    for (std::size_t i = 0; i < run.fleet().movers.size(); ++i) {
        const auto &mover = run.fleet().movers[i];
        const auto &id = mover.definition.id;
        counts.emplace_back(id + " distance", mover.distance);
        counts.emplace_back(id + " idle ticks", double(mover.idle_ticks));
        counts.emplace_back(id + " transport ticks", double(mover.transport_ticks));
        counts.emplace_back(id + " interactions", double(mover.interactions));
        counts.emplace_back(id + " collision ticks", double(mover.collision_ticks));
        counts.emplace_back(id + " contact seconds", mover.contact_seconds);
        counts.emplace_back(id + " waiting now", run.waiting(i).current);
        counts.emplace_back(id + " waiting", run.waiting(i).total);
    }
    for (const auto &station : run.production().producers()) {
        const auto &id = station.definition.id;
        counts.emplace_back(id + " interactions", double(station.interactions));
        counts.emplace_back(id + " processing ticks", double(station.processing_ticks));
        counts.emplace_back(id + " idle ticks", double(station.idle_ticks));
        counts.emplace_back(id + " queue", double(station.queue.size()));
    }
    return counts;
}
void check_same_counts(const Simulation &kept, const Simulation &changed) {
    for (const auto &[what, count] : counts_of(kept)) {
        CAPTURE(what);
        const auto now = counts_of(changed);
        const auto at = std::ranges::find(now, what, &std::pair<std::string, double>::first);
        REQUIRE(at != now.end());
        CHECK(at->second == count);
    }
}
Blueprint touching_floor() {
    auto floor = hall();
    floor.zones = {{"touched", {1000, 600}, {200, 200}}, {"far", {2200, 0}, {200, 200}}};
    floor.movers = {{"at wall", Model::apm4220, {892, 640}},
                    {"left", Model::apm4220, {240, 240}},
                    {"right", Model::apm4220, {350, 240}}};
    return floor;
}
Simulation touching_run(bool counting = true) {
    auto run = hall_run(touching_floor());
    run.record_events(true);
    run.switch_system(detail::motion_system::contacts, counting);
    for (std::size_t i = 0; i < run.fleet().movers.size(); ++i)
        run.toggle_mover(i);
    tick(run, 50);
    return run;
}
Blueprint without(const Blueprint &floor, const std::string &wall) {
    auto fewer = floor;
    std::erase_if(fewer.zones, [&wall](const auto &zone) { return zone.id == wall; });
    return fewer;
}
}

TEST_CASE("a contact that goes on through changes stays one contact, of two movers and with a wall") {
    const auto floor = touching_floor();
    auto run = touching_run();
    REQUIRE(run.motion().collisions() == 2);
    REQUIRE(run.motion().border_contact_ticks() == 50);
    REQUIRE(run.motion().contact_ticks() == 100);
    const auto added = edited(place_unit(floor, Model::apm4220, cell_at(floor, {1700, 300})));
    const std::vector<std::pair<std::string, Blueprint>> floors{
        {"a wall with lower borders added", walled(floor, {100, 900})},
        {"a wall with higher borders added", walled(floor, {1900, 1100})},
        {"a wall removed", without(floor, "far")},
        {"a wall added and one removed", without(walled(floor, {100, 900}), "far")},
        {"the touched side made longer", walled(floor, {1100, 900})},
        {"a mover added", added},
        {"a mover and a wall added", walled(added, {100, 900})},
        {"a larger floor", edited(resize_floor(floor, 14, 8))}};
    for (const auto &[what, wanted] : floors) {
        CAPTURE(what);
        auto kept = run, changed = changed_floor(run, wanted);
        REQUIRE(changed.floor_changes().size() == 1);
        auto again = restored(snapshot_of(changed));
        CHECK(snapshot_of(again) == snapshot_of(changed));
        for (const int ticks : {1, 4, 200}) {
            CAPTURE(ticks);
            tick(kept, ticks);
            tick(changed, ticks);
            tick(again, ticks);
            check_same_counts(kept, changed);
            CHECK(snapshot_of(again) == snapshot_of(changed));
        }
    }

    auto kept = run, changed = run;
    for (const auto &[what, wanted] : floors) {
        if (what.starts_with("a mover") || what.starts_with("a larger"))
            continue;
        changed = changed_floor(changed, wanted);
        tick(changed, 10);
        tick(kept, 10);
    }
    REQUIRE(changed.floor_changes().size() == 5);
    check_same_counts(kept, changed);
}

TEST_CASE("a side that a change makes shorter is still the same contact") {
    auto floor = touching_floor();
    floor.zones.push_back({"above", {1000, 400}, {200, 200}});
    floor.zones.push_back({"below", {1000, 800}, {200, 200}});
    auto run = hall_run(floor);
    run.record_events(true);
    run.toggle_mover(0);
    tick(run, 50);
    REQUIRE(run.motion().border_contact_ticks() == 50);
    for (const auto &wanted :
         {without(floor, "above"), without(floor, "below"), without(without(floor, "above"), "below")}) {
        auto kept = run, changed = changed_floor(run, wanted);
        tick(kept, 200);
        tick(changed, 200);
        check_same_counts(kept, changed);
    }
}

TEST_CASE("a contact ends with its wall, and one that starts after a change counts once") {
    const auto floor = touching_floor();
    const auto run = touching_run();
    auto freed = changed_floor(run, without(floor, "touched"));
    auto kept = run;
    tick(freed, 200);
    tick(kept, 200);
    CHECK(freed.motion().border_contact_ticks() == run.motion().border_contact_ticks());
    CHECK(freed.motion().collisions() == run.motion().collisions());
    CHECK(test::count(freed.event_log().events(), EventKind::contact) == 2);
    CHECK(freed.motion().contact_ticks() == kept.motion().contact_ticks() - 200);

    const auto uncounted = touching_run(false);
    REQUIRE(uncounted.motion().collisions() == 0);
    auto changed = changed_floor(uncounted, walled(floor, {100, 900}));
    changed.switch_system(detail::motion_system::contacts, true);
    tick(changed, 200);
    CHECK(changed.motion().collisions() == 2);
    CHECK(test::count(changed.event_log().events(), EventKind::contact) == 2);
}

TEST_CASE("a safety stop that goes on through changes is one stop") {
    auto floor = hall();
    floor.movers = {{"west", Model::apm4220, {300, 640}}, {"east", Model::apm4220, {1300, 640}}};
    auto run = hall_run(floor);
    MotionSettings head_on;
    head_on.profile = SteeringProfile::original;
    head_on.speed = 6 * 200;
    head_on.acceleration_limit = 6 * 200 * 200;
    head_on.horizon = 4.0 / 200;
    run.configure_motion(head_on);
    run.record_events(true);
    REQUIRE(run.move_to(0, {1500, 700}));
    REQUIRE(run.move_to(1, {200, 700}));
    while (run.motion().safety_stop_ticks() == 0 && run.ticks() < 1000)
        run.tick();
    REQUIRE(run.motion().safety_stop_ticks() == 2);
    REQUIRE(run.motion().safety_stops() == 2);
    auto changed = run;
    for (int i = 0; i < 5; ++i) {
        changed = changed_floor(changed, with_far_wall(changed));
        auto again = restored(snapshot_of(changed));
        changed.tick();
        again.tick();
        CHECK(snapshot_of(again) == snapshot_of(changed));
    }
    REQUIRE(changed.floor_changes().size() == 5);
    const auto events = changed.event_log().events();
    for (const std::size_t mover : {0u, 1u})
        CHECK(std::ranges::count_if(events, [mover](const SimulationEvent &event) {
                  return event.kind == EventKind::safety_stop && event.movers[0] == mover;
              }) == 1);
    CHECK(changed.motion().safety_stops() == std::uint64_t(test::count(events, EventKind::safety_stop)));
    CHECK(changed.motion().safety_stop_ticks() == changed.motion().safety_stops() + 10);
}

TEST_CASE("the ends of a change stand by the mover that makes way, also when the trips cross") {
    auto motion = test::with_plain_reciprocal();
    motion.heatmap = false;
    motion.make_way = true;
    const auto lane = load_blueprint(test::showcase_blueprint("make-way"));
    auto lanes = lane;
    lanes.dimension.y *= 2;
    const Vec2 below{0, lane.dimension.y};
    for (auto zone : lane.zones) {
        zone.id += " below";
        zone.position += below;
        lanes.zones.push_back(zone);
    }
    auto through = lane.movers[0], parked = lane.movers[1];
    for (auto *mover : {&through, &parked}) {
        mover->id += " below";
        mover->position += below;
    }
    for (const bool crossed : {false, true}) {
        CAPTURE(crossed);
        lanes.movers = crossed ? std::vector{through, lane.movers[0], lane.movers[1], parked}
                               : std::vector{lane.movers[0], through, lane.movers[1], parked};
        Simulation run(lanes, 7);
        run.configure_motion(motion);
        run.record_events(true);
        run.run();
        const Vec2 goal{1100, 300};
        run.move_to(crossed ? 1 : 0, goal);
        run.move_to(crossed ? 0 : 1, goal + below);
        const auto started = [&run] {
            return std::ranges::count(run.event_log().events(), EventKind::make_way_started,
                                      &SimulationEvent::kind);
        };
        while (started() < 2 && run.ticks() < 6000)
            run.tick();
        REQUIRE(started() == 2);
        const auto &grid = run.floor_plan().grid();
        const auto changed =
            changed_floor(run, edited(resize_floor(draft_of(run), grid.width() + 1, grid.height())));
        std::vector<std::array<std::size_t, 2>> ends;
        for (const auto &event : changed.event_log().events())
            if (event.kind == EventKind::make_way_ended)
                ends.push_back({event.movers[0], event.movers[1]});
        CHECK(ends == (crossed ? std::vector<std::array<std::size_t, 2>>{{1, 2}, {0, 3}}
                               : std::vector<std::array<std::size_t, 2>>{{0, 2}, {1, 3}}));
        for (const auto &fault : test::faults_of_change(run, changed))
            FAIL_CHECK(fault);
    }
}

TEST_CASE("three movers that make way end it in the order of their numbers, whichever lane each stands in") {
    auto motion = test::with_plain_reciprocal();
    motion.make_way = true;
    const auto lane = load_blueprint(test::showcase_blueprint("make-way"));
    std::array<std::size_t, 3> lanes_of_the_parked{0, 1, 2};
    do {
        CAPTURE(lanes_of_the_parked);
        auto floor = lane;
        floor.dimension.y *= 3;
        floor.zones.clear();
        floor.movers.clear();
        const auto placed = [&](auto piece, std::size_t row) {
            piece.id += " in lane " + std::to_string(row);
            piece.position.y += float(row) * lane.dimension.y;
            return piece;
        };
        for (std::size_t row = 0; row < 3; ++row) {
            for (const auto &zone : lane.zones)
                floor.zones.push_back(placed(zone, row));
            floor.movers.push_back(placed(lane.movers[0], row));
        }
        for (const auto row : lanes_of_the_parked)
            floor.movers.push_back(placed(lane.movers[1], row));
        Simulation run(floor, 7);
        run.configure_motion(motion);
        run.record_events(true);
        run.run();
        for (std::size_t row = 0; row < 3; ++row)
            REQUIRE(run.move_to(row, {1100, 300 + float(row) * lane.dimension.y}));
        const auto started = [&run] {
            return std::ranges::count(run.event_log().events(), EventKind::make_way_started,
                                      &SimulationEvent::kind);
        };
        while (started() < 3 && run.ticks() < 6000)
            run.tick();
        REQUIRE(started() == 3);
        const auto &grid = run.floor_plan().grid();
        const auto changed =
            changed_floor(run, edited(resize_floor(draft_of(run), grid.width() + 1, grid.height())));
        std::vector<std::array<std::size_t, 2>> ends, wanted;
        for (const auto &event : changed.event_log().events())
            if (event.kind == EventKind::make_way_ended)
                ends.push_back({event.movers[1], event.movers[0]});
        for (std::size_t place = 0; place < 3; ++place)
            wanted.push_back({3 + place, lanes_of_the_parked[place]});
        CHECK(ends == wanted);
        for (const auto &fault : test::faults_of_change(run, changed))
            FAIL_CHECK(fault);
    } while (std::ranges::next_permutation(lanes_of_the_parked).found);
}

TEST_CASE("every count goes on after a change as it does in the run that was kept") {
    for (const std::string name : {"1680x960+", "3840x2400"})
        for (const auto &motion : {MotionSettings{}, test::every_switch()}) {
            CAPTURE(name);
            auto run = factory(name, motion);
            run.record_events(true);
            tick(run, 6000);
            REQUIRE(run.stalls().stall_count() == 0);
            for (std::size_t i = 0; i < run.fleet().movers.size(); ++i)
                run.toggle_mover(i);
            tick(run, 1);
            auto kept = run, changed = changed_floor(run, with_far_wall(run));
            auto again = restored(snapshot_of(changed));
            for (const int ticks : {1, 20, 3000}) {
                CAPTURE(ticks);
                tick(kept, ticks);
                tick(changed, ticks);
                tick(again, ticks);
                check_same_counts(kept, changed);
                CHECK(changed.summary() == kept.summary());
                CHECK(std::ranges::equal(changed.floor_plan().presence(), kept.floor_plan().presence()));
                CHECK(snapshot_of(again) == snapshot_of(changed));
            }
        }
}

TEST_CASE("random edits at random ticks keep every rule") {
    std::size_t changes = 0;
    std::uint64_t junction_stops = 0, corridor_stops = 0, passing = 0;
    for (const auto &floor : test::shipped_floors()) {
        const auto name = floor.stem().string();
        CAPTURE(name);
        const bool largest = name == "8640x4800";
        for (std::uint32_t seed = 1; seed <= (largest ? 1u : 4u); ++seed) {
            CAPTURE(seed);
            test::RandomEdits edits{.floor = floor,
                                    .seed = seed,
                                    .motion = seed % 2 ? MotionSettings{} : test::every_switch(),
                                    .ticks = largest ? 600u : 3000u,
                                    .longest_pause = 400,
                                    .disturb = true};
            const auto outcome = test::run_random_edits(edits);
            changes += outcome.changes;
            if (seed % 2 == 0) {
                edits.motion = test::with_planner_off(edits.motion);
                const auto planner_off = test::run_random_edits(edits);
                junction_stops += planner_off.work.junction_stops;
                corridor_stops += planner_off.work.corridor_stops;
                passing += planner_off.work.passing;
                CHECK_MESSAGE(planner_off.faults.empty(),
                              (planner_off.faults.empty() ? "" : planner_off.faults.front()));
            }
            CHECK_MESSAGE(outcome.faults.empty(), (outcome.faults.empty() ? "" : outcome.faults.front()));
        }
    }
    CHECK(changes > 150);
    CHECK(junction_stops > 0);
    CHECK(corridor_stops > 0);
    CHECK(passing > 0);
}

TEST_CASE("random edits at random ticks keep every rule on the wait-for graph") {
    for (const bool planner_off : {false, true}) {
        CAPTURE(planner_off);
        auto motion = test::every_switch();
        motion.geometry.guaranteed_avoidance = true;
        motion.planning.wait_for_graph = motion.planning.detour_clearance = true;
        if (planner_off)
            motion = test::with_planner_off(motion);
        std::size_t changes = 0;
        std::uint64_t yields = 0, right_of_way = 0;
        for (const auto &floor : test::shipped_floors()) {
            const auto name = floor.stem().string();
            if (!name.starts_with("1680x960"))
                continue;
            CAPTURE(name);
            const auto outcome = test::run_random_edits({.floor = floor,
                                                         .seed = 5,
                                                         .motion = motion,
                                                         .ticks = 3000,
                                                         .longest_pause = 300,
                                                         .disturb = true});
            changes += outcome.changes;
            yields += outcome.yields;
            CHECK_MESSAGE(outcome.faults.empty(), (outcome.faults.empty() ? "" : outcome.faults.front()));
        }
        for (const std::uint32_t seed : {4U, 5U, 6U, 7U}) {
            CAPTURE(seed);
            const auto outcome =
                test::run_random_edits({.floor = test::blueprint_directory() / "1680x960+.json",
                                        .seed = seed,
                                        .motion = motion,
                                        .ticks = 6000,
                                        .longest_pause = 600,
                                        .disturb = true});
            yields += outcome.yields;
            right_of_way += outcome.work.right_of_way;
            CHECK_MESSAGE(outcome.faults.empty(), (outcome.faults.empty() ? "" : outcome.faults.front()));
        }
        CHECK(changes > 10);
        CHECK(yields > 0);
        if (planner_off)
            CHECK(right_of_way > 0);
    }
}

TEST_CASE("random edits at random ticks lose no work that is assigned together, and serve none twice") {
    auto motion = test::every_switch();
    motion.geometry.guaranteed_avoidance = true;
    motion.planning.assignment = WorkAssignment::together;
    struct Work {
        std::size_t changes = 0;
        std::uint64_t steps = 0, steps_off_graph = 0, steps_with_nearest = 0;
    };
    std::map<std::string_view, Work> work;
    struct Run {
        std::string_view floor;
        std::uint32_t seed;
        std::uint64_t ticks, longest_pause;
    };
    for (const bool on_graph : {false, true})
        for (const auto &[floor, seed, ticks, longest_pause] :
             {Run{"1680x960+.json", 1, 6000, 300}, Run{"1680x960+.json", 3, 12000, 1200},
              Run{"4320x2400.json", 1, 2000, 600}, Run{"4320x2400.json", 3, 6000, 600}}) {
            CAPTURE(on_graph);
            CAPTURE(floor);
            CAPTURE(seed);
            motion.planning.wait_for_graph = motion.planning.detour_clearance = on_graph;
            test::RandomEdits edits{.floor = test::blueprint_directory() / floor,
                                    .seed = seed,
                                    .motion = motion,
                                    .ticks = ticks,
                                    .longest_pause = longest_pause,
                                    .disturb = true};
            const auto outcome = test::run_random_edits(edits);
            auto &here = work[floor];
            here.changes += outcome.changes;
            here.steps += outcome.steps;
            CHECK_MESSAGE(outcome.faults.empty(), (outcome.faults.empty() ? "" : outcome.faults.front()));
            if (on_graph)
                continue;
            here.steps_off_graph += outcome.steps;
            edits.motion.planning.assignment = WorkAssignment::nearest;
            here.steps_with_nearest += test::run_random_edits(edits).steps;
        }
    std::size_t changes = 0;
    std::uint64_t steps = 0;
    CHECK(work.size() == 2);
    for (const auto &[floor, done] : work) {
        CAPTURE(floor);
        CHECK(done.changes > 20);
        CHECK(done.steps > 10);
        CHECK(done.steps_off_graph >= done.steps_with_nearest);
        changes += done.changes;
        steps += done.steps;
    }
    CHECK(changes > 30);
    CHECK(steps > 10);
}

TEST_CASE("every planning switch goes on and off under closed aisles and floor changes, and any stored run "
          "goes on") {
    auto motion = test::every_switch();
    motion.geometry.guaranteed_avoidance = true;
    motion.planning = {true, true, WorkAssignment::together};
    std::size_t changes = 0, closed = 0, yielding = 0, all_on = 0;
    for (const std::string name : {"1680x960+", "4320x2400"}) {
        CAPTURE(name);
        std::mt19937 random(11);
        const auto below = [&random](std::size_t count) { return std::size_t(random()) % count; };
        auto run = factory(name, motion);
        run.record_events(true);
        for (int round = 0; round < (name == "4320x2400" ? 30 : 120); ++round) {
            CAPTURE(round);
            const auto yields = [&run] {
                std::size_t count = 0;
                for (std::size_t i = 0; i < run.fleet().movers.size(); ++i)
                    count += run.fleet().yields_to_cycle(i);
                return count > 0;
            };
            for (int i = 0; i < 400 && !yields(); ++i)
                run.tick();
            yielding += yields();
            const auto &grid = run.floor_plan().grid();
            const auto cell = below(std::size_t(grid.width()) * std::size_t(grid.height()));
            auto settings = run.motion_settings();
            switch (below(6)) {
            case 0:
                settings.planning.wait_for_graph ^= true;
                break;
            case 1:
                settings.planning.detour_clearance ^= true;
                break;
            case 2:
                settings.planning.assignment = settings.planning.assignment == WorkAssignment::together
                                                   ? WorkAssignment::nearest
                                                   : WorkAssignment::together;
                break;
            case 3:
                if (run.floor_plan().aisle_origin(int(cell)))
                    run.disrupt(
                        {DisruptionKind::aisle_block, cell, !run.floor_plan().aisle_closed(int(cell))});
                break;
            case 4:
                run.move_to(below(run.fleet().movers.size()), grid.center(int(cell)));
                break;
            default:
                auto result = below(3) == 0 ? delete_piece(draft_of(run), {PieceKind::mover, below(4)})
                                            : place_wall(draft_of(run), int(cell));
                if (auto *edit = std::get_if<Edit>(&result); edit && !change_refusal(run, edit->floor)) {
                    auto changed = changed_floor(run, edit->floor);
                    const auto faults = test::faults_of_change(run, changed);
                    REQUIRE_MESSAGE(faults.empty(), (faults.empty() ? "" : faults.front()));
                    run = std::move(changed);
                    ++changes;
                }
            }
            run.configure_motion(settings);
            closed += run.floor_plan().any_closed();
            all_on += settings.planning.wait_for_graph && settings.planning.detour_clearance &&
                      settings.planning.assignment == WorkAssignment::together;
            tick(run, int(below(20)));
            const auto text = snapshot_of(run);
            auto again = restored(text);
            REQUIRE(snapshot_of(again) == text);
            test::InvariantChecker checker(settings, run.blueprint().dimension);
            for (int i = 0; i < 200; ++i) {
                run.tick();
                again.tick();
                checker.observe(run);
            }
            REQUIRE_MESSAGE(checker.violations() == 0, checker.first_violation());
            REQUIRE(snapshot_of(again) == snapshot_of(run));
        }
    }
    CHECK(changes > 5);
    CHECK(closed > 10);
    CHECK(yielding > 1);
    CHECK(all_on > 10);
}

namespace {
MotionSettings by_plans() {
    auto motion = test::every_switch();
    motion.heatmap = false;
    motion.geometry.guaranteed_avoidance = true;
    motion.planning = {true, true, WorkAssignment::together, true};
    return motion;
}
const detail::MoverPlan &plan_of(const Simulation &run, const std::string &id) {
    const auto &movers = run.fleet().movers;
    const auto at = std::ranges::find(movers, id, [](const Mover &m) { return m.definition.id; });
    REQUIRE(at != movers.end());
    return run.planning().plans()[std::size_t(at - movers.begin())];
}
void check_plans_fit(const Simulation &run) {
    const auto &planning = run.planning();
    const auto &movers = run.fleet().movers;
    const auto &grid = run.floor_plan().grid();
    REQUIRE(planning.plans().size() == movers.size());
    REQUIRE(planning.check(run.fleet()).conflicts == 0);
    for (std::size_t i = 0; i < movers.size(); ++i) {
        CAPTURE(movers[i].definition.id);
        const auto &plan = planning.plans()[i];
        REQUIRE(kinetra::distance(planned_position(plan, run.time_at(run.ticks() - 1)),
                                  movers[i].previous_position) <
                float(run.motion_settings().speed * detail::plan_interval_seconds) + 1);
        for (const auto &segment : plan.segments)
            REQUIRE((!plan.planned || grid.clear(segment.from, segment.to, movers[i].body.half_extents)));
    }
}
}

TEST_CASE("after every kind of floor change movers drive by new plans, around what is there now") {
    auto start = factory("4320x2400", by_plans());
    tick(start, 4000);
    const auto floor = draft_of(start);
    const auto &grid = start.floor_plan().grid();
    const auto &fleet = start.fleet().movers;
    const auto wall_on_a_way = [&]() -> std::optional<Blueprint> {
        for (std::size_t i = 0; i < fleet.size(); ++i)
            for (const auto &segment : start.planning().plans()[i].segments)
                if (fleet[i].product && segment.from != segment.to && segment.start > start.time())
                    if (const auto wall = place_wall(floor, grid.cell(segment.to));
                        std::holds_alternative<Edit>(wall) &&
                        !change_refusal(start, std::get<Edit>(wall).floor))
                        return std::get<Edit>(wall).floor;
        return std::nullopt;
    };
    while (!wall_on_a_way()) {
        REQUIRE(start.time() < 120);
        start.tick();
    }
    const auto on_a_way = *wall_on_a_way();
    const auto first_that_fits = [&](const auto &edit_at) -> Blueprint {
        for (int cell = 0; cell < grid.width() * grid.height(); ++cell)
            if (auto result = edit_at(cell); auto *edit = std::get_if<Edit>(&result))
                if (!change_refusal(start, edit->floor))
                    return edit->floor;
        throw std::runtime_error("no cell takes this edit");
    };
    const auto driving = std::size_t(
        std::ranges::find_if(fleet, [](const Mover &m) { return m.product && m.moving(); }) - fleet.begin());
    REQUIRE(driving < fleet.size());
    const Piece mover{PieceKind::mover, driving}, station{PieceKind::station, 0};
    const std::vector<std::pair<std::string, Blueprint>> changes{
        {"a mover added", first_that_fits([&](int cell) { return place_unit(floor, Model::apm4220, cell); })},
        {"a mover moved", first_that_fits([&](int cell) { return move_piece(floor, mover, cell); })},
        {"a mover deleted", edited(delete_piece(floor, mover))},
        {"a station added",
         first_that_fits([&](int cell) { return place_unit(floor, floor.producers[0].model, cell); })},
        {"a station moved", first_that_fits([&](int cell) { return move_piece(floor, station, cell); })},
        {"a station deleted", edited(delete_piece(floor, station))},
    };
    const auto after = [](const Simulation &before, const Blueprint &wanted) {
        REQUIRE(wanted != draft_of(before));
        auto run = changed_floor(before, wanted);
        const auto faults = test::faults_of_change(before, run);
        CHECK_MESSAGE(faults.empty(), (faults.empty() ? "" : faults.front()));
        CHECK(run.planning().plans().empty());
        CHECK(run.wait_graph().holders(0).empty());
        auto again = restored(snapshot_of(run));
        for (int i = 0; i < 1200; ++i) {
            run.tick();
            again.tick();
            if (i % 20 == 0)
                check_plans_fit(run);
        }
        CHECK(snapshot_of(again) == snapshot_of(run));
        CHECK(run.planning().counts().arrivals > 0);
        CHECK(run.motion().collisions() == before.motion().collisions());
        return run;
    };
    for (const auto &[change, wanted] : changes) {
        CAPTURE(change);
        after(start, wanted);
    }
    const auto walled_in = after(start, on_a_way);
    after(walled_in, edited(delete_piece(draft_of(walled_in), {PieceKind::wall, 0})));
    auto larger = after(start, edited(resize_floor(floor, grid.width() + 2, grid.height() + 1)));
    const auto smaller = edited(resize_floor(draft_of(larger), grid.width(), grid.height()));
    while (change_refusal(larger, smaller)) {
        REQUIRE(larger.time() < 240);
        larger.tick();
    }
    after(larger, smaller);
}

TEST_CASE("a change that changes nothing on the floor keeps the plans, a change elsewhere starts new ones") {
    auto run = factory("3840x2400", by_plans());
    tick(run, 2000);
    auto renamed = run.blueprint();
    renamed.name += " again";
    auto same = changed_floor(run, renamed);
    REQUIRE(same.planning().plans().size() == run.fleet().movers.size());
    tick(same, 400);
    auto on = run;
    tick(on, 400);
    CHECK(same.fingerprint() == on.fingerprint());
    const auto id = run.fleet().movers.front().definition.id;
    auto larger = changed_floor(run, edited(resize_floor(draft_of(run), run.floor_plan().grid().width() + 1,
                                                         run.floor_plan().grid().height())));
    CHECK(larger.planning().plans().empty());
    larger.tick();
    CHECK(plan_of(larger, id).position == run.fleet().movers.front().body.position);
}

TEST_CASE("random edits at random ticks keep every rule while movers drive by plans") {
    std::size_t changes = 0, closed = 0, failed = 0;
    std::uint64_t steps = 0;
    struct Run {
        std::string_view floor;
        std::uint32_t seed;
        std::uint64_t ticks, longest_pause;
    };
    for (const auto &[floor, seed, ticks, longest_pause] :
         {Run{"1680x960+.json", 4, 6000, 600}, Run{"1680x960+.json", 5, 6000, 300},
          Run{"1680x960-.json", 6, 6000, 300}, Run{"3840x2400.json", 7, 4000, 400},
          Run{"4320x2400.json", 1, 4000, 600}, Run{"4320x2400.json", 3, 4000, 300}}) {
        CAPTURE(floor);
        CAPTURE(seed);
        const auto outcome = test::run_random_edits({.floor = test::blueprint_directory() / floor,
                                                     .seed = seed,
                                                     .motion = by_plans(),
                                                     .ticks = ticks,
                                                     .longest_pause = longest_pause,
                                                     .disturb = true});
        changes += outcome.changes;
        closed += outcome.with_closed;
        failed += outcome.with_failed;
        steps += outcome.steps;
        CHECK_MESSAGE(outcome.faults.empty(), (outcome.faults.empty() ? "" : outcome.faults.front()));
    }
    CHECK(changes > 40);
    CHECK(closed > 5);
    CHECK(failed > 2);
    CHECK(steps > 10);
}

TEST_CASE("driving by plans goes on and off under closed aisles and floor changes, and any stored run goes "
          "on") {
    std::size_t changes = 0, closed = 0, planned = 0, switched = 0, stops = 0;
    for (const std::string name : {"1680x960+", "4320x2400"}) {
        CAPTURE(name);
        std::mt19937 random(23);
        const auto below = [&random](std::size_t count) { return std::size_t(random()) % count; };
        auto run = factory(name, by_plans());
        run.record_events(true);
        for (int round = 0; round < (name == "4320x2400" ? 40 : 60); ++round) {
            CAPTURE(round);
            tick(run, int(below(400)));
            const auto &grid = run.floor_plan().grid();
            const auto cell = below(std::size_t(grid.width()) * std::size_t(grid.height()));
            auto settings = run.motion_settings();
            switch (below(8)) {
            case 0:
            case 1:
                settings.planning.reservations ^= true;
                ++switched;
                break;
            case 2:
                settings.planning.detour_clearance ^= true;
                break;
            case 3:
                settings.speed = settings.speed == 400 ? 300 : 400;
                break;
            case 4:
            case 5:
                if (run.floor_plan().aisle_origin(int(cell)))
                    run.disrupt(
                        {DisruptionKind::aisle_block, cell, !run.floor_plan().aisle_closed(int(cell))});
                break;
            case 6:
                run.toggle_mover(below(run.fleet().movers.size()));
                break;
            default:
                auto result = below(3) == 0 ? delete_piece(draft_of(run), {PieceKind::mover, below(4)})
                                            : place_wall(draft_of(run), int(cell));
                if (auto *edit = std::get_if<Edit>(&result); edit && !change_refusal(run, edit->floor)) {
                    auto changed = changed_floor(run, edit->floor);
                    const auto faults = test::faults_of_change(run, changed);
                    REQUIRE_MESSAGE(faults.empty(), (faults.empty() ? "" : faults.front()));
                    run = std::move(changed);
                    ++changes;
                }
            }
            run.configure_motion(settings);
            closed += run.floor_plan().any_closed();
            planned += settings.planning.reservations;
            tick(run, int(below(20)));
            for (const auto &control : run.fleet().controls)
                stops += control && control->zone == detail::plan_control;
            const auto text = snapshot_of(run);
            auto again = restored(text);
            REQUIRE(snapshot_of(again) == text);
            test::InvariantChecker checker(settings, run.blueprint().dimension);
            for (int i = 0; i < 200; ++i) {
                run.tick();
                again.tick();
                checker.observe(run);
                if (settings.planning.reservations)
                    REQUIRE(run.planning().check(run.fleet()).conflicts == 0);
            }
            REQUIRE_MESSAGE(checker.violations() == 0, checker.first_violation());
            REQUIRE(snapshot_of(again) == snapshot_of(run));
        }
    }
    CHECK(changes > 5);
    CHECK(closed > 10);
    CHECK(planned > 30);
    CHECK(switched > 10);
    CHECK(stops > 5);
}
