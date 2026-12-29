#pragma once

#include "evo/application.h"
#include "evo/open_terrain.h"
#include "evo/settling.h"
#include "evo/world.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/solid_height.h>
#include <kinetra/view/solid_picker.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace evo {

namespace solid_height {
inline constexpr float wall = 0.5f, gate = 0.52f;
inline constexpr float share_of_rock = 0.2f, share_of_food = 1;

namespace in_radii {
inline constexpr float tool_stone = 0.28f, loose_wood = 0.3f, loose_stone = 0.32f;
inline constexpr float pile = 0.54f, hearth = 0.42f, flame = 0.9f, flame_core = 0.96f;
inline constexpr float hut = 1.6f, roof = 0.7f, kiln = 1.8f, kiln_mouth = 0.88f;
inline constexpr float mine = 1.12f, shaft = 1.2f, post = 0.5f, mine_beam = 0.3f;
inline constexpr float engine = 1.24f, engine_wheel = 0.76f, engine_hub = 0.86f;
inline constexpr float smoke_above = 0.5f, highest_smoke = 5.1f;
inline constexpr float cart = 0.63f, cart_wheel = 0.4f;
inline constexpr float store = 1.9f, store_roof_step = 0.32f, store_door = 0.82f;
inline constexpr float store_bar_base = 1.08f, store_bar = 0.46f;
inline constexpr float limb = 0.248f, rim = 0.504f, body = 0.848f, hollow = 0.924f, mark = 0.97f;
inline constexpr float spark = 1, eye_base = 0.84f, eye = 1.108f;
inline constexpr float carried_above = 0.25f, carried = 0.3f, load = 0.3f;
}

inline constexpr float lowest_creature_step = 0.001f, between_creatures = 0.004f;
inline constexpr std::uint32_t creature_steps = 16;
}

namespace footprint_in_radii {
inline constexpr kinetra::Vec2 tool_stone{.40f, .30f}, loose_wood{.50f, .16f}, loose_stone{.28f, .28f};
inline constexpr float hearth_ring = 1.1f, hearth_stone = .26f;
inline constexpr float flame = .80f, flame_core = .40f;
inline constexpr kinetra::Vec2 hut_walls{1.5f, 1.2f}, hut_roof{1.7f, .7f}, standing_roof{1.7f, 1.4f};
inline constexpr float roof_rise = .5f;
inline constexpr kinetra::Vec2 kiln{.9f, 1.1f}, mine{1.7f, 1.25f}, engine{.9f, .7f};
inline constexpr kinetra::Vec2 store{1.7f, 1.2f}, store_door{.36f, .42f}, store_bar{1.7f, .22f};
inline constexpr float store_roof = 2.05f, store_gable = 1.05f, store_bar_below = .36f;
inline constexpr float store_proud = .06f;
inline constexpr float cart_bed = .40f, wheel = .20f, wheels = .42f;
inline constexpr float spark_behind = .45f, spark = .22f, cart_behind = 1.7f, carried_above = 1.4f;
inline constexpr float spark_beside_brain = 1.2f, spark_base_beside_brain = .8f;
inline constexpr kinetra::Vec2 wedge{.65f, .22f}, carried{.65f, .24f};
inline constexpr float stone = .24f, stone_side = .3f;
inline constexpr float load_start = .3f, load_step = .6f, load_reach = .37f;
inline constexpr kinetra::Vec2 load_wood{.34f, .14f}, load_stone{.22f, .22f};
inline constexpr float hunter_ring = 1.4f, body_fill = .8f, hunter_hollow = .85f;
inline constexpr float limb = .24f, mark = .5f, eye = .28f, eye_ahead = .55f;
}

struct CreatureRise {
    kinetra::SolidHeight limb, rim, body, hollow, mark, eye, spark, carried, load;
    float top() const { return eye.top(); }
};
CreatureRise creature_rise(const Creature &creature, const WorldSettings &settings);

inline constexpr std::size_t spine_beads = 5;
std::array<kinetra::Vec2, spine_beads> body_spine(const Pose &pose, float core, float radius, float phase);

struct Limbs {
    std::array<kinetra::Vec2, 4> at{};
    std::size_t count{};
    const kinetra::Vec2 *begin() const { return at.data(); }
    const kinetra::Vec2 *end() const { return at.data() + count; }
};
Limbs limbs(const Pose &pose, float core, float radius, float phase);

struct Back {
    kinetra::Vec2 at, behind;
};
Back back_of(const std::array<kinetra::Vec2, spine_beads> &spine, float core, kinetra::Vec2 facing);

struct CreatureShape {
    Pose pose;
    float radius{}, core{};
    bool hunter{};
    std::array<kinetra::Vec2, spine_beads> spine{};
    Limbs limbs;
    Back back;
    CreatureRise rise;

    float outer() const { return radius * (hunter ? footprint_in_radii::hunter_ring : 1.f); }
    kinetra::Vec2 eye() const {
        return spine.front() + pose.facing * (radius * footprint_in_radii::eye_ahead);
    }
};
CreatureShape creature_shape(const Application &application, const Creature &creature);
void stand(kinetra::SolidPicker &picker, const CreatureShape &shape);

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
std::vector<GroundSolid> solids_from_above(const World &world, TerrainLook &look, kinetra::Aabb floor,
                                           float margin);
