#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/simulation/detail/motion_step.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/run_report.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/event_counts.h"
#include "i4sim/testing/floor_changes.h"
#include "i4sim/testing/floors.h"
#include "i4sim/testing/invariants.h"
#include "i4sim/testing/named_motion.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <ranges>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace i4sim;
using test::draft_of;
using test::edited;

namespace {
constexpr int minute = 60 * 200;
constexpr unsigned one_step = 5 * 200;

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
Piece piece_of(const Blueprint &floor, const std::string &id) {
    const auto at = [&id](const auto &units) {
        const auto found = std::ranges::find_if(units, [&id](const auto &unit) { return unit.id == id; });
        return found == units.end() ? std::nullopt : std::optional(std::size_t(found - units.begin()));
    };
    if (const auto station = at(floor.producers))
        return {PieceKind::station, *station};
    if (const auto mover = at(floor.movers))
        return {PieceKind::mover, *mover};
    return {PieceKind::wall, at(floor.zones).value()};
}
Blueprint deleted(const Blueprint &floor, const std::string &id) {
    return edited(delete_piece(floor, piece_of(floor, id)));
}
Blueprint moved(const Blueprint &floor, const std::string &id, Vec2 place) {
    return edited(move_piece(floor, piece_of(floor, id), floor_cell(floor, place).value()));
}
Blueprint turned(const Blueprint &floor, const std::string &id) {
    return edited(turn_station(floor, piece_of(floor, id)));
}
Blueprint placed(const Blueprint &floor, Model model, Vec2 place) {
    return edited(place_unit(floor, model, floor_cell(floor, place).value()));
}
Blueprint walled(const Blueprint &floor, Vec2 place) {
    return edited(place_wall(floor, floor_cell(floor, place).value()));
}

const Mover *mover_named(const Simulation &run, const std::string &id) {
    const auto &movers = run.fleet().movers;
    const auto at = std::ranges::find_if(movers, [&id](const Mover &m) { return m.definition.id == id; });
    return at == movers.end() ? nullptr : &*at;
}
std::size_t mover_number(const Simulation &run, const std::string &id) {
    const auto *mover = mover_named(run, id);
    REQUIRE(mover != nullptr);
    return run.fleet().index(*mover);
}
const Producer *station_named(const Simulation &run, const std::string &id) {
    const auto &stations = run.production().producers();
    const auto at = std::ranges::find_if(
        stations, [&id](const Producer &station) { return station.definition.id == id; });
    return at == stations.end() ? nullptr : &*at;
}
const Product *order(const Simulation &run, std::uint64_t id) {
    const auto &orders = run.production().products();
    const auto at = std::ranges::find(orders, id, &Product::id);
    return at == orders.end() ? nullptr : &*at;
}
std::vector<std::uint64_t> open_orders(const Simulation &run) {
    std::vector<std::uint64_t> ids;
    for (const auto &each : run.production().products())
        ids.push_back(each.id);
    std::ranges::sort(ids);
    return ids;
}
bool completed(const Simulation &run, std::uint64_t id) {
    return std::ranges::find(run.production().completed_products(), id, &Product::id) !=
           run.production().completed_products().end();
}
std::size_t without_mover(const Simulation &run) {
    return std::size_t(
        std::ranges::count_if(run.production().products(), [](const Product &each) { return !each.mover; }));
}
void check_change(const Simulation &before, const Simulation &after) {
    const auto faults = test::faults_of_change(before, after);
    CHECK_MESSAGE(faults.empty(), (faults.empty() ? "" : faults.front()));
}
void check_completes(Simulation run, int ticks) {
    auto left = open_orders(run);
    test::InvariantChecker checker(run.motion_settings(), run.blueprint().dimension);
    for (int i = 0; i < ticks && !left.empty(); ++i) {
        run.tick();
        checker.observe(run);
        std::erase_if(left, [&run](std::uint64_t id) { return completed(run, id); });
    }
    CHECK_MESSAGE(checker.violations() == 0, checker.first_violation());
    CAPTURE(left.empty() ? 0 : left.front());
    CHECK(left.empty());
}

Simulation small_factory(const Blueprint &floor, int trimmers, const MotionSettings &motion = {}) {
    Simulation run(floor, 7);
    run.configure_motion(motion);
    run.set_workload(false);
    run.run();
    for (int i = 0; i < trimmers; ++i)
        run.add_product(ProductKind::trimmer);
    return run;
}
Simulation factory(const std::string &name = "1680x960+", MotionSettings motion = {}) {
    Simulation run(load_blueprint(test::blueprint_directory() / (name + ".json")), 7);
    run.configure_motion(motion);
    run.run();
    return run;
}
void run_until(Simulation &run, const std::function<bool(const Simulation &)> &reached, int ticks = 60000) {
    for (int i = 0; i < ticks && !reached(run); ++i)
        run.tick();
    REQUIRE(reached(run));
}
bool under_way(const Simulation &run, std::uint64_t id, const std::string &station) {
    const auto *at = station_named(run, station);
    return at->product == id && at->remaining < one_step / 2;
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
    run.record_events(true);
    run.run();
    return run;
}
MoverDefinition small_mover(std::string id, Vec2 center) {
    return {std::move(id), Model::apm4220, center - mover_spec(Model::apm4220).dimension / 2};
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
Blueprint first_accepted(const Simulation &run, const Blueprint &floor,
                         const std::function<EditResult(int cell)> &edit) {
    const auto &grid = run.floor_plan().grid();
    for (int cell = 0; cell < grid.width() * grid.height(); ++cell)
        if (auto result = edit(cell); std::holds_alternative<Edit>(result) && edited(result) != floor &&
                                      refusal(run, edited(result)).empty())
            return edited(std::move(result));
    throw std::runtime_error("No cell takes this edit");
}
Blueprint placed_somewhere(const Simulation &run, const Blueprint &floor, Model model) {
    return first_accepted(run, floor, [&](int cell) { return place_unit(floor, model, cell); });
}
Blueprint moved_somewhere(const Simulation &run, const Blueprint &floor, const std::string &id) {
    return first_accepted(run, floor, [&](int cell) { return move_piece(floor, piece_of(floor, id), cell); });
}
}

TEST_CASE("a moved mover stands in its new cell at once, parks there and keeps its counts") {
    auto floor = hall();
    floor.movers = {small_mover("first", {100, 100}), small_mover("second", {500, 100})};
    auto run = hall_run(floor);
    REQUIRE(run.move_to(1, {500, 900}));
    tick(run, 200);
    REQUIRE(run.fleet().movers[1].moving());
    auto changed = changed_floor(run, moved(floor, "second", {1500, 700}));
    check_change(run, changed);
    CHECK(changed.floor_changes().back() == FloorChange{200, 0, 1, 0});
    const auto &mover = changed.fleet().movers[1];
    for (const Vec2 place : {mover.body.position, mover.previous_position, mover.parking, mover.destination})
        CHECK(place == Vec2{1500, 700});
    CHECK(mover.lifecycle == MoverLifecycle::idle);
    CHECK(mover.goal_source == GoalKind::automatic);
    tick(changed, 400);
    CHECK(mover.body.position == Vec2{1500, 700});
    CHECK(mover.distance == run.fleet().movers[1].distance);
    REQUIRE(changed.move_to(1, {1500, 100}));
    tick(changed, 2000);
    CHECK(kinetra::distance(mover.body.position, {1500, 100}) < 1);
}

TEST_CASE("an order goes along with its moved mover, and a step under way starts over") {
    const auto floor = starting_floor("factory");
    auto run = small_factory(floor, 3);
    const auto kuka = floor.producers.front().id;
    run_until(run, [&](const Simulation &at) { return at.production().producers()[0].remaining == 300; });
    const auto id = station_named(run, kuka)->product.value();
    const auto carrier = run.fleet().movers[order(run, id)->mover.value()].definition.id;
    const auto step = order(run, id)->step;
    const auto done = station_named(run, kuka)->interactions;
    auto changed = changed_floor(run, moved(floor, carrier, {840, 840}));
    check_change(run, changed);
    CHECK(mover_named(changed, carrier)->product == id);
    CHECK(order(changed, id)->state == ProductState::transporting);
    CHECK(order(changed, id)->step == step);
    CHECK(station_named(changed, kuka)->queue == station_named(run, kuka)->queue);
    CHECK_FALSE(station_named(changed, kuka)->product.has_value());
    run_until(changed, [&](const Simulation &at) { return station_named(at, kuka)->product == id; });
    CHECK(station_named(changed, kuka)->remaining == one_step - 1);
    CHECK(station_named(changed, kuka)->interactions == done);
    tick(changed, int(one_step) - 2);
    CHECK(station_named(changed, kuka)->interactions == done);
    changed.tick();
    CHECK(station_named(changed, kuka)->interactions == done + 1);
    check_completes(changed, 20 * minute);
}

TEST_CASE("a moved or turned station keeps its queue and counts, and a step under way starts over there") {
    const auto floor = starting_floor("factory");
    const auto kuka = floor.producers.front().id;
    auto run = small_factory(floor, 3);
    run_until(run, [&](const Simulation &at) {
        return station_named(at, kuka)->interactions == 1 && station_named(at, kuka)->remaining == 300;
    });
    const auto was = *station_named(run, kuka);
    const auto id = was.product.value();
    REQUIRE(was.queue.size() == 2);
    for (const auto &wanted : {moved(floor, kuka, {840, 120}), turned(floor, kuka)}) {
        auto changed = changed_floor(run, wanted);
        check_change(run, changed);
        CHECK(changed.floor_changes().back() == FloorChange{run.ticks(), 0, 1, 0});
        const auto &is = changed.production().producers()[0];
        CHECK(is.definition != was.definition);
        CHECK(is.definition.id == kuka);
        CHECK(is.queue == was.queue);
        CHECK(is.interactions == was.interactions);
        CHECK(is.processing_ticks == was.processing_ticks);
        CHECK(is.idle_ticks == was.idle_ticks);
        CHECK_FALSE(is.product.has_value());
        CHECK(order(changed, id)->step == 1);
        const auto &mover = changed.fleet().movers[order(changed, id)->mover.value()];
        const auto stop = changed.floor_plan().processing_goal(is.definition.processing_position);
        CHECK(kinetra::distance(mover.destination, stop) < 1);
        run_until(changed, [&](const Simulation &at) { return station_named(at, kuka)->product == id; });
        CHECK(is.remaining == one_step - 1);
        CHECK(kinetra::distance(mover.body.position, stop) < 1);
        CHECK(is.interactions == was.interactions);
        check_completes(changed, 20 * minute);
    }
}

TEST_CASE("the orders of a deleted station wait again with their finished steps, and another station helps") {
    const auto floor = placed(starting_floor("factory"), Model::kuka, {840, 120});
    const auto first = floor.producers.front().id, other = floor.producers.back().id;
    auto run = small_factory(floor, 3);
    run_until(run, [&](const Simulation &at) {
        const auto *station = station_named(at, first);
        return station->product && order(at, *station->product)->step == 1 && station->remaining == 300;
    });
    const auto queue = station_named(run, first)->queue;
    const auto id = station_named(run, first)->product.value();
    auto changed = changed_floor(run, deleted(floor, first));
    check_change(run, changed);
    CHECK(station_named(changed, first) == nullptr);
    for (const auto each : queue) {
        CHECK(order(changed, each)->state == ProductState::waiting);
        CHECK_FALSE(order(changed, each)->producer.has_value());
        CHECK(order(changed, each)->step == order(run, each)->step);
        CHECK(order(changed, each)->mover == order(run, each)->mover);
    }
    run_until(changed, [&](const Simulation &at) { return station_named(at, other)->product == id; });
    CHECK(station_named(changed, other)->remaining == one_step - 1);
    CHECK(order(changed, id)->step == 1);
    check_completes(changed, 20 * minute);
}

TEST_CASE("an order whose last station is deleted waits with its mover until there is one again") {
    const auto floor = starting_floor("factory");
    const auto kuka = floor.producers.front().id;
    auto run = small_factory(floor, 3);
    run_until(run, [&](const Simulation &at) { return under_way(at, 1, kuka); });
    auto changed = changed_floor(run, deleted(floor, kuka));
    check_change(run, changed);
    const auto old_stop = run.floor_plan().processing_goal(floor.producers.front().processing_position);
    CHECK(kinetra::distance(changed.fleet().movers[order(changed, 1)->mover.value()].destination, old_stop) >
          1);
    test::InvariantChecker checker(run.motion_settings(), floor.dimension);
    for (int i = 0; i < 2 * minute; ++i) {
        changed.tick();
        checker.observe(changed);
    }
    CHECK_MESSAGE(checker.violations() == 0, checker.first_violation());
    CHECK(open_orders(changed) == open_orders(run));
    CHECK(order(changed, 1)->state == ProductState::waiting);
    CHECK(order(changed, 1)->mover == order(run, 1)->mover);
    CHECK_FALSE(changed.fleet().movers[order(changed, 1)->mover.value()].moving());
    auto again = changed_floor(changed, placed_somewhere(changed, draft_of(changed), Model::kuka));
    check_change(changed, again);
    check_completes(again, 20 * minute);
}

TEST_CASE("a moved mover whose order has no station parks in its new cell until there is one") {
    const auto floor = starting_floor("factory");
    const auto kuka = floor.producers.front().id;
    auto run = small_factory(floor, 3);
    run_until(run, [&](const Simulation &at) { return under_way(at, 1, kuka); });
    auto without = changed_floor(run, deleted(floor, kuka));
    tick(without, minute);
    const auto carrier = without.fleet().movers[order(without, 1)->mover.value()].definition.id;
    REQUIRE_FALSE(order(without, 1)->producer.has_value());
    const auto draft = draft_of(without);
    auto changed = changed_floor(without, moved_somewhere(without, draft, carrier));
    check_change(without, changed);
    const auto place = mover_named(changed, carrier)->body.position;
    for (int i = 0; i < 1000; ++i) {
        const auto &mover = *mover_named(changed, carrier);
        REQUIRE(mover.product == 1);
        REQUIRE_FALSE(mover.moving());
        REQUIRE(mover.body.position == place);
        REQUIRE(mover.parking == place);
        REQUIRE(mover.destination == place);
        changed.tick();
    }
    auto again = changed_floor(changed, placed_somewhere(changed, draft_of(changed), Model::kuka));
    check_completes(again, 20 * minute);
}

TEST_CASE("the order of a deleted mover keeps its finished steps and the next free mover takes it") {
    const auto floor = starting_floor("factory");
    const auto kuka = floor.producers.front().id;
    auto run = small_factory(floor, 2);
    run_until(run, [&](const Simulation &at) { return under_way(at, 1, kuka) && order(at, 1)->step == 1; });
    const auto carrier = run.fleet().movers[order(run, 1)->mover.value()].definition.id;
    auto changed = changed_floor(run, deleted(floor, carrier));
    check_change(run, changed);
    CHECK(changed.floor_changes().back() == FloorChange{run.ticks(), 0, 0, 1});
    CHECK(changed.fleet().movers.size() == 2);
    CHECK(order(changed, 1)->state == ProductState::waiting);
    CHECK(order(changed, 1)->step == 1);
    CHECK_FALSE(order(changed, 1)->mover.has_value());
    CHECK(station_named(changed, kuka)->queue == std::vector<std::uint64_t>{2});
    changed.tick();
    REQUIRE(order(changed, 1)->mover.has_value());
    CHECK(station_named(changed, kuka)->queue == std::vector<std::uint64_t>{2, 1});
    check_completes(changed, 20 * minute);
}

namespace {
Simulation all_movers_behind_one_stop(const Blueprint &floor) {
    const auto manuel = floor.producers.back().id;
    auto run = small_factory(floor, 3);
    run_until(run, [&](const Simulation &at) {
        const auto *station = station_named(at, manuel);
        return station->product == 1 && order(at, 2)->step < 2 && order(at, 3)->step < 2 &&
               order(at, 2)->mover && order(at, 3)->mover;
    });
    return run;
}
}

TEST_CASE("more orders than movers do not block a station's stop with every mover behind it") {
    const auto whole = starting_floor("factory");
    const auto floor = deleted(whole, whole.producers[1].id);
    REQUIRE(floor.producers.back().model == Model::manuel);
    const auto run = all_movers_behind_one_stop(floor);
    const auto carrier = run.fleet().movers[order(run, 1)->mover.value()].definition.id;
    auto changed = changed_floor(run, deleted(floor, carrier));
    check_change(run, changed);
    CHECK(order(changed, 1)->step == order(run, 1)->step);
    CHECK_FALSE(order(changed, 1)->mover.has_value());
    CHECK_FALSE(order(changed, 1)->producer.has_value());
    CHECK(station_named(changed, floor.producers.back().id)->queue.empty());
    CHECK_THROWS_WITH(changed.add_product(ProductKind::trimmer), doctest::Contains("capacity"));
    auto again = restored(snapshot_of(changed));
    for (int i = 0; i < 10 * minute; ++i) {
        changed.tick();
        again.tick();
        REQUIRE(again.fingerprint() == changed.fingerprint());
    }
    CHECK(changed.production().completed() == 3);
    CHECK(changed.production().products().empty());
    CHECK(snapshot_of(again) == snapshot_of(changed));
}

TEST_CASE(
    "an order without a mover blocks no station's stop while the only free mover has failed or is shut in") {
    const auto whole = starting_floor("factory");
    const auto floor = deleted(whole, whole.producers[1].id);
    const auto manuel = floor.producers.back().id, kuka = floor.producers.front().id;
    for (const bool failed : {true, false})
        for (const bool new_station : {false, true}) {
            CAPTURE(failed);
            CAPTURE(new_station);
            const auto four = placed(floor, Model::apm4220, {1560, 120});
            const auto spare = four.movers.back().id;
            Simulation run(four, 7);
            run.set_workload(false);
            run.run();
            run.toggle_mover(mover_number(run, spare));
            for (int i = 0; i < 3; ++i)
                run.add_product(ProductKind::trimmer);
            run_until(run, [&](const Simulation &at) {
                return new_station ? under_way(at, 1, kuka) && order(at, 2)->mover
                                   : station_named(at, manuel)->product == 1 && order(at, 3)->mover &&
                                         order(at, 2)->step < 2 && order(at, 3)->step < 2;
            });
            const auto carrier = run.fleet().movers[order(run, 1)->mover.value()].definition.id;
            auto wanted = deleted(four, carrier);
            if (new_station)
                wanted = placed(deleted(wanted, kuka), Model::kuka, {840, 120});
            if (!failed) {
                run.toggle_mover(mover_number(run, spare));
                wanted = walled(walled(wanted, {1560, 360}), {1320, 120});
            }
            const auto changed = changed_floor(run, wanted);
            check_change(run, changed);
            check_completes(changed, 10 * minute);
        }
}

namespace {
constexpr float wall_column = 840;
constexpr Vec2 gate{wall_column, 600};

Blueprint two_kukas() {
    auto floor = edited(resize_floor(starting_floor("factory"), 13, 5));
    floor = moved(floor, floor.producers[1].id, {2520, 120});
    floor = moved(floor, floor.producers[2].id, {2520, 1080});
    floor = moved(floor, floor.producers[3].id, {1560, 1080});
    for (std::size_t i = 0; i < 3; ++i)
        floor = moved(floor, floor.movers[i].id, {1800 + 240 * float(i), 600});
    return placed(floor, Model::kuka, {1560, 120});
}
Blueprint walled_beside(Blueprint floor, Vec2 open = {}) {
    for (const float y : {120.f, 360.f, 600.f, 840.f, 1080.f})
        if (Vec2{wall_column, y} != open)
            floor = walled(floor, {wall_column, y});
    return floor;
}
std::size_t left_of_the_wall(const Simulation &run) {
    return std::size_t(std::ranges::count_if(
        run.fleet().movers, [](const Mover &mover) { return mover.body.position.x < wall_column; }));
}
std::vector<std::uint64_t> shut_in_orders(const Simulation &run) {
    std::vector<std::uint64_t> ids;
    for (const auto &mover : run.fleet().movers)
        if (mover.product && mover.body.position.x < wall_column)
            ids.push_back(*mover.product);
    return ids;
}
bool nobody_queues(const Simulation &run) {
    return std::ranges::all_of(run.production().producers(),
                               [](const Producer &station) { return station.queue.empty(); });
}
void check_restores(Simulation run, int ticks) {
    auto again = restored(snapshot_of(run));
    for (int i = 0; i < ticks; ++i) {
        run.tick();
        again.tick();
        REQUIRE(again.fingerprint() == run.fingerprint());
    }
    CHECK(snapshot_of(again) == snapshot_of(run));
}
}

TEST_CASE("an order on its way to a station that is cut off goes to another that its mover reaches") {
    const auto floor = two_kukas();
    auto run = small_factory(floor, 3);
    tick(run, 100);
    REQUIRE(left_of_the_wall(run) == 0);
    REQUIRE(run.production().producers()[0].queue.size() == 2);
    const auto changed = changed_floor(run, walled_beside(floor));
    check_change(run, changed);
    check_restores(changed, minute);
    check_completes(changed, 10 * minute);
}

namespace {
void check_failed_mover(bool station_goes) {
    const auto floor = placed(starting_floor("factory"), Model::kuka, {840, 120});
    const auto kuka = floor.producers.front().id, other = floor.producers.back().id;
    CAPTURE(station_goes);
    auto run = small_factory(floor, 3);
    tick(run, 20);
    const auto front = station_named(run, kuka)->queue.front();
    const auto failed = order(run, front)->mover.value();
    const auto wanted = station_goes ? deleted(floor, kuka) : walled(floor, {1560, 120});
    if (station_goes)
        run.toggle_mover(failed);
    auto changed = changed_floor(run, wanted);
    check_change(run, changed);
    if (!station_goes) {
        changed.tick();
        REQUIRE(station_named(changed, kuka)->queue.front() == front);
        changed.toggle_mover(failed);
    }
    check_restores(changed, minute);
    test::InvariantChecker checker(changed.motion_settings(), floor.dimension);
    for (int i = 0; i < 10 * minute; ++i) {
        changed.tick();
        checker.observe(changed);
        REQUIRE_FALSE(order(changed, front)->producer.has_value());
    }
    CHECK_MESSAGE(checker.violations() == 0, checker.first_violation());
    CHECK(changed.production().completed() == 2);
    CHECK(order(changed, front)->mover == failed);
    CHECK(station_named(changed, other)->interactions > 0);
    changed.toggle_mover(failed);
    changed.tick();
    CHECK(order(changed, front)->producer.has_value());
    check_completes(changed, 10 * minute);
}
}

TEST_CASE("an order whose mover failed holds no place in a queue once its station went, and the working "
          "movers go on") {
    check_failed_mover(true);
}

TEST_CASE("an order whose mover fails gives up its place in the queue, and the working movers go on") {
    check_failed_mover(false);
}

TEST_CASE(
    "nobody queues for a stop where a failed mover stands, and its step under way goes on once it works") {
    const auto floor = placed(starting_floor("factory"), Model::kuka, {840, 120});
    const auto kuka = floor.producers.front().id;
    auto run = small_factory(floor, 3);
    run.tick();
    auto changed = changed_floor(run, walled(floor, {1560, 120}));
    run_until(changed, [&](const Simulation &at) {
        return station_named(at, kuka)->product && station_named(at, kuka)->remaining == 300 &&
               station_named(at, kuka)->queue.size() == 2;
    });
    const auto front = station_named(changed, kuka)->product.value();
    const auto failed = order(changed, front)->mover.value();
    changed.toggle_mover(failed);
    changed.tick();
    CHECK(station_named(changed, kuka)->queue == std::vector<std::uint64_t>{front});
    check_restores(changed, minute);
    tick(changed, 10 * minute);
    CHECK(changed.production().completed() == 2);
    CHECK(station_named(changed, kuka)->product == front);
    CHECK(station_named(changed, kuka)->remaining == 300);
    changed.toggle_mover(failed);
    check_completes(changed, 10 * minute);
}

namespace {
MoverDefinition mover_at(const Blueprint &floor, std::string id, Model model, Vec2 center) {
    return {std::move(id), model, center - mover_spec(model).dimension * floor.length_scale / 2};
}
Vec2 stop_of(const Blueprint &floor, std::size_t station) {
    return floor.producers[station].processing_position +
           Vec2{floor.mover_max_extent, floor.mover_max_extent} / 2;
}
}

TEST_CASE("a failed mover beside a stop closes its station only while another has no room there") {
    const auto floor = starting_floor("factory");
    for (const auto &[apart, open] :
         {std::pair{112.f, false}, {114.f, false}, {120.f, true}, {173.9f, true}, {240.f, true}}) {
        CAPTURE(apart);
        auto beside = floor;
        beside.movers.back() =
            mover_at(floor, floor.movers.back().id, Model::apm4220, stop_of(floor, 0) + Vec2{apart, 0});
        auto run = small_factory(beside, 0);
        run.toggle_mover(2);
        run.tick();
        auto changed = changed_floor(run, walled(beside, {1560, 360}));
        for (int i = 0; i < 2; ++i)
            changed.add_product(ProductKind::trimmer);
        changed.tick();
        CHECK(changed.production().producers().front().queue.size() == (open ? 2 : 0));
        if (open)
            check_completes(changed, 10 * minute);
    }
}

TEST_CASE("the room beside a failed mover is judged by the size of the mover of each order") {
    auto floor = placed(starting_floor("factory"), Model::kuka, {840, 120});
    const auto kuka = floor.producers.front().id, other = floor.producers.back().id;
    const auto stop = stop_of(floor, 0);
    floor.movers = {mover_at(floor, "failed", Model::apm4220, {840, 840}),
                    mover_at(floor, "large", Model::apm4550, {600, 600}),
                    mover_at(floor, "small", Model::apm4220, {1080, 600})};
    auto run = small_factory(floor, 0);
    run.toggle_mover(0);
    run.tick();
    const auto with_failed_at = [&](float apart) {
        auto wanted = floor;
        wanted.movers.front() = mover_at(floor, "failed", Model::apm4220, stop + Vec2{apart, 0});
        return changed_floor(run, wanted);
    };
    const auto last = floor.producers.size() - 1;
    SUBCASE("an order without a mover gets one that has room at the stop") {
        auto changed = with_failed_at(150);
        changed.toggle_producer(last);
        changed.add_product(ProductKind::trimmer);
        changed.tick();
        CHECK(order(changed, 1)->mover == 2);
        CHECK(order(changed, 1)->producer == 0);
        check_completes(changed, 10 * minute);
    }
    SUBCASE("an order without a mover goes at once to a station where a free mover has room") {
        run.toggle_mover(2);
        auto changed = with_failed_at(150);
        changed.add_product(ProductKind::trimmer);
        changed.tick();
        CHECK(order(changed, 1)->mover == 1);
        CHECK(order(changed, 1)->producer == last);
        check_restores(changed, 1000);
        check_completes(changed, 10 * minute);
    }
    SUBCASE("an order keeps its place only when its own mover has room at the stop") {
        run.toggle_producer(last);
        for (int i = 0; i < 2; ++i)
            run.add_product(ProductKind::trimmer);
        run.tick();
        REQUIRE(order(run, 1)->mover == 1);
        REQUIRE(order(run, 2)->mover == 2);
        REQUIRE(station_named(run, kuka)->queue == std::vector<std::uint64_t>{1, 2});
        auto too_close = with_failed_at(114);
        too_close.tick();
        CHECK(nobody_queues(too_close));
        auto changed = with_failed_at(150);
        tick(changed, 200);
        CHECK_FALSE(order(changed, 1)->producer.has_value());
        CHECK(station_named(changed, kuka)->queue == std::vector<std::uint64_t>{2});
        changed.toggle_producer(last);
        tick(changed, 200);
        CHECK(station_named(changed, other)->queue == std::vector<std::uint64_t>{1});
        check_restores(changed, 1000);
        check_completes(changed, 10 * minute);
    }
}

TEST_CASE("a mover that works again does not drive to the stop of a station that stopped meanwhile") {
    const auto floor = starting_floor("factory");
    const auto kuka = floor.producers.front().id;
    auto run = small_factory(floor, 3);
    run.tick();
    auto changed = changed_floor(run, walled(floor, {1560, 120}));
    tick(changed, 100);
    const auto front = station_named(changed, kuka)->queue.front();
    const auto failed = order(changed, front)->mover.value();
    REQUIRE(changed.fleet().movers[failed].moving());
    changed.toggle_mover(failed);
    changed.tick();
    changed.toggle_producer(0);
    changed.toggle_mover(failed);
    tick(changed, minute);
    const auto stop = changed.floor_plan().processing_goal(floor.producers.front().processing_position);
    for (const auto &mover : changed.fleet().movers) {
        CHECK_FALSE(mover.moving());
        CHECK(kinetra::distance(mover.body.position, stop) > floor.cell_size.x);
    }
    changed.toggle_producer(0);
    check_completes(changed, 10 * minute);
}

namespace {
void check_order_behind_the_front(bool aisle) {
    const auto floor = two_kukas();
    const auto kuka = floor.producers.front().id;
    CAPTURE(aisle);
    auto run = small_factory(floor, 3);
    run.tick();
    auto changed = changed_floor(run, walled_beside(floor, gate));
    run_until(changed, [&](const Simulation &at) {
        return station_named(at, kuka)->product && station_named(at, kuka)->queue.size() == 2;
    });
    const auto behind = station_named(changed, kuka)->queue.back();
    REQUIRE(changed.fleet().movers[order(changed, behind)->mover.value()].body.position.x > wall_column);
    if (aisle) {
        const auto cell = std::size_t(changed.floor_plan().grid().cell(gate));
        REQUIRE(changed.disrupt({DisruptionKind::aisle_block, cell, true}));
    } else {
        changed = changed_floor(changed, walled_beside(floor));
    }
    check_restores(changed, minute);
    changed.tick();
    CHECK(station_named(changed, kuka)->queue.size() == 1);
    CHECK(station_named(changed, kuka)->product.has_value());
    CHECK(order(changed, behind)->producer == changed.production().producers().size() - 1);
    tick(changed, 10 * minute);
    CHECK(completed(changed, behind));
}
}

TEST_CASE("an order behind the front of a station that a wall cuts off goes to another at once") {
    check_order_behind_the_front(false);
}

TEST_CASE("an order behind the front of a station that a closed aisle cuts off goes to another at once") {
    check_order_behind_the_front(true);
}

TEST_CASE("an aisle that closes while every mover has failed counts once one works again") {
    auto floor = two_kukas();
    floor = deleted(floor, floor.producers.back().id);
    while (floor.movers.size() > 1)
        floor = deleted(floor, floor.movers.back().id);
    auto run = small_factory(floor, 1);
    run.tick();
    auto changed = changed_floor(run, walled_beside(floor, gate));
    tick(changed, 20);
    REQUIRE(order(changed, 1)->producer == 0);
    changed.toggle_mover(0);
    const auto cell = std::size_t(changed.floor_plan().grid().cell(gate));
    REQUIRE(changed.disrupt({DisruptionKind::aisle_block, cell, true}));
    tick(changed, 20);
    CHECK(order(changed, 1)->producer == 0);
    check_restores(changed, 100);
    changed.toggle_mover(0);
    changed.tick();
    CHECK_FALSE(order(changed, 1)->producer.has_value());
    REQUIRE(changed.disrupt({DisruptionKind::aisle_block, cell, false}));
    check_completes(changed, 10 * minute);
}

TEST_CASE("an order whose mover finds no way from the spot beside a wall gives up its place") {
    auto floor = starting_floor("factory");
    const auto manuel = floor.producers.back().id;
    floor = moved(deleted(floor, floor.movers.back().id), floor.movers[1].id, {600, 360});
    floor.movers.front().position = Vec2{472.8f, 602} - mover_spec(floor.movers.front().model).dimension / 2;
    const auto beside = floor.movers.front().id;
    auto run = small_factory(floor, 2, test::with_ties_by_index());
    run.tick();
    auto changed = changed_floor(run, walled(walled(floor, {600, 840}), {120, 840}));
    changed.toggle_producer(1);
    run_until(changed, [&](const Simulation &at) { return station_named(at, manuel)->product == 1; });
    changed.toggle_producer(floor.producers.size() - 1);
    tick(changed, 1000);
    changed.toggle_producer(floor.producers.size() - 1);
    run_until(changed, [&](const Simulation &at) {
        const auto &station = *station_named(at, manuel);
        const auto id = mover_named(at, beside)->product;
        return id && station.queue.size() == 2 && station.queue.back() == *id;
    });
    const auto id = mover_named(changed, beside)->product.value();
    run_until(changed, [&](const Simulation &at) {
        return mover_named(at, beside)->lifecycle == MoverLifecycle::unreachable;
    });
    changed.tick();
    CHECK_FALSE(order(changed, id)->producer.has_value());
    CHECK(station_named(changed, manuel)->queue.empty());
    check_completes(changed_floor(changed, floor), 10 * minute);
}

TEST_CASE("an order gives up its place when its mover leaves a closed aisle on the wrong side") {
    auto floor = two_kukas();
    floor = deleted(floor, floor.producers.front().id);
    floor = moved(floor, floor.movers.front().id, {120, 600});
    auto run = small_factory(floor, 0);
    run.set_workload(true);
    run.tick();
    auto changed = changed_floor(run, walled_beside(floor, gate));
    std::uint64_t id = 0;
    run_until(changed, [&id](const Simulation &at) {
        const auto &mover = at.fleet().movers.front();
        const auto x = mover.body.position.x;
        if (!mover.product || x < wall_column || x > wall_column + 240 || mover.destination.x > wall_column)
            return false;
        id = *mover.product;
        const auto station = order(at, id)->producer;
        return station && at.production().producers()[*station].queue.front() != id;
    });
    const auto cell = std::size_t(changed.floor_plan().grid().cell(gate));
    REQUIRE(changed.disrupt({DisruptionKind::aisle_block, cell, true}));
    changed.tick();
    REQUIRE(order(changed, id)->producer.has_value());
    const auto &mover = changed.fleet().movers.front();
    test::InvariantChecker checker(changed.motion_settings(), floor.dimension);
    for (int i = 0; i < 2000 && !changed.floor_plan().closed_aisles_at(mover.body.position).empty(); ++i) {
        changed.tick();
        checker.observe(changed);
    }
    REQUIRE(changed.floor_plan().closed_aisles_at(mover.body.position).empty());
    CHECK(mover.body.position.x < wall_column);
    CHECK(mover.product == id);
    CHECK_FALSE(order(changed, id)->producer.has_value());
    CHECK_MESSAGE(checker.violations() == 0, checker.first_violation());
}

namespace {
void check_shut_in(std::uint32_t seed) {
    const auto floor = two_kukas();
    CAPTURE(seed);
    Simulation run(floor, seed);
    run.run();
    run_until(run, [](const Simulation &at) { return left_of_the_wall(at) == 1; });
    const auto closed = walled_beside(floor);
    run_until(run, [&closed](const Simulation &at) { return refusal(at, closed).empty(); });
    auto changed = changed_floor(run, closed);
    check_change(run, changed);
    const auto shut_in = left_of_the_wall(changed);
    REQUIRE(shut_in > 0);
    REQUIRE(shut_in < 3);
    check_restores(changed, 2 * minute);
    const auto done = changed.production().completed();
    tick(changed, 5 * minute);
    CHECK(changed.production().completed() >= done + 5);
    for (int i = 0; i < 200; ++i) {
        changed.tick();
        for (const auto id : shut_in_orders(changed))
            REQUIRE_FALSE(order(changed, id)->producer.has_value());
    }
    const auto waiting = shut_in_orders(changed);
    REQUIRE(waiting.size() == shut_in);
    auto open = changed_floor(changed, floor);
    check_change(changed, open);
    open.tick();
    CHECK(order(open, waiting.front())->producer.has_value());
    check_completes(open, 20 * minute);
}
}

TEST_CASE("a mover shut in with its order holds no place in a queue, and the others go on, the personalized "
          "order second") {
    check_shut_in(5);
}

TEST_CASE("a mover shut in with its order holds no place in a queue, and the others go on, the personalized "
          "order last") {
    check_shut_in(11);
}

TEST_CASE("with every free mover shut in the orders wait in no queue, and go on once a wall opens") {
    auto floor = two_kukas();
    floor = deleted(floor, floor.producers.front().id);
    for (std::size_t i = 0; i < 3; ++i)
        floor = moved(floor, floor.movers[i].id, {120 + 240 * float(i), 1080});
    auto run = small_factory(floor, 0);
    run.tick();
    auto changed = changed_floor(run, walled_beside(floor));
    for (int i = 0; i < 3; ++i)
        changed.add_product(ProductKind::trimmer);
    for (int i = 0; i < minute; ++i) {
        changed.tick();
        REQUIRE(without_mover(changed) == 3);
        REQUIRE(nobody_queues(changed));
    }
    REQUIRE(changed.disrupt({DisruptionKind::rush_order, 3, true}));
    auto open = changed_floor(changed, walled_beside(floor, gate));
    check_change(changed, open);
    open.tick();
    CHECK(open.production().producers().back().queue.front() == 3);
    CHECK(without_mover(open) == 1);
    check_restores(open, minute);
    check_completes(open, 20 * minute);

    auto closed = changed_floor(run, walled_beside(floor, gate));
    const auto aisle = std::size_t(closed.floor_plan().grid().cell(gate));
    REQUIRE(closed.disrupt({DisruptionKind::aisle_block, aisle, true}));
    for (int i = 0; i < 3; ++i)
        closed.add_product(ProductKind::trimmer);
    tick(closed, 50);
    CHECK(without_mover(closed) == 3);
    auto again = restored(snapshot_of(closed));
    for (auto *each : {&closed, &again})
        REQUIRE(each->disrupt({DisruptionKind::aisle_block, aisle, false}));
    for (int i = 0; i < 200; ++i) {
        closed.tick();
        again.tick();
        REQUIRE(again.fingerprint() == closed.fingerprint());
    }
    CHECK(without_mover(closed) == 1);
    check_completes(closed, 20 * minute);
}

TEST_CASE("the mover of a finished order takes a waiting one at once, beside free movers that are shut in") {
    auto floor = two_kukas();
    floor = deleted(floor, floor.producers.front().id);
    for (std::size_t i = 0; i < 2; ++i)
        floor = moved(floor, floor.movers[i].id, {120 + 240 * float(i), 1080});
    auto run = small_factory(floor, 0);
    run.tick();
    auto changed = changed_floor(run, walled_beside(floor));
    for (int i = 0; i < 3; ++i)
        changed.add_product(ProductKind::trimmer);
    for (std::uint64_t id = 1; id < 3; ++id) {
        run_until(changed, [id](const Simulation &at) { return completed(at, id); });
        changed.tick();
        CHECK(order(changed, id + 1)->mover == 2);
    }
    check_completes(changed, 10 * minute);
}

namespace {
void check_closed_aisle(bool under_way) {
    const auto floor = two_kukas();
    auto run = small_factory(floor, 0);
    run.tick();
    auto closed = changed_floor(run, walled_beside(floor, gate));
    const auto aisle = std::size_t(closed.floor_plan().grid().cell(gate));
    CAPTURE(under_way);
    if (!under_way)
        REQUIRE(closed.disrupt({DisruptionKind::aisle_block, aisle, true}));
    for (int i = 0; i < 3; ++i)
        closed.add_product(ProductKind::trimmer);
    tick(closed, 100);
    REQUIRE((closed.production().producers()[0].queue.size() > 0) == under_way);
    if (under_way)
        REQUIRE(closed.disrupt({DisruptionKind::aisle_block, aisle, true}));
    check_restores(closed, minute);
    auto open = closed;
    check_completes(closed, 10 * minute);
    open.toggle_producer(open.production().producers().size() - 1);
    tick(open, 2 * minute);
    CHECK(open.production().completed() == 0);
    REQUIRE(open.disrupt({DisruptionKind::aisle_block, aisle, false}));
    tick(open, 10 * minute);
    CHECK(open.production().completed() == 3);
    CHECK(open.production().producers()[0].interactions == 6);
}
}

TEST_CASE("a closed aisle sends the new orders of a changed run elsewhere, and once opened they come back") {
    check_closed_aisle(false);
}

TEST_CASE(
    "a closed aisle sends the orders under way in a changed run elsewhere, and once opened they come back") {
    check_closed_aisle(true);
}

TEST_CASE("an order finds the one station in reach among more cut-off ones than are searched in a while") {
    auto floor = hall({4800, 1600});
    floor.movers = {small_mover("mover", {2300, 1500})};
    for (int i = 0; i < 24; ++i)
        floor = placed(floor, Model::kuka, {100 + 200 * float(i), 100});
    auto run = hall_run(floor);
    auto slow = run.motion_settings();
    slow.steps_per_second = 30;
    run.configure_motion(slow);
    run.tick();
    auto wanted = floor;
    for (int i = 0; i < 24; ++i)
        wanted = walled(wanted, {100 + 200 * float(i), 500});
    wanted = placed(wanted, Model::kuka, {4500, 1300});
    auto changed = changed_floor(run, wanted);
    changed.add_product(ProductKind::trimmer);
    int ticks = 0;
    while (!order(changed, 1)->mover && ticks < 30) {
        changed.tick();
        ++ticks;
    }
    REQUIRE(order(changed, 1)->mover.has_value());
    CHECK(order(changed, 1)->producer == changed.production().producers().size() - 1);
    CHECK(ticks >= 12);
}

TEST_CASE("an order with a mover finds the station in reach beside several behind a closed aisle") {
    auto floor = two_kukas();
    floor = deleted(floor, floor.producers.back().id);
    floor = moved(floor, floor.movers.front().id, {1560, 600});
    auto run = small_factory(floor, 1);
    run.tick();
    REQUIRE(order(run, 1)->mover == 0);
    auto changed = changed_floor(run, walled_beside(deleted(floor, floor.producers.front().id), gate));
    const auto cell = std::size_t(changed.floor_plan().grid().cell(gate));
    REQUIRE(changed.disrupt({DisruptionKind::aisle_block, cell, true}));
    tick(changed, 1000);
    REQUIRE_FALSE(changed.fleet().movers.front().moving());
    auto wanted = draft_of(changed);
    for (const Vec2 place : {Vec2{600, 120}, Vec2{600, 1080}, Vec2{3000, 120}})
        wanted = placed(wanted, Model::kuka, place);
    auto more = changed_floor(changed, wanted);
    more.tick();
    CHECK(order(more, 1)->mover == 0);
    CHECK(station_named(more, wanted.producers.back().id)->queue == std::vector<std::uint64_t>{1});
    check_completes(more, 10 * minute);
}

TEST_CASE("without route planning an order with a mover takes the station its straight line reaches") {
    struct Case {
        Vec2 mover;
        float lowest_wall;
        std::vector<Vec2> stations;
        bool arrives;
    };
    for (const auto &[place, lowest_wall, stations, arrives] :
         {Case{{1700, 700}, 1100, {{300, 500}, {100, 500}, {3700, 500}}, true},
          Case{{1700, 1100}, 1300, {{300, 500}, {100, 900}}, false}}) {
        CAPTURE(arrives);
        auto floor = hall({4000, 1400});
        floor.movers = {small_mover("mover", place)};
        for (float y = 100; y <= lowest_wall; y += 200)
            if (y != 700)
                floor = walled(floor, {1100, y});
        auto run = hall_run(placed(floor, Model::kuka, {1700, 300}));
        auto straight = run.motion_settings();
        straight.path_planning = false;
        run.configure_motion(straight);
        run.add_product(ProductKind::trimmer);
        run.tick();
        REQUIRE(order(run, 1)->mover == 0);
        auto changed = changed_floor(run, floor);
        const auto cell = std::size_t(changed.floor_plan().grid().cell({1100, 700}));
        REQUIRE(changed.disrupt({DisruptionKind::aisle_block, cell, true}));
        tick(changed, 200);
        REQUIRE_FALSE(changed.fleet().movers.front().moving());
        auto wanted = floor;
        for (const Vec2 station : stations)
            wanted = placed(wanted, Model::kuka, station);
        const auto reached = wanted.producers.back().id;
        auto more = changed_floor(changed, wanted);
        more.tick();
        CHECK(order(more, 1)->mover == 0);
        CHECK(station_named(more, reached)->queue == std::vector<std::uint64_t>{1});
        check_restores(more, 1000);
        if (!arrives)
            continue;
        run_until(more, [](const Simulation &at) { return order(at, 1)->step == 2; });
        CHECK(station_named(more, reached)->interactions == 2);
    }
}

TEST_CASE("many orders with a mover that are cut off at once look for a station a few in a tick") {
    auto floor = hall({4800, 2000});
    for (int i = 0; i < 12; ++i)
        floor.movers.push_back(small_mover("mover " + std::to_string(i), {100 + 200 * float(i), 1900}));
    const auto movers_only = floor;
    for (int i = 0; i < 12; ++i)
        floor = placed(floor, Model::kuka, {100 + 400 * float(i), 1100});
    auto run = hall_run(floor);
    for (std::size_t i = 0; i < floor.movers.size(); ++i)
        run.add_product(ProductKind::trimmer);
    run.tick();
    REQUIRE(without_mover(run) == 0);
    auto wanted = movers_only;
    for (int i = 0; i < 24; ++i)
        wanted = placed(wanted, Model::kuka, {100 + 200 * float(i), 100});
    for (int i = 0; i < 8; ++i) {
        wanted = placed(wanted, Model::kuka, {300 + 400 * float(i), 1300});
        for (const Vec2 place : {Vec2{300, 1700}, Vec2{500, 1500}})
            wanted = walled(wanted, place + Vec2{400 * float(i), 0});
    }
    wanted = walled(wanted, {100, 1500});
    for (auto &station : wanted.producers)
        station.id = "new " + station.id;
    auto changed = changed_floor(run, wanted);
    check_change(run, changed);
    REQUIRE(nobody_queues(changed));
    std::ptrdiff_t queued = 0;
    for (int i = 0; i < 40; ++i) {
        changed.tick();
        const auto now = std::ranges::count_if(changed.production().products(),
                                               [](const Product &each) { return each.producer.has_value(); });
        CHECK(now - queued <= 1);
        queued = now;
    }
    CHECK(queued == 12);
}

TEST_CASE("orders without a mover get one before a new order is made, a rushed one first") {
    auto run = factory("1680x960+");
    tick(run, 3 * minute);
    const auto movers = run.fleet().movers.size();
    REQUIRE(run.production().products().size() == movers);
    const auto open = open_orders(run);
    const auto next = open.back() + 1;
    auto floor = draft_of(run);
    for (std::size_t i = 1; i < movers; ++i)
        floor = deleted(floor, run.fleet().movers[i].definition.id);
    auto changed = changed_floor(run, floor);
    check_change(run, changed);
    REQUIRE(without_mover(changed) == movers - 1);
    CHECK(open_orders(changed) == open);
    const auto rushed = open.back();
    REQUIRE_FALSE(order(changed, rushed)->mover.has_value());
    REQUIRE(changed.disrupt({DisruptionKind::rush_order, rushed, true}));
    CHECK(changed.production().rushed(rushed));
    CHECK(changed.disrupted(DisruptionKind::rush_order, rushed));
    CHECK_FALSE(changed.disrupt({DisruptionKind::rush_order, rushed, true}));
    CHECK(restored(snapshot_of(changed)).production().rushed(rushed));
    std::vector<std::uint64_t> done;
    test::InvariantChecker checker(changed.motion_settings(), floor.dimension);
    while (done.size() < open.size() && changed.ticks() < std::uint64_t{100} * minute) {
        const auto before = changed.production().completed();
        changed.tick();
        checker.observe(changed);
        if (changed.production().completed() > before)
            done.push_back(changed.production().completed_products().back().id);
        if (done.size() < open.size())
            REQUIRE(open_orders(changed).back() < next);
    }
    CHECK_MESSAGE(checker.violations() == 0, checker.first_violation());
    REQUIRE(done.size() == open.size());
    CHECK(done[1] == rushed);
    CHECK(std::ranges::is_sorted(done | std::views::drop(2)));
    changed.tick();
    CHECK(open_orders(changed) == std::vector<std::uint64_t>{next});
}

TEST_CASE("the mover of a finished order goes to the rushed order, also when an older one waits elsewhere") {
    const auto floor = starting_floor("factory");
    const auto manuel = floor.producers.size() - 1;
    auto run = small_factory(floor, 2);
    run.toggle_producer(manuel);
    run_until(run, [](const Simulation &at) { return order(at, 1)->step == 3 && order(at, 2)->step == 3; });
    run.add_product(ProductKind::trimmer);
    run_until(run, [](const Simulation &at) { return order(at, 3)->mover.has_value(); });
    REQUIRE(run.disrupt({DisruptionKind::rush_order, 3, true}));
    run.toggle_producer(manuel);
    auto wanted = floor;
    for (const std::uint64_t id : {2u, 3u})
        wanted = deleted(wanted, run.fleet().movers[order(run, id)->mover.value()].definition.id);
    auto changed = changed_floor(run, wanted);
    check_change(run, changed);
    run_until(changed, [](const Simulation &at) { return completed(at, 1); });
    changed.tick();
    changed.tick();
    CHECK(order(changed, 3)->mover.has_value());
    CHECK_FALSE(order(changed, 2)->mover.has_value());
    check_completes(changed, 10 * minute);
}

TEST_CASE("without a mover every order waits, and the movers that come later finish them") {
    auto run = factory("1680x960+");
    tick(run, minute);
    const auto open = open_orders(run);
    auto empty = draft_of(run);
    empty.movers.clear();
    auto changed = changed_floor(run, empty);
    check_change(run, changed);
    CHECK(without_mover(changed) == open.size());
    CHECK(std::ranges::all_of(changed.production().producers(),
                              [](const Producer &station) { return station.queue.empty(); }));
    CHECK_THROWS(changed.add_product(ProductKind::trimmer));
    tick(changed, minute);
    CHECK(open_orders(changed) == open);
    CHECK(run_report(changed).waiting_share <= 1);
    auto back = changed_floor(changed, placed(draft_of(changed), Model::apm4220, {840, 600}));
    check_change(changed, back);
    CHECK(open_orders(back) == open);
    check_completes(back, 40 * minute);
}

TEST_CASE("every order open at a change completes, whatever busy pieces are moved, turned or deleted" *
          doctest::test_suite("long")) {
    for (const auto &motion : {MotionSettings{}, test::every_switch()}) {
        CAPTURE(motion.make_way);
        auto run = factory("1680x960+", motion);
        tick(run, 9000);
        const auto draft = draft_of(run);
        const auto busy = std::ranges::find_if(
            run.production().products(), [](const Product &each) { return each.mover && each.producer; });
        REQUIRE(busy != run.production().products().end());
        const auto carrier = run.fleet().movers[*busy->mover].definition.id;
        const auto station = run.production().producers()[*busy->producer].definition.id;
        const auto model = run.production().producers()[*busy->producer].definition.model;
        const auto &grid = run.floor_plan().grid();
        const auto wider = edited(resize_floor(draft, grid.width() + 4, grid.height()));
        const auto spare =
            placed(wider, model, {wider.dimension.x - 1.5f * wider.cell_size.x, wider.cell_size.y / 2});
        std::vector<Blueprint> floors{
            deleted(draft, carrier), deleted(spare, station), deleted(deleted(spare, station), carrier),
            moved_somewhere(run, draft, station), moved_somewhere(run, draft, carrier)};
        if (auto result = turn_station(draft, piece_of(draft, station)); std::holds_alternative<Edit>(result))
            floors.push_back(edited(result));
        for (const auto &wanted : floors) {
            REQUIRE(refusal(run, wanted) == "");
            const auto changed = changed_floor(run, wanted);
            check_change(run, changed);
            check_completes(changed, 30 * minute);
        }
    }
}

TEST_CASE("a piece deleted and placed again under its name is a moved piece, and in its place no change") {
    auto run = factory();
    tick(run, 5000);
    const auto draft = draft_of(run);
    const auto station = draft.producers[0];
    auto same = deleted(draft, station.id);
    same.producers.push_back(station);
    CHECK(changed_floor(run, same).floor_changes().empty());
    const auto elsewhere = placed_somewhere(run, deleted(draft, station.id), station.model);
    REQUIRE(elsewhere.producers.back().id == station.id);
    const auto changed = changed_floor(run, elsewhere);
    check_change(run, changed);
    CHECK(changed.floor_changes().back() == FloorChange{5000, 0, 1, 0});
    CHECK(changed.production().producers()[0].queue == run.production().producers()[0].queue);

    auto other = placed_somewhere(run, deleted(draft, draft.movers[0].id), Model::apm4221);
    other.movers.back().id = draft.movers[0].id;
    CHECK(changed_floor(run, other).floor_changes().back() == FloorChange{5000, 1, 0, 1});
}

TEST_CASE("the order of moves, turns and deletes does not matter" * doctest::test_suite("long")) {
    auto run = factory("3840x2400", test::every_switch());
    tick(run, 5000);
    const auto draft = draft_of(run);
    using Step = std::function<Blueprint(const Blueprint &)>;
    const auto turns = [&](std::size_t from) {
        for (std::size_t i = from; i < draft.producers.size(); ++i)
            if (std::holds_alternative<Edit>(turn_station(draft, {PieceKind::station, i})))
                return draft.producers[i].id;
        return std::string();
    }(2);
    const auto open = placed_somewhere(run, placed_somewhere(run, draft, Model::apm4550), Model::apm4550);
    const auto place = [&](std::size_t back) {
        const auto &mover = open.movers[open.movers.size() - back];
        return mover.position + mover_spec(mover.model).dimension / 2;
    };
    const std::vector<Step> steps{
        [&](const Blueprint &floor) { return deleted(floor, draft.movers[2].id); },
        [&](const Blueprint &floor) { return deleted(floor, draft.producers[1].id); },
        [&](const Blueprint &floor) { return turned(floor, turns); },
        [&](const Blueprint &floor) { return walled(floor, place(1)); },
        [&](const Blueprint &floor) { return moved(floor, draft.movers[5].id, place(2)); }};
    auto forward = draft, backward = draft;
    for (const auto &step : steps)
        forward = step(forward);
    for (const auto &step : std::views::reverse(steps))
        backward = step(backward);
    auto one = changed_floor(run, forward), other = changed_floor(run, backward);
    check_change(run, one);
    CHECK(one.floor_changes().back() == FloorChange{5000, 1, 2, 2});
    CHECK(snapshot_of(one) == snapshot_of(other));
    for (int i = 0; i < minute; ++i) {
        one.tick();
        other.tick();
        REQUIRE(one.fingerprint() == other.fingerprint());
    }
}

TEST_CASE("a smaller floor is refused while a mover that stays is in the part that goes") {
    auto floor = hall();
    floor.movers = {small_mover("mover", {100, 100}), small_mover("at the edge", {2300, 1100})};
    floor.zones = {{"wall_1", {2200, 0}, {200, 200}}};
    auto run = hall_run(floor);
    REQUIRE(run.move_to(0, {2100, 100}));
    tick(run, 3000);
    REQUIRE(kinetra::distance(run.fleet().movers[0].body.position, {2100, 100}) < 1);
    const auto columns = [&](int count) { return edited(resize_floor(floor, count, 6)); };
    check_refused(run, columns(10), "mover is there now");
    auto changed = changed_floor(run, columns(11));
    check_change(run, changed);
    CHECK(changed.floor_changes().back() == FloorChange{3000, 0, 0, 2});
    CHECK(changed.fleet().movers.size() == 1);
    REQUIRE(changed.move_to(0, {100, 100}));
    tick(changed, 3000);
    auto small = changed_floor(changed, edited(resize_floor(draft_of(changed), 4, 3)));
    CHECK(small.floor_changes().back() == FloorChange{6000, 0, 0, 0});
    CHECK(small.floor_plan().grid().width() == 4);
    CHECK(std::ranges::equal(small.floor_plan().presence() | std::views::take(4),
                             changed.floor_plan().presence() | std::views::take(4)));
    tick(small, 100);
    CHECK(small.motion().contact_ticks() == 0);
}

TEST_CASE("a mover on its way to the part of a smaller floor that goes, or back and forth to it, goes home") {
    auto floor = hall();
    floor.movers = {small_mover("sent", {100, 100}), small_mover("shuttle", {100, 500})};
    auto run = hall_run(floor);
    REQUIRE(run.move_to(0, {2300, 100}));
    REQUIRE(run.shuttle(1, {2300, 500}));
    tick(run, 100);
    auto changed = changed_floor(run, edited(resize_floor(floor, 8, 6)));
    check_change(run, changed);
    tick(changed, 4000);
    for (const auto &mover : changed.fleet().movers) {
        CHECK_FALSE(mover.moving());
        CHECK(kinetra::distance(mover.body.position, mover.parking) < 1);
    }
    CHECK_FALSE(changed.shuttle().contains(1));
}

TEST_CASE("a smaller floor keeps closed aisles in their place and refuses to cut one") {
    auto floor = hall();
    floor.movers = {small_mover("mover", {100, 100})};
    auto run = hall_run(floor);
    const auto &grid = run.floor_plan().grid();
    const auto near = std::size_t(grid.cell({500, 900})), far = std::size_t(grid.cell({2300, 500}));
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, far, true}));
    tick(run, 10);
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, far, false}));
    const auto smaller = edited(resize_floor(floor, 9, 6));
    auto cut = run;
    REQUIRE(cut.disrupt({DisruptionKind::aisle_block, far, true}));
    check_refused(cut, smaller, "aisle that is closed");
    auto planned = hall_run(floor);
    planned.schedule({{{DisruptionKind::aisle_block, far, true}, 5}});
    check_refused(planned, smaller, "aisle there is still to be closed or opened");
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, near, true}));
    auto changed = changed_floor(run, smaller);
    const auto now = std::size_t(changed.floor_plan().grid().cell({500, 900}));
    REQUIRE(now != near);
    CHECK(changed.disrupted(DisruptionKind::aisle_block, now));
    const auto before = run_report(run).disruptions, after = run_report(changed).disruptions;
    REQUIRE(after.size() == 2);
    for (std::size_t i = 0; i < 2; ++i) {
        CHECK(after[i].target == before[i].target);
        CHECK(after[i].ended == before[i].ended);
    }
    auto again = restored(snapshot_of(changed));
    CHECK(snapshot_of(again) == snapshot_of(changed));
    REQUIRE(changed.disrupt({DisruptionKind::aisle_block, now, false}));
    CHECK_FALSE(changed.floor_plan().any_closed());
}

