#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/floor_draft.h"
#include "i4sim/simulation/deletion_forecast.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/floor_changes.h"
#include "i4sim/testing/floors.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/room_floor.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using namespace i4sim;
using test::draft_of;
using test::edited;

namespace {
const std::string there_now = "A mover is there now.", parks_there = "A mover parks there.",
                  still_there = "A mover is still there.",
                  closed_aisle = "That aisle is closed. Open it first.";

void tick(Simulation &run, int ticks) {
    for (int i = 0; i < ticks; ++i)
        run.tick();
}
std::string snapshot_of(const Simulation &run) {
    std::ostringstream out;
    store_snapshot(out, run);
    return out.str();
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
MoverDefinition small_mover(std::string id, Vec2 center) {
    return {std::move(id), Model::apm4220, center - mover_spec(Model::apm4220).dimension / 2};
}
ProducerDefinition station(std::string id, Model model, Vec2 center, Vec2 stop) {
    return {std::move(id), model, center, stop - Vec2{155, 155} / 2, model == Model::manuel};
}
Simulation idle_run(const Blueprint &floor, const MotionSettings &motion = {}) {
    Simulation run(floor, 7);
    run.configure_motion(motion);
    run.set_workload(false);
    run.run();
    return run;
}
FloorDraft paused(Simulation run) {
    FloorDraft draft(draft_of(run));
    draft.edit_run(std::make_shared<const Simulation>(std::move(run)));
    return draft;
}
Simulation gone_on(const FloorDraft &draft) {
    return changed_floor(*draft.run(), draft.recorded());
}
void tap(FloorDraft &draft, Vec2 at) {
    draft.press(at);
    draft.release();
}
void tap_with(FloorDraft &draft, FloorTool tool, Vec2 at) {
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
void check_refused(FloorDraft &draft, const std::string &line, const std::function<void()> &edit) {
    const std::pair before(draft.recorded(), draft.changes());
    edit();
    CHECK(draft.message() == line);
    CHECK(draft.recorded() == before.first);
    CHECK(draft.changes() == before.second);
}

const Vec2 home{300, 300}, away{900, 900}, stop{1100, 300}, kuka{1100, 100};

Simulation mover_away_from_home() {
    auto floor = hall();
    floor.movers = {small_mover("near", home), small_mover("far", {1700, 700})};
    floor.producers = {station("KUKA_1", Model::kuka, kuka, stop)};
    auto run = idle_run(floor);
    REQUIRE(run.move_to(0, away));
    tick(run, 1500);
    REQUIRE_FALSE(run.fleet().movers[0].moving());
    return run;
}
}

TEST_CASE("nothing is put where a mover is or parks, and its place now is where you take it") {
    auto draft = paused(mover_away_from_home());
    for (const auto tool : {FloorTool::wall, FloorTool::kuka, FloorTool::mover})
        check_refused(draft, parks_there, [&] { tap_with(draft, tool, home); });
    check_refused(draft, there_now, [&] { drag(draft, kuka, away); });
    check_refused(draft, there_now, [&] { drag(draft, {1700, 700}, away); });
    check_refused(draft, parks_there, [&] { drag(draft, {1700, 700}, home); });
    check_refused(draft, "A mover stops there for a station.",
                  [&] { tap_with(draft, FloorTool::wall, stop); });
    check_refused(draft, "", [&] { tap(draft, away); });
    CHECK(selected_name(draft) == "near");
    CHECK(draft.standing().movers[0].position ==
          draft.run()->fleet().movers[0].body.position - draft.run()->fleet().movers[0].body.half_extents);

    drag(draft, away, {1500, 900});
    CHECK(draft.message().empty());
    CHECK(draft.standing().movers[0] == small_mover("near", {1500, 900}));
    tap_with(draft, FloorTool::wall, home);
    tap_with(draft, FloorTool::wall, away);
    CHECK(draft.recorded().zones.size() == 2);
    const auto after = gone_on(draft);
    CHECK(after.fleet().movers[0].body.position == Vec2{1500, 900});
}

TEST_CASE("the check names the conflict that the change of the run is refused for") {
    auto run = mover_away_from_home();
    const auto &grid = run.floor_plan().grid();
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, std::size_t(grid.cell({1300, 1100})), true}));
    run.schedule({{{DisruptionKind::aisle_block, std::size_t(grid.cell({2100, 900})), true}, 1000}});
    const auto floor = draft_of(run);
    const auto walled = [&floor](Vec2 center) {
        auto wanted = floor;
        wanted.zones.push_back({"wall_1", center - Vec2{100, 100}, {200, 200}});
        return wanted;
    };
    auto queue = floor;
    ++queue.producer_max_queue;
    auto no_room = walled({1500, 500});
    no_room.movers[1] = small_mover("far", {1500, 500});
    auto smaller = floor;
    smaller.movers[1] = small_mover("far", {100, 700});
    smaller.producers.clear();
    smaller.dimension = {800, 1200};
    const std::vector<std::pair<Blueprint, ChangeRefusal>> refusals{
        {walled(away), {FloorConflict::mover_there, "near"}},
        {walled(home), {FloorConflict::mover_parks, "near"}},
        {smaller, {FloorConflict::mover_outside, "near"}},
        {no_room, {FloorConflict::mover_without_room, "far"}},
        {walled(stop), {FloorConflict::station_stop, ""}},
        {walled({1300, 1100}), {FloorConflict::aisle_closed, ""}},
        {walled({2100, 900}), {FloorConflict::aisle_scheduled, ""}},
        {queue, {FloorConflict::settings, ""}}};
    std::set<std::string> lines;
    for (const auto &[wanted, refusal] : refusals) {
        const auto line = refusal_message(refusal);
        CAPTURE(line);
        CHECK(change_refusal(run, wanted) == refusal);
        CHECK(lines.insert(line).second);
        try {
            static_cast<void>(changed_floor(run, wanted));
            FAIL_CHECK("the run took it");
        } catch (const FloorChangeRefused &refused) {
            CHECK(refused.refusal == refusal);
        }
    }
    CHECK_FALSE(change_refusal(run, floor).has_value());
}

TEST_CASE("a stroke of wall leaves out the places where a mover is and parks") {
    auto draft = paused(mover_away_from_home());
    draft.choose(FloorTool::wall);
    drag(draft, {100, 900}, {1500, 900});
    CHECK(draft.message() == there_now);
    CHECK(draft.recorded().zones.size() == 7);
    drag(draft, {100, 300}, {500, 300});
    CHECK(draft.message() == parks_there);
    CHECK(draft.recorded().zones.size() == 9);
    static_cast<void>(gone_on(draft));
}

TEST_CASE("a mover does not go back to its parking place by hand, only by UNDO") {
    auto draft = paused(mover_away_from_home());
    check_refused(draft, parks_there, [&] { drag(draft, away, home); });
    drag(draft, away, {1500, 900});
    check_refused(draft, parks_there, [&] { drag(draft, {1500, 900}, home); });
    draft.undo();
    CHECK(draft.message().empty());
    CHECK(draft.standing().movers[0].position == small_mover("", away).position);
    drag(draft, away, {1500, 900});
    tap_with(draft, FloorTool::wall, away);
    REQUIRE(draft.recorded().zones.size() == 1);
    check_refused(draft, parks_there, [&] { drag(draft, {1500, 900}, home); });

    auto at_home = paused(idle_run(draft.recorded()));
    drag(at_home, home, {1500, 900});
    drag(at_home, {1500, 900}, home);
    CHECK(at_home.message().empty());
    CHECK(at_home.recorded().movers[0].position == small_mover("", home).position);
}

