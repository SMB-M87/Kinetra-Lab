#pragma once
#include "i4sim/blueprint/blueprint.h"

#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace i4sim::test {
inline Blueprint room_floor(std::uint32_t seed, float scale = 1) {
    std::mt19937 random(seed);
    const auto below = [&random](int count) { return int(random() % std::uint32_t(count)); };
    const int columns = 9 + below(6), rows = 9 + below(6);
    const float cell = 240 * scale;
    Blueprint floor;
    floor.name = "rooms";
    floor.time_cap = 18000;
    floor.dimension = {float(columns) * cell, float(rows) * cell};
    floor.cell_size = {cell, cell};
    floor.mover_max_extent = 235 * scale;
    floor.producer_max_queue = 2;
    std::vector<bool> taken(std::size_t(columns * rows));
    const auto corner = [&](int id) {
        const int column = id % columns, row = id / columns;
        return Vec2{float(column) * cell, float(row) * cell};
    };
    const auto wall = [&](int id) {
        if (taken[std::size_t(id)])
            return;
        taken[std::size_t(id)] = true;
        floor.zones.push_back({"wall_" + std::to_string(id), corner(id), floor.cell_size});
    };
    const int upright = 3 + below(columns - 6), level = 3 + below(rows - 6);
    const int door = seed % 3 == 0 ? below(rows) : -1;
    for (int row = 0; row < rows; ++row)
        if (row != door)
            wall(row * columns + upright);
    if (seed % 2 == 0)
        for (int column = 0; column < upright; ++column)
            wall(level * columns + column);
    for (int i = below(6); i > 0; --i)
        wall(below(columns * rows));
    const auto free_cell = [&] {
        int id = below(columns * rows);
        while (taken[std::size_t(id)])
            id = (id + 1) % (columns * rows);
        taken[std::size_t(id)] = true;
        return id;
    };
    for (int i = 0, stations = 1 + below(6); i < stations; ++i) {
        const Model model = Model(int(Model::kuka) + i % 4);
        const Vec2 body = corner(free_cell()) + floor.cell_size / 2;
        const float gap = 2.5f * scale;
        floor.producers.push_back(
            {model_name(model) + "_" + std::to_string(i), model, body, corner(free_cell()) + Vec2{gap, gap}});
    }
    for (int i = 1 + below(6); i > 0; --i) {
        const Model model = i % 3 == 0 ? Model::apm4330 : Model::apm4220;
        const int id = free_cell(), edge = scale == 1 ? below(8) : 2;
        Vec2 center = corner(id) + floor.cell_size / 2;
        if (edge == 0 && id % columns > 0)
            center.x -= cell / 2;
        if (edge == 1 && id >= columns)
            center.y -= cell / 2;
        floor.movers.push_back(
            {model_name(model) + "_" + std::to_string(i), model, center - mover_spec(model).dimension / 2});
    }
    return floor;
}
}