TEST_CASE("a moved piece leaves its old place free, and does not take one where a mover is or parks") {
    auto floor = hall();
    floor.movers = {small_mover("away", {100, 100}), small_mover("home", {900, 900})};
    floor.producers = {{"KUKA_1", Model::kuka, {1100, 100}, {1022.5f, 222.5f}, false}};
    auto run = hall_run(floor);
    REQUIRE(run.move_to(0, {500, 500}));
    tick(run, 2000);
    REQUIRE_FALSE(run.fleet().movers[0].moving());
    check_refused(run, moved(floor, "home", {500, 500}), "away is there now");
    auto on_parking = floor;
    on_parking.movers[1].position = {60, 60};
    check_refused(run, on_parking, "away parks there");
    check_refused(run, moved(floor, "KUKA_1", {500, 500}), "away is there now");
    auto in_wall = moved(floor, "home", {1500, 500});
    in_wall.zones.push_back({"wall_1", {1400, 400}, {200, 200}});
    check_refused(run, in_wall, "home has no room there");

    const auto where_it_was = walled(moved(floor, "home", {1500, 500}), {900, 900});
    check_change(run, changed_floor(run, where_it_was));
    const auto old_stop = walled(moved(floor, "KUKA_1", {1900, 900}), {1100, 300});
    check_change(run, changed_floor(run, old_stop));
    const auto old_home = walled(moved(floor, "away", {1500, 500}), {500, 500});
    const auto changed = changed_floor(run, old_home);
    check_change(run, changed);
    CHECK(changed.fleet().movers[0].body.position == Vec2{1500, 500});
    const auto gone = walled(deleted(floor, "away"), {500, 500});
    check_change(run, changed_floor(run, gone));
}

