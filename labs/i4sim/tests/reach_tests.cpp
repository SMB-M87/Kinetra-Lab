#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/reach.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/cut_off_floor.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/state_text.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace i4sim;
using kinetra::RouteTies;

namespace {
class RandomHall {
  public:
    RandomHall(std::uint32_t seed, int movers) : random_(seed) {
        constexpr Vec2 cells[]{{100, 100}, {115, 115}, {240, 300}};
        blueprint.name = "random";
        blueprint.cell_size = cells[seed % 3];
        blueprint.dimension = {columns * blueprint.cell_size.x, rows * blueprint.cell_size.y};
        blueprint.mover_max_extent = 235;
        blueprint.producer_max_queue = 2;
        for (int wall = 0; wall < 14; ++wall)
            blueprint.zones.push_back({"wall_" + std::to_string(wall), corner(), blueprint.cell_size});
        const detail::FloorPlan plan(blueprint);
        for (int mover = 0; mover < movers; ++mover) {
            const Model model = below(2) ? Model::apm4330 : Model::apm4220;
            const Vec2 half = mover_spec(model).dimension / 2;
            blueprint.movers.push_back({std::to_string(mover), model, place(plan, half) - half});
        }
    }
    int below(int count) { return int(random_() % std::uint32_t(count)); }
    Vec2 place(const detail::FloorPlan &plan, Vec2 half) {
        const Vec2 offsets[]{blueprint.cell_size / 2, half, blueprint.cell_size - half, {}};
        Vec2 at{};
        while (!plan.grid().clear(at, at, half)) {
            const Vec2 low = corner();
            const Vec2 offset{offsets[below(4)].x, offsets[below(4)].y};
            at = low + offset;
        }
        return at;
    }

    Blueprint blueprint;

  private:
    static constexpr int columns = 10, rows = 8;
    Vec2 corner() {
        const int column = below(columns), row = below(rows);
        return {float(column) * blueprint.cell_size.x, float(row) * blueprint.cell_size.y};
    }
    std::mt19937 random_;
};

Vec2 holding_position_by_searches(const detail::Goals &goals, const Mover &m, Vec2 target) {
    const auto &floor = goals.floor;
    const auto &grid = floor.grid();
    const auto &settings = goals.motion.settings;
    const Vec2 half = m.body.half_extents;
    const auto has_way = [&](Vec2 place) {
        return !grid.path(m.body.position, place, half, detail::route_ties(settings)).empty();
    };
    const auto conflict = [&](Vec2 place) {
        return settings.parking_traffic && goals.parking_conflict(m, place);
    };
    const bool enclosed = m.product && goals.fleet.parks_enclosed(goals.fleet.index(m));
    if (!enclosed && grid.cell(m.parking) != grid.cell(target) &&
        kinetra::distance(m.parking, target) > kinetra::length(half) * 2 && !conflict(m.parking) &&
        has_way(m.parking))
        return m.parking;
    const float goal_clearance =
        m.product ? kinetra::length(half + goals.fleet.max_half) + 2 * floor.mover_max_extent() : 0;
    const auto order = goals.place_order(goals.approach(m, target));
    float best = std::numeric_limits<float>::infinity();
    Vec2 result = m.parking;
    for (int cell = 0; cell < grid.width() * grid.height(); ++cell) {
        const Vec2 place = grid.center(cell);
        const float score = kinetra::distance(place, target) +
                            grid.weight(cell) * std::max(floor.cell_size().x, floor.cell_size().y);
        if (grid.blocked(cell) || !order.prefers(place, score, result, best) || floor.processing_cell(cell) ||
            kinetra::distance(place, target) < goal_clearance || floor.passage_cell(cell) ||
            (plans_drive(settings) && floor.behind_stations(cell)))
            continue;
        const bool taken = std::ranges::any_of(goals.fleet.movers, [&](const Mover &other) {
            const float apart = kinetra::length(half + other.body.half_extents) + goals.motion.scaled(10);
            return &other != &m && (kinetra::distance(place, other.body.position) < apart ||
                                    (other.moving() && kinetra::distance(place, other.destination) < apart));
        });
        if (!taken && !conflict(place) && has_way(place)) {
            best = std::min(best, score);
            result = place;
        }
    }
    return result;
}
}

