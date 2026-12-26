#include "dotio/picking.h"
#include "dotio/application.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/view/solid_picker.h>
#include <kinetra/view/ui/layout.h>

#include <algorithm>
#include <vector>

namespace dotio {
using namespace kinetra;
namespace {
constexpr float sight_radius = 0.02f;

class StandingBodies {
  public:
    void stand(const Body &body, float top, std::optional<std::size_t> enemy = std::nullopt) {
        const Vec2 center = to_world(body.position);
        if (body.shape == Shape::circle)
            drawn_.circle(center, world_length(body.radius), {0, top});
        else
            drawn_.box(center, Vec2{world_length(body.half_extents.x), world_length(body.half_extents.y)}, 0,
                       {0, top});
        standing_.push_back({enemy, body, top});
    }

    std::optional<Pointed> nearest(const SceneCamera &eye, Vec2 pixel) const {
        const auto seen = drawn_.nearest(eye, pixel);
        if (!seen)
            return std::nullopt;
        const auto &solid = standing_[*seen];
        const Vec2 at =
            place_met(solid.body, from_world(eye.ground(pixel, solid.top)), from_world(eye.ground(pixel)));
        return Pointed{solid.enemy, to_world(at), to_world(at)};
    }

  private:
    struct Standing {
        std::optional<std::size_t> enemy;
        Body body;
        float top;
    };

    static Vec2 place_met(Body solid, Vec2 from, Vec2 to) {
        Body tip;
        tip.radius = sight_radius;
        tip.position = from;
        tip.velocity = to - from;
        solid.velocity = {};
        solid.angular_velocity = 0;
        const auto met = time_of_impact(tip, solid, 1);
        return met ? lerp(from, to, met->time) : from;
    }

    SolidPicker drawn_;
    std::vector<Standing> standing_;
};

void stand_walls(StandingBodies &bodies, const Simulation &simulation, const SceneCamera &eye, Vec2 pixel) {
    const Vec2 from = from_world(eye.ground(pixel, solid_height::wall)), to = from_world(eye.ground(pixel));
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
            bodies.stand(wall, solid_height::wall);
        }
}
}

float standing_height(const Enemy &enemy) {
    if (enemy.is<Hunt>())
        return solid_height::hunter;
    return solid_height::enemy + solid_height::between_states * float(enemy.states().index());
}

Aabb visible_floor(const SceneCamera &eye, float tallest) {
    const Aabb floor = floor_in_view(eye, tallest);
    const Vec2 reach{farthest_floor, farthest_floor};
    const Vec2 nearest = eye.camera().position - reach, farthest = eye.camera().position + reach;
    return {{std::max(floor.min.x, nearest.x), std::max(floor.min.y, nearest.y)},
            {std::min(floor.max.x, farthest.x), std::min(floor.max.y, farthest.y)}};
}

Pointed pointed_at(Simulation &simulation, const SceneCamera &eye, Vec2 pixel) {
    const Vec2 floor = eye.ground(pixel);
    if (eye.view().mode == ViewMode::flat)
        return {std::nullopt, floor, floor};
    const Pointed open{std::nullopt, floor, eye.ground(pixel, solid_height::enemy)};
    if (!ui::Rect{{}, eye.camera().viewport}.contains(pixel))
        return open;
    StandingBodies bodies;
    stand_walls(bodies, simulation, eye, pixel);
    for (const auto &crate : simulation.get_objects())
        bodies.stand(crate.body, solid_height::crate);
    auto &enemies = simulation.get_enemies();
    for (std::size_t slot = 0; slot < enemies.get_size(); ++slot)
        if (enemies[slot].is_active)
            bodies.stand(enemies[slot].body, standing_height(enemies[slot]), slot);
    bodies.stand(simulation.get_player().body, solid_height::player);
    return bodies.nearest(eye, pixel).value_or(open);
}

}
