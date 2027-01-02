#include "i4sim/blueprint/blueprint.h"
#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/floor_draft.h"
#include "i4sim/simulation/detail/parking.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/run_report.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/floor_changes.h"
#include "i4sim/testing/resting.h"
#include "i4sim/testing/showcase.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

using namespace i4sim;

namespace {
constexpr float cell_mm = 200;
constexpr int columns = 12, rows = 5;

struct Cell {
    int column{}, row{};
};

Vec2 center(Cell cell) {
    return Vec2{float(cell.column) + 0.5f, float(cell.row) + 0.5f} * cell_mm;
}

Blueprint hall(const std::vector<Cell> &places, const std::vector<Cell> &walls = {}) {
    Blueprint floor;
    floor.name = "a hall that makes trimmers";
    floor.dimension = Vec2{float(columns), float(rows)} * cell_mm;
    floor.cell_size = {cell_mm, cell_mm};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 3;
    for (const auto place : places)
        floor.movers.push_back({std::to_string(floor.movers.size()), Model::apm4220,
                                center(place) - mover_spec(Model::apm4220).dimension / 2});
    const Vec2 to_corner = Vec2{155, 155} / 2, outside{-cell_mm, -cell_mm};
    floor.producers = {{"first", Model::kuka, outside, center({1, 4}) - to_corner},
                       {"last", Model::manuel, outside, center({3, 4}) - to_corner}};
    for (const auto wall : walls)
        floor.zones.push_back({"wall " + std::to_string(floor.zones.size()),
                               center(wall) - floor.cell_size / 2, floor.cell_size});
    check_blueprint(floor);
    return floor;
}

MotionSettings settings_of(bool demand, bool reservations) {
    MotionSettings settings;
    settings.profile = SteeringProfile::reciprocal;
    settings.heatmap = false;
    settings.parking_traffic = settings.make_way = settings.departure_check = true;
    settings.geometry.guaranteed_avoidance = true;
    settings.planning = {.wait_for_graph = true,
                         .detour_clearance = true,
                         .assignment = WorkAssignment::together,
                         .reservations = reservations,
                         .demand_parking = demand};
    return settings;
}

struct Hall {
    Hall(const Blueprint &floor, bool demand, bool reservations) : run(floor) {
        run.configure_motion(settings_of(demand, reservations));
        run.set_workload(false);
        run.run();
    }
    void drive(int seconds) {
        for (int tick = 0; tick < seconds * int(run.motion_settings().steps_per_second); ++tick)
            run.tick();
    }
    void send(std::size_t mover, Cell place, int seconds) {
        REQUIRE(run.move_to(mover, center(place)));
        drive(seconds);
        REQUIRE(stands_at(mover, place));
    }
    void finish_product() {
        const auto wanted = run.production().completed() + 1;
        for (int second = 0; second < 60 && run.production().completed() < wanted; ++second)
            for (int tick = 0;
                 tick < int(run.motion_settings().steps_per_second) && run.production().completed() < wanted;
                 ++tick)
                run.tick();
        REQUIRE(run.production().completed() == wanted);
    }
    const Mover &mover(std::size_t index) const { return run.fleet().movers[index]; }
    bool stands_at(std::size_t index, Cell place) const {
        return !mover(index).moving() && kinetra::distance(mover(index).body.position, center(place)) < 1;
    }
    bool parks_at(std::size_t index, Cell place) const {
        return stands_at(index, place) && mover(index).parking == center(place);
    }

    Simulation run;
};

Simulation restored_from(const Simulation &run) {
    std::stringstream text;
    store_snapshot(text, run);
    return restored_snapshot(text);
}
}

TEST_CASE("a mover that comes home behind a parked one parks on that one's place, which moves up") {
    const Cell inner{5, 0}, outer{5, 1};
    for (const bool reservations : {false, true})
        for (const bool demand : {false, true}) {
            CAPTURE(reservations);
            CAPTURE(demand);
            Hall hall(::hall({inner, outer}, {{4, 0}, {6, 0}, {4, 1}, {6, 1}}), demand, reservations);
            hall.send(1, {9, 3}, 10);
            hall.send(0, {2, 3}, 10);
            hall.send(1, outer, 10);
            hall.run.add_product(ProductKind::trimmer);
            hall.finish_product();
            REQUIRE(hall.stands_at(1, outer));
            hall.drive(15);
            CHECK(hall.parks_at(0, outer) == demand);
            CHECK(hall.parks_at(1, inner) == demand);
            CHECK(hall.run.motion().collisions() == 0);
        }
}

