#include "evo/presentation/births_deaths.h"

#include "evo/overlays.h"
#include "evo/relations.h"

#include <kinetra/simulation/fingerprint.h>
#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>

namespace evo {
namespace look = births_deaths_look;
using kinetra::Aabb;
using kinetra::Vec2;

LifeEnd life_end(Cause cause) {
    switch (cause) {
    case Cause::starved:
        return LifeEnd::starved;
    case Cause::aged:
        return LifeEnd::aged;
    case Cause::caught:
        return LifeEnd::caught;
    case Cause::left:
        break;
    }
    return LifeEnd::alive;
}

std::string_view body_card(Cause cause, bool eaten_empty) {
    switch (cause) {
    case Cause::starved:
        return eaten_empty ? "evo.object.empty_body_starved" : "evo.object.body_starved";
    case Cause::aged:
        return eaten_empty ? "evo.object.empty_body_aged" : "evo.object.body_aged";
    case Cause::caught:
    case Cause::left:
        break;
    }
    return eaten_empty ? "evo.object.empty_body_caught" : "evo.object.body_caught";
}

namespace {
struct ScreenAxes {
    Vec2 right{1, 0}, up{0, 1};
    float stretch{1};
};

ScreenAxes screen_axes(const kinetra::SceneView &view) {
    if (view.mode == kinetra::ViewMode::flat)
        return {};
    const kinetra::Rotation turn{view.turn}, tilt{view.tilt};
    const Vec2 right{turn.cosine, turn.sine};
    return {right, kinetra::perpendicular(right),
            std::min(look::most_stretch, 1 / std::max(tilt.cosine, 1 / look::most_stretch))};
}

float pixels_per_unit(const kinetra::SceneCamera &eye, Vec2 at) {
    return eye.view().mode == kinetra::ViewMode::flat ? eye.camera().pixels_per_unit
                                                      : eye.pixels_per_unit(kinetra::at_height(at, 0));
}
}

std::vector<FallenBody> fallen_bodies(const Application &application, const kinetra::SceneCamera &eye,
                                      Aabb floor) {
    const auto &settings = application.world().settings();
    const auto axes = screen_axes(eye.view());
    std::vector<FallenBody> bodies;
    for (const auto &carcass : application.bodies()) {
        const float strength = look::strength(carcass.laid > 0 ? carcass.left / carcass.laid : 0);
        const float pixels = pixels_per_unit(eye, carcass.position);
        const float radius =
            settings.creature_radius * carcass.body.size * application.births_deaths().shown_grown(carcass);
        const float across = 2 * radius * pixels;
        if (!(across >= look::drawn_from_pixels))
            continue;
        const auto scale = scale_of(carcass.body);
        FallenBody body{.carcass = carcass,
                        .radius = radius,
                        .along = carcass.facing,
                        .side = kinetra::perpendicular(carcass.facing),
                        .half_length = look::half_length * radius * scale.length,
                        .half_width = look::half_width * radius * scale.width,
                        .strength = strength,
                        .eaten_empty = carcass.left <= 0,
                        .detailed = across >= look::detailed_from_pixels,
                        .mark = {}};
        const float longest = std::max(body.half_length, body.half_width);
        float reach = longest + look::leg_length * radius;
        if (across >= look::marked_from_pixels) {
            const float half = std::max(look::mark_half * radius, look::least_mark_pixels / (2 * pixels));
            const Vec2 up = axes.up * (half * axes.stretch);
            const float away = longest + (look::mark_above * radius + half) * axes.stretch;
            body.mark = CauseMark{
                .center = carcass.position + axes.up * away,
                .right = axes.right * half,
                .up = up,
                .width = std::max(look::mark_width * radius, look::least_mark_width_pixels / pixels)};
            reach = std::max(reach, away + half * axes.stretch);
        }
        if (floor.expanded({reach, reach}).overlaps({carcass.position, carcass.position}))
            bodies.push_back(body);
    }
    return bodies;
}

namespace {
bool links_kin(const Application &application, const Creature &child, std::uint32_t parent) {
    const auto *followed = application.lab() ? application.inspected() : nullptr;
    return application.sees(SeeLayer::bonds) ||
           (followed && (followed->id == child.id || followed->id == parent));
}
}

std::vector<YoungChild> young_children(const Application &application, Aabb floor) {
    const auto &world = application.world();
    std::vector<YoungChild> children;
    for (const auto &creature : world.creatures()) {
        if (youth_of(creature, world.settings()) >= 1)
            continue;
        const auto at = application.drawn(creature).position;
        YoungChild child{.at = at, .parents = {}, .tribe = creature.tribe, .ring = {}};
        Aabb all{at, at};
        for (const auto id : parents_of(creature)) {
            const auto *parent = creature_with(world.creatures(), id);
            if (!parent)
                continue;
            const auto from = application.drawn(*parent).position;
            child.parents.push_back({from, links_kin(application, creature, id)});
            all = {{std::min(all.min.x, from.x), std::min(all.min.y, from.y)},
                   {std::max(all.max.x, from.x), std::max(all.max.y, from.y)}};
        }
        if (creature.age < look::ring_seconds)
            child.ring = 1 - creature.age / look::ring_seconds;
        if (floor.expanded({look::ring_radius, look::ring_radius}).overlaps(all))
            children.push_back(child);
    }
    return children;
}

std::vector<Blade> grass_blades(const World &world, const kinetra::SceneCamera &eye, Aabb floor) {
    const float cell = world.settings().ground.cell;
    const auto grid = richness_grid(world, floor.expanded({cell, cell}), cell);
    if (!grid)
        return {};
    const auto &settings = world.settings();
    const auto land = world.open_terrain() ? floor : world.bounds();
    const auto visible = floor.expanded({look::blade_length, look::blade_length});
    const auto axes = screen_axes(eye.view());
    std::vector<Blade> blades;
    for (std::size_t index = 0; index < grid->size(); ++index) {
        const auto center = grid->center(grid->cell(index));
        const float own = world.has_regions() ? ground_place(settings.ground, center).richness : 1;
        const float above = grid->values()[index] - std::max(1.f, own);
        const float pixels = above > 0 ? pixels_per_unit(eye, center) : 0;
        if (look::blade_length * pixels < look::shortest_blade_pixels)
            continue;
        const float share = std::min(1.f, above / (look::richest - 1));
        const int count = static_cast<int>(share * static_cast<float>(look::most_blades) + 0.999f);
        kinetra::Fingerprint of_cell;
        of_cell.add(center);
        std::mt19937 random(static_cast<std::uint32_t>(of_cell.value()));
        for (int blade = 0; blade < count; ++blade) {
            const float along = kinetra::uniform_signed_unit(random),
                        across = kinetra::uniform_signed_unit(random),
                        leaning = kinetra::uniform_signed_unit(random);
            const Vec2 at = center + Vec2{along, across} * (cell / 2);
            if (!visible.overlaps({at, at}) || !land.overlaps({at, at}))
                continue;
            const auto lean = axes.right * (leaning * look::blade_lean);
            blades.push_back({at, at + (axes.up + lean) * look::blade_length,
                              std::max(look::blade_width, look::least_blade_pixels / pixels)});
        }
    }
    return blades;
}

}