TEST_CASE("no place that a search finds a way to is ruled out of reach") {
    std::size_t reached = 0, cut_off = 0, in_vain = 0;
    for (std::uint32_t seed = 1; seed <= 100; ++seed) {
        CAPTURE(seed);
        RandomHall hall(seed, 1);
        const detail::FloorPlan plan(hall.blueprint);
        const auto &grid = plan.grid();
        const Vec2 half = mover_spec(hall.blueprint.movers[0].model).dimension / 2;
        const Vec2 from = hall.blueprint.movers[0].position + half;
        const detail::PlacesInReach in_reach(plan, from, half);
        const auto check = [&](Vec2 to, bool may_reach) {
            CAPTURE(to.x);
            CAPTURE(to.y);
            for (const auto ties : {RouteTies::index, RouteTies::travel}) {
                const bool found = !grid.path(from, to, half, ties).empty();
                CHECK((may_reach || !found));
                ++(found ? reached : cut_off);
                in_vain += may_reach && !found;
            }
        };
        for (int cell = 0; cell < grid.width() * grid.height(); ++cell)
            if (!grid.blocked(cell))
                check(grid.center(cell), in_reach.may_reach_center(cell));
        for (int each = 0; each < 10; ++each) {
            const Vec2 to = hall.place(plan, half);
            check(to, in_reach.may_reach(to));
        }
    }
    CHECK(reached >= 2000);
    CHECK(cut_off >= 1000);
    CHECK(20 * in_vain < cut_off);
}

TEST_CASE("a floor that takes over another floor's walls forgets what was in reach before") {
    const auto open = test::cut_off_floor(4, 2, false);
    detail::FloorPlan plan(open);
    const detail::FloorPlan walled(test::cut_off_floor(4, 2, true));
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    const Vec2 from = open.movers[0].position + half;
    const Vec2 stop = plan.processing_goal(open.producers[0].processing_position);
    const auto in_reach = [&] { return detail::PlacesInReach(plan, from, half).may_reach(stop); };
    REQUIRE(in_reach());

    std::stringstream state;
    kinetra::StateWriter out(state);
    walled.store_state(out);
    kinetra::StateReader in(state);
    plan.restore_state(in);
    CHECK_FALSE(in_reach());
}

TEST_CASE("a mover waits at the place that a search to every free place would choose") {
    std::size_t moved = 0, stayed = 0;
    for (std::uint32_t seed = 1; seed <= 240; ++seed) {
        CAPTURE(seed);
        RandomHall hall(seed, 5);
        const detail::FloorPlan floor(hall.blueprint);
        auto fleet = Simulation(hall.blueprint).fleet();
        detail::Traffic traffic(floor);
        detail::PredictivePassing passing;
        detail::EventLog log;
        MotionSettings settings;
        settings.numerics.route_ties_by_travel = hall.below(2) == 0;
        settings.parking_traffic = hall.below(2) == 0;
        settings.planning.reservations = hall.below(3) == 0;
        const auto motion = detail::per_tick_settings(settings);
        const detail::Goals goals{floor, fleet, traffic, passing, log, motion, 0};
        for (auto &mover : fleet.movers) {
            mover.body.position = hall.place(floor, mover.body.half_extents);
            mover.destination = hall.place(floor, mover.body.half_extents);
            mover.lifecycle = hall.below(2) ? MoverLifecycle::moving : MoverLifecycle::idle;
            if (hall.below(2))
                mover.product = 1;
            if (mover.moving())
                mover.route.follow({mover.destination});
        }
        for (std::size_t index = 0; index < fleet.movers.size(); ++index) {
            CAPTURE(index);
            const auto &mover = fleet.movers[index];
            const Vec2 target = hall.place(floor, mover.body.half_extents);
            const Vec2 chosen = goals.holding_position(mover, target);
            CHECK(chosen == holding_position_by_searches(goals, mover, target));
            ++(chosen == mover.parking ? stayed : moved);
        }
    }
    CHECK(moved >= 100);
    CHECK(stayed >= 100);
}

TEST_CASE("a change that cuts every station off leaves each order without a station and with its mover") {
    Simulation run(test::cut_off_floor(12, 6, false), 42);
    run.set_workload(false);
    run.run();
    for (int order = 0; order < 12; ++order)
        run.add_product(ProductKind::trimmer);
    run.tick();
    const auto carried = [](const Simulation &floor) {
        return std::ranges::count_if(floor.fleet().movers,
                                     [](const Mover &mover) { return mover.product.has_value(); });
    };
    REQUIRE(carried(run) == 12);
    auto changed = changed_floor(run, test::cut_off_floor(12, 6, true));
    changed.tick();
    CHECK(carried(changed) == 12);
    for (const auto &order : changed.production().products())
        CHECK_FALSE(order.producer.has_value());
    const auto &plan = changed.floor_plan();
    for (const auto &mover : changed.fleet().movers)
        CHECK_FALSE(plan.processing_cell(plan.grid().cell(mover.destination)));
}
