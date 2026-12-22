#include "dotio/picking.h"
#include "dotio/application.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/math3.h>

#include <algorithm>

namespace dotio {
using namespace kinetra;
namespace {
constexpr float sight_radius = 0.02f, longest_sight = 100;

class Sight {
  public:
    Sight(const SceneCamera &eye, Vec2 pixel)
        : floor_(eye.ground(pixel)), ray_(eye.ray(eye.screen(at_height(floor_, 0)).value_or(pixel))) {}

    Vec2 floor() const { return from_world(floor_); }

    Vec2 at(float height) const {
        const Vec3 point = ray_.at((height - ray_.origin.z) / ray_.direction.z);
        return from_world({point.x, point.y});
    }

    void meet(Body solid, float top, std::optional<std::size_t> enemy = std::nullopt) {
        const Vec2 floor = this->floor();
        Body tip;
        tip.radius = sight_radius;
        tip.position = at(top);
        tip.velocity = floor - tip.position;
        if (!bounds(tip).merged(Aabb{floor, floor}).overlaps(bounds(solid)))
            return;
        solid.velocity = {};
        solid.angular_velocity = 0;
        const auto met = time_of_impact(tip, solid, 1);
        if (!met)
            return;
        const float height = top * (1 - met->time), off_center = distance(tip.position, solid.position);
        if (height < height_ || (height == height_ && off_center >= off_center_))
            return;
        nearest_ = {enemy, to_world(lerp(tip.position, floor, met->time))};
        height_ = height;
        off_center_ = off_center;
    }

    Pointed pointed() const { return nearest_.value_or(Pointed{std::nullopt, floor_}); }

  private:
    Vec2 floor_;
    Ray3 ray_;
    std::optional<Pointed> nearest_;
    float height_{-1}, off_center_{};
};

void meet_walls(Sight &sight, const Simulation &simulation) {
    const Vec2 from = sight.at(solid_height::wall), to = sight.floor();
    const Aabb passed = Aabb{from, from}.merged(Aabb{to, to}).expanded({sight_radius, sight_radius});
    const auto first = grid_cell(passed.min, Grid::cell_size, Grid::origin),
               last = grid_cell(passed.max, Grid::cell_size, Grid::origin);
    for (int row = first.row; row <= last.row; ++row)
        for (int column = first.column; column <= last.column; ++column) {
            if (!simulation.terrain_cell(row, column))
                continue;
            Body wall;
            wall.shape = Shape::box;
            wall.position = Grid::center_of({row, column});
            wall.half_extents = {Grid::cell_size / 2, Grid::cell_size / 2};
            sight.meet(wall, solid_height::wall);
        }
}
}

float standing_height(const Enemy &enemy) {
    return solid_height::enemy + solid_height::between_states * float(enemy.states().index());
}

Aabb visible_floor(const SceneCamera &eye) {
    const Vec2 window = eye.camera().viewport;
    const auto seen_at = [&](Vec2 pixel) {
        const Vec2 point = eye.ground(pixel);
        return Aabb{point, point};
    };
    const Aabb floor =
        seen_at({}).merged(seen_at({window.x, 0})).merged(seen_at({0, window.y})).merged(seen_at(window));
    const Vec2 reach{farthest_floor, farthest_floor};
    const Vec2 nearest = eye.camera().position - reach, farthest = eye.camera().position + reach;
    return {{std::max(floor.min.x, nearest.x), std::max(floor.min.y, nearest.y)},
            {std::min(floor.max.x, farthest.x), std::min(floor.max.y, farthest.y)}};
}

Pointed pointed_at(Simulation &simulation, const SceneCamera &eye, Vec2 pixel) {
    if (eye.view().mode == ViewMode::flat)
        return {std::nullopt, eye.ground(pixel)};
    Sight sight(eye, pixel);
    if (world_length(distance(sight.at(solid_height::player), sight.floor())) > longest_sight)
        return sight.pointed();
    meet_walls(sight, simulation);
    for (const auto &crate : simulation.get_objects())
        sight.meet(crate.body, solid_height::crate);
    auto &enemies = simulation.get_enemies();
    for (std::size_t slot = 0; slot < enemies.get_size(); ++slot)
        if (enemies[slot].is_active)
            sight.meet(enemies[slot].body, standing_height(enemies[slot]), slot);
    sight.meet(simulation.get_player().body, solid_height::player);
    return sight.pointed();
}

}