TEST_CASE("a scheduled disruption that already came does not come again after another mover goes") {
    auto run = factory("1680x960+");
    tick(run, 100);
    const auto kept = run.fleet().movers[2].definition.id,
               stopped = run.production().producers()[1].definition.id;
    run.schedule({{{DisruptionKind::mover_failure, 0, true}, run.time() + 0.1},
                  {{DisruptionKind::mover_failure, 2, true}, run.time() + 0.1},
                  {{DisruptionKind::producer_stop, 1, true}, run.time() + 5}});
    tick(run, 100);
    REQUIRE(run.disrupted(DisruptionKind::mover_failure, 2));
    REQUIRE(run.disrupt({DisruptionKind::mover_failure, 2, false}));
    auto changed = changed_floor(run, deleted(draft_of(run), run.fleet().movers[0].definition.id));
    check_change(run, changed);
    CHECK(changed.scheduled().size() == 2);
    auto again = restored(snapshot_of(changed));
    tick(changed, 100);
    CHECK_FALSE(changed.disrupted(DisruptionKind::mover_failure, mover_number(changed, kept)));
    CHECK_FALSE(station_named(changed, stopped)->blocked);
    tick(changed, 1200);
    CHECK_FALSE(changed.disrupted(DisruptionKind::mover_failure, mover_number(changed, kept)));
    CHECK(station_named(changed, stopped)->blocked);
    tick(again, 1300);
    CHECK(snapshot_of(again) == snapshot_of(changed));
}

