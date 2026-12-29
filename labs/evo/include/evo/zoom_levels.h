#pragma once

#include "evo/world.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/camera.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace evo {

enum class ZoomLevel : std::uint8_t { world, region, camp, creature };
inline constexpr std::array zoom_levels{ZoomLevel::world, ZoomLevel::region, ZoomLevel::camp,
                                        ZoomLevel::creature};
std::string_view zoom_level_label(ZoomLevel level);

inline constexpr float creatures_gone_zoom = 2.5f, creatures_whole_zoom = 5;
inline constexpr float territory_whole_zoom = 2.5f, territory_gone_zoom = 6;
inline constexpr float region_zoom = 6, region_ends_zoom = 7.5f;
inline constexpr float rays_gone_zoom = 70, rays_whole_zoom = 140;

struct ZoomShares {
    float territory{}, creatures{1}, rays{};
};
inline constexpr float explained_share = 0.25f;
ZoomShares zoom_shares(float pixels_per_unit);

inline constexpr float brain_gone_pixels = 28, brain_whole_pixels = 44;
float brain_share(float pixels_per_unit, float body_pixels);

inline constexpr float dot_pixels = 3.5f, energy_dot_pixels = 2;
inline constexpr float bodies_gone_pixels = 3, bodies_whole_pixels = 4.5f;
float body_share(const WorldSettings &settings, float pixels_per_unit);
struct CreatureShares {
    float dot{}, body{1};
};
CreatureShares creature_shares(const World &world, float pixels_per_unit);

inline constexpr float camp_light_pixels = 2.5f, fire_light_pixels = 14;
float camp_light_reach(bool burns);
float camp_light_share(const World &world, float pixels_per_unit);
ZoomLevel zoom_level_at(float pixels_per_unit);

float closest_zoom(const WorldSettings &settings, kinetra::Vec2 viewport);
float camp_zoom(const WorldSettings &settings, kinetra::Vec2 viewport);
float creature_zoom(const WorldSettings &settings, const Creature &creature, kinetra::Vec2 viewport);

kinetra::Aabb explored_land(const World &world);

enum class SenseRayKind : std::uint8_t { nothing, neighbor, rock, hunter, goal, call };
struct SenseRay {
    SenseRayKind kind{};
    kinetra::Vec2 from, to;
};
std::vector<SenseRay> sense_rays(const World &world, const Creature &creature, kinetra::Vec2 at,
                                 kinetra::Vec2 facing);

}