TEST_CASE("a station whose only free side is a parking place is refused for the mover that parks there") {
    auto floor = hall();
    floor.movers = {small_mover("near", home)};
    floor.zones = {{"wall_1", {0, 0}, {200, 200}}, {"wall_2", {400, 0}, {200, 200}}};
    auto run = idle_run(floor);
    REQUIRE(run.move_to(0, away));
    tick(run, 1500);
    auto draft = paused(run);
    check_refused(draft, parks_there, [&] { tap_with(draft, FloorTool::kuka, {300, 100}); });
    tap_with(draft, FloorTool::wall, {300, 500});
    draft.leave_run();
    check_refused(draft, "No free cell beside it for a mover to stop.",
                  [&] { tap_with(draft, FloorTool::kuka, {300, 100}); });
}

TEST_CASE("a copy of a mover comes beside the place where it is now") {
    auto draft = paused(mover_away_from_home());
    tap(draft, away);
    draft.copy();
    REQUIRE(draft.recorded().movers.size() == 3);
    const auto &copy = draft.recorded().movers.back();
    CHECK(kinetra::distance(copy.position + mover_spec(copy.model).dimension / 2, away) < 201);
}

TEST_CASE("a closed aisle stays as it is until it is open") {
    auto run = mover_away_from_home();
    const auto aisle = std::size_t(run.floor_plan().grid().cell({1300, 1100}));
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, aisle, true}));
    auto draft = paused(run);
    check_refused(draft, closed_aisle, [&] { tap_with(draft, FloorTool::wall, {1300, 1100}); });
    check_refused(draft, closed_aisle, [&] { tap_with(draft, FloorTool::manuel, {1500, 1100}); });
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, aisle, false}));
    draft.edit_run(std::make_shared<const Simulation>(run));
    tap_with(draft, FloorTool::wall, {1300, 1100});
    CHECK(draft.message().empty());
    CHECK(draft.recorded().zones.size() == 1);
}

TEST_CASE("a smaller floor does not take away a mover of the run, whether it is, parks or was put there") {
    auto floor = hall();
    floor.movers = {small_mover("goes", {100, 100}), small_mover("comes", {2300, 1100})};
    auto run = idle_run(floor);
    REQUIRE(run.move_to(0, {2300, 300}));
    tick(run, 4000);
    auto draft = paused(run);
    drag(draft, {2300, 1100}, {300, 1100});
    check_refused(draft, still_there, [&] { draft.resize({11, 6}); });
    REQUIRE(run.move_to(1, {300, 1100}));
    tick(run, 4000);
    draft = paused(run);
    drag(draft, {2300, 300}, {700, 300});
    check_refused(draft, parks_there, [&] { draft.resize({11, 6}); });
    drag(draft, {300, 1100}, {2100, 1100});
    check_refused(draft, still_there, [&] { draft.resize({10, 6}); });
    draft.resize({11, 6});
    CHECK(draft.message().empty());

    tap_with(draft, FloorTool::mover, {2100, 100});
    REQUIRE(draft.recorded().movers.size() == 3);
    drag(draft, {2100, 1100}, {500, 500});
    draft.resize({10, 6});
    CHECK(draft.message() == "1 piece did not fit. UNDO brings it back.");
    CHECK(gone_on(draft).fleet().movers.size() == 2);

    draft.undo();
    draft.undo();
    tap(draft, {2100, 1100});
    REQUIRE(selected_name(draft) == "comes");
    draft.remove();
    draft.resize({10, 6});
    CHECK(gone_on(draft).fleet().movers.size() == 1);
}

TEST_CASE("REDO of a smaller floor from before the run does not take away a mover of the run") {
    auto floor = hall();
    floor.movers = {small_mover("stays", {100, 100}), small_mover("mover", {2300, 1100})};
    FloorDraft draft(floor);
    draft.resize({11, 6});
    REQUIRE(draft.recorded().movers.size() == 1);
    draft.undo();
    auto run = idle_run(draft.recorded());
    draft.edit_run(std::make_shared<const Simulation>(run));
    check_refused(draft, still_there, [&] { draft.redo(); });
    CHECK(draft.can_redo());
    CHECK_FALSE(draft.can_undo());
    REQUIRE(run.move_to(1, {1100, 1100}));
    tick(run, 3000);
    draft.edit_run(std::make_shared<const Simulation>(run));
    check_refused(draft, parks_there, [&] { draft.redo(); });
    draft.leave_run();
    draft.redo();
    CHECK(draft.recorded().movers.size() == 1);
}

TEST_CASE("UNDO and REDO across CONTINUE change the floor and wait for a mover that is in the way") {
    auto draft = paused(mover_away_from_home());
    drag(draft, kuka, {1900, 100});
    auto run = gone_on(draft);
    REQUIRE(run.move_to(0, kuka));
    tick(run, 1500);
    draft.edit_run(std::make_shared<const Simulation>(run));
    tap(draft, {1900, 100});
    check_refused(draft, there_now, [&] { draft.undo(); });
    CHECK(selected_name(draft) == "KUKA_1");
    CHECK(draft.can_undo());
    CHECK_FALSE(draft.can_redo());
    REQUIRE(run.move_to(0, away));
    tick(run, 1500);
    draft.edit_run(std::make_shared<const Simulation>(run));
    draft.undo();
    CHECK(draft.message().empty());
    CHECK(draft.recorded().producers[0].position == kuka);
    run = gone_on(draft);
    REQUIRE(run.move_to(0, {1900, 100}));
    tick(run, 2500);
    draft.edit_run(std::make_shared<const Simulation>(run));
    check_refused(draft, there_now, [&] { draft.redo(); });
    CHECK(draft.can_redo());
    CHECK_FALSE(draft.can_undo());
}

TEST_CASE("a draft takes no run that its floor does not fit, and keeps the run it had") {
    auto draft = paused(mover_away_from_home());
    const auto *run = draft.run();
    auto other = hall();
    other.movers = {small_mover("near", kuka)};
    CHECK_THROWS_AS(draft.edit_run(std::make_shared<const Simulation>(idle_run(other))),
                    std::invalid_argument);
    CHECK(draft.run() == run);
    draft.leave_run();
    CHECK(draft.run() == nullptr);
    CHECK(draft.standing() == draft.recorded());
    tap_with(draft, FloorTool::wall, away);
    CHECK(draft.recorded().zones.size() == 1);
}

TEST_CASE("a session tells the player why the floor of its run cannot change") {
    BlueprintSession session(7, true, 200);
    REQUIRE(session.run(mover_away_from_home().blueprint()));
    auto wanted = draft_of(session.simulation());
    wanted.zones.push_back({"wall_1", home - Vec2{100, 100}, {200, 200}});
    CHECK_FALSE(session.change_floor(wanted));
    CHECK(session.message() == there_now);
}