TEST_CASE("a mover whose place another was sent to by hand parks on the place of that one") {
    const Cell own{5, 0}, other{9, 0};
    for (const bool reservations : {false, true})
        for (const bool demand : {false, true}) {
            CAPTURE(reservations);
            CAPTURE(demand);
            Hall hall(::hall({own, other}), demand, reservations);
            hall.run.add_product(ProductKind::trimmer);
            hall.drive(5);
            REQUIRE(hall.mover(0).product);
            hall.send(1, own, 8);
            hall.finish_product();
            hall.drive(15);
            CHECK(hall.stands_at(1, own));
            CHECK(hall.parks_at(0, other) == demand);
            CHECK(hall.run.motion().collisions() == 0);
        }
}

TEST_CASE(
    "a player deletes a mover and walls its start place, and the one that parked there gets the other") {
    const Cell own{5, 0}, other{9, 0};
    for (const bool reservations : {false, true}) {
        CAPTURE(reservations);
        Hall hall(::hall({own, other}), true, reservations);
        hall.run.add_product(ProductKind::trimmer);
        hall.drive(5);
        hall.send(1, own, 8);
        hall.finish_product();
        hall.drive(15);
        REQUIRE(hall.parks_at(0, other));
        hall.send(0, {9, 3}, 10);

        FloorDraft draft(i4sim::test::draft_of(hall.run));
        draft.edit_run(std::make_shared<const Simulation>(hall.run));
        const auto wall = [&draft](Cell place) {
            draft.select(std::nullopt);
            if (draft.tool() != FloorTool::wall)
                draft.choose(FloorTool::wall);
            const auto walls = draft.recorded().zones.size();
            draft.press(center(place));
            draft.release();
            return draft.recorded().zones.size() > walls;
        };
        CHECK_FALSE(wall(other));
        CHECK(draft.message() == "A mover parks there.");
        draft.choose(std::nullopt);
        draft.select(Piece{PieceKind::mover, 1});
        draft.remove();
        REQUIRE(draft.recorded().movers.size() == 1);
        CHECK_FALSE(wall(own));
        CHECK(draft.message() == "A mover parks there.");
        CHECK(wall(other));
        CHECK(draft.message().empty());

        hall.run = changed_floor(hall.run, draft.recorded());
        CHECK(hall.mover(0).parking == center(own));
        hall.run.add_product(ProductKind::trimmer);
        hall.finish_product();
        hall.drive(15);
        CHECK(hall.parks_at(0, own));
        CHECK(hall.run.motion().collisions() == 0);
    }
}

TEST_CASE("a mover back at its place 1 mm from a wall counts as one neighbour, as it does 5 mm from it") {
    const Cell beside{4, 0}, own{5, 0}, other{8, 1};
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    for (const bool reservations : {false, true})
        for (const float gap : {1.f, 5.f}) {
            CAPTURE(reservations);
            CAPTURE(gap);
            auto floor = ::hall({beside, own, other});
            floor.movers[0].position = Vec2{center(beside).x + 40, gap + half.y} - half;
            floor.movers[1].position.x -= 40;
            Hall hall(floor, true, reservations);
            const Vec2 parking = hall.mover(1).parking;
            hall.run.toggle_mover(1);
            hall.run.toggle_mover(2);
            hall.run.add_product(ProductKind::trimmer);
            hall.finish_product();
            hall.drive(15);
            REQUIRE(hall.mover(0).lifecycle == MoverLifecycle::idle);
            REQUIRE((hall.mover(0).body.position != hall.mover(0).parking) == (gap < 2));
            hall.run.toggle_mover(0);
            hall.run.toggle_mover(1);
            hall.run.toggle_mover(2);
            hall.send(2, {10, 3}, 10);
            hall.run.toggle_mover(2);
            hall.run.add_product(ProductKind::trimmer);
            hall.finish_product();
            CHECK(hall.mover(1).parking == parking);
        }
}

TEST_CASE("a mover that a closed aisle cuts off from its place parks on one it can reach") {
    const Cell behind{10, 2}, near{3, 0}, gap{8, 2};
    const auto floor = hall({behind, near}, {{8, 0}, {8, 1}, {8, 3}, {8, 4}});
    const auto aisle = std::size_t(gap.row) * columns + std::size_t(gap.column);
    for (const bool reservations : {false, true})
        for (const bool on_its_way_home : {false, true}) {
            CAPTURE(reservations);
            CAPTURE(on_its_way_home);
            Hall hall(floor, true, reservations);
            hall.send(0, {4, 3}, 10);
            hall.run.add_product(ProductKind::trimmer);
            if (!on_its_way_home) {
                hall.drive(5);
                hall.send(1, {0, 0}, 5);
                REQUIRE(hall.run.disrupt({DisruptionKind::aisle_block, aisle, true}));
            }
            hall.finish_product();
            if (on_its_way_home) {
                REQUIRE(hall.mover(0).destination == center(behind));
                REQUIRE(hall.run.move_to(1, center({0, 0})));
                hall.drive(1);
                REQUIRE(hall.mover(0).body.position.x < center(gap).x - cell_mm);
                REQUIRE(hall.run.disrupt({DisruptionKind::aisle_block, aisle, true}));
            }
            hall.drive(15);
            CHECK(hall.parks_at(0, near));
        }
}

