#include "evo/zoom_levels.h"

#include "evo/inspection.h"

#include <kinetra/view/motion.h>
#include <kinetra/view/scene_camera.h>

#include <algorithm>
#include <stdexcept>

namespace evo {
namespace {
using kinetra::Vec2;

constexpr float least_closest_zoom = 120;
constexpr float closest_share = 0.6f, creature_share = 0.35f;
constexpr float camp_share = 0.9f, least_camp_zoom = 10;
constexpr float light_margin = 3;

float passed(float zoom, float from, float to) {
    return kinetra::smoothstep((zoom - from) / (to - from));
}

float shorter(Vec2 viewport) {
    return std::min(viewport.x, viewport.y);
}
}

std::string_view zoom_level_label(ZoomLevel level) {
    switch (level) {
    case ZoomLevel::world:
        return "WORLD";
    case ZoomLevel::region:
        return "REGION";
    case ZoomLevel::camp:
        return "CAMP";
    case ZoomLevel::creature:
        return "CREATURE";
    }
    throw std::invalid_argument("Unknown zoom level");
}

ZoomShares zoom_shares(float pixels_per_unit) {
    return {.territory = 1 - passed(pixels_per_unit, territory_whole_zoom, territory_gone_zoom),
            .creatures = passed(pixels_per_unit, creatures_gone_zoom, creatures_whole_zoom),
            .rays = passed(pixels_per_unit, rays_gone_zoom, rays_whole_zoom)};
}

float brain_share(float pixels_per_unit, float body_pixels) {
    return zoom_shares(pixels_per_unit).rays * passed(body_pixels, brain_gone_pixels, brain_whole_pixels);
}

float body_share(const WorldSettings &settings, float pixels_per_unit) {
    return passed(settings.creature_radius * pixels_per_unit, bodies_gone_pixels, bodies_whole_pixels);
}

CreatureShares creature_shares(const World &world, float pixels_per_unit) {
    if (!world.open_terrain())
        return {};
    const float shown = zoom_shares(pixels_per_unit).creatures,
                body = body_share(world.settings(), pixels_per_unit);
    return {.dot = shown * (1 - body), .body = shown * body};
}

float camp_light_reach(bool burns) {
    return burns ? fire_light_pixels : camp_light_pixels + light_margin;
}

float camp_light_share(const World &world, float pixels_per_unit) {
    if (!world.open_terrain())
        return 0;
    return std::max(zoom_shares(pixels_per_unit).territory,
                    1 - body_share(world.settings(), pixels_per_unit));
}

ZoomLevel zoom_level_at(float pixels_per_unit) {
    const auto shares = zoom_shares(pixels_per_unit);
    if (shares.territory >= 0.5f)
        return ZoomLevel::world;
    if (pixels_per_unit < region_ends_zoom)
        return ZoomLevel::region;
    return shares.rays >= 0.5f ? ZoomLevel::creature : ZoomLevel::camp;
}

float closest_zoom(const WorldSettings &settings, Vec2 viewport) {
    return std::max(least_closest_zoom, closest_share * shorter(viewport) / (2 * settings.creature_radius));
}

float camp_zoom(const WorldSettings &settings, Vec2 viewport) {
    return std::clamp(camp_share * shorter(viewport) / (2 * settings.fire_glow), least_camp_zoom,
                      rays_gone_zoom);
}

float creature_zoom(const WorldSettings &settings, const Creature &creature, Vec2 viewport) {
    const float closest = closest_zoom(settings, viewport);
    return std::clamp(creature_share * shorter(viewport) / (2 * body_radius(creature, settings)),
                      std::min(rays_whole_zoom, closest), closest);
}

kinetra::Aabb explored_land(const World &world) {
    auto land = world.bounds();
    for (const auto &camp : world.camps())
        land = land.merged({camp.center, camp.center});
    if (const auto *terrain = world.open_terrain())
        for (const auto cell : terrain->revealed())
            if (const auto *tile = terrain->at(kinetra::grid_cell_center(cell, OpenTerrain::tile_size));
                tile && tile->explored)
                land = land.merged(tile->area);
    return land;
}

std::vector<SenseRay> sense_rays(const World &world, const Creature &creature, Vec2 at, Vec2 facing) {
    const auto felt = brain_state(world, creature).felt;
    const float radius = body_radius(creature, world.settings());
    const float reach = world.settings().sense.radii * radius;
    std::vector<SenseRay> rays;
    constexpr float sector_angle = kinetra::radians(360.f / static_cast<float>(senses::sectors));
    for (std::size_t sector = 0; sector < senses::sectors; ++sector) {
        const auto direction = kinetra::rotated(facing, sector_angle * (static_cast<float>(sector) + 0.5f));
        const float neighbor = felt[senses::neighbors + sector], rock = felt[senses::obstacles + sector],
                    hunter = felt[senses::hunters + sector];
        const float nearest = std::max({neighbor, rock, hunter});
        const auto kind = nearest <= 0        ? SenseRayKind::nothing
                          : hunter == nearest ? SenseRayKind::hunter
                          : rock == nearest   ? SenseRayKind::rock
                                              : SenseRayKind::neighbor;
        rays.push_back({kind, at + direction * radius, at + direction * (radius + reach * (1 - nearest))});
    }
    if (const auto goal = world.goal_of(creature); goal && kinetra::distance(*goal, at) > radius)
        rays.push_back({SenseRayKind::goal, at + kinetra::normalized(*goal - at) * radius, *goal});
    return rays;
}

}