TEST_CASE("disruptions follow their piece, and those of a deleted piece keep its name and end") {
    auto run = factory("3840x2400");
    tick(run, 2000);
    const auto draft = draft_of(run);
    const auto id = [&](std::size_t mover) { return run.fleet().movers[mover].definition.id; };
    const auto station = [&](std::size_t at) { return run.production().producers()[at].definition.id; };
    run.toggle_mover(1);
    run.toggle_mover(3);
    run.toggle_producer(0);
    run.toggle_producer(4);
    tick(run, 200);
    run.toggle_mover(0);
    tick(run, 100);
    run.toggle_mover(0);
    run.schedule({{{DisruptionKind::mover_failure, 1, false}, 5},
                  {{DisruptionKind::mover_failure, 0, true}, run.time() + 10},
                  {{DisruptionKind::mover_failure, 3, false}, run.time() + 10},
                  {{DisruptionKind::producer_stop, 4, false}, run.time() + 10}});
    tick(run, 1);
    REQUIRE_FALSE(run.disrupted(DisruptionKind::mover_failure, 1));
    REQUIRE(run.disrupt({DisruptionKind::mover_failure, 1, true}));
    tick(run, 99);
    const auto at = run.ticks();
    auto changed = changed_floor(run, deleted(deleted(deleted(draft, id(0)), id(1)), station(0)));
    check_change(run, changed);
    CHECK(changed.disrupted(DisruptionKind::mover_failure, mover_number(changed, id(3))));
    CHECK(mover_number(changed, id(3)) == 1);
    CHECK(changed.disrupted(DisruptionKind::producer_stop, 3));
    CHECK(changed.production().producers()[3].definition.id == station(4));
    CHECK(changed.scheduled().size() == 2);

    const auto before = run_report(run).disruptions, after = run_report(changed).disruptions;
    REQUIRE(after.size() == before.size());
    for (std::size_t i = 0; i < before.size(); ++i) {
        CAPTURE(i);
        CHECK(after[i].target == before[i].target);
        CHECK(after[i].start.tick == before[i].start.tick);
        const bool gone =
            after[i].target == id(0) || after[i].target == id(1) || after[i].target == station(0);
        if (before[i].ended)
            CHECK(after[i].ended == before[i].ended);
        else if (gone)
            CHECK(after[i].ended == at + 1);
        else
            CHECK_FALSE(after[i].ended.has_value());
        CHECK_FALSE(before[i].deleted);
        CHECK(after[i].deleted == (gone && !before[i].ended));
    }
    auto again = restored(snapshot_of(changed));
    CHECK(again.disruptions() == changed.disruptions());
    tick(changed, 2500);
    tick(again, 2500);
    CHECK(snapshot_of(again) == snapshot_of(changed));
    CHECK_FALSE(changed.disrupted(DisruptionKind::mover_failure, 1));
    CHECK_FALSE(changed.disrupted(DisruptionKind::producer_stop, 3));
    CHECK(changed.disruptions().size() == run.disruptions().size() + 2 + 2);
}

