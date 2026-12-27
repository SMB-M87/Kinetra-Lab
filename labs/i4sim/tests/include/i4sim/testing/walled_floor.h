#pragma once
#include "i4sim/blueprint/blueprint.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>

namespace i4sim::test {
inline Blueprint walled_floor(int movers, int stations, bool wall = true) {
    constexpr float cell = 240;
    const int columns = std::max(3, int(std::lround(std::sqrt(std::max(2.5 * movers, 3.0 * stations)))));
    const int stations_per_row = columns - 2;
    const int mover_rows = (movers + columns - 1) / columns;
    const int station_rows = 2 * ((stations + stations_per_row - 1) / stations_per_row);
    const int rows = std::max(columns, mover_rows + 1 + station_rows);
    const int wall_row = rows - station_rows - 1;
    Blueprint floor;
    floor.name = wall ? "walled" : "open";
    floor.time_cap = 18000;
    floor.dimension = {float(columns) * cell, float(rows) * cell};
    floor.cell_size = {cell, cell};
    floor.mover_max_extent = 235;
    floor.producer_max_queue = 2;
    for (int column = 0; wall && column < columns; ++column)
        floor.zones.push_back({"wall_" + std::to_string(column + 1),
                               {float(column) * cell, float(wall_row) * cell},
                               floor.cell_size});
    for (int i = 0; i < movers; ++i) {
        const int column = i % columns, row = i / columns;
        const Vec2 center{(float(column) + 0.5f) * cell, (float(row) + 0.5f) * cell};
        floor.movers.push_back({model_name(Model::apm4220) + "_" + std::to_string(i), Model::apm4220,
                                center - mover_spec(Model::apm4220).dimension / 2});
    }
    constexpr std::array kinds{Model::kuka, Model::staubli, Model::viper, Model::manuel};
    for (int i = 0; i < stations; ++i) {
        const Model model = kinds[std::size_t(i) % kinds.size()];
        const int column = 1 + i % stations_per_row, row = wall_row + 1 + 2 * (i / stations_per_row);
        const Vec2 corner{float(column) * cell, float(row) * cell};
        floor.producers.push_back({model_name(model) + "_" + std::to_string(i), model,
                                   corner + Vec2{0.5f * cell, 1.5f * cell}, corner + Vec2{2.5f, 2.5f}});
    }
    return floor;
}
}