void stand(kinetra::SolidPicker &picker, const GroundSolid &solid);

std::optional<kinetra::Aabb> pile_box(const Camp &camp, const WorldSettings &settings);
float store_share(const Camp &camp, const StoreSettings &settings);
kinetra::Aabb store_box(kinetra::Vec2 center, const WorldSettings &settings);
std::optional<kinetra::Vec2> engine_center(const Camp &camp, const WorldSettings &settings);
kinetra::Vec2 cart_center(const Camp &camp, const WorldSettings &settings, int cart);

enum class PartKind : std::uint8_t {
    pile_wood,
    pile_stone,
    pile_metal,
    hearth,
    flame,
    flame_core,
    hut,
    roof,
    kiln,
    kiln_mouth,
    smoke,
    mine,
    shaft,
    beam,
    post,
    engine,
    engine_wheel,
    engine_hub,
    store,
    store_roof,
    store_door,
    store_empty,
    store_full,
    cart_bed,
    cart_wheel,
    spark,
    held_wedge,
    held_stone,
    load_wood,
    load_stone
};
struct CampPart {
    PartKind kind{PartKind::pile_wood};
    kinetra::Vec2 center, half_extents;
    kinetra::SolidHeight rise;
    bool is_round{}, working{}, is_gable{};
    float detail_radius{};
    std::size_t camp{};
    bool of_engine{};
    std::array<kinetra::Vec2, 3> gable() const {
        return {center - half_extents, center + kinetra::Vec2{half_extents.x, -half_extents.y},
                center + kinetra::Vec2{0, half_extents.y}};
    }
};
enum class CampLook : std::uint8_t { from_above, standing };
std::vector<CampPart> camp_parts(const World &world, CampLook look, float flicker = 1);
std::array<CampPart, 3> cart_parts(kinetra::Vec2 center, kinetra::Vec2 along, float unit);
void stand(kinetra::SolidPicker &picker, const CampPart &part);
struct MovedAside {
    kinetra::Vec2 carried;
    float spark{}, spark_base{};
};
std::vector<CampPart> belongings(const Creature &creature, const CreatureShape &shape, CampLook look,
                                 const MovedAside &aside = {});

template <class Solids> void each_solid(Solids &&solids, const CreatureShape &shape) {
    const auto layer = [&](float half, kinetra::SolidHeight rise) {
        if (shape.core <= 0)
            solids.disc(shape.spine.front(), half, rise);
        else
            for (std::size_t bead = 1; bead < shape.spine.size(); ++bead)
                solids.bar(shape.spine[bead - 1], shape.spine[bead], half, rise);
    };
    for (const auto limb : shape.limbs)
        solids.disc(limb, shape.radius * footprint_in_radii::limb, shape.rise.limb);
    layer(shape.outer(), shape.rise.rim);
    layer(shape.outer() * footprint_in_radii::body_fill, shape.rise.body);
    if (shape.hunter)
        layer(shape.radius * footprint_in_radii::hunter_hollow, shape.rise.hollow);
    solids.disc(shape.eye(), shape.radius * footprint_in_radii::eye, shape.rise.eye);
}

bool creatures_shown(const Application &application, const kinetra::SceneCamera &eye);
bool dots_shown(const Application &application, const kinetra::SceneCamera &eye);
bool bodies_shown(const Application &application, const kinetra::SceneCamera &eye);
kinetra::Vec3 dot_place(const Application &application, const Creature &creature);
bool lands_shown(const Application &application, const kinetra::SceneCamera &eye);
const Camp *camp_at(const Application &application, const kinetra::SceneCamera &eye, kinetra::Vec2 pixel);
std::optional<std::uint32_t> dot_at(const Application &application, const kinetra::SceneCamera &eye,
                                    kinetra::Vec2 pixel);
std::optional<std::uint32_t> creature_at(const Application &application, TerrainLook &look,
                                         const kinetra::SceneCamera &eye, kinetra::Vec2 pixel);
bool on_body(const Application &application, const kinetra::SceneCamera &eye, kinetra::Vec2 pixel,
             const Creature &creature);

struct BrainPlace {
    const Creature *creature{};
    float share{}, radius{}, height{};
    kinetra::Vec2 center, body, front;
    MovedAside aside;
    std::optional<kinetra::Aabb> carried, spark;

    kinetra::Aabb box() const {
        return {body - kinetra::Vec2{radius, height}, body + kinetra::Vec2{radius, height}};
    }
};
bool on_belongings(const Application &application, const kinetra::SceneCamera &eye, kinetra::Vec2 pixel,
                   const Creature &creature);
std::optional<BrainPlace> brain_place(const Application &application, const kinetra::SceneCamera &eye);
MovedAside moved_aside(const std::optional<BrainPlace> &brain, const Creature &creature);

std::optional<kinetra::Vec2> spot_in_window(const Application &application, const kinetra::SceneCamera &eye,
                                            std::uint32_t creature);

}