TEST_CASE("the stalls of a deleted mover go and stay counted, and the others keep their mover") {
    auto floor = hall({2400, 600});
    floor.zones = {{"between", {0, 200}, {2400, 200}}};
    floor.movers = {small_mover("held above", {900, 100}), small_mover("behind above", {100, 100}),
                    small_mover("held below", {900, 500}), small_mover("behind below", {100, 500})};
    auto run = hall_run(floor);
    run.toggle_mover(0);
    run.toggle_mover(2);
    REQUIRE(run.move_to(1, {2300, 100}));
    REQUIRE(run.move_to(3, {2300, 500}));
    run_until(run, [](const Simulation &at) { return at.stalls().stall_count() >= 2; });
    tick(run, 10);
    const auto count = run.stalls().stall_count();
    const auto changed = changed_floor(run, deleted(floor, "behind above"));
    check_change(run, changed);
    CHECK(changed.stalls().stall_count() == count);
    const auto report = run_report(changed);
    REQUIRE_FALSE(report.stalls.empty());
    for (const auto &stall : report.stalls) {
        CHECK(report.movers[stall.mover].id == "behind below");
        REQUIRE(stall.blocker.has_value());
        CHECK(report.movers[*stall.blocker].id == "held below");
    }
    const auto without_blocker = run_report(changed_floor(run, deleted(floor, "held below")));
    CHECK(std::ranges::any_of(without_blocker.stalls, [&](const ReportStall &stall) {
        return without_blocker.movers[stall.mover].id == "behind below" && !stall.blocker;
    }));
}