namespace {
const Product &order(const Simulation &run, std::uint64_t id) {
    return *std::ranges::find(run.production().products(), id, &Product::id);
}
std::vector<std::size_t> stations_with_room(const Simulation &run, const Product &order, std::size_t mover) {
    std::vector<std::size_t> stations;
    const auto &floor = run.floor_plan();
    const Vec2 room = run.fleet().movers[mover].body.half_extents + floor.clearance();
    for (std::size_t i = 0; i < run.production().producers().size(); ++i) {
        const auto &station = run.production().producers()[i];
        const Vec2 goal = floor.processing_goal(station.definition.processing_position);
        const bool taken = std::ranges::any_of(run.fleet().movers, [&](const Mover &failed) {
            return failed.operator_held && kinetra::swept_box_overlaps(goal, goal, room, failed.body);
        });
        if (!taken && !station.blocked && station.queue.size() < run.blueprint().producer_max_queue &&
            supports(station.definition.model, recipe(order.kind)[order.step]))
            stations.push_back(i);
    }
    return stations;
}
bool has_room_for_a_mover(const Simulation &run, const Product &order) {
    for (std::size_t i = 0; i < run.fleet().movers.size(); ++i)
        if (!run.fleet().movers[i].operator_held && !stations_with_room(run, order, i).empty())
            return true;
    return false;
}
bool reaches_room(const Simulation &run, std::size_t mover, const Product &order, bool departs) {
    const auto motion = detail::per_tick_settings(run.motion_settings(), run.blueprint().length_scale);
    return std::ranges::any_of(stations_with_room(run, order, mover), [&](std::size_t station) {
        const auto &place = run.production().producers()[station].definition.processing_position;
        return !detail::plan_route(run.floor_plan(), run.fleet(), motion, mover,
                                   run.floor_plan().processing_goal(place), departs)
                    .empty();
    });
}
bool could_start(const Simulation &run, const Product &order) {
    for (std::size_t i = 0; i < run.fleet().movers.size(); ++i) {
        const auto &mover = run.fleet().movers[i];
        if (!mover.operator_held && !mover.product && mover.goal_source == GoalKind::automatic &&
            reaches_room(run, i, order, true))
            return true;
    }
    return false;
}
Blueprint workshop() {
    auto floor = hall();
    floor.movers = {small_mover("a", {300, 700}), small_mover("b", {700, 700})};
    floor.producers = {station("KUKA_1", Model::kuka, {500, 100}, {500, 300}),
                       station("KUKA_2", Model::kuka, {2100, 100}, {2100, 300}),
                       station("MANUEL_1", Model::manuel, {1300, 1100}, {1300, 900})};
    return floor;
}
Simulation busy(const Blueprint &floor, int orders, const MotionSettings &motion = {}) {
    auto run = idle_run(floor, motion);
    for (int i = 0; i < orders; ++i)
        run.add_product(ProductKind::trimmer);
    tick(run, 5);
    return run;
}
Simulation both_at_first_kuka(const Blueprint &floor) {
    auto run = idle_run(floor);
    for (std::size_t i = 1; i < floor.producers.size(); ++i)
        run.toggle_producer(i);
    for (int i = 0; i < 2; ++i)
        run.add_product(ProductKind::trimmer);
    tick(run, 5);
    for (std::size_t i = 1; i < floor.producers.size(); ++i)
        run.toggle_producer(i);
    return run;
}
std::optional<std::vector<OrderForecast>> forecast_of(FloorDraft &draft, const std::string &id) {
    const auto &floor = draft.recorded();
    for (std::size_t i = 0; i < floor.movers.size(); ++i)
        if (floor.movers[i].id == id)
            draft.select(Piece{PieceKind::mover, i});
    for (std::size_t i = 0; i < floor.producers.size(); ++i)
        if (floor.producers[i].id == id)
            draft.select(Piece{PieceKind::station, i});
    REQUIRE(selected_name(draft) == id);
    return draft.forecast();
}
using Forecast = std::vector<OrderForecast>;
}

TEST_CASE("the card of a busy station knows where each of its orders goes, and the run does not notice") {
    auto run = both_at_first_kuka(workshop());
    for (const std::uint64_t id : {1u, 2u})
        REQUIRE(run.production().producers()[*order(run, id).producer].definition.id == "KUKA_1");
    const auto before = snapshot_of(run);
    auto draft = paused(run);
    CHECK(forecast_of(draft, "KUKA_1") ==
          Forecast{{1, OrderNext::goes_to_station, "KUKA_2"}, {2, OrderNext::goes_to_station, "KUKA_2"}});
    CHECK(forecast_of(draft, "KUKA_2") == Forecast{});
    CHECK(snapshot_of(*draft.run()) == before);
    static_cast<void>(forecast_of(draft, "KUKA_1"));
    draft.remove();
    auto after = gone_on(draft);
    tick(after, 1);
    for (const std::uint64_t id : {1u, 2u})
        CHECK(after.production().producers()[*order(after, id).producer].definition.id == "KUKA_2");
}

TEST_CASE("two orders of one deleted station go to two stations when the first makes a queue") {
    auto floor = workshop();
    floor.producers.push_back(station("KUKA_3", Model::kuka, {2300, 700}, {2100, 700}));
    auto draft = paused(both_at_first_kuka(floor));
    const auto forecast = forecast_of(draft, "KUKA_1").value();
    REQUIRE(forecast.size() == 2);
    CHECK(forecast[0].station != forecast[1].station);
    draft.remove();
    auto after = gone_on(draft);
    tick(after, 1);
    for (const auto &each : forecast)
        CHECK(after.production().producers()[*order(after, each.order).producer].definition.id ==
              each.station);
}

TEST_CASE("the forecast counts from where the mover is now and not from where it started") {
    auto floor = workshop();
    floor.producers.insert(floor.producers.begin(), station("KUKA_3", Model::kuka, {1700, 100}, {1700, 300}));
    auto run = both_at_first_kuka(floor);
    tick(run, 600);
    const auto &first = run.fleet().movers[*order(run, 1).mover];
    const auto x_now = first.body.position.x, x_home = first.parking.x;
    REQUIRE(x_home < 1300);
    REQUIRE(x_now > 1400);
    auto draft = paused(run);
    const auto forecast = forecast_of(draft, "KUKA_3").value();
    CHECK(forecast.front() == OrderForecast{1, OrderNext::goes_to_station, "KUKA_2"});
}

TEST_CASE("the forecast names no station that the mover of the order cannot reach") {
    auto floor = workshop();
    floor.producers.push_back(station("KUKA_3", Model::kuka, {1700, 1100}, {1700, 900}));
    auto run = both_at_first_kuka(floor);
    auto draft = paused(run);
    CHECK(forecast_of(draft, "KUKA_1").value().front().station == "KUKA_3");
    for (const Vec2 at :
         {Vec2{1500, 700}, {1700, 700}, {1900, 700}, {1500, 900}, {1500, 1100}, {1900, 900}, {1900, 1100}})
        tap_with(draft, FloorTool::wall, at);
    REQUIRE(draft.recorded().zones.size() == 7);
    const auto forecast = forecast_of(draft, "KUKA_1").value();
    CHECK(forecast.front() == OrderForecast{1, OrderNext::goes_to_station, "KUKA_2"});
    draft.remove();
    auto after = gone_on(draft);
    tick(after, 1);
    CHECK(after.production().producers()[*order(after, 1).producer].definition.id == "KUKA_2");

    CHECK(forecast_of(draft, "KUKA_2") == Forecast{});
    draft.remove();
    draft.undo();
    draft.undo();
    static_cast<void>(forecast_of(draft, "KUKA_2"));
    draft.remove();
    CHECK(forecast_of(draft, "KUKA_1") ==
          Forecast{{1, OrderNext::no_station_in_reach, ""}, {2, OrderNext::no_station_in_reach, ""}});
}