TEST_CASE("under ORIGINAL a mover that a closed aisle cuts off keeps its place though parking by demand is "
          "still chosen") {
    const Cell behind{10, 2}, near{3, 0}, gap{8, 2};
    const auto aisle = std::size_t(gap.row) * columns + std::size_t(gap.column);
    for (const bool reservations : {false, true}) {
        CAPTURE(reservations);
        Hall demand(hall({behind, near}, {{8, 0}, {8, 1}, {8, 3}, {8, 4}}), true, reservations);
        demand.send(0, {4, 3}, 10);
        demand.run.add_product(ProductKind::trimmer);
        demand.finish_product();
        REQUIRE(demand.mover(0).destination == center(behind));
        REQUIRE(demand.run.move_to(1, center({0, 0})));
        demand.drive(1);
        REQUIRE(demand.mover(0).body.position.x < center(gap).x - cell_mm);
        REQUIRE(demand.run.disrupt({DisruptionKind::aisle_block, aisle, true}));
        test::RunAndItsNamedTwin both(
            demand.run, test::chosen_under(demand.run.motion_settings(), SteeringProfile::original, true));
        demand.drive(15);
        REQUIRE(demand.parks_at(0, near));
        both.tick(3000);
        CHECK(both.run().fleet().movers[0].parking == center(behind));
    }
}

TEST_CASE("a mover that a new wall cuts off from its place parks on one it can reach, a restored run too") {
    const Cell behind{10, 2}, near{3, 0}, gap{8, 2};
    std::vector<Cell> walls{{8, 0}, {8, 1}, {8, 3}, {8, 4}};
    const auto floor = hall({behind, near}, walls);
    walls.push_back(gap);
    const auto divided = hall({behind, near}, walls);
    for (const bool reservations : {false, true}) {
        CAPTURE(reservations);
        Hall hall(floor, true, reservations);
        hall.send(0, {4, 3}, 10);
        hall.run.add_product(ProductKind::trimmer);
        hall.finish_product();
        REQUIRE(hall.run.move_to(1, center({0, 0})));
        hall.drive(1);
        REQUIRE_FALSE(change_refusal(hall.run, divided));
        hall.run = changed_floor(hall.run, divided);
        REQUIRE(hall.mover(0).lifecycle == MoverLifecycle::unreachable);
        auto again = restored_from(hall.run);
        hall.drive(15);
        CHECK(hall.parks_at(0, near));
        while (again.ticks() < hall.run.ticks())
            again.tick();
        CHECK(again.fingerprint() == hall.run.fingerprint());
    }
}

TEST_CASE("a shuttle whose end becomes another mover's place keeps driving between its ends") {
    const Cell end{3, 0}, far_end{11, 3};
    for (const bool reservations : {false, true}) {
        CAPTURE(reservations);
        Hall hall(::hall({end, {11, 0}}), true, reservations);
        hall.send(1, {2, 3}, 12);
        hall.run.add_product(ProductKind::trimmer);
        hall.drive(5);
        REQUIRE(hall.run.shuttle(0, center(far_end)));
        hall.finish_product();
        REQUIRE(hall.mover(1).parking == center(end));
        int turns = 0;
        bool at_far_end = false;
        for (int second = 0; second < 60; ++second) {
            hall.drive(1);
            const Cell next = at_far_end ? end : far_end;
            if (kinetra::distance(hall.mover(0).body.position, center(next)) < cell_mm) {
                at_far_end = !at_far_end;
                ++turns;
            }
        }
        CHECK(turns >= 4);
        CHECK(hall.run.shuttle().contains(0));
        CHECK(hall.run.motion().collisions() == 0);
    }
}

TEST_CASE("a broken mover on another's place drives to its own once repaired, after the switch goes off") {
    const Cell own{5, 0}, other{9, 0};
    for (const bool reservations : {false, true}) {
        CAPTURE(reservations);
        Hall hall(::hall({own, other}), true, reservations);
        hall.run.add_product(ProductKind::trimmer);
        hall.drive(5);
        hall.send(1, own, 8);
        hall.finish_product();
        hall.drive(15);
        REQUIRE(hall.parks_at(0, other));
        hall.run.toggle_mover(0);
        hall.run.configure_motion(settings_of(false, reservations));
        CHECK(hall.mover(0).parking == center(own));
        CHECK(hall.mover(1).parking == center(other));
        hall.drive(5);
        CHECK(hall.mover(0).body.position == center(other));
        hall.run.toggle_mover(0);
        hall.drive(20);
        CHECK(hall.parks_at(0, own));
        CHECK(hall.parks_at(1, other));
        CHECK(hall.run.motion().collisions() == 0);
    }
}

