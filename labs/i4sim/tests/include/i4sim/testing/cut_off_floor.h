#pragma once
#include "i4sim/blueprint/blueprint.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace i4sim::test {
inline Blueprint cut_off_floor(int movers, int stations, bool cut_off) {
    constexpr float cell = 240;
    constexpr int rows_to_the_wall = 4;
    const int columns = std::max(5, int(std::lround(std::sqrt(4.0 * std::max(movers, stations)))));
    const int per_row = (columns - 1) / 2;
    const int mover_rows = (movers + columns - 1) / columns;
    const int station_rows = 2 * ((stations + per_row - 1) / per_row);
    const int wall_row = mover_rows + rows_to_the_wall;
    Blueprint floor;
    floor.name = cut_off ? "cut off" : "open";
    floor.time_cap = 18000;
    floor.dimension = {float(columns) * cell, float(wall_row + 2 + station_rows) * cell};
    floor.cell_size = {cell, cell};
    floor.mover_max_extent = 235;
    floor.producer_max_queue = unsigned((movers + stations - 1) / stations);
    for (int column = 0; cut_off && column < columns; ++column)
        floor.zones.push_back({"wall_" + std::to_string(column + 1),
                               {float(column) * cell, float(wall_row) * cell},
                               floor.cell_size});
    for (int i = 0; i < movers; ++i) {
        const Vec2 center{(float(i % columns) + 0.5f) * cell, (float(i / columns) + 0.5f) * cell};
        floor.movers.push_back({model_name(Model::apm4220) + "_" + std::to_string(i), Model::apm4220,
                                center - mover_spec(Model::apm4220).dimension / 2});
    }
    for (int i = 0; i < stations; ++i) {
        const Vec2 corner{float(1 + 2 * (i % per_row)) * cell,
                          float(wall_row + 1 + 2 * (i / per_row)) * cell};
        floor.producers.push_back({model_name(Model::kuka) + "_" + std::to_string(i), Model::kuka,
                                   corner + Vec2{0.5f * cell, 1.5f * cell}, corner + Vec2{2.5f, 2.5f}});
    }
    return floor;
}
}