TEST_CASE("the forecast sees an aisle that is closed") {
    auto floor = workshop();
    for (const float y : {500.f, 700.f, 900.f, 1100.f})
        floor.zones.push_back({"wall_" + std::to_string(int(y)), {1800, y - 100}, {200, 200}});
    floor.zones.push_back({"wall_1", {1800, 0}, {200, 200}});
    auto run = both_at_first_kuka(floor);
    auto draft = paused(run);
    CHECK(forecast_of(draft, "KUKA_1").value().front().station == "KUKA_2");
    const auto gap = std::size_t(run.floor_plan().grid().cell({1900, 300}));
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, gap, true}));
    draft.edit_run(std::make_shared<const Simulation>(run));
    CHECK(forecast_of(draft, "KUKA_1").value().front().next == OrderNext::no_station_in_reach);
}

TEST_CASE("an order that finds no place after a deletion waits, and the forecast says for what") {
    auto floor = workshop();
    floor.producer_max_queue = 1;
    floor.movers.push_back(small_mover("c", {1100, 700}));
    auto run = busy(floor, 2);
    REQUIRE(order(run, 1).producer != order(run, 2).producer);
    auto draft = paused(run);
    const auto first = run.production().producers()[*order(run, 1).producer].definition.id;
    CHECK(forecast_of(draft, first) == Forecast{{1, OrderNext::waits_for_station, ""}});
    draft.remove();
    const auto second = first == "KUKA_1" ? "KUKA_2" : "KUKA_1";
    const auto both = forecast_of(draft, second);
    CHECK(both == Forecast{{2, OrderNext::no_station, ""}});
    draft.undo();
    tap_with(draft, FloorTool::kuka, {1700, 700});
    CHECK(draft.recorded().producers.size() == 4);
    CHECK(forecast_of(draft, first)->front().next == OrderNext::goes_to_station);
}

TEST_CASE("the order of a deleted mover goes to the next free mover, if one is left that works") {
    auto run = busy(workshop(), 1);
    const auto carrier = run.fleet().movers[*order(run, 1).mover].definition.id;
    const auto other = std::size_t(carrier == "a");
    auto draft = paused(run);
    CHECK(forecast_of(draft, carrier) == Forecast{{1, OrderNext::next_free_mover, ""}});
    CHECK(forecast_of(draft, run.fleet().movers[other].definition.id) == Forecast{});
    run.toggle_mover(other);
    draft.edit_run(std::make_shared<const Simulation>(run));
    CHECK(forecast_of(draft, carrier) == Forecast{{1, OrderNext::no_mover, ""}});
    static_cast<void>(forecast_of(draft, run.fleet().movers[other].definition.id));
    draft.remove();
    CHECK(forecast_of(draft, carrier) == Forecast{{1, OrderNext::no_mover, ""}});
    draft.remove();
    CHECK(gone_on(draft).production().products().size() == 1);
}

TEST_CASE("the order of a deleted mover waits when the only station is stopped, also with a free mover") {
    auto floor = workshop();
    floor.producers.erase(floor.producers.begin() + 1);
    auto run = busy(floor, 1);
    const auto carrier = run.fleet().movers[*order(run, 1).mover].definition.id;
    run.toggle_producer(0);
    auto draft = paused(run);
    CHECK(forecast_of(draft, carrier) == Forecast{{1, OrderNext::waits_for_station, ""}});
    draft.remove();
    auto after = gone_on(draft);
    after.run();
    tick(after, 300);
    CHECK_FALSE(order(after, 1).mover.has_value());
    after.toggle_producer(0);
    tick(after, 1);
    CHECK(order(after, 1).mover.has_value());
}

TEST_CASE("the order of a deleted mover waits while a failed mover stands on the stop of the only station") {
    auto floor = workshop();
    floor.producers.erase(floor.producers.begin() + 1);
    floor.movers = {small_mover("a", {1900, 700}), small_mover("b", {2100, 700}),
                    small_mover("fails", {700, 300})};
    auto run = idle_run(floor);
    run.toggle_mover(2);
    run.add_product(ProductKind::trimmer);
    tick(run, 5);
    run.toggle_mover(2);
    REQUIRE(run.move_to(2, {500, 300}));
    for (int i = 0; i < 1000 && run.fleet().movers[2].moving(); ++i)
        run.tick();
    run.toggle_mover(2);
    REQUIRE(order(run, 1).mover.has_value());
    REQUIRE_FALSE(has_room_for_a_mover(run, order(run, 1)));
    const auto carrier = run.fleet().movers[*order(run, 1).mover].definition.id;
    auto draft = paused(run);
    CHECK(forecast_of(draft, carrier) == Forecast{{1, OrderNext::waits_for_station, ""}});
    draft.remove();
    auto after = gone_on(draft);
    after.run();
    tick(after, 300);
    CHECK_FALSE(order(after, 1).mover.has_value());
}

TEST_CASE("a mover that finds no way halfway a cell but does from where it goes is a next free mover") {
    auto floor = hall();
    for (int column = 0; column < 12; ++column)
        if (column != 5)
            floor.zones.push_back({"wall_" + std::to_string(column), {200 * float(column), 400}, {200, 200}});
    floor.movers = {small_mover("carrier", {700, 300}), small_mover("drives", {300, 700})};
    floor.producers = {station("KUKA_1", Model::kuka, {500, 100}, {500, 300})};
    auto run = busy(floor, 1, test::with_ties_by_index());
    REQUIRE(order(run, 1).mover == 0);
    REQUIRE(run.move_to(1, {1300, 700}));
    const auto &drives = run.fleet().movers[1];
    for (int i = 0; i < 2000 && drives.body.position.x < 1160; ++i)
        run.tick();
    REQUIRE(drives.moving());
    REQUIRE_FALSE(reaches_room(run, 1, order(run, 1), false));
    auto draft = paused(run);
    CHECK(forecast_of(draft, "carrier") == Forecast{{1, OrderNext::next_free_mover, ""}});
    draft.remove();
    auto after = gone_on(draft);
    after.run();
    tick(after, 1500);
    CHECK(order(after, 1).mover == 0);
}

TEST_CASE("no forecast without a run, without a choice or for a piece that cannot go") {
    auto floor = hall({1000, 200});
    floor.movers = {small_mover("mover", {900, 100})};
    floor.zones = {{"wall_1", {400, 0}, {200, 200}}};
    auto run = idle_run(floor);
    const auto aisle = std::size_t(run.floor_plan().grid().cell({300, 100}));
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, aisle, true}));
    auto draft = paused(run);
    CHECK_FALSE(draft.forecast().has_value());
    draft.select(Piece{PieceKind::wall, 0});
    CHECK_FALSE(draft.forecast().has_value());
    check_refused(draft, closed_aisle, [&] { draft.remove(); });
    draft.select(Piece{PieceKind::mover, 0});
    CHECK(draft.forecast() == Forecast{});
    draft.leave_run();
    CHECK_FALSE(draft.forecast().has_value());
}

