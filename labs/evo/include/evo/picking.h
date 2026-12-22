#pragma once

#include "evo/open_terrain.h"
#include "evo/settling.h"
#include "evo/world.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/solid_height.h>
#include <kinetra/view/solid_picker.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace evo {

namespace solid_height {
inline constexpr float wall = 0.7f, gate = 0.72f;
inline constexpr float share_of_rock = 0.3f, share_of_food = 1;

namespace in_radii {
inline constexpr float tool_stone = 0.28f, loose_wood = 0.3f, loose_stone = 0.32f;
inline constexpr float pile = 0.5f, hearth = 0.4f, flame = 0.9f, flame_core = 1;
inline constexpr float hut = 1.6f, roof = 0.7f, kiln = 1.8f, kiln_mouth = 0.9f;
inline constexpr float mine = 1.1f, mine_beam = 0.3f, engine = 1.2f, engine_wheel = 0.76f;
inline constexpr float cart = 0.6f, cart_wheel = 0.4f;
inline constexpr float limb = 0.25f, rim = 0.5f, body = 0.9f, hollow = 1, mark = 1.05f, eye = 1.15f;
inline constexpr float spark = 0.6f, carried_above = 0.25f, carried = 0.3f;
}

inline constexpr float between_creatures = 0.004f;
inline constexpr std::uint32_t creature_steps = 16;
}

namespace footprint_in_radii {
inline constexpr kinetra::Vec2 tool_stone{.40f, .30f}, loose_wood{.50f, .16f}, loose_stone{.28f, .28f};
}

struct CreatureRise {
    kinetra::SolidHeight limb, rim, body, hollow, mark, eye, spark, carried;
    float top() const { return eye.top(); }
};
CreatureRise creature_rise(const Creature &creature, const WorldSettings &settings);
float tallest_solid(const WorldSettings &settings);

inline constexpr float farthest_floor = 1000;
kinetra::Aabb visible_floor(const kinetra::SceneCamera &eye, float tallest = 0);

enum class GroundKind : std::uint8_t { rock, wall, gate, food, tool_stone, wood, stone };
struct GroundSolid {
    GroundKind kind{GroundKind::rock};
    kinetra::Vec2 center, half_extents;
    kinetra::SolidHeight rise;
    bool is_round() const { return kind == GroundKind::rock || kind == GroundKind::food; }
};
std::vector<GroundSolid> ground_solids(const World &world, TerrainLook &look, kinetra::Aabb floor);
void stand(kinetra::SolidPicker &picker, const GroundSolid &solid);

}
