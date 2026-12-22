#include "evo/picking.h"
#include "evo/application.h"
#include "evo/regions.h"

#include <kinetra/simulation/geometry.h>

#include <algorithm>

namespace evo {
using kinetra::Aabb;
using kinetra::SolidHeight;
using kinetra::Vec2;
namespace in_radii = solid_height::in_radii;

CreatureRise creature_rise(const Creature &creature, const WorldSettings &settings) {
    const float radius = settings.creature_radius * creature.body.size * scale_of(creature.body).width;
    const float step =
        solid_height::between_creatures * static_cast<float>(creature.id % solid_height::creature_steps);
    const auto up_to = [&](float share) { return SolidHeight{0, share * radius + step}; };
    return {
        .limb = up_to(in_radii::limb),
        .rim = up_to(in_radii::rim),
        .body = up_to(in_radii::body),
        .hollow = up_to(in_radii::hollow),
        .mark = up_to(in_radii::mark),
        .eye = up_to(in_radii::eye),
        .spark = up_to(in_radii::spark),
        .carried = {(in_radii::eye + in_radii::carried_above) * radius + step, in_radii::carried * radius}};
}

float tallest_solid(const WorldSettings &settings) {
    const float unit = settings.creature_radius;
    const float creature =
        (in_radii::eye + in_radii::carried_above + in_radii::carried) * size_range[1] * unit +
        solid_height::between_creatures * solid_height::creature_steps;
    return std::max({solid_height::gate, solid_height::share_of_rock * settings.rock_radius_max,
                     solid_height::share_of_food * settings.food_radius,
                     (in_radii::hut + in_radii::roof) * unit, in_radii::kiln * unit, creature});
}

Aabb visible_floor(const kinetra::SceneCamera &eye, float tallest) {
    if (eye.view().mode == kinetra::ViewMode::flat)
        return camera_view(eye.camera());
    const Aabb floor = floor_in_view(eye, tallest);
    const Vec2 reach{farthest_floor, farthest_floor};
    const Vec2 nearest = eye.camera().position - reach, farthest = eye.camera().position + reach;
    return {{std::max(floor.min.x, nearest.x), std::max(floor.min.y, nearest.y)},
            {std::min(floor.max.x, farthest.x), std::min(floor.max.y, farthest.y)}};
}

std::vector<GroundSolid> ground_solids(const World &world, TerrainLook &look, Aabb floor) {
    const auto &settings = world.settings();
    const float unit = settings.creature_radius;
    std::vector<GroundSolid> solids;
    const auto add = [&](GroundKind kind, Vec2 center, Vec2 half_extents, float top) {
        if (floor.expanded(half_extents).overlaps({center, center}))
            solids.push_back({kind, center, half_extents, {0, top}});
    };
    const auto add_rock = [&](const Neighbor &rock) {
        if (rock.radius > 0)
            add(GroundKind::rock, rock.position, {rock.radius, rock.radius},
                solid_height::share_of_rock * rock.radius);
    };
    const auto add_box = [&](GroundKind kind, const Aabb &box, float top) {
        add(kind, box.center(), box.half_extents(), top);
    };
    for (const auto &rock : world.rocks())
        add_rock(rock);
    if (const auto *terrain = world.open_terrain())
        look.each(*terrain, floor, [&](const OpenTile &tile) { add_rock(tile.rock); });
    if (!world.river())
        for (const auto &wall : world.walls())
            add_box(GroundKind::wall, wall, solid_height::wall);
    if (world.has_regions())
        for (const auto &wall : region_stone_walls(floor))
            add_box(GroundKind::wall, wall, solid_height::wall);
    if (const auto gate = world.rift_gate())
        add_box(GroundKind::gate, *gate, solid_height::gate);
    for (const auto piece : world.food())
        add(GroundKind::food, piece, {settings.food_radius, settings.food_radius},
            solid_height::share_of_food * settings.food_radius);
    for (const auto stone : world.stones())
        add(GroundKind::tool_stone, stone, footprint_in_radii::tool_stone * unit,
            in_radii::tool_stone * unit);
    for (const auto &piece : world.materials()) {
        const bool wood = piece.kind == Material::wood;
        add(wood ? GroundKind::wood : GroundKind::stone, piece.position,
            (wood ? footprint_in_radii::loose_wood : footprint_in_radii::loose_stone) * unit,
            (wood ? in_radii::loose_wood : in_radii::loose_stone) * unit);
    }
    return solids;
}

void stand(kinetra::SolidPicker &picker, const GroundSolid &solid) {
    if (solid.is_round())
        picker.circle(solid.center, solid.half_extents.x, solid.rise);
    else
        picker.box(solid.center, solid.half_extents, 0, solid.rise);
}

}