TEST_CASE("a busy station, the last of a kind, a carrying mover and a wall across the way are allowed") {
    auto draft = paused(busy(workshop(), 2));
    draft.choose(FloorTool::wall);
    for (const float x : {900.f, 1700.f})
        drag(draft, {x, 100}, {x, 1100});
    CHECK(draft.message().empty());
    CHECK(draft.recorded().zones.size() == 12);
    for (const auto *id : {"MANUEL_1", "KUKA_1", "a", "b"}) {
        CAPTURE(id);
        CHECK(forecast_of(draft, id).has_value());
        draft.remove();
        CHECK(draft.message().empty());
        CHECK(gone_on(draft).production().products().size() == 2);
    }
}

namespace {
class RandomEditor {
  public:
    RandomEditor(Simulation run, std::uint32_t seed)
        : random_(seed), run_(std::move(run)), draft_(draft_of(run_)) {
        pause();
    }

    void step() {
        const auto kind = below(16);
        if (kind == 0)
            go_on();
        else if (kind < 3)
            history(kind == 1);
        else
            edit(kind);
        CHECK_NOTHROW(static_cast<void>(gone_on(draft_)));
    }
    std::map<std::string, std::size_t> lines;
    std::size_t accepted{}, kept_movers{}, forecasts{};

  private:
    std::size_t below(std::size_t count) { return std::size_t(random_()) % count; }
    void pause() { draft_.edit_run(std::make_shared<const Simulation>(run_)); }
    void go_on() {
        run_ = gone_on(draft_);
        run_.run();
        const auto cells = run_.floor_plan().presence().size();
        const auto cell = below(cells);
        if (!run_.fleet().movers.empty() && below(2) == 0) {
            const auto mover = below(run_.fleet().movers.size());
            const auto goal = int(below(cells));
            run_.move_to(mover, run_.floor_plan().grid().center(goal));
        }
        if (run_.floor_plan().aisle_origin(int(cell)) && below(3) == 0)
            run_.disrupt({DisruptionKind::aisle_block, cell, !run_.floor_plan().aisle_closed(int(cell))});
        const auto ticks = 1 + below(1500);
        for (std::size_t i = 0; i < ticks; ++i)
            run_.tick();
        pause();
    }
    bool continues(const Blueprint &floor) const {
        try {
            static_cast<void>(changed_floor(run_, floor));
            return true;
        } catch (const FloorChangeRefused &) {
            return false;
        }
    }
    bool loses_mover(const Blueprint &from, const Blueprint &to) const {
        const auto has = [](const Blueprint &floor, const Mover &mover) {
            return std::ranges::any_of(floor.movers, [&mover](const MoverDefinition &each) {
                return each.id == mover.definition.id && each.model == mover.definition.model;
            });
        };
        const auto size = floor_size(from), smaller = floor_size(to);
        return (smaller.columns < size.columns || smaller.rows < size.rows) &&
               std::ranges::any_of(run_.fleet().movers,
                                   [&](const Mover &mover) { return has(from, mover) && !has(to, mover); });
    }
    bool comes_back(const Edit &edit) const {
        if (!edit.piece || edit.piece->kind != PieceKind::mover)
            return false;
        const auto &wanted = edit.floor.movers[edit.piece->index];
        return std::ranges::any_of(run_.fleet().movers, [&](const Mover &mover) {
            return mover.definition == wanted &&
                   floor_cell(edit.floor, mover.body.position) != floor_cell(edit.floor, mover.parking);
        });
    }
    void expect(const Blueprint &from, const Blueprint &wanted, bool allowed) {
        CHECK(draft_.recorded() == (allowed ? wanted : from));
        if (allowed) {
            ++accepted;
            return;
        }
        CHECK_FALSE(draft_.message().empty());
        ++lines[draft_.message()];
    }
    void history(bool back) {
        if (!(back ? draft_.can_undo() : draft_.can_redo()))
            return;
        const auto from = draft_.recorded();
        auto copy = draft_;
        copy.leave_run();
        back ? copy.undo() : copy.redo();
        const auto &wanted = copy.recorded();
        back ? draft_.undo() : draft_.redo();
        expect(from, wanted, continues(wanted) && !loses_mover(from, wanted));
    }
    std::optional<Piece> any_piece() {
        const auto &floor = draft_.recorded();
        const std::array counts{floor.producers.size(), floor.movers.size(), floor.zones.size()};
        const auto kind = below(counts.size());
        if (counts[kind] == 0)
            return std::nullopt;
        return Piece{PieceKind(kind), below(counts[kind])};
    }
    void edit(std::size_t kind) {
        const auto from = draft_.recorded();
        const auto size = floor_size(from);
        const int cell = int(below(std::size_t(size.columns) * std::size_t(size.rows)));
        const Vec2 at = cell_center(from, cell);
        const auto piece = any_piece();
        std::optional<EditResult> raw;
        if (kind < 6) {
            if (!pieces_in(draft_.standing(), cell).empty())
                return;
            const auto tool = floor_tools[below(floor_tools.size())];
            const auto model = tool_model(tool);
            raw = model ? place_unit(from, *model, cell) : place_wall(from, cell);
            tap_with(draft_, tool, at);
        } else if (kind == 6) {
            const FloorSize wanted{std::max(1, size.columns + 1 - int(below(4))),
                                   std::max(1, size.rows + 1 - int(below(3)))};
            raw = resize_floor(from, wanted.columns, wanted.rows);
            draft_.resize(wanted);
        } else if (!piece) {
            return;
        } else if (kind == 7) {
            if (piece->kind != PieceKind::station)
                return;
            draft_.select(piece);
            raw = turn_station(from, *piece);
            draft_.turn();
        } else if (kind == 8) {
            check_deletion(*piece);
            raw = delete_piece(from, *piece);
            draft_.remove();
        } else {
            raw = drag_piece(from, *piece, cell);
        }
        if (!raw)
            return;
        const auto *edit = std::get_if<Edit>(&*raw);
        const bool stays = edit && (loses_mover(from, edit->floor) || comes_back(*edit));
        kept_movers += stays && continues(edit->floor);
        expect(from, edit ? edit->floor : from, edit && !stays && continues(edit->floor));
    }
    std::optional<EditResult> drag_piece(const Blueprint &from, Piece piece, int cell) {
        const auto standing = draft_.standing();
        const auto place = [&]() -> Vec2 {
            if (piece.kind == PieceKind::station)
                return standing.producers[piece.index].position;
            if (piece.kind == PieceKind::wall)
                return standing.zones[piece.index].position + standing.cell_size / 2;
            const auto &mover = standing.movers[piece.index];
            return mover.position + mover_spec(mover.model).dimension / 2;
        }();
        const auto start = floor_cell(from, place);
        if (!start || *start == cell)
            return std::nullopt;
        draft_.select(piece);
        if (draft_.tool() == FloorTool::wall)
            draft_.choose(std::nullopt);
        drag(draft_, place, cell_center(from, cell));
        return move_piece(from, piece, cell);
    }
    void check_deletion(Piece piece) {
        draft_.select(piece);
        const auto forecast = draft_.forecast();
        const auto deleted = delete_piece(draft_.recorded(), piece);
        const auto *edit = std::get_if<Edit>(&deleted);
        const bool goes = edit && continues(edit->floor);
        CHECK(forecast.has_value() == goes);
        if (!goes || forecast->empty())
            return;
        auto after = changed_floor(run_, edit->floor);
        after.tick();
        for (const auto &each : *forecast) {
            const auto &now = order(after, each.order);
            if (each.next == OrderNext::goes_to_station) {
                REQUIRE(now.producer.has_value());
                CHECK(after.production().producers()[*now.producer].definition.id == each.station);
            } else if (each.next == OrderNext::next_free_mover) {
                CHECK((now.mover || has_room_for_a_mover(after, now)));
            } else {
                CHECK_FALSE(now.producer.has_value());
            }
            ++forecasts;
        }
    }