TEST_CASE("a mover sent back and forth keeps going when another is deleted, and stops when it is moved") {
    auto floor = hall();
    floor.movers = {small_mover("other", {100, 100}), small_mover("shuttle", {100, 500}),
                    small_mover("last", {100, 900})};
    auto run = hall_run(floor);
    REQUIRE(run.shuttle(1, {1500, 500}));
    tick(run, 100);
    auto fewer = changed_floor(run, deleted(floor, "other"));
    CHECK(fewer.shuttle().contains(0));
    CHECK_FALSE(fewer.shuttle().contains(1));
    int turns = 0;
    for (int i = 0; i < 9000; ++i) {
        const auto heading = fewer.fleet().movers[0].destination;
        fewer.tick();
        turns += fewer.fleet().movers[0].destination != heading;
    }
    CHECK(turns >= 2);
    CHECK(fewer.fleet().movers[1].distance == 0);
    CHECK_FALSE(changed_floor(run, moved(floor, "shuttle", {900, 900})).shuttle().contains(1));
    CHECK_FALSE(changed_floor(run, deleted(floor, "shuttle")).shuttle().contains(1));
}

namespace {
std::vector<std::pair<std::string, double>> counts_per_piece(const Simulation &run,
                                                             const std::vector<std::string> &left_out) {
    std::vector<std::pair<std::string, double>> counts;
    const auto counted = [&](const std::string &id) { return std::ranges::count(left_out, id) == 0; };
    const auto report = run_report(run);
    for (std::size_t i = 0; i < run.fleet().movers.size(); ++i) {
        const auto &mover = run.fleet().movers[i];
        const auto &id = mover.definition.id;
        if (!counted(id))
            continue;
        counts.emplace_back(id + " distance", mover.distance);
        counts.emplace_back(id + " idle ticks", double(mover.idle_ticks));
        counts.emplace_back(id + " transport ticks", double(mover.transport_ticks));
        counts.emplace_back(id + " interactions", double(mover.interactions));
        counts.emplace_back(id + " collision ticks", double(mover.collision_ticks));
        counts.emplace_back(id + " contact seconds", mover.contact_seconds);
        counts.emplace_back(id + " waiting now", run.waiting(i).current);
        counts.emplace_back(id + " waiting", run.waiting(i).total);
        counts.emplace_back(id + " waiting in the report", report.movers[i].waiting_seconds);
    }
    for (const auto &station : run.production().producers()) {
        const auto &id = station.definition.id;
        if (!counted(id))
            continue;
        counts.emplace_back(id + " interactions", double(station.interactions));
        counts.emplace_back(id + " processing ticks", double(station.processing_ticks));
        counts.emplace_back(id + " idle ticks", double(station.idle_ticks));
    }
    counts.emplace_back("contacts", double(run.motion().collisions()));
    counts.emplace_back("contact events", double(test::count(run.event_log().events(), EventKind::contact)));
    counts.emplace_back("safety stops", double(run.motion().safety_stops()));
    counts.emplace_back("safety stop events",
                        double(test::count(run.event_log().events(), EventKind::safety_stop)));
    counts.emplace_back("completed", double(run.production().completed()));
    return counts;
}
void check_same_counts(const Simulation &kept, const Simulation &changed,
                       const std::vector<std::string> &left_out) {
    const auto expected = counts_per_piece(kept, left_out), actual = counts_per_piece(changed, left_out);
    REQUIRE(actual.size() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CAPTURE(expected[i].first);
        CHECK(actual[i] == expected[i]);
    }
}
}