TEST_CASE("a run stored after a floor change keeps its places and every planning switch") {
    const auto floor = load_blueprint(i4sim::test::blueprint_directory() / "1680x960+.json");
    std::size_t elsewhere = 0;
    for (const bool graph : {false, true})
        for (const auto assignment : {WorkAssignment::nearest, WorkAssignment::together})
            for (const auto mutation : {ReservationMutation::none, ReservationMutation::ignore_others}) {
                if (!graph && mutation != ReservationMutation::none)
                    continue;
                CAPTURE(graph);
                CAPTURE(int(assignment));
                CAPTURE(int(mutation));
                auto settings = settings_of(true, graph);
                settings.planning.wait_for_graph = settings.planning.detour_clearance = graph;
                settings.planning.assignment = assignment;
                settings.planning.reservation_mutation = mutation;
                Simulation run(floor);
                run.configure_motion(settings);
                run.run();
                for (int tick = 0; tick < 2500; ++tick)
                    run.tick();
                auto smaller = floor;
                smaller.movers.erase(smaller.movers.begin());
                REQUIRE_FALSE(change_refusal(run, smaller));
                run = changed_floor(run, smaller);
                auto again = restored_from(run);
                const auto &planning = again.motion_settings().planning;
                CHECK(planning.demand_parking);
                CHECK(planning.wait_for_graph == graph);
                CHECK(planning.detour_clearance == graph);
                CHECK(planning.reservations == graph);
                CHECK(planning.assignment == assignment);
                CHECK(planning.reservation_mutation == mutation);
                CHECK(again.fleet().enclosed == run.fleet().enclosed);
                REQUIRE(again.floor_changes().size() == 1);
                for (std::size_t mover = 0; mover < run.fleet().movers.size(); ++mover) {
                    const auto &was = run.fleet().movers[mover];
                    CHECK(again.fleet().movers[mover].parking == was.parking);
                    elsewhere += was.parking != detail::start_place(was);
                }
                for (int tick = 0; tick < 200; ++tick) {
                    run.tick();
                    again.tick();
                }
                CHECK(again.fingerprint() == run.fingerprint());
                settings.planning.demand_parking = false;
                run.configure_motion(settings);
                again = restored_from(run);
                CHECK_FALSE(again.motion_settings().planning.demand_parking);
                for (int tick = 0; tick < 100; ++tick) {
                    run.tick();
                    again.tick();
                }
                CHECK(again.fingerprint() == run.fingerprint());
            }
    CHECK(elsewhere > 0);
}

TEST_CASE("a run by plans and with parking by demand goes on after EDIT, with and without a changed floor") {
    const auto floor = load_blueprint(i4sim::test::blueprint_directory() / "1680x960+.json");
    BlueprintSession session(1, true, 200), never_paused(1, true, 200);
    const auto drive = [](BlueprintSession &one, int ticks) {
        for (int tick = 0; tick < ticks; ++tick)
            one.simulation().tick();
    };
    for (auto *one : {&session, &never_paused}) {
        REQUIRE(one->run(floor));
        one->motion_setter().set(settings_of(true, true));
        REQUIRE(one->message().empty());
        one->simulation().run();
        drive(*one, 2500);
    }
    auto paused = session.set_aside();
    REQUIRE(paused);
    FloorDraft draft(i4sim::test::draft_of(*paused));
    draft.edit_run(paused);
    REQUIRE(session.continue_with(draft.recorded()));
    drive(session, 200);
    drive(never_paused, 200);
    CHECK(session.simulation().fingerprint() == never_paused.simulation().fingerprint());

    paused = session.set_aside();
    REQUIRE(paused);
    draft.edit_run(paused);
    const auto &movers = paused->fleet().movers;
    const auto parks_at_home = [](const Mover &mover) { return mover.parking == detail::start_place(mover); };
    REQUIRE_FALSE(std::ranges::all_of(movers, parks_at_home));
    const auto leaves = std::ranges::find_if(movers, parks_at_home);
    REQUIRE(leaves != movers.end());
    draft.select(Piece{PieceKind::mover, std::size_t(leaves - movers.begin())});
    draft.remove();
    REQUIRE(draft.message().empty());
    REQUIRE(session.continue_with(draft.recorded()));
    const auto &after = session.simulation();
    CHECK(after.motion_settings().planning.reservations);
    CHECK(after.motion_settings().planning.demand_parking);
    CHECK(i4sim::test::faults_of_change(*paused, after) == std::vector<std::string>{});
    CHECK(run_report(after).floor_changed_at == std::vector{paused->time()});
    for (int tick = 0; tick < 400; ++tick) {
        drive(session, 1);
        REQUIRE(after.planning().check(after.fleet()).conflicts == 0);
    }
}