    std::mt19937 random_;
    Simulation run_;
    FloorDraft draft_;
};
}

TEST_CASE("what a random edit, UNDO or REDO of a paused run accepts is what CONTINUE accepts" *
          doctest::test_suite("long")) {
    std::map<std::string, std::size_t> lines;
    std::size_t accepted = 0, kept_movers = 0, forecasts = 0;
    for (const auto &file : test::shipped_floors()) {
        const auto name = file.stem().string();
        if (name == "8640x4800")
            continue;
        CAPTURE(name);
        for (std::uint32_t seed = 1; seed <= 3; ++seed) {
            CAPTURE(seed);
            auto floor = load_blueprint(file);
            floor.time_cap = 18000;
            Simulation run(floor, seed);
            run.run();
            tick(run, 1000);
            RandomEditor editor(std::move(run), seed);
            for (int i = 0; i < 100; ++i)
                editor.step();
            for (const auto &[line, times] : editor.lines)
                lines[line] += times;
            accepted += editor.accepted;
            kept_movers += editor.kept_movers;
            forecasts += editor.forecasts;
        }
    }
    CAPTURE(accepted);
    CAPTURE(kept_movers);
    CAPTURE(forecasts);
    for (const auto &line : {there_now, parks_there, still_there, closed_aisle})
        CHECK(lines[line] >= 5);
    CHECK(accepted >= 600);
    CHECK(kept_movers >= 5);
    CHECK(forecasts >= 20);
}

namespace {
std::vector<Piece> busy_pieces(const Simulation &run, const Blueprint &floor) {
    std::vector<Piece> pieces;
    for (std::size_t i = 0; i < floor.producers.size(); ++i)
        pieces.push_back({PieceKind::station, i});
    for (std::size_t i = 0; i < floor.movers.size(); ++i)
        pieces.push_back({PieceKind::mover, i});
    std::erase_if(pieces, [&](Piece piece) {
        return deletion_forecast(run, floor, piece).value_or(std::vector<OrderForecast>{}).empty();
    });
    return pieces;
}
struct Seen {
    std::map<OrderNext, std::size_t> answers;
    std::size_t started{};
};
void check_forecast(const Simulation &run, const Blueprint &floor, Piece piece, Seen &seen) {
    const auto forecast = deletion_forecast(run, floor, piece).value();
    auto after = changed_floor(run, edited(delete_piece(floor, piece)));
    after.run();
    std::vector<bool> taken(forecast.size()), made_way(forecast.size());
    std::vector<int> passed_over(forecast.size());
    for (int i = 0; i < 300; ++i) {
        after.tick();
        for (std::size_t j = 0; j < forecast.size(); ++j) {
            const auto &now = after.production().products();
            const auto at = std::ranges::find(now, forecast[j].order, &Product::id);
            if (taken[j] || at == now.end())
                continue;
            CAPTURE(int(forecast[j].next));
            CAPTURE(forecast[j].order);
            CAPTURE(i);
            switch (forecast[j].next) {
            case OrderNext::goes_to_station:
                if (!at->producer)
                    break;
                taken[j] = true;
                CHECK(after.production().producers()[*at->producer].definition.id == forecast[j].station);
                break;
            case OrderNext::waits_for_station:
                taken[j] = true;
                CHECK_FALSE(at->producer.has_value());
                for (std::size_t mover = 0; !at->mover && mover < after.fleet().movers.size(); ++mover)
                    CHECK((after.fleet().movers[mover].operator_held ||
                           !reaches_room(after, mover, *at, false)));
                break;
            case OrderNext::makes_way_first:
                if (after.fleet().movers[at->mover.value()].goal_source == GoalKind::making_way)
                    made_way[j] = true;
                if (!at->producer)
                    break;
                taken[j] = true;
                CHECK(made_way[j]);
                break;
            case OrderNext::waits_for_repair:
                CHECK(after.fleet().movers[at->mover.value()].operator_held);
                CHECK(at->state == ProductState::waiting);
                CHECK_FALSE(at->producer.has_value());
                break;
            case OrderNext::no_station:
                CHECK_FALSE(at->producer.has_value());
                break;
            case OrderNext::no_station_in_reach:
            case OrderNext::no_mover:
                CHECK_FALSE((at->producer && at->mover));
                break;
            case OrderNext::next_free_mover:
                if (i == 0)
                    CHECK((at->mover || has_room_for_a_mover(after, *at)));
                if (i % 30 == 0)
                    passed_over[j] = !at->mover && could_start(after, *at) ? passed_over[j] + 1 : 0;
                CHECK(passed_over[j] <= 3);
                taken[j] = at->mover.has_value();
                seen.started += taken[j];
                break;
            }
        }
    }
    for (std::size_t j = 0; j < forecast.size(); ++j) {
        ++seen.answers[forecast[j].next];
        CHECK((taken[j] || forecast[j].next != OrderNext::goes_to_station));
        CHECK((made_way[j] || forecast[j].next != OrderNext::makes_way_first));
    }
}
Blueprint shut_in(const Simulation &run, Blueprint floor, std::size_t mover) {
    const auto &body = run.fleet().movers[mover].body;
    const auto grid = run.floor_plan().grid();
    for (int cell = 0; cell < grid.width() * grid.height(); ++cell)
        if (kinetra::distance(grid.center(cell), body.position) < 2.5f * grid.cell_size().x)
            if (const auto walled = place_wall(floor, cell); std::holds_alternative<Edit>(walled))
                if (const auto &wanted = std::get<Edit>(walled).floor; !change_refusal(run, wanted))
                    floor = wanted;
    return floor;
}
}

namespace {
Simulation making_way(int later) {
    auto floor = hall({2200, 600});
    floor.zones = {{"north", {0, 0}, {1400, 200}},
                   {"southwest", {0, 400}, {600, 200}},
                   {"southeast", {800, 400}, {600, 200}}};
    floor.movers = {small_mover("through", {300, 300}), small_mover("yields", {700, 300}),
                    small_mover("fails", {2100, 500})};
    floor.producers = {station("KUKA_1", Model::kuka, {1900, 100}, {1900, 300}),
                       station("KUKA_2", Model::kuka, {1700, 500}, {1700, 300})};
    auto run = idle_run(floor);
    MotionSettings motion;
    motion.profile = SteeringProfile::reciprocal;
    motion.heatmap = false;
    motion.make_way = true;
    run.configure_motion(motion);
    run.toggle_producer(1);
    run.add_product(ProductKind::trimmer);
    run.add_product(ProductKind::trimmer);
    tick(run, 2);
    REQUIRE(run.fleet().movers[2].product == 1);
    REQUIRE(run.fleet().movers[1].product == 2);
    run.toggle_mover(2);
    tick(run, 100);
    run.toggle_producer(1);
    REQUIRE(run.move_to(0, {1300, 300}));
    const auto &yields = run.fleet().movers[1];
    for (int i = 0; i < 2000 && yields.goal_source != GoalKind::making_way; ++i)
        run.tick();
    REQUIRE(yields.goal_source == GoalKind::making_way);
    tick(run, later);
    REQUIRE(yields.goal_source == GoalKind::making_way);
    return run;
}
}