TEST_CASE("the contacts of the movers that stay go on as one contact when others go, move or come") {
    auto floor = hall();
    floor.zones = {{"touched", {1000, 600}, {200, 200}}};
    floor.movers = {small_mover("first", {100, 100}),
                    {"left", Model::apm4220, {240, 240}},
                    small_mover("between", {500, 900}),
                    {"right", Model::apm4220, {350, 240}},
                    {"at wall", Model::apm4220, {892, 640}}};
    floor.producers = {{"KUKA_1", Model::kuka, {2100, 100}, {2022.5f, 222.5f}, false}};
    auto run = hall_run(floor);
    for (std::size_t i = 0; i < run.fleet().movers.size(); ++i)
        run.toggle_mover(i);
    tick(run, 50);
    REQUIRE(run.motion().collisions() == 2);
    const std::vector<std::pair<Blueprint, std::vector<std::string>>> floors{
        {deleted(floor, "first"), {"first"}},
        {deleted(deleted(floor, "first"), "between"), {"first", "between"}},
        {deleted(floor, "KUKA_1"), {"KUKA_1"}},
        {placed(deleted(floor, "between"), Model::apm4220, {1700, 900}),
         {"between", "APM4220_1", "APM4220_2"}},
        {moved(deleted(floor, "first"), "between", {1700, 900}), {"first", "between"}},
        {moved(floor, "KUKA_1", {2100, 900}), {"KUKA_1"}},
        {walled(edited(resize_floor(deleted(floor, "first"), 14, 7)), {100, 100}), {"first"}}};
    for (std::size_t i = 0; i < floors.size(); ++i) {
        CAPTURE(i);
        auto kept = run, changed = changed_floor(run, floors[i].first);
        check_change(run, changed);
        for (const int ticks : {1, 4, 200}) {
            CAPTURE(ticks);
            tick(kept, ticks);
            tick(changed, ticks);
            auto names = floors[i].second;
            for (const auto &mover : changed.fleet().movers)
                if (!mover_named(run, mover.definition.id))
                    names.push_back(mover.definition.id);
            check_same_counts(kept, changed, names);
        }
    }
    auto apart = changed_floor(run, moved(floor, "right", {1700, 900}));
    CHECK_FALSE(apart.fleet().movers[3].contacting);
    tick(apart, 200);
    CHECK(apart.motion().collisions() == 2);
    CHECK(apart.motion().contact_ticks() == run.motion().contact_ticks() + 200);
}

