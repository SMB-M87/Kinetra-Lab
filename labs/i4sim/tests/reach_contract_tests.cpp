#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/named_motion.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace i4sim;

namespace {
struct Desk {
    explicit Desk(const Blueprint &blueprint, const MotionSettings &settings = {})
        : floor(blueprint), fleet(Simulation(blueprint).fleet()), traffic(floor),
          motion(detail::per_tick_settings(settings, blueprint.length_scale)) {}

    detail::Goals goals() { return {floor, fleet, traffic, passing, log, motion, 0}; }

    detail::FloorPlan floor;
    detail::Fleet fleet;
    detail::Traffic traffic;
    detail::PredictivePassing passing;
    detail::EventLog log;
    detail::PerTickSettings motion;
};

struct Hall {
    float cell;
    int columns, rows;

    Vec2 middle(int column, int row) const {
        return {(float(column) + 0.5f) * cell, (float(row) + 0.5f) * cell};
    }
    Blueprint floor(const std::vector<std::pair<Model, Vec2>> &movers, int wall_column,
                    int open_row = -1) const {
        Blueprint floor;
        floor.name = "hall";
        floor.dimension = {float(columns) * cell, float(rows) * cell};
        floor.cell_size = {cell, cell};
        floor.mover_max_extent = 155;
        floor.producer_max_queue = 1;
        for (const auto &[model, center] : movers)
            floor.movers.push_back({"mover_" + std::to_string(floor.movers.size()), model,
                                    center - mover_spec(model).dimension / 2});
        for (int row = 0; row < rows; ++row)
            if (row != open_row)
                floor.zones.push_back({"wall_" + std::to_string(row),
                                       {float(wall_column) * cell, float(row) * cell},
                                       floor.cell_size});
        return floor;
    }
};
}

TEST_CASE("a mover walled off from its start place waits on its own side, at the nearest place not claimed") {
    const Hall hall{200, 9, 5};
    Desk desk(hall.floor({{Model::apm4220, hall.middle(1, 2)}, {Model::apm4220, hall.middle(0, 0)}}, 5),
              test::with_ties_by_index());
    auto &mover = desk.fleet.movers[0];
    auto &other = desk.fleet.movers[1];
    mover.parking = hall.middle(8, 2);
    const auto waits_at = [&] { return desk.goals().holding_position(mover, hall.middle(7, 2)); };

    CHECK(waits_at() == hall.middle(4, 2));

    other.body.position = hall.middle(4, 1);
    other.destination = hall.middle(4, 2);
    other.lifecycle = MoverLifecycle::moving;
    CHECK(waits_at() == hall.middle(4, 3));

    other.body.position = hall.middle(4, 2);
    other.destination = hall.middle(4, 1);
    other.lifecycle = MoverLifecycle::idle;
    CHECK(waits_at() == hall.middle(4, 1));
}

TEST_CASE("a gap in a wall lets the small mover through and not the wide one, whoever asks first") {
    const Hall hall{120, 9, 5};
    Desk desk(hall.floor({{Model::apm4220, hall.middle(1, 1)}, {Model::apm4330, hall.middle(1, 3)}}, 4, 2));
    const auto &small = desk.fleet.movers[0], &wide = desk.fleet.movers[1];
    const Vec2 beyond = hall.middle(7, 2), beside = hall.middle(2, 2);
    for (const bool small_first : {true, false}) {
        CAPTURE(small_first);
        const auto goals = desk.goals();
        if (small_first)
            CHECK(goals.reaches(small, beyond));
        CHECK_FALSE(goals.reaches(wide, beyond));
        CHECK(goals.reaches(small, beyond));
        CHECK(goals.reaches(wide, beside));
    }
}

TEST_CASE("a place is in reach exactly when a mover that is sent there sets off") {
    std::size_t sets_off = 0, stays = 0, stays_for_an_aisle = 0;
    for (std::uint32_t seed = 1; seed <= 45; ++seed) {
        CAPTURE(seed);
        std::mt19937 random(seed);
        const auto below = [&](int count) { return int(random() % std::uint32_t(count)); };
        const float scales[]{1, 0.001f, 40}, sizes[]{100, 120, 160, 240};
        const float scale = scales[below(3)];
        Blueprint blueprint;
        blueprint.name = "tight";
        blueprint.length_scale = scale;
        blueprint.cell_size = Vec2{sizes[below(4)], sizes[below(4)]} * scale;
        blueprint.dimension = {10 * blueprint.cell_size.x, 8 * blueprint.cell_size.y};
        blueprint.mover_max_extent = 155 * scale;
        blueprint.producer_max_queue = 1;
        for (int wall = 0; wall < 12; ++wall)
            blueprint.zones.push_back(
                {"wall_" + std::to_string(wall),
                 {float(below(10)) * blueprint.cell_size.x, float(below(8)) * blueprint.cell_size.y},
                 blueprint.cell_size});
        MotionSettings settings;
        settings.path_planning = below(4) != 0;
        settings.numerics.route_ties_by_travel = below(2) == 0;
        const auto ties =
            settings.numerics.route_ties_by_travel ? kinetra::RouteTies::travel : kinetra::RouteTies::index;

        const Model model = below(2) == 0 ? Model::apm4220 : Model::apm4330;
        const Vec2 half = mover_spec(model).dimension * scale / 2;
        const kinetra::WeightedGrid grid = detail::FloorPlan(blueprint).grid();
        const auto spot = [&] {
            const Vec2 cell = blueprint.cell_size;
            const Vec2 corner{float(below(10)) * cell.x, float(below(8)) * cell.y};
            const float x[]{cell.x / 2, half.x, cell.x - half.x, 0},
                y[]{cell.y / 2, half.y, cell.y - half.y, 0};
            return corner + Vec2{x[below(4)], y[below(4)]};
        };
        const auto fitting = [&] {
            Vec2 at = spot();
            while (!grid.clear(at, at, half, ties))
                at = spot();
            return at;
        };
        blueprint.movers.push_back({"mover", model, fitting() - half});
        Desk desk(blueprint, settings);
        auto &mover = desk.fleet.movers[0];
        const auto set_off = [&](Vec2 from, Vec2 to) {
            mover.body.position = from;
            const bool in_reach = desk.goals().reaches(mover, to);
            desk.goals().resume(mover, to);
            CHECK(in_reach == mover.moving());
            return mover.moving();
        };
        std::vector<int> aisles;
        for (int cell = 0; cell < 80; ++cell)
            if (desk.floor.aisle_origin(cell))
                aisles.push_back(cell);
        for (int trip = 0; trip < 25; ++trip) {
            const Vec2 from = fitting(), to = trip % 5 == 0 ? spot() : fitting();
            CAPTURE(from.x);
            CAPTURE(from.y);
            CAPTURE(to.x);
            CAPTURE(to.y);
            const bool went = set_off(from, to);
            ++(went ? sets_off : stays);
            if (aisles.empty())
                continue;
            const int aisle = aisles[std::size_t(below(int(aisles.size())))];
            CAPTURE(aisle);
            desk.floor.close_aisle(aisle, true);
            stays_for_an_aisle += went && !set_off(from, to);
            desk.floor.close_aisle(aisle, false);
        }
    }
    CHECK(sets_off >= 150);
    CHECK(stays >= 150);
    CHECK(stays_for_an_aisle >= 20);
}