TEST_CASE("an order whose mover is making way or has failed gets no station in the forecast yet") {
    const auto run = making_way(0);
    const auto wanted = draft_of(run);
    const Piece deleted{PieceKind::station, 0};
    CHECK(deletion_forecast(run, wanted, deleted) ==
          Forecast{{1, OrderNext::waits_for_repair, ""}, {2, OrderNext::makes_way_first, ""}});
    Seen seen;
    check_forecast(run, wanted, deleted, seen);
    auto after = changed_floor(run, edited(delete_piece(wanted, deleted)));
    for (int i = 0; i < 6000 && !order(after, 2).producer; ++i)
        after.tick();
    CHECK(order(after, 2).producer.has_value());
}

TEST_CASE("the forecast waits for an order that may choose only after another found no way") {
    auto run = both_at_first_kuka(workshop());
    const auto floor = shut_in(run, draft_of(run), *order(run, 1).mover);
    const Piece deleted{PieceKind::station, 0};
    CHECK(deletion_forecast(run, floor, deleted) ==
          Forecast{{1, OrderNext::no_station_in_reach, ""}, {2, OrderNext::goes_to_station, "KUKA_2"}});
    Seen seen;
    check_forecast(run, floor, deleted, seen);
}

TEST_CASE("the forecast names no station while a failed mover stands on its stop") {
    auto floor = workshop();
    floor.movers.push_back(small_mover("fails", {1900, 700}));
    auto run = both_at_first_kuka(floor);
    REQUIRE(run.move_to(2, {2100, 300}));
    for (int i = 0; i < 2000 && run.fleet().movers[2].moving(); ++i)
        run.tick();
    const Piece deleted{PieceKind::station, 0};
    Seen seen;
    const auto free = deletion_forecast(run, draft_of(run), deleted).value();
    REQUIRE_FALSE(free.empty());
    CHECK(free.front().station == "KUKA_2");
    run.toggle_mover(2);
    const auto forecast = deletion_forecast(run, draft_of(run), deleted).value();
    CHECK(forecast.front().next == OrderNext::waits_for_station);
    check_forecast(run, draft_of(run), deleted, seen);
}

namespace {
struct BesideTheStop {
    Model mover;
    float apart;
    bool room;
};
const std::vector<BesideTheStop> beside_the_stop{{Model::apm4220, 114, false},
                                                 {Model::apm4220, 150, true},
                                                 {Model::apm4550, 150, false},
                                                 {Model::apm4550, 180, true}};
Simulation failed_beside_the_second_stop(const BesideTheStop &beside, Model carrier) {
    auto floor = hall({2880, 1440});
    floor.cell_size = {240, 240};
    floor.mover_max_extent = 240;
    const auto put = [&floor](std::string id, Model model, Vec2 center) {
        floor.movers.push_back({std::move(id), model, center - mover_spec(model).dimension / 2});
    };
    const Vec2 first{600, 360}, second{2520, 360}, corner{120, 120};
    put("carrier", carrier, {600, 840});
    put("other", beside.mover, {1080, 840});
    put("fails", Model::apm4220, second + Vec2{beside.apart, 0});
    floor.producers = {{"KUKA_1", Model::kuka, {600, 120}, first - corner, false},
                       {"KUKA_2", Model::kuka, {2520, 120}, second - corner, false}};
    auto run = idle_run(floor);
    run.toggle_mover(2);
    run.toggle_producer(1);
    run.add_product(ProductKind::trimmer);
    run.add_product(ProductKind::trimmer);
    tick(run, 5);
    run.toggle_producer(1);
    REQUIRE(order(run, 1).mover == 0);
    REQUIRE(order(run, 2).mover == 1);
    return run;
}
}

TEST_CASE("the forecast names a station beside a failed mover when the mover of the order has room there") {
    Seen seen;
    for (const auto &beside : beside_the_stop) {
        CAPTURE(int(beside.mover));
        CAPTURE(beside.apart);
        const auto run = failed_beside_the_second_stop(beside, beside.mover);
        const auto floor = draft_of(run);
        const Piece deleted{PieceKind::station, 0};
        const auto next = beside.room ? OrderNext::goes_to_station : OrderNext::waits_for_station;
        const std::string name = beside.room ? "KUKA_2" : "";
        CHECK(deletion_forecast(run, floor, deleted) == Forecast{{1, next, name}, {2, next, name}});
        check_forecast(run, floor, deleted, seen);

        const auto beside_small = failed_beside_the_second_stop(beside, Model::apm4220);
        const auto shut = shut_in(beside_small, draft_of(beside_small), 0);
        CHECK(deletion_forecast(beside_small, shut, deleted) ==
              Forecast{{1, OrderNext::no_station_in_reach, ""}, {2, next, name}});
        check_forecast(beside_small, shut, deleted, seen);
    }
}

TEST_CASE("the forecast of a deleted mover asks for room beside a failed mover for the mover that is left") {
    Seen seen;
    for (const auto &beside : beside_the_stop)
        for (const auto carrier : {Model::apm4220, Model::apm4550}) {
            CAPTURE(int(beside.mover));
            CAPTURE(beside.apart);
            CAPTURE(int(carrier));
            auto run = failed_beside_the_second_stop(beside, carrier);
            run.toggle_producer(0);
            const auto floor = draft_of(run);
            const Piece deleted{PieceKind::mover, 0};
            CHECK(deletion_forecast(run, floor, deleted) ==
                  Forecast{{1, beside.room ? OrderNext::next_free_mover : OrderNext::waits_for_station, ""}});
            check_forecast(run, floor, deleted, seen);
        }
}