TEST_CASE("every count of the pieces that stay goes on as in the run that was kept") {
    for (const auto &motion : {MotionSettings{}, test::every_switch()}) {
        auto run = factory("3840x2400", motion);
        run.record_events(true);
        tick(run, 6000);
        for (std::size_t i = 0; i < run.fleet().movers.size(); ++i)
            run.toggle_mover(i);
        tick(run, 1);
        const auto draft = draft_of(run);
        const auto free_mover =
            std::ranges::find_if(run.fleet().movers, [](const Mover &mover) { return !mover.product; });
        const auto gone = free_mover == run.fleet().movers.end() ? run.fleet().movers[2].definition.id
                                                                 : free_mover->definition.id;
        auto kept = run, changed = changed_floor(run, deleted(draft, gone));
        check_change(run, changed);
        auto again = restored(snapshot_of(changed));
        std::vector<std::string> left_out{gone};
        for (const auto &station : run.production().producers())
            left_out.push_back(station.definition.id);
        for (const int ticks : {1, 20, 3000}) {
            CAPTURE(ticks);
            tick(kept, ticks);
            tick(changed, ticks);
            tick(again, ticks);
            check_same_counts(kept, changed, left_out);
            CHECK(snapshot_of(again) == snapshot_of(changed));
        }
    }
}

TEST_CASE("the report keeps the distance, waiting and time of a mover that went" *
          doctest::test_suite("long")) {
    auto run = factory("3840x2400", test::every_switch());
    tick(run, 2 * minute);
    const auto before = run_report(run);
    const auto most = most_waiting(before, 1).front();
    const auto gone = before.movers[most];
    REQUIRE(gone.waiting_seconds >= 0.5);
    REQUIRE(gone.distance > 100);
    const auto totals = [](const RunReport &report) {
        std::pair<double, double> sum;
        for (const auto &mover : report.movers) {
            sum.first += mover.distance;
            sum.second += mover.waiting_seconds;
        }
        return sum;
    };
    const double count = double(before.movers.size()), start = before.seconds;
    CHECK(before.waiting_share == doctest::Approx(totals(before).second / (count * start)));

    auto changed = changed_floor(run, deleted(draft_of(run), gone.id));
    const auto after = run_report(changed);
    CHECK(after.movers.size() == before.movers.size() - 1);
    CHECK(after.distance == doctest::Approx(before.distance));
    CHECK(after.waiting_share == doctest::Approx(before.waiting_share));
    CHECK(after.contact_ticks == before.contact_ticks);
    tick(changed, minute);
    const auto later = run_report(changed);
    CHECK(later.distance == doctest::Approx(totals(later).first + gone.distance));
    CHECK(later.waiting_share == doctest::Approx((totals(later).second + gone.waiting_seconds) /
                                                 ((count - 1) * later.seconds + start)));
    CHECK(run_report(restored(snapshot_of(changed))).waiting_share == later.waiting_share);

    auto fuller = draft_of(changed);
    for (int i = 0; i < 6; ++i)
        fuller = placed_somewhere(changed, fuller, Model::apm4220);
    auto larger = changed_floor(changed, fuller);
    CHECK(run_report(larger).waiting_share == doctest::Approx(later.waiting_share));
    tick(larger, minute);
    const auto last = run_report(larger);
    CHECK(last.waiting_share == doctest::Approx((totals(last).second + gone.waiting_seconds) /
                                                ((count + 5) * last.seconds + start - 6 * later.seconds)));
}

TEST_CASE("the report tells when the floor changed, in the time of the run, also after a restored snapshot") {
    const auto without_first = [](const Simulation &run) {
        return deleted(draft_of(run), run.fleet().movers.front().definition.id);
    };
    auto run = factory("1680x960+");
    CHECK(run_report(run).floor_changed_at.empty());
    tick(run, 300);
    CHECK(run_report(changed_floor(run, draft_of(run))).floor_changed_at.empty());
    std::vector<double> times{run.time()};
    auto once = changed_floor(run, without_first(run));
    CHECK(run_report(once).floor_changed_at == times);
    auto motion = once.motion_settings();
    REQUIRE(motion.steps_per_second != 50);
    motion.steps_per_second = 50;
    once.configure_motion(motion);
    tick(once, 100);
    REQUIRE(once.time() == doctest::Approx(times.front() + 2));
    times.push_back(once.time());
    auto twice = changed_floor(once, without_first(once));
    tick(twice, 10);
    CHECK(run_report(twice).floor_changed_at == times);
    CHECK(run_report(restored(snapshot_of(twice))).floor_changed_at == times);
}

TEST_CASE("the report counts every kind of floor change once, and two at one moment as two") {
    const auto floor = placed(starting_floor("factory"), Model::kuka, {840, 120});
    const auto kuka = floor.producers.back().id;
    auto run = small_factory(floor, 1);
    tick(run, 200);
    const int columns = int(std::lround(floor.dimension.x / 240)),
              rows = int(std::lround(floor.dimension.y / 240));
    const auto now = draft_of(run);
    for (const auto &wanted : std::vector<Blueprint>{
             deleted(now, kuka), moved(now, kuka, {840, 1080}), turned(now, kuka), walled(now, {1560, 120}),
             placed(now, Model::apm4220, {1560, 120}), edited(resize_floor(now, columns + 1, rows)),
             edited(resize_floor(now, columns, rows + 1))}) {
        const auto once = changed_floor(run, wanted);
        CHECK(run_report(once).floor_changed_at == std::vector<double>{1});
        const auto back = changed_floor(once, now);
        CHECK(run_report(back).floor_changed_at == std::vector<double>{1, 1});
    }
    CHECK(run_report(run).floor_changed_at.empty());
}

TEST_CASE("the report keeps the time of each floor change when the tick rate changes at that same moment") {
    auto run = factory("1680x960+");
    const auto rate = [](Simulation &changing, unsigned steps_per_second) {
        auto motion = changing.motion_settings();
        motion.steps_per_second = steps_per_second;
        changing.configure_motion(motion);
    };
    const auto without_first = [](const Simulation &changing) {
        return deleted(draft_of(changing), changing.fleet().movers.front().definition.id);
    };
    REQUIRE(run.updates_per_second() == 200);
    tick(run, 300);
    rate(run, 50);
    auto once = changed_floor(run, without_first(run));
    tick(once, 100);
    auto twice = changed_floor(once, without_first(once));
    rate(twice, 400);
    tick(twice, 200);
    auto thrice = changed_floor(twice, without_first(twice));
    rate(thrice, 100);
    tick(thrice, 50);
    const std::vector<double> expected{1.5, 3.5, 4};
    CHECK(run_report(thrice).floor_changed_at == expected);
    CHECK(run_report(thrice).seconds == 4.5);
    CHECK(run_report(restored(snapshot_of(thrice))).floor_changed_at == expected);
}

TEST_CASE("the report of a run that reached its time cap still tells when its floor changed") {
    auto floor = starting_floor("factory");
    floor.time_cap = 3;
    auto run = small_factory(floor, 1);
    tick(run, 200);
    auto changed = changed_floor(run, walled(draft_of(run), {1560, 120}));
    tick(changed, 1000);
    const auto report = run_report(changed);
    REQUIRE(report.finished);
    CHECK(report.seconds == 3);
    CHECK(report.floor_changed_at == std::vector<double>{1});
}

TEST_CASE("the summary lists the orders without a mover, and finished ones without the mover that is gone") {
    auto run = factory("1680x960+");
    tick(run, 6 * minute);
    REQUIRE(run.production().completed() > 0);
    auto floor = draft_of(run);
    for (std::size_t i = 1; i < run.fleet().movers.size(); ++i)
        floor = deleted(floor, run.fleet().movers[i].definition.id);
    const auto changed = changed_floor(run, floor);
    const auto listed = [](const Simulation &at) {
        const auto text = at.summary();
        std::size_t count = 0;
        for (auto place = text.find("\"processingTicks\""); place != std::string::npos;
             place = text.find("\"processingTicks\"", place + 1))
            ++count;
        return count - at.production().producers().size();
    };
    REQUIRE(without_mover(changed) > 0);
    CHECK(listed(changed) == listed(run));
    const auto &was = run.production().completed_products(), &is = changed.production().completed_products();
    REQUIRE(is.size() == was.size());
    for (std::size_t i = 0; i < is.size(); ++i)
        CHECK(is[i].mover == (was[i].mover == std::size_t{0} ? std::optional(std::size_t{0}) : std::nullopt));
}

TEST_CASE("a snapshot of a changed run refuses broken waiting tracks and totals") {
    auto run = factory("1680x960+");
    tick(run, minute);
    auto empty = draft_of(run);
    empty.movers.resize(1);
    run.toggle_mover(3);
    const auto text = snapshot_of(changed_floor(run, empty));
    CHECK(text.starts_with("kinetra-snapshot 1 i4sim 8 "));
    CHECK(snapshot_of(restored(text)) == text);
    const auto broken = [&text](const std::string &tag, std::size_t word, const std::string &value) {
        auto at = text.find("\n" + tag + " ");
        REQUIRE(at != std::string::npos);
        ++at;
        for (std::size_t i = 0; i < word; ++i)
            at = text.find(' ', at) + 1;
        const auto end = text.find_first_of(" \n", at);
        return text.substr(0, at) + value + text.substr(end);
    };
    CHECK_THROWS_WITH_AS(restored(broken("waiting_tracks", 1, "0")), doctest::Contains("waiting track"),
                         std::runtime_error);
    CHECK_THROWS_AS(restored(broken("departed", 1, "nan")), std::runtime_error);
}

TEST_CASE("a snapshot of a changed run refuses an order with a station but no mover") {
    const auto floor = starting_floor("factory");
    auto run = small_factory(floor, 1);
    run.tick();
    const auto text = snapshot_of(changed_floor(run, walled(floor, {1560, 360})));
    const std::string head = "\nproduct 1 0 1 0 ", mover = "1 0 ", station = "1 0 ";
    const auto at = text.find(head + mover + station);
    REQUIRE(at != std::string::npos);
    CHECK(order(restored(text), 1)->mover == 0);
    CHECK_THROWS_WITH_AS(
        restored(text.substr(0, at) + head + "0 " + text.substr(at + head.size() + mover.size())),
        doctest::Contains("without a mover"), std::runtime_error);

    auto failed = small_factory(floor, 1);
    for (std::size_t i = 0; i < floor.movers.size(); ++i)
        failed.toggle_mover(i);
    failed.tick();
    REQUIRE_FALSE(order(failed, 1)->mover.has_value());
    REQUIRE(order(failed, 1)->producer.has_value());
    const auto unchanged = snapshot_of(failed);
    CHECK(snapshot_of(restored(unchanged)) == unchanged);
}