TEST_CASE("without route planning the forecast goes by the straight line of the mover") {
    auto floor = hall({4000, 1400});
    for (const float y : {100.f, 300.f, 500.f, 900.f, 1100.f})
        floor.zones.push_back({"wall_" + std::to_string(int(y)), {1000, y - 100}, {200, 200}});
    floor.movers = {small_mover("carrier", {1700, 700}), small_mover("other", {2100, 700})};
    floor.producers = {station("KUKA_1", Model::kuka, {1700, 100}, {1700, 300}),
                       station("KUKA_2", Model::kuka, {300, 500}, {300, 700}),
                       station("KUKA_3", Model::kuka, {100, 500}, {100, 700}),
                       station("KUKA_4", Model::kuka, {3700, 500}, {3700, 700})};
    auto run = idle_run(floor);
    run.add_product(ProductKind::trimmer);
    tick(run, 5);
    REQUIRE(order(run, 1).mover == 0);
    REQUIRE(order(run, 1).producer == 0);
    const auto gap = std::size_t(run.floor_plan().grid().cell({1100, 700}));
    REQUIRE(run.disrupt({DisruptionKind::aisle_block, gap, true}));
    const auto only_behind_the_aisle = [](const Simulation &at) {
        return edited(delete_piece(draft_of(at), {PieceKind::station, 3}));
    };
    const Piece first_station{PieceKind::station, 0}, carrier{PieceKind::mover, 0};
    Seen seen;
    const auto check = [&](const Simulation &at, const Blueprint &wanted, Piece deleted,
                           const OrderForecast &forecast) {
        CHECK(deletion_forecast(at, wanted, deleted) == Forecast{forecast});
        check_forecast(at, wanted, deleted, seen);
    };
    auto straight = run;
    auto motion = run.motion_settings();
    motion.path_planning = false;
    straight.configure_motion(motion);

    check(run, draft_of(run), first_station, {1, OrderNext::goes_to_station, "KUKA_2"});
    check(straight, draft_of(straight), first_station, {1, OrderNext::goes_to_station, "KUKA_4"});
    check(run, only_behind_the_aisle(run), first_station, {1, OrderNext::goes_to_station, "KUKA_2"});
    check(straight, only_behind_the_aisle(straight), first_station, {1, OrderNext::no_station_in_reach, ""});

    run.toggle_producer(0);
    straight.toggle_producer(0);
    check(run, only_behind_the_aisle(run), carrier, {1, OrderNext::next_free_mover, ""});
    check(straight, only_behind_the_aisle(straight), carrier, {1, OrderNext::waits_for_station, ""});
}

TEST_CASE("a mover that is shut in is no next free mover") {
    auto run = busy(workshop(), 1);
    const auto carrier = *order(run, 1).mover, other = 1 - carrier;
    const auto floor = draft_of(run);
    const Piece deleted{PieceKind::mover, carrier};
    CHECK(deletion_forecast(run, floor, deleted) == Forecast{{1, OrderNext::next_free_mover, ""}});
    const auto walled = shut_in(run, floor, other);
    CHECK(deletion_forecast(run, walled, deleted) == Forecast{{1, OrderNext::no_station_in_reach, ""}});
    Seen seen;
    check_forecast(run, walled, deleted, seen);
}

TEST_CASE("a mover put back under the name of a deleted one is that mover, and is kept like it") {
    const std::string name = model_name(Model::apm4220) + "_1";
    auto floor = workshop();
    floor.movers[0].id = name;
    floor.movers[1].id = "stays";
    auto run = busy(floor, 2);
    tick(run, 200);
    const auto before = run.fleet().movers[0];
    REQUIRE(before.product.has_value());
    REQUIRE(before.distance > 0);
    auto draft = paused(run);
    draft.select(Piece{PieceKind::mover, 0});
    draft.remove();
    tap_with(draft, FloorTool::mover, {2300, 1100});
    REQUIRE(draft.recorded().movers.back().id == name);
    check_refused(draft, still_there, [&] { draft.resize({11, 6}); });
    CHECK(forecast_of(draft, name)->front().order == *before.product);

    const auto after = gone_on(draft);
    const auto &now = after.fleet().movers[0];
    CHECK(now.definition.id == name);
    CHECK(now.body.position == Vec2{2300, 1100});
    CHECK(now.product == before.product);
    CHECK(now.distance == before.distance);
    CHECK(order(after, *before.product).mover == 0);
    CHECK(after.floor_changes().back() == FloorChange{.tick = run.ticks(), .moved = 1});
}

TEST_CASE("a mover goes back to its parking place by hand when that is not the middle of a cell") {
    auto floor = hall();
    floor.movers = {small_mover("mover", home + Vec2{15, 0})};
    auto run = idle_run(floor);
    REQUIRE(run.move_to(0, away));
    tick(run, 1500);
    auto draft = paused(run);
    drag(draft, away, home);
    CHECK(draft.message().empty());
    CHECK(gone_on(draft).fleet().movers[0].body.position == home);
}

TEST_CASE("the forecast is what the run does with closed aisles and with failed and shut-in movers" *
          doctest::test_suite("long")) {
    Seen seen;
    for (const auto &file : test::shipped_floors()) {
        const auto name = file.stem().string();
        if (name == "8640x4800")
            continue;
        CAPTURE(name);
        for (const std::uint32_t seed : {1u, 2u, 3u, 4u, 5u, 93u}) {
            CAPTURE(seed);
            std::mt19937 random(seed);
            const auto below = [&random](std::size_t count) { return std::size_t(random()) % count; };
            auto loaded = load_blueprint(file);
            loaded.time_cap = 18000;
            Simulation run(loaded, seed);
            run.run();
            tick(run, 500 + int(below(3000)));
            const auto cells = run.floor_plan().presence().size();
            for (std::size_t i = 0; i < cells / 6; ++i)
                if (const auto cell = below(cells); run.floor_plan().aisle_origin(int(cell)))
                    run.disrupt({DisruptionKind::aisle_block, cell, true});
            const auto movers = run.fleet().movers.size();
            for (std::size_t i = 0; i < movers; ++i)
                if (seed == 5 || below(3) == 0)
                    run.toggle_mover(i);
            tick(run, int(below(400)));
            const auto floor = draft_of(run);
            for (const auto &wanted : {floor, shut_in(run, floor, below(movers))})
                for (const auto piece : busy_pieces(run, wanted)) {
                    CAPTURE(piece_id(wanted, piece));
                    check_forecast(run, wanted, piece, seen);
                }
        }
    }
    for (int later = 0; later < 100; later += 10) {
        CAPTURE(later);
        const auto run = making_way(later);
        const auto floor = draft_of(run);
        for (const auto piece : busy_pieces(run, floor))
            check_forecast(run, floor, piece, seen);
    }
    for (const auto next : {OrderNext::goes_to_station, OrderNext::waits_for_station, OrderNext::no_station,
                            OrderNext::no_station_in_reach, OrderNext::waits_for_repair,
                            OrderNext::makes_way_first, OrderNext::next_free_mover, OrderNext::no_mover}) {
        CAPTURE(int(next));
        CAPTURE(seen.answers[next]);
        CHECK(seen.answers[next] >= 5);
    }
    CAPTURE(seen.started);
    CHECK(seen.started >= 5);
}

TEST_CASE("the forecast is what the run does on floors cut into rooms" * doctest::test_suite("long")) {
    Seen seen;
    for (std::uint32_t seed = 1; seed <= 16; ++seed) {
        CAPTURE(seed);
        std::mt19937 random(seed);
        const auto below = [&random](std::size_t count) { return std::size_t(random()) % count; };
        Simulation run(test::busy_rooms(seed), seed);
        run.run();
        tick(run, 200 + int(below(3000)));
        for (std::size_t i = 0; seed % 2 == 0 && i < run.fleet().movers.size(); ++i)
            if (below(3) == 0)
                run.toggle_mover(i);
        tick(run, 1 + int(below(200)));
        for (const auto piece : busy_pieces(run, run.blueprint())) {
            CAPTURE(piece_id(run.blueprint(), piece));
            check_forecast(run, run.blueprint(), piece, seen);
        }
    }
    for (const auto next :
         {OrderNext::goes_to_station, OrderNext::waits_for_station, OrderNext::no_station_in_reach,
          OrderNext::waits_for_repair, OrderNext::next_free_mover}) {
        CAPTURE(int(next));
        CAPTURE(seen.answers[next]);
        CHECK(seen.answers[next] >= 5);
    }
}
