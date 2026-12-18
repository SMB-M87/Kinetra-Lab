#include "evo/presentation/presentation.h"
#include "evo/configuration.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/settings.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace evo {
namespace {
using kinetra::Color;
using kinetra::Runtime;
using kinetra::Vec2;

constexpr float brain_width = 250, brain_row = 13, brain_top = 150, brain_pad = 12, brain_header = 76,
                brain_node = 9;
/// The names of the outputs under their squares, and the line under the name field while a
/// name is typed.
constexpr std::array<std::string_view, output_count> action_names{"FWD", "LEFT", "CALL"};
constexpr std::string_view naming_keys = "ENTER SAVE   ESC CANCEL";
/// Where a selected creature's name is drawn, in screen pixels from its center.
constexpr Vec2 name_offset{8, -20};
/// The ring around each listener of a selected caller and its arrow, in body radii.
constexpr float listener_ring = 1.65f, listener_arrow = 2.5f;

constexpr Color background{0.02f, 0.03f, 0.04f}, border{0.25f, 0.30f, 0.22f},
    floor_color{0.07f, 0.11f, 0.08f}, rock_color{0.30f, 0.31f, 0.34f}, food_color{0.45f, 0.85f, 0.30f},
    eye_color{0.96f, 0.97f, 0.92f}, selection_color{1, 1, 1}, range_color{0.45f, 0.55f, 0.70f},
    graph_color{0.40f, 0.75f, 0.95f}, hunter_core{0.06f, 0.02f, 0.03f}, call_color{0.80f, 0.95f, 1.00f},
    rift_color{0.78f, 0.54f, 0.99f}, rift_floor{0.19f, 0.10f, 0.25f}, stone_color{0.94f, 0.71f, 0.36f},
    wedge_color{1.f, 0.92f, 0.57f}, patch_color{0.11f, 0.20f, 0.11f}, wood_color{0.66f, 0.44f, 0.24f},
    cobble_color{0.72f, 0.74f, 0.78f}, camp_floor{0.13f, 0.12f, 0.09f}, glow_floor{0.20f, 0.13f, 0.06f},
    flame_color{1.00f, 0.55f, 0.10f}, flame_core{1.00f, 0.90f, 0.45f}, soil_color{0.21f, 0.15f, 0.08f},
    sprout_color{0.55f, 0.78f, 0.30f}, hut_wall{0.56f, 0.38f, 0.20f}, hut_roof{0.36f, 0.22f, 0.11f},
    wheel_color{0.20f, 0.15f, 0.10f}, smoke_floor{0.11f, 0.11f, 0.12f}, smoke_color{0.52f, 0.52f, 0.56f},
    brick_color{0.62f, 0.26f, 0.17f}, metal_color{0.66f, 0.72f, 0.80f}, drought_color{0.86f, 0.74f, 0.42f};
/// A calling creature's circle, in body radii: this far out when barely calling, and this
/// much farther at full loudness.
constexpr float call_circle = 1.6f, call_spread = 1.6f;
/// A hunter is a ring in its own color around a dark core, a grazer a full disc: the
/// ring's outer and the core's radius, in body radii.
constexpr float hunter_ring = 1.4f, hunter_hollow = 0.85f;
/// A body's own color fills it within this share of its outer edge; the rim beyond is its
/// tribe's color. Its pattern is a dark mark in the middle, of this many body radii at a
/// pattern of 1 and this brightness against its color.
constexpr float body_fill = 0.8f, mark_radius = 0.5f, mark_brightness = 0.35f;
/// A round body walks on four legs and a long one swims with two fins, each a circle of this
/// many body radii in its rim's color at this brightness. Legs stand this far out and swing
/// this far forward and back by the gait (Application::gait_phase()); a long body's tail swings
/// sideways this many radii (body_spine()).
constexpr float limb_radius = 0.24f, limb_shade = 0.55f, leg_reach = 0.4f, tail_swing = 0.6f;
/// A body leaning fully into its turn (Pose::lean) shifts its body this many radii toward the
/// inside over its limbs; a tail at a full swing (Pose::swing) bends this many radii to the
/// outside of the turn, behind it (body_spine()).
constexpr float lean_shift = 0.3f, tail_bend = 0.8f;
/// The population graph at the bottom right: its size and its distance from the corner.
constexpr float history_width = 300, history_height = 48, history_pad = 10;
/// A trail's width in body radii, and its brightness against the tribe's color.
constexpr float trail_width = 0.5f, trail_brightness = 0.45f;

/// The tribes' colors: the default theme's categories (#629), so a creature's rim, its camp and
/// its row in the census panel share one color, and Evo keeps no palette of its own.
constexpr auto tribe_colors = kinetra::ui::default_theme().colors.categories;

Color scaled(Color color, float share) {
    return {color.r * share, color.g * share, color.b * share, color.a};
}

/// `from` moved toward `to` by `share`, from 0 to 1, keeping the alpha of `from`: Kinetra's
/// lerp on the channels two at a time.
Color mixed(Color from, Color to, float share) {
    const auto red_green = kinetra::lerp({from.r, from.g}, {to.r, to.g}, share);
    const auto blue = kinetra::lerp({from.b, from.a}, {to.b, from.a}, share);
    return {red_green.x, red_green.y, blue.x, from.a};
}

/// By night (World::night(), #1048): the nights alternate, as the user asked, between a
/// moonlit night (their mockup A) and a dark one (B). The floor of a world of pieces at this
/// share of its daylight; outside a fire's light grazers and food at the unlit share of their
/// colors, so the family by the fire stands out; a hunter keeps its colors, ringed in red.
constexpr float moonlit_floor = 0.7f, moonlit_unlit = 0.5f, dark_floor = 0.3f, dark_unlit = 0.22f;
/// A moonlit floor takes this share of the moon's silver, so it reads as moonlight beside a dark night.
constexpr Color moon_silver{0.30f, 0.34f, 0.42f};
constexpr float moon_share = 0.3f;
constexpr Color hunter_by_night{0.95f, 0.25f, 0.20f};
constexpr Color clock_by_night{0.95f, 0.75f, 0.35f};
/// The fire by night is cosier than by day: its light a little brighter, and two rings of
/// warmer ground toward the hearth that flicker with its flame.
constexpr float glow_by_night = 1.4f;
constexpr Color warm_glow{0.34f, 0.17f, 0.05f}, hearth_glow{0.48f, 0.24f, 0.06f};

/// `color` as a thing at `point` shows by night: dimmed outside a fire's light, more on a
/// dark night than on a moonlit one.
Color by_night(const World &world, Vec2 point, Color color) {
    const auto clock = world.night_clock();
    if (!clock || !clock->night || world.lit(point))
        return color;
    return scaled(color, clock->moonlit ? moonlit_unlit : dark_unlit);
}

/// Under the flow ecology (#653): ground paler where its soil is poor, greener where plants
/// grow, and the whole floor dimmer by night down to this share of its daylight.
constexpr Color poor_soil{0.17f, 0.15f, 0.10f}, plant_color{0.10f, 0.34f, 0.09f};
constexpr float night_share = 0.45f;

/// A straight line between two screen points, `width` screen pixels wide.
void screen_line(Runtime &runtime, Vec2 from, Vec2 to, float width, Color color) {
    const auto &camera = runtime.camera;
    runtime.renderer().line(camera.screen_to_world(from), camera.screen_to_world(to),
                            width / camera.pixels_per_unit, color);
}

/// How draw_camps() lays out a camp's pieces, in a creature's radius: as explain_screen()
/// registers them.
namespace parts {
/// The rows of the pile show at most this many pieces each.
constexpr int shown = 12;
/// The hearth's stones lie on a ring this far from the camp's center, each this wide.
constexpr float hearth_ring = 1.1f, hearth_stone = .26f;
/// A fire's outer flame.
constexpr float flame = .80f;
/// A hut's walls and its roof, as half sizes, and how far the roof stands above the walls.
constexpr Vec2 hut_walls{1.5f, 1.2f}, hut_roof{1.7f, .7f};
constexpr float roof_rise = .5f;
/// A kiln's brick stack, a mine's entrance and an engine's body with its flywheel, as half sizes.
constexpr Vec2 kiln{.9f, 1.1f}, mine{1.7f, 1.25f}, engine{.9f, .7f};
/// A cart's bed, its wheels and how far they stand to either side of it: it reaches
/// `wheels + wheel` from its center.
constexpr float cart_bed = .40f, wheel = .20f, wheels = .42f;
/// On a creature: the spark and the cart, behind its back, and what it carries, above it.
constexpr float spark_behind = .45f, spark = .22f, cart_behind = 1.7f, carried_above = 1.4f;
/// A wedge, as a half size, and the carried stones: their radius and how far each lies to the
/// side. The box of `carried` covers either.
constexpr Vec2 wedge{.65f, .22f}, carried{.65f, .24f};
constexpr float stone = .24f, stone_side = .3f;
/// A load: its first piece lies `load_start` left of the middle, each next one `load_step`
/// farther right; a piece of wood and of stone as half sizes. A capsule of `load_reach` around
/// the row covers a piece's corners.
constexpr float load_start = .3f, load_step = .6f, load_reach = .37f;
constexpr Vec2 load_wood{.34f, .14f}, load_stone{.22f, .22f};
/// Loose material on the ground, as half sizes.
constexpr Vec2 loose_wood{.50f, .16f}, loose_stone{.28f, .28f};
} // namespace parts

void draw_carried(Runtime &runtime, const Creature &creature, Vec2 drawn_at, float radius) {
    const auto materials = creature.crafting.materials;
    if (materials == Materials::empty)
        return;
    const auto at = drawn_at + Vec2{0, parts::carried_above * radius};
    auto &renderer = runtime.renderer();
    if (materials == Materials::wedge) {
        renderer.box(at, parts::wedge * radius, 0, wedge_color);
        return;
    }
    renderer.circle(at - Vec2{parts::stone_side * radius, 0}, parts::stone * radius, stone_color);
    if (materials == Materials::two_stones)
        renderer.circle(at + Vec2{parts::stone_side * radius, 0}, parts::stone * radius, stone_color);
}

/// The wood and stone a settling creature carries, above its body.
void draw_load(Runtime &runtime, const Creature &creature, Vec2 drawn_at, float radius) {
    auto &renderer = runtime.renderer();
    auto at = drawn_at + Vec2{-parts::load_start * radius, parts::carried_above * radius};
    for (const auto kind : {Material::wood, Material::stone})
        for (int piece = 0; piece < creature.carried[static_cast<std::size_t>(kind)]; ++piece) {
            if (kind == Material::wood)
                renderer.box(at, parts::load_wood * radius, 0, wood_color);
            else
                renderer.box(at, parts::load_stone * radius, 0, cobble_color);
            at.x += parts::load_step * radius;
        }
}

/// The ground of the camps, below everything that lies or walks on it: the smoke of a kiln
/// that works as gray ground inside a gray ring (under flow only the ring: the plant layer
/// shows what the smoke does), the light of a fire as warmer ground over it, and the camp as
/// trodden ground with a ring in its tribe's color.
void draw_camp_grounds(Runtime &runtime, const World &world) {
    auto &renderer = runtime.renderer();
    const auto &settings = world.settings();
    for (const auto &camp : world.camps())
        if (camp.kiln && camp.kiln->working) {
            if (!world.plants())
                renderer.circle(camp.kiln->center, settings.smoke_reach, smoke_floor);
            kinetra::draw_debug_circle(runtime, camp.kiln->center, settings.smoke_reach, smoke_color);
        }
    for (const auto &camp : world.camps()) {
        if (!camp.fire)
            continue;
        if (!world.night()) {
            renderer.circle(camp.center, settings.fire_glow, glow_floor);
            continue;
        }
        const float flame = flame_flicker(world.ticks(), runtime.theme().motion.flashes);
        renderer.circle(camp.center, settings.fire_glow, scaled(glow_floor, glow_by_night));
        renderer.circle(camp.center, settings.fire_glow * 0.66f, scaled(warm_glow, flame));
        renderer.circle(camp.center, settings.fire_glow * 0.4f, scaled(hearth_glow, flame));
    }
    for (const auto &camp : world.camps()) {
        renderer.circle(camp.center, settings.camp_radius, camp_floor);
        kinetra::draw_debug_circle(runtime, camp.center, settings.camp_radius, tribe_color(camp.tribe));
        // The shelter of a hut is trodden ground like the camp's; a field is tilled soil
        // inside its fence, with a sprout for each seed that waits.
        for (std::size_t hut = 0; hut < camp.hut_count; ++hut)
            renderer.circle(camp.huts[hut], settings.hut_shelter, camp_floor);
        if (!camp.field)
            continue;
        renderer.circle(camp.field->center, settings.field_radius, soil_color);
        kinetra::draw_debug_circle(runtime, camp.field->center, settings.field_radius, wood_color);
        for (int seed = 0; seed < camp.field->seeds; ++seed)
            renderer.circle(camp.field->center + Vec2{(static_cast<float>(seed) -
                                                       .5f * static_cast<float>(camp.field->seeds - 1)) *
                                                          .5f * settings.creature_radius,
                                                      -.7f * settings.field_radius},
                            .12f * settings.creature_radius, sprout_color);
    }
}

/// The corner the rows of a camp's pile start from.
Vec2 pile_corner(const Camp &camp, const WorldSettings &settings) {
    return camp.center + Vec2{-settings.camp_radius * .8f, -settings.camp_radius * .55f};
}

/// The pieces a row of the pile shows, by its offset from pile_corner() in a creature's radius:
/// wood above stone, metal on top.
struct PileRow {
    float rise, step;
    Vec2 half;
    Color color;
};
constexpr std::array<PileRow, 3> pile_rows{{{.32f, .28f, {.10f, .26f}, wood_color},
                                            {-.30f, .44f, {.18f, .18f}, cobble_color},
                                            {.95f, .44f, {.20f, .12f}, metal_color}}};

/// How many pieces each row of the pile shows: wood, stone and metal.
std::array<int, 3> pile_counts(const Camp &camp) {
    return {std::min(parts::shown, camp.stock[0]), std::min(parts::shown, camp.stock[1]),
            std::min(parts::shown, camp.metal)};
}

/// The box the pile covers; none while it is empty.
std::optional<kinetra::Aabb> pile_box(const Camp &camp, const WorldSettings &settings) {
    const float unit = settings.creature_radius;
    const auto corner = pile_corner(camp, settings);
    const auto counts = pile_counts(camp);
    std::optional<kinetra::Aabb> box;
    for (std::size_t row = 0; row < pile_rows.size(); ++row) {
        if (counts[row] == 0)
            continue;
        const auto &shape = pile_rows[row];
        const Vec2 first = corner + Vec2{0, shape.rise * unit};
        const Vec2 last = first + Vec2{static_cast<float>(counts[row] - 1) * shape.step * unit, 0};
        const kinetra::Aabb covered{first - shape.half * unit, last + shape.half * unit};
        box = box ? kinetra::Aabb{{std::min(box->min.x, covered.min.x), std::min(box->min.y, covered.min.y)},
                                  {std::max(box->max.x, covered.max.x), std::max(box->max.y, covered.max.y)}}
                  : covered;
    }
    return box;
}

/// Where a camp's engine stands, by its field; none without both.
std::optional<Vec2> engine_center(const Camp &camp, const WorldSettings &settings) {
    if (!camp.engine || !camp.field)
        return std::nullopt;
    return camp.field->center + Vec2{0, .75f * settings.field_radius};
}

/// Where the `cart`th waiting cart of a camp stands.
Vec2 cart_center(const Camp &camp, const WorldSettings &settings, int cart) {
    return camp.center +
           Vec2{settings.camp_radius * .6f, settings.camp_radius * (.55f - .5f * static_cast<float>(cart))};
}

/// The back of a creature's spine and the way out behind it, where its spark and cart are.
struct Back {
    Vec2 at, behind;
};
Back back_of(const std::array<Vec2, spine_beads> &spine, float core, Vec2 facing) {
    const auto tail = kinetra::normalized(spine.back() - spine[spine.size() - 2]);
    return {spine.back(), core > 0 && tail != Vec2{} ? tail : -facing};
}

/// A cart: its bed with a wheel on either side of `along`, the way it rolls.
void draw_cart(Runtime &runtime, Vec2 center, Vec2 along, float unit) {
    auto &renderer = runtime.renderer();
    const auto side = kinetra::perpendicular(along) * (parts::wheels * unit);
    renderer.circle(center, parts::cart_bed * unit, wood_color);
    renderer.circle(center + side, parts::wheel * unit, wheel_color);
    renderer.circle(center - side, parts::wheel * unit, wheel_color);
}

/// A kiln at `center`: a brick stack with a mouth that glows while it works, under puffs of
/// smoke that rise in turn with the world's ticks.
void draw_kiln(Runtime &runtime, Vec2 center, bool working, std::uint64_t ticks, float unit) {
    auto &renderer = runtime.renderer();
    renderer.box(center, parts::kiln * unit, 0, brick_color);
    renderer.circle(center + Vec2{0, -.5f * unit}, .45f * unit, working ? flame_color : wheel_color);
    if (!working)
        return;
    // Three puffs, each a third of a second higher than the one below it.
    const auto phase = static_cast<float>((ticks / 20) % 3);
    for (int puff = 0; puff < 3; ++puff) {
        const float height = 1.6f + .9f * static_cast<float>(puff) + .3f * phase;
        renderer.circle(center + Vec2{.25f * static_cast<float>(puff), height} * unit,
                        (.38f + .14f * static_cast<float>(puff)) * unit, smoke_color);
    }
}

/// An engine at `center`: a metal body on a flywheel, with a puff above it while it runs.
void draw_engine(Runtime &runtime, Vec2 center, bool running, std::uint64_t ticks, float unit) {
    auto &renderer = runtime.renderer();
    renderer.box(center, Vec2{.9f, .6f} * unit, 0, metal_color);
    renderer.circle(center + Vec2{-.4f, -.3f} * unit, .38f * unit, wheel_color);
    renderer.circle(center + Vec2{-.4f, -.3f} * unit, .14f * unit, metal_color);
    if (running)
        renderer.circle(center + Vec2{.5f, 1.f + .3f * static_cast<float>((ticks / 20) % 2)} * unit,
                        .28f * unit, smoke_color);
}

/// A timber entrance with a dark shaft. The crossbeam dims when the vein runs out.
void draw_mine(Runtime &runtime, const Mine &mine, float unit) {
    auto &renderer = runtime.renderer();
    renderer.box(mine.center, parts::mine * unit, 0, rock_color);
    renderer.box(mine.center, Vec2{1.2f, .85f} * unit, 0, background);
    renderer.box(mine.center + Vec2{0, .85f} * unit, Vec2{1.45f, .25f} * unit, 0,
                 mine.remaining > 0 ? wood_color : wheel_color);
    for (const float side : {-1.f, 1.f})
        renderer.box(mine.center + Vec2{side * 1.25f, -.15f} * unit, Vec2{.18f, .8f} * unit, 0, wood_color);
}

/// What stands in a camp: its pile, a row of wood above a row of stone and below one of
/// metal, its hearth as a ring of stones, its fire, which flickers with the world's ticks
/// (flame_flicker(), steady under calm mode), its
/// huts, its kiln, the engine by its field and its waiting carts.
void draw_camps(Runtime &runtime, const World &world) {
    auto &renderer = runtime.renderer();
    const auto &settings = world.settings();
    const float unit = settings.creature_radius;
    constexpr int hearth_stones = 8;
    constexpr std::array<Vec2, hearth_stones> around{{{1, 0},
                                                      {.707f, .707f},
                                                      {0, 1},
                                                      {-.707f, .707f},
                                                      {-1, 0},
                                                      {-.707f, -.707f},
                                                      {0, -1},
                                                      {.707f, -.707f}}};
    for (const auto &camp : world.camps()) {
        const auto corner = pile_corner(camp, settings);
        const auto counts = pile_counts(camp);
        for (std::size_t row = 0; row < pile_rows.size(); ++row) {
            const auto &shape = pile_rows[row];
            for (int at = 0; at < counts[row]; ++at)
                renderer.box(corner + Vec2{static_cast<float>(at) * shape.step, shape.rise} * unit,
                             shape.half * unit, 0, shape.color);
        }
        if (camp.hearth)
            for (const auto direction : around)
                renderer.circle(camp.center + direction * (parts::hearth_ring * unit),
                                parts::hearth_stone * unit, cobble_color);
        if (camp.fire) {
            const float flicker = flame_flicker(world.ticks(), runtime.theme().motion.flashes);
            renderer.circle(camp.center, parts::flame * unit * flicker, flame_color);
            renderer.circle(camp.center, .40f * unit * flicker, flame_core);
        }
        for (std::size_t hut = 0; hut < camp.hut_count; ++hut) {
            renderer.box(camp.huts[hut], parts::hut_walls * unit, 0, hut_wall);
            renderer.box(camp.huts[hut] + Vec2{0, parts::roof_rise * unit}, parts::hut_roof * unit, 0,
                         hut_roof);
        }
        if (camp.kiln)
            draw_kiln(runtime, camp.kiln->center, camp.kiln->working, world.ticks(), unit);
        if (camp.mine)
            draw_mine(runtime, *camp.mine, unit);
        if (const auto engine = engine_center(camp, settings))
            draw_engine(runtime, *engine, camp.fire && camp.metal > 0, world.ticks(), unit);
        for (int cart = 0; cart < camp.carts; ++cart)
            draw_cart(runtime, cart_center(camp, settings, cart), Vec2{1, 0}, unit);
    }
}

/// A trail behind each creature that went farther than a body's width in the last frame,
/// from where it stood when the frame's ticks began: at speed a creature crosses the screen
/// between two frames and would seem to vanish (#627).
void draw_trails(Runtime &runtime, const Application &application) {
    const auto &world = application.world();
    const float radius = world.settings().creature_radius;
    for (const auto &creature : world.creatures()) {
        const auto start = application.trail_start(creature.id);
        const auto end = application.drawn(creature).position;
        if (!start || kinetra::distance(*start, end) <= 2 * radius)
            continue;
        runtime.renderer().line(*start, end, trail_width * radius,
                                scaled(rim_color(runtime.theme(), creature), trail_brightness));
    }
}

/// The plant layer of a world of flow, cell by cell within `area` (the world's walls, or the
/// open world's view), lit by its star.
void draw_plants(Runtime &runtime, const World &world, kinetra::Aabb area) {
    const auto *plants = world.plants();
    if (!plants)
        return;
    auto &renderer = runtime.renderer();
    const float daylight = night_share + (1 - night_share) * plants->star().light;
    const auto capacity = static_cast<float>(plants->capacity());
    const float soil_half = plants->flow().soil_half;
    for (const auto &block : plants->blocks()) {
        const auto &cells = block.plants;
        if (!cells.bounds().overlaps(area))
            continue;
        const float half = cells.cell_size() / 2;
        for (std::size_t index = 0; index < cells.size(); ++index) {
            const auto cell = cells.cell(index);
            const auto center = cells.center(cell);
            if (block.ground.at(cell) == 0 || !area.overlaps({center, center}))
                continue;
            const auto soil = static_cast<float>(block.soil.at(cell));
            const auto tone = mixed(poor_soil, floor_color, soil / (soil + soil_half));
            const float cover = std::clamp(static_cast<float>(cells.at(cell)) / capacity, 0.f, 1.f);
            renderer.box(center, Vec2{half, half}, 0, scaled(mixed(tone, plant_color, cover), daylight));
        }
    }
}

void draw_meadow(Runtime &runtime, const Application &application) {
    const auto &world = application.world();
    auto &renderer = runtime.renderer();
    const auto &settings = world.settings();
    const auto bounds = world.bounds();
    if (const auto *terrain = world.open_terrain()) {
        const auto view = camera_view(runtime.camera);
        renderer.box(view.center(), view.half_extents(), 0, floor_color);
        terrain->each(view, [&](const OpenTile &tile) {
            if (tile.shaded)
                renderer.box(tile.area.center(), tile.area.half_extents(), 0, scaled(floor_color, 1.12f));
        });
        draw_plants(runtime, world, view);
    } else {
        const float edge = 4 / runtime.camera.pixels_per_unit;
        renderer.box(bounds.center(), bounds.half_extents() + Vec2{edge, edge}, 0, border);
        const auto clock = world.night_clock();
        const float daylight = world.plants() ? night_share + (1 - night_share) * world.plants()->star().light
                               : clock && clock->night ? (clock->moonlit ? moonlit_floor : dark_floor)
                                                       : 1.f;
        const auto ground = scaled(floor_color, daylight);
        renderer.box(bounds.center(), bounds.half_extents(), 0,
                     clock && clock->moonlit ? mixed(ground, moon_silver, moon_share) : ground);
        draw_plants(runtime, world, bounds);
    }
    if (const auto beyond = world.beyond_rift())
        renderer.box(beyond->center(), beyond->half_extents(), 0, rift_floor);
    if (const auto gate = world.rift_gate()) {
        const float damage = static_cast<float>(world.rift_damage()) / rift_hits_to_open;
        renderer.box(gate->center(), gate->half_extents(), 0, scaled(rift_color, .4f + .6f * damage));
    }
    // Richer ground where food grows now; a wilted patch leaves only its pieces.
    for (const auto &patch : world.patches())
        renderer.circle(patch.center, settings.patch_radius, patch_color);
    draw_camp_grounds(runtime, world);
    for (const auto &rock : world.rocks())
        renderer.circle(rock.position, rock.radius, rock_color);
    if (const auto *terrain = world.open_terrain())
        terrain->each(camera_view(runtime.camera), [&](const OpenTile &tile) {
            if (tile.rock.radius > 0)
                renderer.circle(tile.rock.position, tile.rock.radius, rock_color);
        });
    for (const auto &wall : world.walls())
        renderer.box(wall.center(), wall.half_extents(), 0, rock_color);
    for (const auto piece : world.food())
        renderer.circle(piece, settings.food_radius, by_night(world, piece, food_color));
    for (const auto stone : world.stones())
        renderer.box(stone, Vec2{.40f, .30f} * settings.creature_radius, 0, stone_color);
    if (const auto sites = world.work_sites())
        for (const auto site : *sites)
            kinetra::draw_debug_circle(runtime, site, 1.2f * settings.creature_radius, stone_color);
    for (const auto &piece : world.materials()) {
        if (piece.kind == Material::wood)
            renderer.box(piece.position, parts::loose_wood * settings.creature_radius, 0, wood_color);
        else
            renderer.box(piece.position, parts::loose_stone * settings.creature_radius, 0, cobble_color);
    }
    draw_camps(runtime, world);
    draw_trails(runtime, application);
    for (const auto &creature : world.creatures()) {
        // Brighter with more energy, full at the energy that breeds, which grows with its mass.
        const auto scale = scale_of(creature.body);
        const float share = std::clamp(creature.energy / (settings.breed_energy * scale.mass), 0.f, 1.f);
        // Its tribe's color (a hunter's: the census's) as a rim around its own (evo::Body::hue),
        // and its pattern as a mark.
        const float brightness = 0.4f + 0.6f * share;
        auto rim = scaled(rim_color(runtime.theme(), creature), brightness);
        auto body = scaled(creature_color(creature.tribe, creature.body), brightness);
        if (creature.role == Role::hunter && world.night()) {
            rim = hunter_by_night;
        } else if (creature.role == Role::grazer) {
            rim = by_night(world, creature.position, rim);
            body = by_night(world, creature.position, body);
        }
        const float outer = creature.role == Role::hunter ? hunter_ring : 1.f;
        // Drawn between its last two ticks, and moving its legs or its body by its gait (#652).
        const auto pose = application.drawn(creature);
        const auto facing = pose.facing;
        const float phase = application.gait_phase(creature.id).value_or(0);
        // Its size scales every part of it; an elongated body is a capsule along its facing,
        // as wide as its half width, and a round one a circle as before.
        const float radius = settings.creature_radius * creature.body.size * scale.width;
        const float core = settings.creature_radius * creature.body.size * scale.length - radius;
        const auto spine = body_spine(pose, core, radius, phase);
        for (const auto &limb : limbs(pose, core, radius, phase))
            renderer.circle(limb, radius * limb_radius, scaled(rim, limb_shade));
        const auto blob = [&](float half, Color color) {
            if (core <= 0) {
                renderer.circle(spine.front(), half, color);
                return;
            }
            // Beads along its bent spine, joined by quadrilaterals as wide as they are.
            for (std::size_t bead = 0; bead < spine.size(); ++bead) {
                renderer.circle(spine[bead], half, color);
                if (bead == 0)
                    continue;
                const auto across =
                    kinetra::perpendicular(kinetra::normalized(spine[bead - 1] - spine[bead])) * half;
                const std::array corners{spine[bead - 1] + across, spine[bead] + across, spine[bead] - across,
                                         spine[bead - 1] - across};
                renderer.polygon(corners, color);
            }
        };
        blob(radius * outer, rim);
        blob(radius * outer * body_fill, body);
        if (creature.role == Role::hunter)
            blob(radius * hunter_hollow, hunter_core);
        const auto middle = spine[spine.size() / 2];
        if (creature.body.pattern > 0)
            renderer.circle(middle, radius * mark_radius * creature.body.pattern,
                            scaled(body, mark_brightness));
        const auto front = spine.front();
        const auto [back, behind] = back_of(spine, core, facing);
        renderer.circle(front + facing * (radius * 0.55f), radius * 0.28f, eye_color);
        if (creature.action.call > 0)
            kinetra::draw_debug_circle(runtime, pose.position,
                                       (radius + core) * (call_circle + call_spread * creature.action.call),
                                       scaled(call_color, 0.5f + 0.5f * creature.action.call));
        // A creature that knows fire carries a spark on its back.
        if ((creature.know_how & static_cast<std::uint8_t>(Craft::fire)) != 0)
            renderer.circle(back + behind * (radius * parts::spark_behind), radius * parts::spark,
                            flame_color);
        if (creature.cart)
            draw_cart(runtime, back + behind * (parts::cart_behind * radius), -behind, radius);
        draw_carried(runtime, creature, pose.position, radius);
        draw_load(runtime, creature, pose.position, radius);
    }
}

/// The slot that `attention` weighs most, or nothing while every slot is empty.
std::optional<std::size_t> most_attended(const std::array<float, objects::slots> &attention) {
    std::optional<std::size_t> most;
    for (std::size_t slot = 0; slot < objects::slots; ++slot)
        if (attention[slot] > 0 && (!most || attention[slot] > attention[*most]))
            most = slot;
    return most;
}

/// What the brain panel shows of a creature this frame: what it senses, the objects a mind
/// attends to, and what its brain makes of them.
struct BrainState {
    bool mind{};
    Objects objects{};
    Senses felt{};
    Brain::Thought thought{};
};

BrainState brain_state(const Application &application, const Creature &creature) {
    BrainState state;
    state.mind = creature.learned.kind() == BrainKind::mind;
    state.felt = application.world().senses_of(creature, nullptr, state.mind ? &state.objects : nullptr);
    state.thought = creature.learned.think(
        state.felt, creature.mind, mood_of(creature.temperament, application.world().settings().diligence),
        state.objects);
    return state;
}

/// The line in the habitat from `creature` to the object it attends to most, in world units,
/// and its weight; none while it attends to nothing.
struct AttentionLine {
    Vec2 from, to;
    float weight{};
};

std::optional<AttentionLine> attention_line(const World &world, const Creature &creature,
                                            const Objects &objects,
                                            const std::array<float, objects::slots> &attention) {
    const auto most = most_attended(attention);
    if (!most)
        return std::nullopt;
    // Back from its direction and nearness to where it lies: a body's near side, or the
    // point of food or fire itself (evo::sense()).
    const auto &object = objects[*most];
    const float radius = world.settings().creature_radius * creature.body.size;
    const float gap = (1 - object[objects::near]) * world.settings().sense.radii * radius;
    const bool body = object[objects::food] == 0 && object[objects::fire] == 0;
    const auto direction = to_world({object[objects::forward], object[objects::left]}, creature.facing);
    return AttentionLine{creature.position, creature.position + direction * (gap + (body ? radius : 0)),
                         attention[*most]};
}

/// Where the brain panel puts its senses and actions, for drawing and for explain mode.
struct BrainRows {
    float first{}, sense_x{}, action_x{};
    std::array<Vec2, output_count> actions{};
    Vec2 sense_at(std::size_t sense) const {
        return {sense_x, first + brain_row * static_cast<float>(sense)};
    }
};

BrainRows brain_rows(Vec2 viewport) {
    const auto corner = brain_panel(viewport).bounds.min;
    BrainRows rows;
    rows.first = corner.y + brain_header + 12;
    rows.sense_x = corner.x + 64;
    rows.action_x = corner.x + 215;
    // The three actions sit above, at and below the middle of the senses.
    const float middle = rows.first + brain_row * static_cast<float>(senses::count - 1) / 2;
    rows.actions = {Vec2{rows.action_x, middle - brain_row * 6}, Vec2{rows.action_x, middle},
                    Vec2{rows.action_x, middle + brain_row * 6}};
    return rows;
}

/// The panel's title: BRAIN or HUNTER, the creature's id, generation and energy.
std::string brain_title(const Creature &creature) {
    char title[64];
    std::snprintf(title, sizeof title, "%s %u  GEN %u  E %.1f",
                  creature.role == Role::hunter ? "HUNTER" : "BRAIN", creature.id, creature.generation,
                  static_cast<double>(creature.energy));
    return title;
}

/// HEARD BY and the count of the creatures that heard `creature`, shown while it calls or was
/// heard; empty otherwise.
std::string heard_by(const Creature &creature, std::size_t listeners) {
    if (listeners == 0 && creature.action.call <= 0)
        return {};
    return "HEARD BY " + std::to_string(listeners);
}

/// The temporal-difference error a mind learns from, shown while rewards are on and it is not
/// zero; empty otherwise.
std::string surprise_text(const World &world, const Creature &creature) {
    const float surprise = creature.mind.surprise;
    if (creature.learned.kind() != BrainKind::mind || world.settings().reward_rate <= 0 || surprise == 0)
        return {};
    char text[24];
    std::snprintf(text, sizeof text, "TD %+.2f", static_cast<double>(surprise));
    return text;
}

/// A mind's attention: a line in the habitat from `creature` to the object it attends to most,
/// its width the weight, and the list of its slots below the brain panel (attention_panel()).
void draw_attention(Runtime &runtime, const World &world, const Creature &creature, const Objects &objects,
                    const std::array<float, objects::slots> &attention) {
    constexpr std::array<std::string_view, objects::count - objects::food> kinds{"FOOD", "KIN", "STRANGER",
                                                                                 "HUNTER", "FIRE"};
    const auto most = most_attended(attention);
    if (const auto line = attention_line(world, creature, objects, attention))
        screen_line(runtime, runtime.camera.world_to_screen(line->from),
                    runtime.camera.world_to_screen(line->to), 1 + 6 * line->weight, attention_color);
    const auto box = attention_panel(runtime.camera.viewport);
    const auto corner = box.min, size = box.max - box.min;
    kinetra::overlay::draw_rectangle(runtime, corner, size, scaled(runtime.theme().colors.surface, 0.9f));
    kinetra::overlay::draw_outline(runtime, corner, size, 1, runtime.theme().colors.border);
    kinetra::draw_text(runtime, "ATTENTION", corner + Vec2{brain_pad, 8}, 1, runtime.theme().colors.text);
    for (std::size_t slot = 0; slot < objects::slots; ++slot) {
        const float y = corner.y + 24 + brain_row * static_cast<float>(slot);
        const auto &object = objects[slot];
        std::string_view kind = "-";
        for (std::size_t flag = objects::food; flag < objects::count; ++flag)
            if (object[flag] > 0)
                kind = kinds[flag - objects::food];
        const auto color = most == slot ? attention_color : runtime.theme().colors.dim;
        char text[32];
        std::snprintf(text, sizeof text, "%zu %-8s %.2f", slot + 1, std::string(kind).c_str(),
                      static_cast<double>(attention[slot]));
        kinetra::draw_text(runtime, text, {corner.x + brain_pad, y}, 1, color);
        const float bar = 80 * attention[slot];
        if (bar > 0)
            kinetra::overlay::draw_rectangle(runtime, {corner.x + 150, y}, {bar, 7}, color);
    }
}

/// The brain of `creature` at work, in a panel at the right edge: its senses, hidden units
/// and action as squares, and its heavier weights as lines; for a mind also its attention
/// (draw_attention()).
void draw_brain(Runtime &runtime, const Application &application, const Creature &creature,
                std::size_t listeners, std::optional<std::string_view> name_draft) {
    constexpr float node = brain_node, pad = brain_pad;
    constexpr float heavy = 0.35f;
    constexpr std::array<std::string_view, senses::count> labels{
        "GOAL F", "GOAL L", "GOAL N", "SPEED",  "HUNGER", "NB 0",   "NB 1",   "NB 2",
        "NB 3",   "NB 4",   "NB 5",   "NB 6",   "NB 7",   "ROCK 0", "ROCK 1", "ROCK 2",
        "ROCK 3", "ROCK 4", "ROCK 5", "ROCK 6", "ROCK 7", "HUNT 0", "HUNT 1", "HUNT 2",
        "HUNT 3", "HUNT 4", "HUNT 5", "HUNT 6", "HUNT 7", "HEAR F", "HEAR L", "HEAR N"};
    const auto panel = brain_panel(runtime.camera.viewport);
    const auto corner = panel.bounds.min, size = panel.bounds.max - corner;
    kinetra::overlay::draw_rectangle(runtime, corner, size, scaled(runtime.theme().colors.surface, 0.9f));
    kinetra::overlay::draw_outline(runtime, corner, size, 1, runtime.theme().colors.border);
    kinetra::draw_text(runtime, brain_title(creature), corner + Vec2{pad, 8}, 1, runtime.theme().colors.text);
    const auto button = panel.camera_button;
    const auto button_size = button.max - button.min;
    const bool locked = application.camera_locked();
    const auto button_color = locked ? attractor_color : runtime.theme().colors.border;
    kinetra::overlay::draw_outline(runtime, button.min, button_size, 1, button_color);
    kinetra::draw_text(runtime, locked ? "UNLOCK CAMERA" : "LOCK CAMERA", button.min + Vec2{8, 6}, 1,
                       locked ? attractor_color : runtime.theme().colors.text);
    if (const auto heard = heard_by(creature, listeners); !heard.empty())
        kinetra::draw_text(runtime, heard, {button.max.x + 12, button.min.y + 6}, 1, call_color);

    const auto field = panel.name_button;
    const auto name = name_draft.value_or(application.selected_name());
    const auto label = !name_draft && name.empty() ? std::string("NAME CREATURE")
                                                   : "NAME  " + std::string(name) + (name_draft ? "_" : "");
    const auto field_color = name_draft ? attractor_color : runtime.theme().colors.border;
    kinetra::overlay::draw_outline(runtime, field.min, field.max - field.min, 1, field_color);
    kinetra::draw_text(runtime, label, field.min + Vec2{8, 6}, 1, runtime.theme().colors.text);
    if (name_draft)
        kinetra::draw_text(runtime, naming_keys, field.min + Vec2{0, 22}, 1, runtime.theme().colors.dim);

    const auto state = brain_state(application, creature);
    const bool mind = state.mind;
    const auto &objects = state.objects;
    const auto &felt = state.felt;
    const auto &thought = state.thought;
    // A mind's units show the state they hold, and beside it what they leak toward now.
    const auto held = mind ? hidden_values(creature.mind) : thought.hidden;
    const auto &genome = creature.learned.genome();
    const auto rows = brain_rows(runtime.camera.viewport);
    const auto sense_at = [&rows](std::size_t s) { return rows.sense_at(s); };
    const auto hidden_at = [&](std::size_t h) { return brain_unit(runtime.camera.viewport, h); };
    const auto &action_at = rows.actions;
    // The weights that carry most of a decision: sense to hidden, then hidden to action.
    for (std::size_t h = 0; h < hidden_count; ++h) {
        for (std::size_t s = 0; s < senses::count; ++s) {
            const float weight = genome[h * (senses::count + 1) + s];
            if (weight > heavy || weight < -heavy)
                screen_line(runtime, sense_at(s), hidden_at(h), 1, scaled(signed_color(weight), 0.5f));
        }
        for (std::size_t o = 0; o < output_count; ++o) {
            const float weight = genome[(senses::count + 1) * hidden_count + o * (hidden_count + 1) + h];
            if (weight > heavy || weight < -heavy)
                screen_line(runtime, hidden_at(h), action_at[o], 1, scaled(signed_color(weight), 0.7f));
        }
    }
    const auto square = [&](Vec2 center, float value) {
        kinetra::overlay::draw_rectangle(runtime, center - Vec2{node / 2, node / 2}, {node, node},
                                         signed_color(value));
    };
    for (std::size_t s = 0; s < senses::count; ++s) {
        kinetra::draw_text(runtime, labels[s], {corner.x + pad, sense_at(s).y - 3}, 1,
                           runtime.theme().colors.dim);
        square(sense_at(s), felt[s]);
    }
    for (std::size_t h = 0; h < hidden_count; ++h) {
        square(hidden_at(h), held[h]);
        if (!mind)
            continue;
        const float small = node / 2;
        kinetra::overlay::draw_rectangle(runtime, hidden_at(h) + Vec2{node / 2 + 2, -small / 2},
                                         {small, small}, signed_color(thought.drive[h]));
        const float time = creature.learned.time_constant(h);
        if (time >= 2) {
            const float frame = node + 4;
            kinetra::overlay::draw_outline(runtime, hidden_at(h) - Vec2{frame / 2, frame / 2}, {frame, frame},
                                           1, slow_unit_color);
            char time_text[8];
            std::snprintf(time_text, sizeof time_text, "%.0f", static_cast<double>(time));
            kinetra::draw_text(runtime, time_text, hidden_at(h) + Vec2{-30, -3}, 1, slow_unit_color);
        }
    }
    square(action_at[0], thought.action.forward);
    square(action_at[1], thought.action.left);
    square(action_at[2], thought.action.call);
    // Each action's name centered under its square.
    for (std::size_t o = 0; o < output_count; ++o)
        kinetra::draw_text(runtime, action_names[o],
                           action_at[o] + Vec2{-kinetra::drawn_text_width(runtime, action_names[o]) / 2, 9},
                           1, runtime.theme().colors.dim);
    if (mind)
        draw_attention(runtime, application.world(), creature, objects, thought.attention);
    if (const auto text = surprise_text(application.world(), creature); !text.empty()) {
        // Better than expected in green, worse in red, as bright as the error up to one; a
        // steady frame under calm mode.
        const auto flash = surprise_color(creature.mind.surprise, runtime.theme().motion.flashes);
        kinetra::overlay::draw_outline(runtime, corner, size, 3, flash);
        kinetra::draw_text(runtime, text, action_at[2] + Vec2{-24, 24}, 1, flash);
    }
}

/// Links the selected caller to living creatures that heard it at their last decision.
/// A ring marks each listener and an arrow shows where it is moving.
std::size_t draw_call_listeners(Runtime &runtime, const World &world, const Creature &caller) {
    const float radius = world.settings().creature_radius;
    const float width = runtime.camera.world_length(2);
    const float ring = listener_ring * radius, arrow_length = listener_arrow * radius;
    // Keep the link and the arrow shaft equally readable when the habitat is zoomed out.
    auto arrow_style = kinetra::velocity_arrow;
    arrow_style.width = width / arrow_length;
    std::size_t listeners = 0;
    for (const auto &creature : world.creatures()) {
        if (creature.heard_from != caller.id)
            continue;
        ++listeners;
        runtime.renderer().line(caller.position, creature.position, width, scaled(call_color, 0.6f));
        kinetra::draw_debug_circle(runtime, creature.position, ring, call_color);
        const auto direction = kinetra::normalized(creature.velocity);
        kinetra::draw_debug_arrow(runtime, creature.position + direction * ring, direction * arrow_length,
                                  arrow_length, call_color, arrow_style);
    }
    return listeners;
}

/// The selected creature's attractor and sense range, around where it is drawn, `at`.
void draw_selection(Runtime &runtime, const World &world, const Creature &creature, Vec2 at) {
    const auto &settings = world.settings();
    // Its senses reach in its own radii (evo::BodyScale).
    const float radius = settings.creature_radius * creature.body.size;
    if (const auto attractor = world.attractor_of(creature))
        runtime.renderer().line(at, *attractor, 1.5f / runtime.camera.pixels_per_unit, attractor_color);
    kinetra::draw_debug_circle(runtime, at, radius * (1 + settings.sense.radii), range_color);
    kinetra::draw_debug_circle(runtime, at, radius * 1.5f, selection_color);
}

void draw_debug_layers(Runtime &runtime, const World &world, const DebugLayers &layers) {
    const auto view = camera_view(runtime.camera);
    const auto &settings = world.settings();
    const float radius = settings.creature_radius;
    const float reach = (1 + settings.sense.radii) * radius;
    if (layers.terrain) {
        if (const auto *terrain = world.open_terrain()) {
            terrain->each(view, [&](const OpenTile &tile) {
                kinetra::draw_debug_box(runtime, tile.area.center(), tile.area.half_extents(), 0,
                                        graph_color);
            });
        } else {
            for (const auto wall : world.walls())
                kinetra::draw_debug_box(runtime, wall.center(), wall.half_extents(), 0, graph_color);
            for (const auto &rock : world.rocks())
                kinetra::draw_debug_circle(runtime, rock.position, rock.radius, graph_color);
        }
    }
    if (!layers.velocity && !layers.senses && !layers.goals)
        return;
    const auto visible = view.expanded({reach * size_range[1], reach * size_range[1]});
    for (const auto &creature : world.creatures()) {
        if (!visible.overlaps({creature.position, creature.position}))
            continue;
        // Its senses reach in its own radii, and its arrow is full at its own top speed.
        const float own = reach * creature.body.size;
        if (layers.velocity)
            kinetra::draw_debug_arrow(
                runtime, creature.position,
                kinetra::arrow_vector(creature.velocity, settings.max_speed * scale_of(creature.body).speed,
                                      own),
                own, graph_color, kinetra::velocity_arrow);
        if (layers.senses)
            kinetra::draw_debug_circle(runtime, creature.position, own, range_color);
        if (layers.goals)
            if (const auto goal = world.attractor_of(creature))
                runtime.renderer().line(creature.position, *goal, 1 / runtime.camera.pixels_per_unit,
                                        attractor_color);
    }
}

/// The population over the history as bars at the bottom right, newest on the right.
void draw_history(Runtime &runtime, const Application &application) {
    constexpr float width = history_width, height = history_height;
    const auto &history = application.history();
    const auto viewport = runtime.camera.viewport;
    const Vec2 corner{viewport.x - width - history_pad, viewport.y - height - history_pad};
    kinetra::overlay::draw_rectangle(runtime, corner, {width, height},
                                     scaled(runtime.theme().colors.surface, 0.9f));
    const float most = static_cast<float>(std::max(1, application.world().settings().population_limit));
    const float bar = width / static_cast<float>(Application::history_limit);
    for (std::size_t index = 0; index < history.size(); ++index) {
        const float tall = height * std::min(1.f, static_cast<float>(history[index].population) / most);
        const float x = corner.x + width - bar * static_cast<float>(history.size() - index);
        kinetra::overlay::draw_rectangle(runtime, {x, corner.y + height - tall}, {std::max(1.f, bar), tall},
                                         graph_color);
        // The hunters among them, at the foot of the bar.
        const float hunters = height * std::min(1.f, static_cast<float>(history[index].hunters) / most);
        if (hunters > 0)
            kinetra::overlay::draw_rectangle(runtime, {x, corner.y + height - hunters},
                                             {std::max(1.f, bar), hunters}, runtime.theme().colors.danger);
    }
    kinetra::draw_text(runtime, "CREATURES, LAST 10 MIN", corner + Vec2{4, 4}, 1, runtime.theme().colors.dim);
}

/// A flow of a minute in a few characters: 0.4, 37, 1300 as 1.3K, two million as 2.0M.
std::string short_amount(double amount) {
    char text[24];
    if (amount >= 1e6)
        std::snprintf(text, sizeof text, "%.1fM", amount / 1e6);
    else if (amount >= 1e4)
        std::snprintf(text, sizeof text, "%.0fK", amount / 1e3);
    else if (amount >= 10)
        std::snprintf(text, sizeof text, "%.0f", amount);
    else
        std::snprintf(text, sizeof text, "%.1f", amount);
    return text;
}

/// A share as one in so many, or a dash when there is none.
std::string one_in(std::optional<double> share) {
    if (!share || *share <= 0)
        return "-";
    char text[24];
    std::snprintf(text, sizeof text, "1/%.0f", 1 / *share);
    return text;
}

/// The flows of the last whole minute of a world of flow (FlowsPanel).
void draw_flows(Runtime &runtime, const Application &application, float census_top) {
    const auto &world = application.world();
    const auto *plants = world.plants();
    if (!plants)
        return;
    const auto placed = flows_panel(
        census_top, map_clear_top(application, kinetra::ui::overlay_theme(runtime), runtime.camera.viewport));
    if (!placed)
        return;
    const auto &panel = *placed;
    const auto &minute = application.minute_flows();
    const auto corner = panel.bounds.min;
    const auto day_ticks = static_cast<std::uint64_t>(plants->flow().day_seconds) *
                           static_cast<std::uint64_t>(ticks_per_second(world.settings()));
    char line[96];
    if (!minute) {
        // A title only, at the panel's foot, just above the statistics.
        const Vec2 foot{corner.x, panel.bounds.max.y - 20};
        kinetra::overlay::draw_rectangle(runtime, foot, {panel.bounds.max.x - corner.x, 20},
                                         scaled(runtime.theme().colors.surface, 0.9f));
        kinetra::draw_text(runtime, "ENERGY: AFTER THE FIRST WHOLE MINUTE", foot + Vec2{6, 6}, 1,
                           runtime.theme().colors.dim);
        return;
    }
    kinetra::overlay::draw_rectangle(runtime, corner, panel.bounds.max - corner,
                                     scaled(runtime.theme().colors.surface, 0.9f));
    const auto &flows = minute->flows;
    constexpr auto grazers = static_cast<std::size_t>(Level::grazers),
                   hunters = static_cast<std::size_t>(Level::hunters);
    const std::uint64_t day = world.ticks() / std::max<std::uint64_t>(day_ticks, 1) + 1;
    std::snprintf(line, sizeof line, "ENERGY, MINUTE %llu   DAY %llu   %.0f K",
                  static_cast<unsigned long long>(minute->minute), static_cast<unsigned long long>(day),
                  static_cast<double>(plants->star().temperature));
    kinetra::draw_text(runtime, line, corner + Vec2{6, 6}, 1, runtime.theme().colors.dim);

    // Every band of the minute on one scale.
    const std::array<double, 3> along{flows.light, flows.intake[grazers], flows.intake[hunters]};
    const std::array<double, 3> died{flows.died, flows.returned[grazers], flows.returned[hunters]};
    const std::array<double, 3> burnt{flows.respired, flows.heat[grazers], flows.heat[hunters]};
    double largest = flows.decayed;
    for (const auto &list : {along, died, burnt})
        for (const double flow : list)
            largest = std::max(largest, flow);
    const auto band = [&](double flow) { return flows_band(flow, largest); };

    const auto &ledger = plants->ledger();
    const auto units = [](std::int64_t quanta) {
        return static_cast<double>(quanta) / static_cast<double>(quanta_per_unit);
    };
    const std::array<Color, 4> colors{light_flow_color, plants_flow_color, grazers_flow_color,
                                      hunters_flow_color};
    const std::array<const char *, 4> names{"LIGHT", "PLANTS", "GRAZERS", "HUNTERS"};
    char amount[24];
    std::snprintf(amount, sizeof amount, "%.0f/100", static_cast<double>(plants->star().light) * 100);
    const std::array<std::string, 4> stocks{amount, short_amount(units(ledger.plants + ledger.fruit)),
                                            short_amount(minute->grazers), short_amount(minute->hunters)};
    // The litter and the heat first, so the bands down run over the litter's bar.
    for (const auto &[bar, color, name] : {std::tuple{panel.litter, litter_flow_color, "LITTER"},
                                           std::tuple{panel.heat, heat_flow_color, "HEAT"}}) {
        kinetra::overlay::draw_rectangle(runtime, bar.min, bar.max - bar.min, scaled(color, 0.45f));
        kinetra::draw_text(runtime, name, {corner.x + 6, bar.min.y + 3}, 1, color);
    }
    std::snprintf(line, sizeof line, "%s HELD", short_amount(units(ledger.litter)).c_str());
    kinetra::draw_text(
        runtime, line,
        {panel.litter.max.x - kinetra::drawn_text_width(runtime, line) - 4, panel.litter.min.y + 3}, 1,
        runtime.theme().colors.dim);
    std::snprintf(
        line, sizeof line, "+%s THIS MINUTE",
        short_amount(flows.respired + flows.decayed + flows.heat[grazers] + flows.heat[hunters]).c_str());
    kinetra::draw_text(
        runtime, line,
        {panel.heat.max.x - kinetra::drawn_text_width(runtime, line) - 4, panel.heat.min.y + 3}, 1,
        runtime.theme().colors.dim);
    for (std::size_t box = 0; box < panel.boxes.size(); ++box) {
        const auto &area = panel.boxes[box];
        kinetra::overlay::draw_rectangle(runtime, area.min, area.max - area.min, scaled(colors[box], 0.3f));
        kinetra::overlay::draw_rectangle(runtime, area.min, {area.max.x - area.min.x, 2}, colors[box]);
        kinetra::draw_text(runtime, names[box], area.min + Vec2{4, 6}, 1, colors[box]);
        kinetra::draw_text(runtime, stocks[box], area.min + Vec2{4, 18}, 1, runtime.theme().colors.dim);
        if (box + 1 < panel.boxes.size()) {
            // A band to the next level, in the color of what it carries, its units of the minute
            // on it, or below it where it is too thin for them.
            const auto &next = panel.boxes[box + 1];
            const float tall = band(along[box]), middle = (area.min.y + area.max.y) / 2;
            if (tall > 0)
                kinetra::overlay::draw_rectangle(runtime, {area.max.x, middle - tall / 2},
                                                 {next.min.x - area.max.x, tall}, colors[box]);
            const auto text = short_amount(along[box]);
            const float x = (area.max.x + next.min.x - kinetra::drawn_text_width(runtime, text)) / 2;
            if (tall >= 9)
                kinetra::draw_text(runtime, text, {x, middle - 3}, 1, scaled(colors[box], 0.2f));
            else
                kinetra::draw_text(runtime, text, {x, area.max.y + 4}, 1, colors[box]);
        }
        if (box == 0)
            continue;
        // Down to the litter from the left of the box, and to the heat from its right.
        const float wide_died = band(died[box - 1]), wide_burnt = band(burnt[box - 1]);
        if (wide_died > 0)
            kinetra::overlay::draw_rectangle(runtime, {area.min.x + 10, area.max.y},
                                             {wide_died, panel.litter.min.y - area.max.y}, litter_flow_color);
        if (wide_burnt > 0)
            kinetra::overlay::draw_rectangle(runtime, {area.max.x - 10 - wide_burnt, area.max.y},
                                             {wide_burnt, panel.heat.min.y - area.max.y}, heat_flow_color);
        // Their units: what died left of its band, above the litter; what burnt right of its
        // band, between the bars.
        const auto died_text = short_amount(died[box - 1]), burnt_text = short_amount(burnt[box - 1]);
        kinetra::draw_text(
            runtime, died_text,
            {area.min.x + 8 - kinetra::drawn_text_width(runtime, died_text), panel.litter.min.y - 12}, 1,
            litter_flow_color);
        kinetra::draw_text(runtime, burnt_text, {area.max.x - 8, panel.litter.max.y + 4}, 1, heat_flow_color);
    }
    // The litter decays into heat.
    if (const float wide = band(flows.decayed); wide > 0)
        kinetra::overlay::draw_rectangle(runtime, {panel.litter.max.x - 4 - wide, panel.litter.max.y},
                                         {wide, panel.heat.min.y - panel.litter.max.y}, heat_flow_color);
    std::snprintf(line, sizeof line, "SOIL %lld GRAINS   +%lld WEATHERED   -%lld LOST",
                  static_cast<long long>(ledger.soil), static_cast<long long>(flows.weathered),
                  static_cast<long long>(flows.lost));
    kinetra::draw_text(runtime, line, {corner.x + 6, panel.heat.max.y + 6}, 1, runtime.theme().colors.dim);
    std::snprintf(line, sizeof line, "GRAZERS TOOK %s OF THE LIGHT, HUNTERS %s OF THAT",
                  one_in(flows.grazer_efficiency()).c_str(), one_in(flows.hunter_efficiency()).c_str());
    kinetra::draw_text(runtime, line, {corner.x + 6, panel.heat.max.y + 18}, 1, runtime.theme().colors.dim);
}

/// One line of the statistics: its text, the HUD line it is drawn on (kinetra::hud::draw_line)
/// and its color, and the explain card that says what it counts.
struct StatisticsLine {
    std::string text;
    int line{};
    Color color{};
    std::string_view card;
};

/// The statistics' lines that `application` shows now, lowest line first.
std::vector<StatisticsLine> statistics_text(const Application &application) {
    std::vector<StatisticsLine> lines;
    const auto &world = application.world();
    const auto count = census(world);
    const auto &tally = world.tally();
    char line[224];
    // The tribes, their counts, the food and the births and deaths per minute are the census
    // panel's (draw_census()); the line keeps what has no row there.
    std::string hunted;
    if (count.hunters > 0 || tally.caught > 0)
        hunted = "  CAUGHT " + std::to_string(tally.caught);
    // Each number with its unit or its scale: energy out of the most a creature stores.
    std::snprintf(line, sizeof line, "GENERATION %.1f MEAN, %u HIGHEST  MEAN ENERGY %.2f OF %g  CALLING %u%s",
                  static_cast<double>(count.mean_generation), count.max_generation,
                  static_cast<double>(count.mean_energy), static_cast<double>(world.settings().energy_limit),
                  static_cast<unsigned>(count.calling), hunted.c_str());
    lines.push_back({line, 2, kinetra::hud::statistics_color, "evo.hud.generation"});
    auto touched = application.touched();
    if (!touched.empty())
        touched.insert(0, "  ");
    std::snprintf(line, sizeof line, "TIME %.0f S  BIRTHS %lu  STARVED %lu  AGED %lu  EATEN %lu  SEED %u%s%s",
                  world.seconds(), static_cast<unsigned long>(tally.births),
                  static_cast<unsigned long>(tally.starved), static_cast<unsigned long>(tally.aged),
                  static_cast<unsigned long>(tally.eaten), application.seed(), touched.c_str(),
                  application.time().paused() ? "  PAUSED" : "");
    lines.insert(lines.begin(), {line, 1, kinetra::hud::statistics_color, "evo.hud.time"});
    if (world.rift_gate()) {
        std::snprintf(line, sizeof line, "RIFT GATE %d / %d DAMAGE", world.rift_damage(), rift_hits_to_open);
        lines.push_back({line, 3, rift_color, "evo.hud.rift"});
    } else if (world.beyond_rift()) {
        lines.push_back({"RIFT OPEN", 3, rift_color, "evo.hud.rift"});
    }
    if (world.settings().tools) {
        std::snprintf(line, sizeof line, "STONES %llu  WEDGES %llu MADE  %llu PLACED  %llu HELPED",
                      static_cast<unsigned long long>(tally.stones_collected),
                      static_cast<unsigned long long>(tally.wedges_crafted),
                      static_cast<unsigned long long>(tally.wedges_used),
                      static_cast<unsigned long long>(tally.useful_wedges));
        lines.push_back({line, 4, stone_color, "evo.hud.tools"});
    }
    if (world.settings().settling) {
        std::snprintf(line, sizeof line,
                      "CAMPS %u  FIRES %u  HUTS %u  FIELDS %u  CARTS %u  KILNS %u  ENGINES %u  METAL %u  "
                      "DELIVERED %llu  DILIGENCE %.0f%% MEAN",
                      static_cast<unsigned>(count.camps), static_cast<unsigned>(count.fires),
                      static_cast<unsigned>(count.huts), static_cast<unsigned>(count.fields),
                      static_cast<unsigned>(count.carts), static_cast<unsigned>(count.kilns),
                      static_cast<unsigned>(count.engines), static_cast<unsigned>(count.metal),
                      static_cast<unsigned long long>(tally.delivered),
                      100 * static_cast<double>(count.diligence));
        lines.push_back({line, 4, flame_color, "evo.hud.camps"});
        if (tally.mines > 0) {
            std::snprintf(line, sizeof line, "MINES %u  STONE MINED %llu", static_cast<unsigned>(count.mines),
                          static_cast<unsigned long long>(tally.mined));
            lines.push_back({line, 5, cobble_color, "evo.hud.mines"});
        }
    }
    return lines;
}

/// Whether `controls` are given and shown this frame.
bool touch_shown(const kinetra::ui::TouchControls<PlayAction> *controls) {
    return controls && controls->shown();
}

/// Where the name of the tool of `button`, a tool button of touch_controls(), stands: left of
/// it, centered on its middle, in the small role of `theme` at `scale` (#1053).
kinetra::ui::Rect tool_name_rect(const kinetra::ui::Theme &theme, float scale,
                                 const kinetra::ui::TouchControlState &button, std::string_view name) {
    const Vec2 size{kinetra::ui::text_width(theme, kinetra::ui::TextRole::small, name) * scale,
                    kinetra::ui::text_height(theme, kinetra::ui::TextRole::small) * scale};
    const float gap = theme.metrics.gap * scale;
    return {{button.center.x - button.radius - gap - size.x, button.center.y - size.y / 2}, size};
}

/// The tool buttons of `controls` (touch_controls(): the stick, then one per hand_tools) with
/// the name of each tool, in hand_tools' order.
template <class Each>
void for_each_tool_button(const kinetra::ui::TouchControls<PlayAction> &controls, Each each) {
    const auto states = controls.states();
    for (std::size_t index = 0; index < hand_tools.size() && index + 1 < states.size(); ++index)
        each(states[index + 1], hand_tool_label(hand_tools[index]));
}

/// The tools' names beside their buttons while the touch controls show, so a thumb finds FIRE
/// without the digit keys' order (#1053).
void draw_tool_names(Runtime &runtime, const kinetra::ui::TouchControls<PlayAction> &controls) {
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const float scale = kinetra::DebugMenu::scale(runtime.camera.viewport);
    for_each_tool_button(controls, [&](const kinetra::ui::TouchControlState &button, std::string_view name) {
        kinetra::ui::draw_text(runtime, theme, kinetra::ui::TextRole::small, name,
                               tool_name_rect(theme, scale, button, name).corner, scale);
    });
}

void draw_statistics(Runtime &runtime, const Application &application,
                     const kinetra::ui::TouchControls<PlayAction> *controls) {
    const auto viewport = runtime.camera.viewport;
    const auto place = statistics_place(application, viewport, controls, kinetra::ui::overlay_theme(runtime));
    for (const auto &line : statistics_text(application))
        kinetra::draw_text(runtime, line.text, {place.left, place.line_top(viewport, line.line)}, place.scale,
                           line.color);
}

/// The icon of each rung of the ladder in the census panel, 5 × 7 pixels as a Glyph: a flame,
/// a hut, a sown field, a wheel, a kiln with its chimney, a gear and a pick.
constexpr std::array<kinetra::Glyph, craft_count> craft_icons{{{4, 12, 14, 27, 17, 27, 14},
                                                               {4, 14, 31, 17, 17, 21, 31},
                                                               {21, 21, 31, 0, 21, 21, 31},
                                                               {0, 14, 21, 31, 21, 14, 0},
                                                               {2, 2, 15, 31, 17, 17, 31},
                                                               {10, 31, 17, 27, 17, 31, 10},
                                                               {14, 17, 4, 4, 4, 4, 4}}};

/// The color of `tribe`'s swatch, bar and learned crafts: its category of the theme.
Color census_color(const kinetra::ui::Theme &theme, std::uint8_t tribe) {
    return theme.colors.categories[tribe % theme.colors.categories.size()];
}

/// Where the census panel's bottom lies in `viewport`: a few pixels above the statistics'
/// highest line.
float census_bottom(const World &world, Vec2 viewport) {
    return kinetra::hud::line_top(viewport, statistics_lines(world)) - 6;
}

/// Draws the census panel of `application` (census_panel(), census_layout()) with the kit, in
/// the runtime's theme, and returns its top; a row's swatch and bar in its tribe's category, a rung its tribe
/// knows in that color and one it does not in the theme's border.
float draw_census(Runtime &runtime, const Application &application) {
    const auto viewport = runtime.camera.viewport;
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const float scale = kinetra::DebugMenu::scale(viewport);
    const auto panel = census_panel(application);
    const auto layout = census_layout(panel, theme, scale, census_bottom(application.world(), viewport));
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, scale, state, &runtime);
    kinetra::ui::panel(frame, layout.bounds, "Census", "evo.hud.census");
    const auto population = static_cast<float>(panel.population);
    for (std::size_t row = 0; row < panel.tribes.size(); ++row) {
        const auto &tribe = panel.tribes[row];
        const auto color = census_color(theme, tribe.tribe);
        kinetra::ui::draw_frame(runtime, layout.swatches[row], {.fill = color, .radius = 1}, scale);
        kinetra::ui::named_bar(frame, layout.bars[row], tribe.name, static_cast<float>(tribe.grazers),
                               population, "grazers", scaled(color, 0.55f), "evo.hud.tribe");
        for (std::size_t rung = 0; rung < layout.crafts[row].size(); ++rung) {
            const bool known = (tribe.know_how & static_cast<std::uint8_t>(ladder[rung])) != 0;
            kinetra::draw_glyph(runtime, craft_icons[rung], layout.crafts[row][rung].corner, scale,
                                known ? color : theme.colors.border);
        }
    }
    if (layout.hunters) {
        kinetra::ui::draw_frame(runtime, *layout.hunters_swatch, {.fill = theme.colors.danger, .radius = 1},
                                scale);
        kinetra::ui::named_bar(frame, *layout.hunters, "Hunters", static_cast<float>(panel.hunters),
                               population, "hunters", scaled(theme.colors.danger, 0.55f), "evo.hud.hunters");
    }
    const auto rates = census_rates_text(panel);
    for (std::size_t row = 0; row < rates.size(); ++row)
        kinetra::ui::draw_text(runtime, theme, kinetra::ui::TextRole::body, rates[row],
                               {layout.rates[row].left() + theme.metrics.padding * scale,
                                layout.rates[row].center().y -
                                    kinetra::ui::text_height(theme, kinetra::ui::TextRole::body) * scale / 2},
                               scale, theme.colors.value);
    return layout.bounds.top();
}

/// What the overlays show over a view: each computed only while its overlay is on.
struct OverlayView {
    float cell{overlay_cell};
    std::optional<TerritoryGrid> territory;
    std::optional<Grid> food, light, smoke;
    std::vector<HeardCall> calls;
};

OverlayView overlay_view(const Application &application, kinetra::Aabb view) {
    const auto &world = application.world();
    const auto &on = application.overlays;
    OverlayView shown;
    shown.cell = overlay_cell_for(view);
    if (on.territory)
        shown.territory = application.territory().grid(world, view, shown.cell);
    if (on.food)
        shown.food = food_grid(world, view, shown.cell);
    if (on.light)
        shown.light = light_grid(world, view, shown.cell);
    if (on.smoke)
        shown.smoke = smoke_grid(world, view, shown.cell);
    if (on.hearing)
        shown.calls = heard_calls(world);
    return shown;
}

/// The overlays' colors in `theme`: food, light, smoke and heard calls each a category of their
/// own, and energy from `danger` (none) to `on` (full). Territory takes its tribes' census colors.
struct OverlayColors {
    Color food, light, smoke, hearing, low, full;
};
OverlayColors overlay_colors(const kinetra::ui::Theme &theme) {
    const auto &category = theme.colors.categories;
    return {category[2], category[3], category[7], category[1], theme.colors.danger, theme.colors.on};
}

/// The labels of the legend's rows, which Application::legend_hidden holds for a row pressed off.
constexpr std::string_view food_row = "Food", light_row = "Fire light", smoke_row = "Kiln smoke",
                           hearing_row = "Heard calls", low_row = "Energy low", full_row = "Energy full",
                           territory_row = "Territory";

bool hidden(const Application &application, std::string_view label) {
    return application.legend_hidden.contains(std::string(label));
}

/// `color` with the alpha `alpha`.
Color see_through(Color color, float alpha) {
    return {color.r, color.g, color.b, alpha};
}

/// Draws each cell of `grid` with a value above zero in the color `color_of(index, value)`
/// gives; a color without alpha is left out.
template <typename ColorOf> void fill_cells(Runtime &runtime, const Grid &grid, ColorOf color_of) {
    auto &renderer = runtime.renderer();
    const float half = grid.cell_size() / 2;
    for (std::size_t index = 0; index < grid.size(); ++index) {
        const float value = grid.values()[index];
        if (value <= 0)
            continue;
        const Color color = color_of(index, value);
        if (color.a > 0)
            renderer.box(grid.center(grid.cell(index)), {half, half}, 0, color);
    }
}

/// Draws the overlays switched on over the view, in the runtime's theme: the territory in its
/// tribes' colors, fading over the minute; food denser where more lies; the light of fires and
/// the smoke of kilns; a line from each listener to the caller it heard; and a dot on each
/// creature from `danger` to `on` by its energy. A row pressed off in the legend draws nothing.
void draw_overlays(Runtime &runtime, const Application &application, const OverlayView &shown) {
    const auto &world = application.world();
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const auto view = camera_view(runtime.camera);
    const auto colors = overlay_colors(theme);
    if (shown.territory) {
        std::array<bool, 256> off{};
        for (const auto tribe : shown.territory->shown)
            off[tribe] = hidden(application, tribe_origin(world, tribe));
        const auto &tribes = shown.territory->tribes;
        fill_cells(runtime, shown.territory->freshness, [&](std::size_t index, float fresh) {
            const auto tribe = tribes.values()[index];
            return see_through(census_color(theme, tribe), off[tribe] ? 0.f : 0.1f + 0.3f * fresh);
        });
    }
    if (shown.food && !hidden(application, food_row)) {
        const float most = largest(*shown.food);
        fill_cells(runtime, *shown.food, [&](std::size_t, float pieces) {
            return see_through(colors.food, 0.15f + 0.45f * pieces / most);
        });
    }
    if (shown.light && !hidden(application, light_row))
        fill_cells(runtime, *shown.light,
                   [&](std::size_t, float) { return see_through(colors.light, 0.3f); });
    if (shown.smoke && !hidden(application, smoke_row))
        fill_cells(runtime, *shown.smoke,
                   [&](std::size_t, float) { return see_through(colors.smoke, 0.3f); });
    if (!shown.calls.empty() && !hidden(application, hearing_row)) {
        // Between the creatures where the window draws them, not where the last tick left them.
        std::unordered_map<std::uint32_t, Vec2> drawn;
        for (const auto &creature : world.creatures())
            drawn.emplace(creature.id, application.drawn(creature).position);
        for (const auto &call : shown.calls)
            runtime.renderer().line(drawn.at(call.listener_id), drawn.at(call.caller_id),
                                    1.5f / runtime.camera.pixels_per_unit, see_through(colors.hearing, 0.8f));
    }
    if (!application.overlays.energy)
        return;
    const bool low_off = hidden(application, low_row), full_off = hidden(application, full_row);
    const float radius = world.settings().creature_radius;
    const auto visible = view.expanded({radius * size_range[1], radius * size_range[1]});
    for (const auto &creature : world.creatures()) {
        if (!visible.overlaps({creature.position, creature.position}))
            continue;
        const float share = energy_share(creature, world.settings());
        if (share < 0.5f ? low_off : full_off)
            continue;
        runtime.renderer().circle(application.drawn(creature).position, 0.4f * radius * creature.body.size,
                                  mixed(colors.low, colors.full, share));
    }
}

/// The least width of the overlays' legend in panel pixels, before the scale.
constexpr float legend_least_width = 160;
} // namespace

kinetra::Color surprise_color(float surprise, bool flashes) {
    const auto color = surprise > 0 ? surprise_better_color : surprise_worse_color;
    return flashes ? scaled(color, std::min(1.f, surprise < 0 ? -surprise : surprise)) : color;
}

float flame_flicker(std::uint64_t ticks, bool flashes) {
    return !flashes || (ticks / 6) % 2 == 0 ? 1.f : .82f;
}

Color signed_color(float value) {
    const float size = std::min(1.f, value < 0 ? -value : value);
    return scaled(value < 0 ? brain_color::negative : brain_color::positive, 0.15f + 0.85f * size);
}

Color tribe_color(std::uint8_t tribe) {
    return tribe_colors[tribe % tribe_colors.size()];
}

Color rim_color(const kinetra::ui::Theme &theme, const Creature &creature) {
    return creature.role == Role::hunter ? theme.colors.danger : tribe_color(creature.tribe);
}

Color creature_color(std::uint8_t tribe, const Body &body) {
    const auto color = tribe_color(tribe);
    if (body.hue == 0)
        return color;
    // Hue, saturation and value of the tribe's color, the hue in sixths of the wheel, turned
    // by the body's hue and turned back into red, green and blue.
    const float most = std::max({color.r, color.g, color.b}), least = std::min({color.r, color.g, color.b});
    const float range = most - least;
    float sixths = 0;
    if (range > 0)
        sixths = most == color.r   ? (color.g - color.b) / range
                 : most == color.g ? 2 + (color.b - color.r) / range
                                   : 4 + (color.r - color.g) / range;
    sixths += 6 * body.hue;
    while (sixths < 0)
        sixths += 6;
    while (sixths >= 6)
        sixths -= 6;
    const auto channel = [&](float offset) {
        float at = sixths + offset;
        while (at >= 6)
            at -= 6;
        // The share of the range this channel holds at `at` sixths from its own peak.
        const float rise = std::clamp(std::min(at, 4 - at), 0.f, 1.f);
        return most - range * rise;
    };
    return {channel(5), channel(3), channel(1), color.a};
}

Vec2 brain_unit(Vec2 viewport, std::size_t unit) {
    const auto corner = brain_panel(viewport).bounds.min;
    const float first = corner.y + brain_header + 12;
    const float step =
        brain_row * static_cast<float>(senses::count - 1) / static_cast<float>(hidden_count - 1);
    return {corner.x + 150, first + step * static_cast<float>(unit)};
}

int statistics_lines(const World &world) {
    if (world.settings().settling)
        return 5;
    if (world.settings().tools)
        return 4;
    return world.rift_gate() || world.beyond_rift() ? 3 : 2;
}

std::optional<FlowsPanel> flows_panel(float bottom, float clear_top) {
    constexpr float left = 12, width = 380, height = 190, box_width = 56, box_height = 30, gap = 32;
    const float top = bottom - 6 - height;
    if (top < clear_top)
        return std::nullopt;
    FlowsPanel panel;
    panel.bounds = {{left, top}, {left + width, top + 190}};
    for (std::size_t box = 0; box < panel.boxes.size(); ++box) {
        const float x = left + 8 + static_cast<float>(box) * (box_width + gap);
        panel.boxes[box] = {{x, top + 22}, {x + box_width, top + 22 + box_height}};
    }
    panel.litter = {{left + 88, top + 118}, {left + width - 8, top + 132}};
    panel.heat = {{left + 88, top + 146}, {left + width - 8, top + 160}};
    return panel;
}

float flows_band(double flow, double largest) {
    if (!(flow > 0) || !(largest > 0))
        return 0;
    return std::max(flows_band_least,
                    flows_band_most * static_cast<float>(std::sqrt(std::min(1.0, flow / largest))));
}

std::string tribe_origin(const World &world, std::uint8_t tribe) {
    constexpr std::array<std::string_view, 3> labs{"Demo", "Dotio", "i4sim"};
    constexpr std::array<std::string_view, habitats.size()> schools{"Meadow", "Maze", "Rift", "Open"};
    const bool graduates = std::ranges::any_of(world.founders(), [&](const Founder &founder) {
        return founder.role == Role::grazer && founder.tribe >= labs.size();
    });
    if (graduates && tribe < schools.size())
        return std::string(schools[tribe]);
    if (!graduates && tribe < labs.size())
        return std::string(labs[tribe]);
    return "Tribe " + std::to_string(tribe);
}

std::string feed_origin(const Application &application, std::uint8_t tribe) {
    if (!application.line_name().empty())
        return written_name(application.line_name()) + "'s line";
    return tribe_origin(application.world(), tribe);
}

CensusPanel census_panel(const Application &application) {
    const auto &world = application.world();
    const auto count = census(world);
    CensusPanel panel;
    panel.population = count.population;
    panel.hunters = count.hunters;
    panel.food = count.food;
    if (world.settings().settling)
        panel.crafts =
            static_cast<std::size_t>(std::clamp(world.settings().crafts, 0, static_cast<int>(craft_count)));
    std::vector<std::uint8_t> know_how(count.tribes.size());
    for (const auto &creature : world.creatures())
        if (creature.role == Role::grazer && creature.tribe < know_how.size())
            know_how[creature.tribe] |= creature.know_how;
    for (std::size_t tribe = 0; tribe < count.tribes.size(); ++tribe)
        if (count.tribes[tribe] > 0) {
            const auto number = static_cast<std::uint8_t>(tribe);
            panel.tribes.push_back(
                {number, tribe_origin(world, number), count.tribes[tribe], know_how[tribe]});
        }
    // The history holds a sample per simulated second: the last minute is its last 61.
    const auto &history = application.history();
    if (history.size() >= 2) {
        const auto span = std::min<std::size_t>(history.size() - 1, 60);
        const auto &first = history[history.size() - 1 - span];
        const auto &last = history.back();
        const float per_minute = 60.f / static_cast<float>(span);
        panel.births_per_minute = static_cast<float>(last.births - first.births) * per_minute;
        panel.deaths_per_minute = static_cast<float>(last.deaths - first.deaths) * per_minute;
    }
    return panel;
}

std::array<std::string, 3> census_rates_text(const CensusPanel &panel) {
    return {kinetra::ui::named_bar_text("Food", static_cast<float>(panel.food), "pieces"),
            kinetra::ui::named_bar_text("Births", panel.births_per_minute, "per minute"),
            kinetra::ui::named_bar_text("Deaths", panel.deaths_per_minute, "per minute")};
}

CensusLayout census_layout(const CensusPanel &panel, const kinetra::ui::Theme &theme, float scale,
                           float bottom) {
    const auto &metrics = theme.metrics;
    const float row = metrics.row_height * scale, gap = metrics.gap * scale, pad = metrics.padding * scale;
    const std::size_t rows = panel.tribes.size() + (panel.hunters > 0 ? 1 : 0) + 3;
    const float height = row + 2 * pad + static_cast<float>(rows) * row + static_cast<float>(rows - 1) * gap;
    const float left = kinetra::hud::margin, width = census_width * scale;
    CensusLayout layout;
    layout.bounds = {{left, bottom - height}, {width, height}};
    // The rows, as kinetra::ui::panel() leaves them: below the title bar, inside the padding.
    const float inner_left = left + pad, inner_width = width - 2 * pad;
    float top = bottom - height + row + pad;
    const float swatch = row - 6 * scale;
    // The icons of the ladder, right-aligned: 5 pixels wide with 3 between, 7 high.
    const float icon_step = 8 * scale;
    const float icons = panel.crafts > 0 ? static_cast<float>(panel.crafts) * icon_step + gap : 0;
    const float bar_left = inner_left + swatch + gap;
    const float bar_width = inner_width - swatch - gap - icons;
    const auto next = [&] {
        const float at = top;
        top += row + gap;
        return at;
    };
    for (std::size_t index = 0; index < panel.tribes.size(); ++index) {
        const float at = next();
        layout.swatches.push_back({{inner_left, at + 3 * scale}, {swatch, swatch}});
        layout.bars.push_back({{bar_left, at}, {bar_width, row}});
        auto &rungs = layout.crafts.emplace_back();
        for (std::size_t rung = 0; rung < panel.crafts; ++rung)
            rungs.push_back({{bar_left + bar_width + gap + static_cast<float>(rung) * icon_step,
                              at + (row - 7 * scale) / 2},
                             {5 * scale, 7 * scale}});
    }
    if (panel.hunters > 0) {
        const float at = next();
        layout.hunters_swatch = kinetra::ui::Rect{{inner_left, at + 3 * scale}, {swatch, swatch}};
        layout.hunters = kinetra::ui::Rect{{bar_left, at}, {bar_width, row}};
    }
    for (auto &rate : layout.rates)
        rate = {{inner_left, next()}, {inner_width, row}};
    return layout;
}

kinetra::Aabb attention_panel(Vec2 viewport) {
    const auto below = brain_panel(viewport).bounds;
    const Vec2 corner{below.min.x, below.max.y + 4};
    return {corner, corner + Vec2{brain_width, 24 + brain_row * static_cast<float>(objects::slots) + 4}};
}

BrainPanel brain_panel(Vec2 viewport) {
    const Vec2 corner{std::max(brain_pad, viewport.x - brain_width - brain_pad), brain_top};
    const Vec2 size{brain_width, brain_header + brain_row * static_cast<float>(senses::count) + brain_pad};
    const Vec2 button = corner + Vec2{brain_pad, 21};
    const Vec2 name = corner + Vec2{brain_pad, 44};
    return {{corner, corner + size},
            {button, button + Vec2{96, 18}},
            {name, name + Vec2{brain_width - 2 * brain_pad, 18}}};
}

std::array<Vec2, spine_beads> body_spine(const Pose &pose, float core, float radius, float phase) {
    const auto left = kinetra::perpendicular(pose.facing);
    // The whole body leans into its turn, over limbs that stay (limbs()).
    const auto middle = pose.position + left * (lean_shift * radius * pose.lean);
    std::array<Vec2, spine_beads> spine;
    spine.fill(middle);
    if (core <= 0)
        return spine;
    // The tail swings most and the head not at all, as a fish's body beats behind its head; it
    // trails to the outside of a turn.
    const auto side = left * (radius * (tail_swing * kinetra::sin(phase) - tail_bend * pose.swing));
    for (std::size_t bead = 0; bead < spine_beads; ++bead) {
        const float behind = static_cast<float>(bead) / static_cast<float>(spine_beads - 1);
        spine[bead] = middle + pose.facing * (core * (1 - 2 * behind)) + side * (behind * behind);
    }
    return spine;
}

Limbs limbs(const Pose &pose, float core, float radius, float phase) {
    const auto side = kinetra::perpendicular(pose.facing);
    const float swing = leg_reach * radius * kinetra::sin(phase);
    Limbs result;
    if (core > 0) {
        // Fins at the shoulders, a quarter of the way from head to middle, rowing together.
        const auto shoulder = pose.position + pose.facing * (core * 0.5f);
        for (const float hand : {1.f, -1.f})
            result.at[result.count++] = shoulder + side * (hand * radius) + pose.facing * swing;
        return result;
    }
    for (const float hand : {1.f, -1.f})
        for (const float end : {1.f, -1.f})
            result.at[result.count++] = pose.position + side * (hand * radius) +
                                        pose.facing * (end * leg_reach * radius + hand * end * swing);
    return result;
}

namespace {

// The logic layer may not include the runtime's settings_view.h, so HandToolbar keeps its own
// numbers; here, where both are visible, they are held to the settings overlay's row (#714).
static_assert(HandToolbar::left == kinetra::SettingsOverlay::debug_button_right,
              "the hand's toolbar starts right of the DEBUG cell, where the overlay's row ends");
static_assert(kinetra_lab::Guide::help_rect().corner.x + kinetra_lab::Guide::help_rect().size.x <=
                  HandToolbar::left,
              "the guide's ? button ends before the hand's toolbar starts");
static_assert(HandToolbar::height == kinetra::SettingsOverlay::toolbar_height,
              "the hand's toolbar is as high as the settings overlay's row");
static_assert(HandToolbar::inset == kinetra::SettingsOverlay::toolbar_inset,
              "the hand's buttons are drawn at the settings overlay's inset");

/// The color a tool's button is filled with when selected, and its preview ring: STONE in
/// the color its pieces are drawn in, HUNTERS in the hunters' rim (rim_color()).
Color hand_tool_color(const kinetra::ui::Theme &theme, HandTool tool) {
    switch (tool) {
    case HandTool::food:
        break;
    case HandTool::fire:
        return flame_color;
    case HandTool::stone:
        return cobble_color;
    case HandTool::drought:
        return drought_color;
    case HandTool::hunters:
        return theme.colors.danger;
    }
    return food_color;
}

/// The explain card of a tool's toolbar button; HUNTERS where the world does not offer it has
/// a card of its own that says why it is dimmed.
const char *hand_tool_card(HandTool tool, bool offered) {
    switch (tool) {
    case HandTool::food:
        break;
    case HandTool::fire:
        return "evo.hand.fire";
    case HandTool::stone:
        return "evo.hand.stone";
    case HandTool::drought:
        return "evo.hand.drought";
    case HandTool::hunters:
        return offered ? "evo.hand.hunters" : "evo.hand.hunters_absent";
    }
    return "evo.hand.food";
}

/// The hand's toolbar on the settings overlay's row: the HAND label, then a button per tool with
/// its digit and its name (HandToolbar::named_cells) or a swatch of its color, the selected one
/// filled in the tool's color, a tool the world does not offer dimmed (FIRE and STONE where it
/// has no camps).
void draw_hand_toolbar(Runtime &runtime, const Application &application) {
    const auto hand_cell = HandToolbar::label();
    const float hand_width = kinetra::drawn_text_width(runtime, "HAND");
    kinetra::draw_text(
        runtime, "HAND",
        kinetra::overlay::snapped(hand_cell.min + Vec2{(hand_cell.max.x - hand_cell.min.x - hand_width) / 2,
                                                       (HandToolbar::height - 7) / 2}),
        1, runtime.theme().colors.dim);
    for (std::size_t index = 0; index < hand_tools.size(); ++index) {
        const auto tool = hand_tools[index];
        const auto cell = HandToolbar::button(index);
        const kinetra::Aabb box{cell.min + Vec2{HandToolbar::inset, HandToolbar::inset},
                                cell.max - Vec2{HandToolbar::inset, HandToolbar::inset}};
        const auto size = box.max - box.min;
        const bool selected = tool == application.hand_tool;
        const bool offered = application.tool_available(tool);
        kinetra::overlay::draw_rectangle(runtime, box.min, size,
                                         selected ? hand_tool_color(runtime.theme(), tool)
                                                  : runtime.theme().colors.button);
        kinetra::overlay::draw_outline(runtime, box.min, size, 1,
                                       selected ? hand_tool_color(runtime.theme(), tool)
                                                : runtime.theme().colors.border);
        const auto label = HandToolbar::named_cells
                               ? std::to_string(index + 1) + " " + std::string(hand_tool_label(tool))
                               : std::to_string(index + 1);
        const Color text = selected  ? runtime.theme().colors.surface
                           : offered ? runtime.theme().colors.text
                                     : runtime.theme().colors.rule;
        // The digit, and without names a swatch of the tool's color after a gap: centered together.
        constexpr float swatch = 6, gap = 4;
        const float width = kinetra::drawn_text_width(runtime, label);
        const float drawn = HandToolbar::named_cells ? width : width + gap + swatch;
        const Vec2 start = box.min + Vec2{(size.x - drawn) / 2, (size.y - 7) / 2};
        kinetra::draw_text(runtime, label, kinetra::overlay::snapped(start), 1, text);
        if (!HandToolbar::named_cells)
            kinetra::overlay::draw_rectangle(
                runtime, kinetra::overlay::snapped(start + Vec2{width + gap, (7 - swatch) / 2}),
                {swatch, swatch},
                selected  ? runtime.theme().colors.surface
                : offered ? hand_tool_color(runtime.theme(), tool)
                          : runtime.theme().colors.rule);
        // A running drought drains along the bottom of its button.
        if (tool == HandTool::drought && application.world().drought_ticks() > 0) {
            const auto &settings = application.world().settings();
            const float share = std::clamp(static_cast<float>(application.world().drought_left()) /
                                               std::max(settings.drought_seconds, settings.tick_seconds),
                                           0.f, 1.f);
            constexpr float bar = 2;
            kinetra::overlay::draw_rectangle(runtime, box.min + Vec2{1, size.y - 1 - bar},
                                             {(size.x - 2) * share, bar},
                                             selected ? runtime.theme().colors.surface : drought_color);
        }
    }
}

/// Whether the pointer is on the world, where the hand's preview shows: off the toolbar and off
/// the brain panel while that is shown.
bool pointer_on_world(Runtime &runtime, bool brain_shown) {
    const auto mouse = runtime.input().mouse;
    const kinetra::Aabb pointer{mouse, mouse};
    return !over_toolbar(mouse) &&
           !(brain_shown && brain_panel(runtime.camera.viewport).bounds.overlaps(pointer));
}

/// The drought's mark over the whole view (drought_look): the preview while DROUGHT is
/// selected and a click would start one (`preview`), and the running drought. Screen space, so
/// it reads the same in every habitat, the open world's too.
void draw_drought_mark(Runtime &runtime, const Application &application, bool preview) {
    const bool running = application.world().drought_ticks() > 0;
    if (!running && !preview)
        return;
    const auto viewport = runtime.camera.viewport;
    switch (drought_look) {
    case DroughtLook::frame:
        kinetra::overlay::draw_outline(runtime, {0, 0}, viewport, running ? 4 : 2,
                                       running ? drought_color : see_through(drought_color, 0.6f));
        break;
    case DroughtLook::wash:
        kinetra::overlay::draw_rectangle(runtime, {0, 0}, viewport,
                                         see_through(drought_color, running ? 0.16f : 0.08f));
        break;
    case DroughtLook::quiet:
        break;
    }
}

/// The top of a line of text at the top right: FIRE's feedback is line 0 and the drought's
/// countdown follows it. Under the frame-time graph while that shows, which takes the corner,
/// and in a world of one line under the top row, whose ladder reaches the right edge in a
/// narrow window.
float top_right_line(const Application &application, int line) {
    const float first = application.frame_times  ? kinetra::FrameTimeGraph::origin({}).y +
                                                       kinetra::FrameTimeGraph::total_height + 4
                        : application.one_line() ? HandToolbar::bounds().max.y + 6
                                                 : 12.f;
    return first + 12.f * static_cast<float>(line);
}

/// The line of the drought's countdown at the top right: under FIRE's feedback when that shows.
float drought_countdown_top(const Application &application) {
    return top_right_line(application, application.fire_feedback().empty() ? 0 : 1);
}

/// The running drought's countdown at the top right, under FIRE's feedback when that shows.
void draw_drought_countdown(Runtime &runtime, const Application &application) {
    const auto text = application.drought_countdown();
    if (text.empty())
        return;
    const float left = runtime.camera.viewport.x - kinetra::drawn_text_width(runtime, text) - 12;
    const float top = drought_countdown_top(application);
    kinetra::draw_text(runtime, text, {left, top}, 1, drought_color);
}

/// HUNTERS' pack in its preview (pack_look): a hunter's ring and core per hunter in a row
/// across the ring's upper half, its size in the middle, or its size in the hint at `hint_at`.
void draw_pack(Runtime &runtime, const Application &application, const HandPreview &preview, Color color,
               Vec2 hint_at) {
    switch (pack_look) {
    case PackLook::figures: {
        const float body = application.world().settings().creature_radius;
        const float spacing =
            std::min(2.5f * hunter_ring * body, 1.6f * preview.radius / static_cast<float>(preview.pack));
        for (int hunter = 0; hunter < preview.pack; ++hunter) {
            const float across =
                (static_cast<float>(hunter) - static_cast<float>(preview.pack - 1) / 2) * spacing;
            // Above the pointer (world Y up), clear of the hint below it.
            const Vec2 at = preview.center + Vec2{across, 0.45f * preview.radius};
            kinetra::draw_debug_circle(runtime, at, body * hunter_ring, color);
            kinetra::draw_debug_circle(runtime, at, body * hunter_hollow, color);
        }
        break;
    }
    case PackLook::number: {
        const auto size = std::to_string(preview.pack);
        const auto middle = runtime.camera.world_to_screen(preview.center);
        kinetra::draw_text(
            runtime, size,
            kinetra::overlay::snapped(middle - Vec2{kinetra::drawn_text_width(runtime, size), 7}), 2, color);
        break;
    }
    case PackLook::hint:
        kinetra::draw_text(runtime, "RIGHT CLICK: " + std::to_string(preview.pack) + " HUNTERS", hint_at, 1,
                           color);
        break;
    }
}

/// What the selected tool would do under the pointer: its ring in the world and, for FIRE and
/// STONE, the hint beside it. Not drawn while the pointer is on the toolbar or the brain panel.
void draw_hand_preview(Runtime &runtime, const Application &application, bool brain_shown) {
    const auto mouse = runtime.input().mouse;
    if (!pointer_on_world(runtime, brain_shown))
        return;
    const auto preview = application.hand_preview(runtime.camera.screen_to_world(mouse));
    const auto color =
        preview.ready ? hand_tool_color(runtime.theme(), application.hand_tool) : runtime.theme().colors.dim;
    if (preview.radius > 0)
        kinetra::draw_debug_circle(runtime, preview.center, preview.radius, color);
    const auto hint_at = kinetra::overlay::snapped(mouse + Vec2{16, 8});
    if (preview.pack > 0) {
        draw_pack(runtime, application, preview, color, hint_at);
        if (pack_look == PackLook::hint)
            return;
    }
    if (!preview.hint.empty())
        kinetra::draw_text(runtime, preview.hint, hint_at, 1, color);
}

/// The habitat's title: a small panel at the top, centered, or right of the hand's toolbar
/// where the window is too narrow for that, with the name of the world's configuration.
kinetra::Aabb habitat_title(Vec2 viewport, std::string_view label) {
    constexpr float pad = 8, height = HandToolbar::height - 2 * HandToolbar::inset;
    const Vec2 size{kinetra::text_width(label) + 2 * pad, height};
    const float left = std::max(viewport.x / 2 - size.x / 2, HandToolbar::bounds().max.x + pad);
    const Vec2 corner{left, HandToolbar::inset};
    return {corner, corner + size};
}

void draw_habitat_title(Runtime &runtime, const Application &application) {
    const auto label = configuration_label(configuration_of(application.world().settings()));
    const auto box = habitat_title(runtime.camera.viewport, label);
    const auto size = box.max - box.min;
    kinetra::overlay::draw_rectangle(runtime, box.min, size, runtime.theme().colors.surface);
    kinetra::overlay::draw_outline(runtime, box.min, size, 1, runtime.theme().colors.border);
    kinetra::draw_text(runtime, label, kinetra::overlay::snapped(box.min + Vec2{8, (size.y - 7) / 2}), 1,
                       runtime.theme().colors.text);
}

/// One line (#1032, look A of the plan): the ring around the creature the camera follows,
/// in its radii and in screen pixels; how long the first child's mark shows, in simulated
/// seconds; and the ladder's chips at the top, in screen pixels.
constexpr float line_ring_radii = 1.9f, line_ring_pixels = 3;
constexpr double first_child_seconds = 2.5;
constexpr float chip_width = 92, chip_gap = 6;

/// The share of the energy that splits `creature` (evo::WorldSettings::breed_energy, scaled
/// by its mass), from 0 to 1: how full its ring is.
float split_share(const WorldSettings &settings, const Creature &creature) {
    return std::clamp(creature.energy / (settings.breed_energy * scale_of(creature.body).mass), 0.f, 1.f);
}

/// The chips of the ladder at the top, in rung order: centered, or right of the hand's
/// toolbar where the window is too narrow for that, as the habitat's title. Where the row
/// does not fit between the toolbar and the right edge, the chips narrow to fit it.
std::array<kinetra::Aabb, rung_count> ladder_chips(Vec2 viewport) {
    constexpr float height = HandToolbar::height - 2 * HandToolbar::inset;
    constexpr float gaps = (rung_count - 1) * chip_gap;
    const float after_toolbar = HandToolbar::bounds().max.x + 8, right = viewport.x - 12;
    const float width = std::min(chip_width, (right - after_toolbar - gaps) / rung_count);
    const float row = rung_count * width + gaps;
    float left = std::max(viewport.x / 2 - row / 2, after_toolbar);
    std::array<kinetra::Aabb, rung_count> chips{};
    for (auto &chip : chips) {
        chip = {{left, HandToolbar::inset}, {left + width, HandToolbar::inset + height}};
        left += width + chip_gap;
    }
    return chips;
}

/// Whether the chips are wide enough for a rung's name and its time; narrower chips show the
/// names alone, and a reached rung is still filled.
bool chips_hold_times(const std::array<kinetra::Aabb, rung_count> &chips) {
    return chips.front().max.x - chips.front().min.x >= kinetra::text_width("FIELD 10:00") + 14;
}

/// A chip's text: the rung, and once reached its simulated time, rounded to whole seconds as
/// tools/evo_observe/pace.py prints them: `CAMP 0:28`. Without `timed`, the rung alone.
std::string chip_text(const Ladder &ladder, Rung rung, float tick_seconds, bool timed) {
    std::string text(rung_name(rung));
    if (const auto &reached = ladder.reached(rung); reached && timed) {
        const auto seconds =
            std::lround(static_cast<double>(reached->tick) * static_cast<double>(tick_seconds));
        const auto second = seconds % 60;
        text += " " + std::to_string(seconds / 60) + (second < 10 ? ":0" : ":") + std::to_string(second);
    }
    return text;
}

/// The explain card of the chip of `rung`.
std::string_view chip_card(Rung rung) {
    constexpr std::array<std::string_view, rung_count> cards{
        "evo.line.child", "evo.line.camp", "evo.line.fire", "evo.line.hut", "evo.line.field"};
    return cards.at(static_cast<std::size_t>(rung));
}

/// The ladder in place of the habitat's title: a reached rung's chip is filled with its time,
/// the next one outlined in the accent, the rest dim.
/// Where the clock stands: centered under the ladder's chips, as wide as `text`.
kinetra::Aabb night_clock_rect(Vec2 viewport, std::string_view text) {
    const auto chips = ladder_chips(viewport);
    const float width = kinetra::text_width(text);
    const float center = (chips.front().min.x + chips.back().max.x) / 2;
    const float top = chips.front().max.y + 6;
    return {{center - width / 2, top}, {center + width / 2, top + 8}};
}

/// The clock under the ladder, amber by night (#1048).
void draw_night_clock(Runtime &runtime, const World &world) {
    const auto clock = world.night_clock();
    if (!clock)
        return;
    const auto text = night_clock_text(*clock);
    const auto rect = night_clock_rect(runtime.camera.viewport, text);
    kinetra::draw_text(runtime, text, kinetra::overlay::snapped(rect.min), 1,
                       clock->night ? clock_by_night : runtime.theme().colors.text);
}

void draw_ladder(Runtime &runtime, const Application &application) {
    const auto &colors = runtime.theme().colors;
    const auto &ladder = application.ladder();
    const auto chips = ladder_chips(runtime.camera.viewport);
    const bool timed = chips_hold_times(chips);
    const auto next = ladder.next();
    for (const auto rung : all_rungs) {
        const auto &chip = chips.at(static_cast<std::size_t>(rung));
        const bool reached = ladder.reached(rung).has_value();
        const auto size = chip.max - chip.min;
        kinetra::overlay::draw_rectangle(runtime, chip.min, size, reached ? colors.accent : colors.surface);
        kinetra::overlay::draw_outline(runtime, chip.min, size, 1,
                                       rung == next ? colors.accent : colors.border);
        kinetra::draw_text(runtime,
                           chip_text(ladder, rung, application.world().settings().tick_seconds, timed),
                           kinetra::overlay::snapped(chip.min + Vec2{7, (size.y - 7) / 2}), 1,
                           reached        ? colors.surface
                           : rung == next ? colors.bright
                                          : colors.dim);
    }
}

/// Where a creature's name is drawn in a world of one line: centered above its ring, at twice
/// the size for the creature the camera follows. Screen pixels.
kinetra::Aabb line_name_box(const kinetra::Camera2D &camera, const WorldSettings &settings, Vec2 at,
                            float body_size, std::string_view name, bool followed) {
    const float scale = followed ? 2.f : 1.f;
    const float radius = settings.creature_radius * body_size * line_ring_radii * camera.pixels_per_unit;
    const Vec2 size{kinetra::text_width(name) * scale, 7 * scale};
    const auto corner =
        kinetra::overlay::snapped(camera.world_to_screen(at) - Vec2{size.x / 2, radius + size.y + 8});
    return {corner, corner + size};
}

/// Where the first child's mark says FIRST CHILD, `age` from 0 to 1 through its seconds: it
/// rises from above the child as the mark widens. Screen pixels.
kinetra::Aabb first_child_text(const kinetra::Camera2D &camera, Vec2 at, float age) {
    constexpr std::string_view text = "FIRST CHILD";
    const Vec2 size{kinetra::text_width(text), 7};
    const auto corner =
        kinetra::overlay::snapped(camera.world_to_screen(at) - Vec2{size.x / 2, 46 + 20 * age});
    return {corner, corner + size};
}

/// How far the first child's mark is through its seconds, from 0 to 1, while it shows.
std::optional<float> first_child_age(const Application &application) {
    const auto &child = application.first_child();
    if (!child)
        return std::nullopt;
    const auto &world = application.world();
    const double seconds = static_cast<double>(world.ticks() - child->tick) * world.settings().tick_seconds;
    if (seconds >= first_child_seconds)
        return std::nullopt;
    return static_cast<float>(seconds / first_child_seconds);
}

/// A ring of `radius` around `at`, `width` screen pixels wide, filled clockwise from the top to
/// `share` in `full` and the rest in `empty`.
void draw_ring(Runtime &runtime, Vec2 at, float radius, float share, float width, Color full, Color empty) {
    constexpr int steps = 72;
    const float line = width / runtime.camera.pixels_per_unit;
    const float turn = 2 * std::numbers::pi_v<float>;
    for (int step = 0; step < steps; ++step) {
        const float from = static_cast<float>(step) / steps, to = static_cast<float>(step + 1) / steps;
        runtime.renderer().line(at + kinetra::rotated(Vec2{0, -radius}, from * turn),
                                at + kinetra::rotated(Vec2{0, -radius}, to * turn), line,
                                (from + to) / 2 <= share ? full : empty);
    }
}

/// A world of one line over the meadow: the ring of the selected creature, filling toward its
/// split; every name the line was given, above its creature; and the first child's mark.
void draw_line(Runtime &runtime, const Application &application) {
    const auto &world = application.world();
    const auto &settings = world.settings();
    const auto &colors = runtime.theme().colors;
    const auto *ringed = application.selected();
    if (ringed)
        draw_ring(runtime, application.drawn(*ringed).position,
                  settings.creature_radius * ringed->body.size * line_ring_radii,
                  split_share(settings, *ringed), line_ring_pixels, colors.accent,
                  scaled(colors.border, 0.8f));
    for (const auto &creature : world.creatures()) {
        const auto name = application.name_of(creature.id);
        if (name.empty())
            continue;
        const bool followed = ringed && ringed->id == creature.id;
        const auto box = line_name_box(runtime.camera, settings, application.drawn(creature).position,
                                       creature.body.size, name, followed);
        kinetra::draw_text(runtime, name, box.min, followed ? 2.f : 1.f, colors.bright);
    }
    if (const auto age = first_child_age(application)) {
        const auto at = application.first_child()->at;
        kinetra::draw_debug_circle(runtime, at, settings.creature_radius * (1.5f + 4 * *age),
                                   scaled(colors.accent, 1 - *age));
        kinetra::draw_text(runtime, "FIRST CHILD", first_child_text(runtime.camera, at, *age).min, 1,
                           colors.accent);
    }
}

/// Where draw_history() puts the population graph.
kinetra::Aabb history_box(Vec2 viewport) {
    const Vec2 corner{viewport.x - history_width - history_pad, viewport.y - history_height - history_pad};
    return {corner, corner + Vec2{history_width, history_height}};
}

} // namespace

void draw_hold_ring(Runtime &runtime, Vec2 at, float share) {
    // Around the finger's tip, wider than a fingertip, in screen pixels.
    constexpr float radius_pixels = 34, width_pixels = 5;
    const auto &colors = runtime.theme().colors;
    const auto &camera = runtime.camera;
    draw_ring(runtime, camera.screen_to_world(at), radius_pixels / camera.pixels_per_unit, share,
              width_pixels, colors.accent, scaled(colors.border, 0.8f));
}

bool on_tool_name(const kinetra::ui::TouchControls<PlayAction> &controls, const kinetra::ui::Theme &theme,
                  Vec2 viewport, Vec2 at) {
    if (!controls.shown())
        return false;
    const float scale = kinetra::DebugMenu::scale(viewport);
    bool on = false;
    for_each_tool_button(controls, [&](const kinetra::ui::TouchControlState &button, std::string_view name) {
        on = on || tool_name_rect(theme, scale, button, name).contains(at);
    });
    return on;
}

namespace {
/// overlay_legend_rows() for the overlays `shown`.
std::vector<kinetra::ui::LegendRow> legend_rows(const Application &application,
                                                const kinetra::ui::Theme &theme, const OverlayView &shown) {
    std::vector<kinetra::ui::LegendRow> rows;
    if (!application.debug || !application.overlays.any())
        return rows;
    const auto &world = application.world();
    const auto colors = overlay_colors(theme);
    const auto row = [&](Color swatch, std::string label, std::string_view card, std::string nothing) {
        const bool on = !hidden(application, label);
        rows.push_back({swatch, std::move(label), std::string(card), on, std::move(nothing)});
    };
    const bool settling = world.settings().settling;
    if (shown.territory) {
        if (shown.territory->shown.empty())
            row(census_color(theme, 0), std::string(territory_row), "evo.overlay.territory",
                "no grazer stood here in the last minute");
        for (const auto tribe : shown.territory->shown)
            row(census_color(theme, tribe), tribe_origin(world, tribe), "evo.overlay.territory", {});
    }
    if (shown.food)
        row(colors.food, std::string(food_row), "evo.overlay.food",
            largest(*shown.food) > 0 ? "" : "no food lies here");
    if (shown.light)
        row(colors.light, std::string(light_row), "evo.overlay.light",
            !settling                   ? "this world has no camps"
            : largest(*shown.light) > 0 ? ""
                                        : "no fire burns here");
    if (shown.smoke)
        row(colors.smoke, std::string(smoke_row), "evo.overlay.smoke",
            !settling                   ? "this world has no camps"
            : largest(*shown.smoke) > 0 ? ""
                                        : "no kiln smokes here");
    if (application.overlays.hearing)
        row(colors.hearing, std::string(hearing_row), "evo.overlay.hearing",
            shown.calls.empty() ? "no creature heard a call" : "");
    if (application.overlays.energy) {
        const std::string nothing = world.creatures().empty() ? "no creature lives" : "";
        row(colors.low, std::string(low_row), "evo.overlay.energy", nothing);
        row(colors.full, std::string(full_row), "evo.overlay.energy", nothing);
    }
    return rows;
}
} // namespace

std::vector<kinetra::ui::LegendRow> overlay_legend_rows(const Application &application,
                                                        const kinetra::ui::Theme &theme, kinetra::Aabb view) {
    if (!application.debug || !application.overlays.any())
        return {};
    return legend_rows(application, theme, overlay_view(application, view));
}

float overlay_legend_width(const kinetra::ui::Theme &theme, std::span<const kinetra::ui::LegendRow> rows) {
    using kinetra::ui::TextRole;
    const auto &metrics = theme.metrics;
    // As legend() lays a row out: padding, swatch, gap, label, gap, note, then the check's icon
    // (five pixels wide) and padding; the title row has the fold icon before its title.
    float widest = metrics.padding + 5 + metrics.gap +
                   kinetra::ui::text_width(theme, TextRole::heading, "Overlays") + metrics.padding;
    for (const auto &row : rows) {
        float width = metrics.padding + kinetra::ui::text_height(theme, TextRole::body) + metrics.gap +
                      kinetra::ui::text_width(theme, TextRole::body, row.label) + metrics.gap + 5 +
                      metrics.padding;
        if (const auto note = kinetra::ui::legend_note(row); !note.empty())
            width += kinetra::ui::text_width(theme, TextRole::small, note) + metrics.gap;
        widest = std::max(widest, width);
    }
    return std::max(legend_least_width, widest);
}

kinetra::ui::Rect overlay_legend_rect(const Application &application, const kinetra::ui::Theme &theme,
                                      Vec2 viewport, std::span<const kinetra::ui::LegendRow> rows) {
    const float scale = kinetra::DebugMenu::scale(viewport);
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    const kinetra::ui::Frame frame(none, theme, scale, state);
    const kinetra::ui::LegendState legend{application.legend_open};
    const float top = map_clear_top(application, theme, viewport);
    // As far up as the hint strip stood before #938 (34 pixels and its 22 scaled ones), so the
    // legend's place stays as it was and clear of the bottom-left touch controls' reach then.
    const float bottom = std::min(statistics_top(application, viewport), viewport.y - 34 - 22 * scale) - 6;
    const float height = std::min(kinetra::ui::legend_height(frame, rows.size(), legend), bottom - top);
    return {{kinetra::hud::margin, top}, {overlay_legend_width(theme, rows) * scale, std::max(0.f, height)}};
}

bool press_overlay_legend(Application &application, const kinetra::Input &input,
                          const kinetra::Camera2D &camera, const kinetra::ui::Theme &theme) {
    // The pointer's press: a left click, or a finger's tap (#1053).
    const auto point = kinetra::ui_actions(input).point;
    if (!point.started && !input.right_clicked)
        return false;
    auto rows = overlay_legend_rows(application, theme, camera_view(camera));
    if (rows.empty())
        return false;
    const auto rect = overlay_legend_rect(application, theme, camera.viewport, rows);
    if (!rect.contains(point.started ? point.position : input.mouse))
        return false;
    // A right click on the legend drops no food under it, and changes nothing.
    if (!point.started)
        return true;
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(input, theme, kinetra::DebugMenu::scale(camera.viewport), state);
    kinetra::ui::LegendState legend{application.legend_open};
    if (kinetra::ui::legend(frame, rect, "Overlays", rows, legend, "evo.overlay.legend"))
        for (const auto &row : rows) {
            if (row.on)
                application.legend_hidden.erase(row.label);
            else
                application.legend_hidden.insert(row.label);
        }
    application.legend_open = legend.open;
    return true;
}

namespace {
/// Draws the overlays' legend (overlay_legend_rows() for the overlays `shown`,
/// overlay_legend_rect()) with the kit, in the runtime's theme; nothing while no overlay shows.
void draw_overlay_legend(Runtime &runtime, const Application &application, const OverlayView &shown) {
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    auto rows = legend_rows(application, theme, shown);
    if (rows.empty())
        return;
    const auto viewport = runtime.camera.viewport;
    const auto rect = overlay_legend_rect(application, theme, viewport, rows);
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(viewport), state, &runtime);
    kinetra::ui::LegendState legend{application.legend_open};
    kinetra::ui::legend(frame, rect, "Overlays", rows, legend, "evo.overlay.legend");
}
/// Draws the chronicle feed of `application` (chronicle_feed(), feed_layout()) with the kit, in
/// the runtime's theme: each entry's time dim, its words in the theme's text, a discovery in its
/// accent, all at the entry's alpha. Nothing outside a settling world or before the first event.
void draw_chronicle(Runtime &runtime, const Application &application, bool brain_shown) {
    const auto &world = application.world();
    if (!world.settings().settling || world.chronicle().empty())
        return;
    const auto viewport = runtime.camera.viewport;
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const float scale = kinetra::DebugMenu::scale(viewport);
    const auto feed = chronicle_feed(world.chronicle(), static_cast<float>(world.seconds()),
                                     world.settings().tick_seconds, theme.motion);
    const auto layout = feed_layout(feed.size(), theme, scale, viewport, brain_shown);
    if (!layout)
        return;
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, scale, state, &runtime);
    kinetra::ui::panel(frame, layout->bounds, "Chronicle", "evo.hud.chronicle");
    const auto role = kinetra::ui::TextRole::body;
    // The time column as wide as the widest time in the feed, so a long run's times keep clear of the words.
    float widest = 0;
    for (const auto &entry : feed)
        widest = std::max(widest, kinetra::ui::text_width(theme, role, feed_time(entry.seconds)));
    const float time_width = (widest + 2 * theme.metrics.gap) * scale;
    for (std::size_t index = 0; index < feed.size(); ++index) {
        const auto &entry = feed[index];
        const auto &row = layout->rows[index];
        const float y = row.center().y - kinetra::ui::text_height(theme, role) * scale / 2;
        const auto faded = [&](Color color) { return see_through(color, color.a * entry.alpha); };
        kinetra::ui::draw_text(runtime, theme, role, feed_time(entry.seconds), {row.left(), y}, scale,
                               faded(theme.colors.dim));
        kinetra::ui::draw_text(runtime, theme, role,
                               feed_origin(application, entry.tribe) + " " + entry.words,
                               {row.left() + time_width, y}, scale,
                               faded(entry.discovery ? theme.colors.accent : theme.colors.text));
    }
}
} // namespace

kinetra::SettingsOverlay make_settings(Application &application, kinetra::Accessibility &accessibility,
                                       kinetra::SoundSettings &sound,
                                       std::vector<kinetra::ActionRow> my_data) {
    // SIM CONTROLS lists Evo's own keys; the time keys every lab shares are debug controls.
    std::vector<std::string> sim_controls{"CLICK  FOLLOW A CREATURE", "1 / 2  PICK HAND TOOL",
                                          "RIGHT CLICK  USE HAND TOOL", "WASD / ARROWS  FREE CAMERA",
                                          "G  NEXT GROUP"};
    auto rows = kinetra_lab::with_cards(
        kinetra_lab::settings_rows(application.statistics, application.debug, application.frame_times,
                                   accessibility, sound, sim_controls, {}, std::move(my_data)),
        "evo");
    return kinetra::SettingsOverlay(std::move(rows), &application.debug,
                                    {"HABITATS", kinetra::SessionRequest::configurations});
}

void render(Runtime &runtime, Application &application, const kinetra::SettingsOverlay &settings,
            const kinetra::DebugMenu &menu, std::optional<std::string_view> name_draft, bool explaining,
            const std::function<void(const kinetra::Camera2D &)> &on_top,
            const kinetra::ui::TouchControls<PlayAction> *controls) {
    runtime.begin(background);
    const auto &world = application.world();
    draw_meadow(runtime, application);
    // The overlays over the view, computed once for their drawing and their legend.
    std::optional<OverlayView> shown;
    if (application.debug && application.overlays.any())
        shown = overlay_view(application, camera_view(runtime.camera));
    if (application.debug)
        draw_debug_layers(runtime, world, application.layers);
    if (shown)
        draw_overlays(runtime, application, *shown);
    // The creature the camera follows by itself in a world of one line is not inspected: its
    // brain panel and senses open with a click (#1032).
    const auto *chosen = application.chosen();
    const bool of_line = application.one_line();
    std::size_t listeners = 0;
    if (chosen) {
        listeners = draw_call_listeners(runtime, world, *chosen);
        draw_selection(runtime, world, *chosen, application.drawn(*chosen).position);
        const auto name = application.selected_name();
        if (!name.empty() && !of_line)
            kinetra::draw_debug_label(runtime, chosen->position, name, selection_color, name_offset);
    }
    if (of_line)
        draw_line(runtime, application);
    // The drought's mark lies under the panels: its preview where the hand's preview shows.
    const bool hand_shown = !settings.visible() && !name_draft && !explaining;
    draw_drought_mark(runtime, application,
                      hand_shown && application.hand_tool == HandTool::drought &&
                          application.world().drought_ticks() == 0 &&
                          pointer_on_world(runtime, chosen != nullptr));
    if (application.statistics) {
        draw_statistics(runtime, application, controls);
        // The panels of the bottom corners rest while the touch controls take the corners.
        if (!touch_shown(controls)) {
            const float census_top = draw_census(runtime, application);
            draw_history(runtime, application);
            draw_flows(runtime, application, census_top);
            draw_chronicle(runtime, application, chosen != nullptr);
        }
    }
    if (chosen)
        draw_brain(runtime, application, *chosen, listeners, name_draft);
    if (!settings.visible() && !name_draft) {
        // In explain mode the pointer points at things, so the tool's ring stays away.
        if (!explaining)
            draw_hand_preview(runtime, application, chosen != nullptr);
        draw_hand_toolbar(runtime, application);
    }
    if (of_line) {
        draw_ladder(runtime, application);
        draw_night_clock(runtime, application.world());
    } else
        draw_habitat_title(runtime, application);
    draw_map(runtime, application);
    if (shown)
        draw_overlay_legend(runtime, application, *shown);
    if (const auto text = application.fire_feedback(); !text.empty()) {
        const float left = runtime.camera.viewport.x - kinetra::drawn_text_width(runtime, text) - 12;
        kinetra::draw_text(runtime, text, {left, top_right_line(application, 0)}, 1, flame_core);
    }
    draw_drought_countdown(runtime, application);
    if (application.frame_times)
        kinetra::draw_frame_times(runtime, runtime.pacer().frame_times());
    if (controls) {
        controls->draw(runtime, runtime.theme());
        if (controls->shown())
            draw_tool_names(runtime, *controls);
    }
    if (menu.visible)
        menu.draw(runtime, application.debug_entries());
    settings.draw(runtime);
    if (on_top)
        on_top(runtime.camera);
    runtime.end();
}

namespace {
kinetra::ui::Rect rect_of(kinetra::Aabb box) {
    return {box.min, box.max - box.min};
}

/// The pointer's reach around a line drawn a pixel wide, in screen pixels to either side.
constexpr float line_reach = 3;

/// What the debug layers and the selection draw this frame, as explain mode registers it.
struct Overlays {
    /// The creatures draw_debug_layers() draws a velocity, senses or goal for, the selected one
    /// first.
    std::vector<const Creature *> drawn;
    /// The creatures draw_call_listeners() links to the selected caller.
    std::vector<const Creature *> listeners;
    /// Where the selected creature is drawn; none without a selection.
    std::optional<Vec2> at;
    /// A body radius of one's sense reach in world units.
    float reach{};
};

Overlays overlays_of(const Application &application, const kinetra::Camera2D &camera,
                     const Creature *chosen) {
    const auto &world = application.world();
    const auto &settings = world.settings();
    const auto &layers = application.layers;
    Overlays overlays;
    overlays.reach = (1 + settings.sense.radii) * settings.creature_radius;
    const auto visible =
        camera_view(camera).expanded({overlays.reach * size_range[1], overlays.reach * size_range[1]});
    if (application.debug && (layers.velocity || layers.senses || layers.goals)) {
        if (chosen && visible.overlaps({chosen->position, chosen->position}))
            overlays.drawn.push_back(chosen);
        for (const auto &creature : world.creatures())
            if (&creature != chosen && visible.overlaps({creature.position, creature.position}))
                overlays.drawn.push_back(&creature);
    }
    if (chosen) {
        overlays.at = application.drawn(*chosen).position;
        for (const auto &creature : world.creatures())
            if (creature.heard_from == chosen->id)
                overlays.listeners.push_back(&creature);
    }
    return overlays;
}

/// Registers the circles of the debug layers and the selection: the SENSES circles, the
/// listeners' rings, the selected creature's reach and ring, and TERRAIN's outlines of the rocks. A circle
/// registers filled, so they go beneath everything that lies on the ground, which keeps its own card inside
/// one.
void explain_discs(kinetra::ui::Frame &frame, const Application &application, const kinetra::Camera2D &camera,
                   const Overlays &overlays, const Creature *chosen) {
    const auto &world = application.world();
    const auto &settings = world.settings();
    const auto disc = [&frame](Vec2 center, float radius, std::string_view card) {
        const std::array core{center};
        frame.explain_world(core, radius, card);
    };
    if (application.layers.senses)
        for (const auto *creature : overlays.drawn)
            disc(creature->position, overlays.reach * creature->body.size, "evo.layer.senses");
    for (const auto *listener : overlays.listeners)
        disc(listener->position, listener_ring * settings.creature_radius, "evo.object.listener");
    if (chosen) {
        const float own = settings.creature_radius * chosen->body.size;
        disc(*overlays.at, own * (1 + settings.sense.radii), "evo.object.reach");
        disc(*overlays.at, own * 1.5f, "evo.object.selection");
    }
    // TERRAIN's outline of a rock: a disc a line's reach wider than the rock, so its rim
    // outside the rock answers TERRAIN, also inside another circle, and the rock keeps its own card.
    if (application.debug && application.layers.terrain && !world.open_terrain())
        for (const auto &rock : world.rocks())
            disc(rock.position, rock.radius + camera.world_length(line_reach), "evo.layer.terrain");
}

/// Registers the lines of the debug layers and the selection, over the ground and beneath the
/// creatures' bodies, so a body keeps its card under its own lines: TERRAIN's outlines of walls
/// and of the open world's squares as their edges, so what they outline keeps its card, then
/// velocities, goals, the call's links and the selected creature's goal and attention.
void explain_lines(kinetra::ui::Frame &frame, const Application &application, const kinetra::Camera2D &camera,
                   const Overlays &overlays, const Creature *chosen) {
    const auto &world = application.world();
    const auto &settings = world.settings();
    const auto &layers = application.layers;
    const float width = camera.world_length(line_reach);
    const auto segment = [&frame, width](Vec2 from, Vec2 to, std::string_view card) {
        const std::array core{from, to};
        frame.explain_world(core, width, card);
    };
    if (application.debug && layers.terrain) {
        const auto outline = [&segment](kinetra::Aabb area) {
            const std::array corners{area.min, Vec2{area.max.x, area.min.y}, area.max,
                                     Vec2{area.min.x, area.max.y}};
            for (std::size_t corner = 0; corner < corners.size(); ++corner)
                segment(corners[corner], corners[(corner + 1) % corners.size()], "evo.layer.terrain");
        };
        if (const auto *terrain = world.open_terrain()) {
            terrain->each(camera_view(camera), [&](const OpenTile &tile) { outline(tile.area); });
        } else {
            for (const auto wall : world.walls())
                outline(wall);
        }
    }
    for (const auto *creature : overlays.drawn) {
        if (layers.goals)
            if (const auto goal = world.attractor_of(*creature))
                segment(creature->position, *goal, "evo.layer.goals");
        if (layers.velocity) {
            const float own = overlays.reach * creature->body.size;
            const auto arrow = kinetra::arrow_vector(
                creature->velocity, settings.max_speed * scale_of(creature->body).speed, own);
            segment(creature->position, creature->position + arrow, "evo.layer.velocity");
        }
    }
    const float ring = listener_ring * settings.creature_radius,
                arrow_length = listener_arrow * settings.creature_radius;
    for (const auto *listener : overlays.listeners) {
        segment(chosen->position, listener->position, "evo.object.listener");
        const auto direction = kinetra::normalized(listener->velocity);
        segment(listener->position + direction * ring, listener->position + direction * (ring + arrow_length),
                "evo.object.listener");
    }
    if (chosen) {
        if (const auto attractor = world.attractor_of(*chosen))
            segment(*overlays.at, *attractor, "evo.object.goal");
        // Computed again for the attention, as draw_brain() does: one creature a frame.
        const auto state = brain_state(application, *chosen);
        if (state.mind)
            if (const auto line = attention_line(world, *chosen, state.objects, state.thought.attention))
                segment(line->from, line->to, "evo.brain.attention");
    }
}

/// Registers the box `area` of the world with `card`.
void explain_box(kinetra::ui::Frame &frame, kinetra::Aabb area, std::string_view card) {
    const std::array core{area.min, Vec2{area.max.x, area.min.y}, area.max, Vec2{area.min.x, area.max.y}};
    frame.explain_world(core, 0, card);
}

/// Registers the disc of `radius` around `center` with `card`.
void explain_disc(kinetra::ui::Frame &frame, Vec2 center, float radius, std::string_view card) {
    const std::array core{center};
    frame.explain_world(core, radius, card);
}

/// Lists in `live`, when given, the entries `frame` registered from `first` on as pieces of the
/// camp at `camp` in World::camps().
void note_camp(const kinetra::ui::Frame &frame, std::vector<LiveObject> *live, std::size_t first,
               std::size_t camp) {
    if (live)
        for (auto entry = first; entry < frame.explained().entries().size(); ++entry)
            live->push_back({entry, true, static_cast<std::uint32_t>(camp)});
}

/// Registers the ground of the camps as draw_camp_grounds() draws it: a working kiln's smoke,
/// a fire's light, then each camp's trodden ground, the shelter of its huts and its field,
/// each listed in `live` as its camp's.
void explain_camp_grounds(kinetra::ui::Frame &frame, const World &world, std::vector<LiveObject> *live) {
    const auto &settings = world.settings();
    for (std::size_t index = 0; index < world.camps().size(); ++index)
        if (const auto &camp = world.camps()[index]; camp.kiln && camp.kiln->working) {
            const auto first = frame.explained().entries().size();
            explain_disc(frame, camp.kiln->center, settings.smoke_reach, "evo.camp.smoke");
            note_camp(frame, live, first, index);
        }
    for (std::size_t index = 0; index < world.camps().size(); ++index)
        if (const auto &camp = world.camps()[index]; camp.fire) {
            const auto first = frame.explained().entries().size();
            explain_disc(frame, camp.center, settings.fire_glow, "evo.camp.glow");
            note_camp(frame, live, first, index);
        }
    for (std::size_t index = 0; index < world.camps().size(); ++index) {
        const auto &camp = world.camps()[index];
        const auto first = frame.explained().entries().size();
        explain_disc(frame, camp.center, settings.camp_radius, "evo.camp.ground");
        for (std::size_t hut = 0; hut < camp.hut_count; ++hut)
            explain_disc(frame, camp.huts[hut], settings.hut_shelter, "evo.camp.shelter");
        if (camp.field)
            explain_disc(frame, camp.field->center, settings.field_radius, "evo.camp.field");
        note_camp(frame, live, first, index);
    }
}

/// Registers what stands in the camps as draw_camps() draws it: the pile, the hearth, the
/// fire, the huts, the kiln, the mine, the engine and the waiting carts, each listed in `live`
/// as its camp's.
void explain_camps(kinetra::ui::Frame &frame, const World &world, std::vector<LiveObject> *live) {
    const auto &settings = world.settings();
    const float unit = settings.creature_radius;
    const auto centered = [](Vec2 center, Vec2 half) { return kinetra::Aabb{center - half, center + half}; };
    for (std::size_t index = 0; index < world.camps().size(); ++index) {
        const auto &camp = world.camps()[index];
        const auto first = frame.explained().entries().size();
        if (const auto pile = pile_box(camp, settings))
            explain_box(frame, *pile, "evo.camp.pile");
        if (camp.hearth)
            explain_disc(frame, camp.center, (parts::hearth_ring + parts::hearth_stone) * unit,
                         "evo.camp.hearth");
        if (camp.fire)
            explain_disc(frame, camp.center, parts::flame * unit, "evo.camp.fire");
        for (std::size_t hut = 0; hut < camp.hut_count; ++hut) {
            const auto at = camp.huts[hut];
            const float top = parts::roof_rise + parts::hut_roof.y;
            explain_box(frame,
                        {at - Vec2{parts::hut_roof.x, parts::hut_walls.y} * unit,
                         at + Vec2{parts::hut_roof.x, top} * unit},
                        "evo.camp.hut");
        }
        if (camp.kiln)
            explain_box(frame, centered(camp.kiln->center, parts::kiln * unit), "evo.camp.kiln");
        if (camp.mine)
            explain_box(frame, centered(camp.mine->center, parts::mine * unit), "evo.camp.mine");
        if (const auto engine = engine_center(camp, settings))
            explain_box(frame, centered(*engine, parts::engine * unit), "evo.camp.engine");
        for (int cart = 0; cart < camp.carts; ++cart)
            explain_disc(frame, cart_center(camp, settings, cart), (parts::wheels + parts::wheel) * unit,
                         "evo.camp.cart");
        note_camp(frame, live, first, index);
    }
}

/// Registers what `creature` carries as draw_meadow() draws it after its body, `radius` wide
/// with `core` along its spine: the spark of fire, its cart, its stones or wedge, and its load.
void explain_carried(kinetra::ui::Frame &frame, const Application &application, const Creature &creature,
                     float radius, float core) {
    const auto pose = application.drawn(creature);
    if ((creature.know_how & static_cast<std::uint8_t>(Craft::fire)) != 0 || creature.cart) {
        const auto spine = body_spine(pose, core, radius, application.gait_phase(creature.id).value_or(0));
        const auto [back, behind] = back_of(spine, core, pose.facing);
        if ((creature.know_how & static_cast<std::uint8_t>(Craft::fire)) != 0)
            explain_disc(frame, back + behind * (radius * parts::spark_behind), radius * parts::spark,
                         "evo.object.spark");
        if (creature.cart)
            explain_disc(frame, back + behind * (parts::cart_behind * radius),
                         (parts::wheels + parts::wheel) * radius, "evo.camp.cart");
    }
    const auto above = pose.position + Vec2{0, parts::carried_above * radius};
    if (creature.crafting.materials != Materials::empty)
        explain_box(frame, {above - parts::carried * radius, above + parts::carried * radius},
                    "evo.object.carried");
    const int load = creature.carried[0] + creature.carried[1];
    if (load > 0) {
        const auto first = above - Vec2{parts::load_start * radius, 0};
        const std::array line{first,
                              first + Vec2{parts::load_step * radius * static_cast<float>(load - 1), 0}};
        frame.explain_world(line, parts::load_reach * radius, "evo.object.load");
    }
}

/// The sense groups of the brain panel, in its rows, each with its card: the rows of a group
/// mean the same thing for another sector or axis.
struct SenseGroup {
    std::size_t first, count;
    std::string_view card;
};
constexpr std::array<SenseGroup, 7> sense_groups{{
    {senses::attractor_forward, 3, "evo.brain.goal"},
    {senses::speed, 1, "evo.brain.speed"},
    {senses::hunger, 1, "evo.brain.hunger"},
    {senses::neighbors, senses::sectors, "evo.brain.neighbors"},
    {senses::obstacles, senses::sectors, "evo.brain.rocks"},
    {senses::hunters, senses::sectors, "evo.brain.hunters"},
    {senses::heard_forward, 3, "evo.brain.hear"},
}};
static_assert(sense_groups.back().first + sense_groups.back().count == senses::count,
              "the sense groups cover every sense");

/// Registers the brain panel of `creature` as draw_brain() draws it: the panel, its title, its
/// buttons, the sense groups, the weights, the hidden units and the actions; a mind's attention,
/// and the TD error while it shows.
void explain_brain(kinetra::ui::Frame &frame, const Application &application, const Creature &creature,
                   Vec2 viewport, bool naming) {
    const auto &world = application.world();
    const auto panel = brain_panel(viewport);
    const auto corner = panel.bounds.min;
    const auto text = [&frame](Vec2 at, std::string_view line, std::string_view card) {
        frame.explain({at, {kinetra::text_width(line), 8}}, card);
    };
    frame.explain(rect_of(panel.bounds), "evo.brain.panel");
    text(corner + Vec2{brain_pad, 8}, brain_title(creature), "evo.brain.title");
    frame.explain(rect_of(panel.camera_button), "evo.brain.camera");
    std::size_t listeners = 0;
    for (const auto &other : world.creatures())
        listeners += other.heard_from == creature.id ? std::size_t{1} : std::size_t{0};
    if (const auto heard = heard_by(creature, listeners); !heard.empty())
        text({panel.camera_button.max.x + 12, panel.camera_button.min.y + 6}, heard, "evo.brain.heard_by");
    frame.explain(rect_of(panel.name_button), "evo.brain.name");
    if (naming)
        text(panel.name_button.min + Vec2{0, 22}, naming_keys, "evo.brain.naming");

    const auto rows = brain_rows(viewport);
    constexpr float half_row = brain_row / 2, half_node = brain_node / 2;
    const float last_row = rows.sense_at(senses::count - 1).y + half_row;
    frame.explain(
        {{rows.sense_x + half_node + 2, rows.first - half_row},
         {rows.action_x - half_node - rows.sense_x - half_node - 4, last_row - rows.first + half_row}},
        "evo.brain.weights");
    for (const auto &group : sense_groups)
        frame.explain({{corner.x + brain_pad - 2, rows.sense_at(group.first).y - half_row},
                       {rows.sense_x + half_node + 2 - corner.x - brain_pad,
                        brain_row * static_cast<float>(group.count)}},
                      group.card);
    // The units with a mind's frame, time constant and drive square beside each.
    const auto top = brain_unit(viewport, 0), bottom = brain_unit(viewport, hidden_count - 1);
    frame.explain(
        {{top.x - 32, top.y - half_node - 2}, {32 + brain_node + 4, bottom.y - top.y + brain_node + 4}},
        "evo.brain.hidden");
    constexpr std::array<std::string_view, output_count> action_cards{"evo.brain.forward", "evo.brain.left",
                                                                      "evo.brain.call"};
    for (std::size_t o = 0; o < output_count; ++o) {
        const float width = std::max(brain_node, kinetra::text_width(action_names[o]));
        const auto at = rows.actions[o];
        // Its square, and its name under it.
        frame.explain({{at.x - width / 2, at.y - half_node}, {width, half_node + 17}}, action_cards[o]);
    }
    if (creature.learned.kind() == BrainKind::mind)
        frame.explain(rect_of(attention_panel(viewport)), "evo.brain.attention");
    if (const auto surprise = surprise_text(world, creature); !surprise.empty())
        text(rows.actions[2] + Vec2{-24, 24}, surprise, "evo.brain.surprise");
}
} // namespace

PlayAction tool_action(HandTool tool) {
    switch (tool) {
    case HandTool::food:
        break;
    case HandTool::fire:
        return PlayAction::fire;
    case HandTool::stone:
        return PlayAction::stone;
    case HandTool::drought:
        return PlayAction::drought;
    case HandTool::hunters:
        return PlayAction::hunters;
    }
    return PlayAction::food;
}

const kinetra::Bindings<PlayAction> &bindings() {
    static const kinetra::Bindings<PlayAction> evo = [] {
        using kinetra::Key;
        kinetra::Bindings<PlayAction> result;
        result.move = kinetra_lab::bindings().move;
        // A drag pans by touch only: the right button places the hand's tool (#1053).
        result.pan = {};
        for (std::size_t index = 0; index < hand_tools.size(); ++index)
            result[tool_action(hand_tools[index])] = {{{tool_keys[index]}}, {}};
        result[PlayAction::next_cluster] = {{{Key::g}}, {}};
        return result;
    }();
    return evo;
}

kinetra::ui::TouchControls<PlayAction> touch_controls() {
    namespace ui = kinetra::ui;
    return ui::TouchControls<PlayAction>{
        {ui::move_stick<PlayAction>(),
         ui::action_button(PlayAction::food, "1", ui::TouchCorner::bottom_right),
         ui::action_button(PlayAction::fire, "2", ui::TouchCorner::bottom_right),
         ui::action_button(PlayAction::stone, "3", ui::TouchCorner::bottom_right),
         ui::action_button(PlayAction::drought, "4", ui::TouchCorner::bottom_right),
         ui::action_button(PlayAction::hunters, "5", ui::TouchCorner::bottom_right),
         ui::action_button(PlayAction::next_cluster, "G", ui::TouchCorner::bottom_left)}};
}

float StatisticsPlace::line_top(Vec2 viewport, int line) const {
    if (scale == kinetra::hud::text_scale)
        return kinetra::hud::line_top(viewport, line);
    return viewport.y -
           static_cast<float>(line) * kinetra::hud::line_height * scale / kinetra::hud::text_scale;
}

StatisticsPlace statistics_place(const Application &application, Vec2 viewport,
                                 const kinetra::ui::TouchControls<PlayAction> *controls,
                                 const kinetra::ui::Theme &theme) {
    if (!touch_shown(controls))
        return {kinetra::hud::margin, kinetra::hud::text_scale};
    float widest = 0;
    for (const auto &line : statistics_text(application))
        widest = std::max(widest, kinetra::text_width(line.text));
    // Between the inner edges of the left corner's controls and the right corner's.
    float left = 0, right = viewport.x;
    for (const auto &state : controls->states())
        if (state.center.x < viewport.x / 2)
            left = std::max(left, state.center.x + state.radius);
        else
            right = std::min(right, state.center.x - state.radius);
    // The tools' names beside their buttons (#1053) are the controls' too.
    const float name_scale = kinetra::DebugMenu::scale(viewport);
    for_each_tool_button(*controls, [&](const kinetra::ui::TouchControlState &button, std::string_view name) {
        const auto rect = tool_name_rect(theme, name_scale, button, name);
        if (button.center.x < viewport.x / 2)
            left = std::max(left, rect.corner.x + rect.size.x);
        else
            right = std::min(right, rect.corner.x);
    });
    const float room = std::max(0.f, right - left);
    const float scale =
        widest > 0 ? std::clamp((room - 2 * kinetra::hud::margin) / widest, 0.f, kinetra::hud::text_scale)
                   : kinetra::hud::text_scale;
    return {(left + right - widest * scale) / 2, scale};
}

float statistics_top(const Application &application, Vec2 viewport,
                     const kinetra::ui::TouchControls<PlayAction> *controls,
                     const kinetra::ui::Theme &theme) {
    if (!application.statistics)
        return viewport.y;
    if (touch_shown(controls)) {
        int highest = 0;
        for (const auto &line : statistics_text(application))
            highest = std::max(highest, line.line);
        return statistics_place(application, viewport, controls, theme).line_top(viewport, highest);
    }
    const auto &world = application.world();
    // The census panel as the default theme lays it out (the runtime's theme by default).
    const float census = census_layout(census_panel(application), kinetra::ui::default_theme(),
                                       kinetra::DebugMenu::scale(viewport), census_bottom(world, viewport))
                             .bounds.top();
    float top = std::min(census, history_box(viewport).min.y);
    if (world.plants())
        if (const auto panel =
                flows_panel(census, map_clear_top(application, kinetra::ui::default_theme(), viewport)))
            top = std::min(top, panel->bounds.min.y);
    return top;
}

float feed_alpha(float age, const kinetra::ui::Motion &motion) {
    const float fade = feed_fade_seconds * motion.transition_scale;
    if (!(fade > 0) || age <= feed_hold_seconds)
        return 1;
    const float share = std::min(1.f, (age - feed_hold_seconds) / fade);
    return 1 - share * (1 - feed_faintest);
}

std::string_view event_card(EventKind kind) {
    switch (kind) {
    case EventKind::camp_founded:
        return "evo.chronicle.camp_founded";
    case EventKind::craft_found:
        return "evo.chronicle.craft_found";
    case EventKind::fire_lit:
        return "evo.chronicle.fire_lit";
    case EventKind::fire_out:
        return "evo.chronicle.fire_out";
    case EventKind::built:
        return "evo.chronicle.built";
    case EventKind::camp_left:
        return "evo.chronicle.camp_left";
    case EventKind::night_lit:
        return "evo.chronicle.night_lit";
    case EventKind::night_dark:
        return "evo.chronicle.night_dark";
    case EventKind::died_in_night:
        return "evo.chronicle.died_in_night";
    }
    return "evo.hud.chronicle";
}

namespace {
/// The crafts in words, in the ladder's order.
constexpr std::array<std::string_view, craft_count> craft_words{
    "fire", "building", "farming", "the wheel", "smelting", "the engine", "mining"};

/// The crafts of the bits of `known` (a bit per Craft) in words, in the ladder's order,
/// separated by commas; `none` when it holds none.
std::string crafts_in_words(std::uint8_t known, std::string_view none) {
    std::string words;
    for (std::size_t rung = 0; rung < craft_count; ++rung)
        if ((known & static_cast<std::uint8_t>(ladder[rung])) != 0)
            words += (words.empty() ? "" : ", ") + std::string(craft_words[rung]);
    return words.empty() ? std::string(none) : words;
}
} // namespace

std::vector<FeedEntry> chronicle_feed(std::span<const Event> chronicle, float now, float tick_seconds,
                                      const kinetra::ui::Motion &motion) {
    const auto &crafts = craft_words;
    std::vector<FeedEntry> feed;
    const std::size_t shown = std::min(feed_length, chronicle.size());
    for (std::size_t index = chronicle.size(); index-- > chronicle.size() - shown;) {
        const auto &event = chronicle[index];
        std::size_t rung = 0;
        while (rung + 1 < craft_count && ladder[rung] != event.craft)
            ++rung;
        std::string words;
        switch (event.kind) {
        case EventKind::camp_founded:
            words = "founded a camp";
            break;
        case EventKind::craft_found:
            words = "found " + std::string(crafts[rung]);
            break;
        case EventKind::fire_lit:
            words = "lit a fire";
            break;
        case EventKind::fire_out:
            words = "lost a fire";
            break;
        case EventKind::built: {
            const auto built = built_words(event.craft);
            words =
                std::string(built.verb) + " " + std::string(built.article) + " " + std::string(built.thing);
            break;
        }
        case EventKind::camp_left:
            words = "left a camp";
            break;
        case EventKind::night_lit:
            words = "kept a fire as night fell";
            break;
        case EventKind::night_dark:
            words = "had no fire as night fell: hunters come";
            break;
        case EventKind::died_in_night:
            words = "died out in the night: no fire kept the hunters off";
            break;
        }
        const float seconds =
            static_cast<float>(static_cast<double>(event.tick) * static_cast<double>(tick_seconds));
        feed.push_back({.seconds = seconds,
                        .alpha = feed_alpha(now - seconds, motion),
                        .tribe = event.tribe,
                        .words = std::move(words),
                        .card = event_card(event.kind),
                        .discovery = event.kind == EventKind::craft_found});
    }
    return feed;
}

std::string night_clock_text(const World::NightClock &clock) {
    const int left = clock.seconds_left;
    return (clock.night ? "NIGHT " : "DAY ") + std::to_string(clock.count) +
           (clock.night ? "  DAWN IN " : "  NIGHT IN ") + std::to_string(left / 60) + ":" +
           (left % 60 < 10 ? "0" : "") + std::to_string(left % 60);
}

std::string feed_time(float seconds) {
    char text[32];
    std::snprintf(text, sizeof text, "%.0f s", static_cast<double>(seconds));
    return text;
}

std::optional<FeedLayout> feed_layout(std::size_t entries, const kinetra::ui::Theme &theme, float scale,
                                      Vec2 viewport, bool brain_shown) {
    const auto &metrics = theme.metrics;
    const float row = metrics.row_height * scale, gap = metrics.gap * scale, pad = metrics.padding * scale;
    const auto rows = static_cast<float>(entries);
    const float height = row + 2 * pad + rows * row + std::max(0.f, rows - 1) * gap;
    const float width = feed_width * scale;
    const auto graph = history_box(viewport);
    const float right = graph.max.x, bottom = graph.min.y - 6;
    FeedLayout layout;
    layout.bounds = {{right - width, bottom - height}, {width, height}};
    if (layout.bounds.top() < flows_panel_clear_top)
        return std::nullopt;
    if (brain_shown && layout.bounds.top() < attention_panel(viewport).max.y + 6 &&
        layout.bounds.left() < attention_panel(viewport).max.x)
        return std::nullopt;
    // The rows, as kinetra::ui::panel() leaves them: below the title bar, inside the padding.
    float top = bottom - height + row + pad;
    for (std::size_t index = 0; index < entries; ++index, top += row + gap)
        layout.rows.push_back({{right - width + pad, top}, {width - 2 * pad, row}});
    return layout;
}

std::string live_values(const Application &application, const LiveObject &object) {
    const auto &world = application.world();
    const auto &rules = world.settings();
    char line[160];
    if (object.camp) {
        if (object.object >= world.camps().size())
            return {};
        const auto &camp = world.camps()[object.object];
        const char *fire = camp.fire ? "fire burns" : camp.hearth ? "hearth cold" : "no hearth yet";
        std::snprintf(line, sizeof line, "Camp of %s: %s. Store: %d wood, %d stone",
                      tribe_origin(world, camp.tribe).c_str(), fire,
                      camp.stock[static_cast<std::size_t>(Material::wood)],
                      camp.stock[static_cast<std::size_t>(Material::stone)]);
        std::string text = line;
        if (camp.kiln || camp.metal > 0)
            text += ", " + std::to_string(camp.metal) + " metal";
        return text + " pieces. Crafts made here: " + crafts_in_words(camp.shows, "none yet") + ".";
    }
    const auto creature = std::ranges::find_if(
        world.creatures(), [&object](const Creature &one) { return one.id == object.object; });
    if (creature == world.creatures().end())
        return {};
    std::string text;
    if (const auto name = application.name_of(creature->id); !name.empty())
        text = std::string(name) + ", ";
    std::snprintf(line, sizeof line, "%s of %s, generation %u. Age %.0f of %.0f s, energy %.1f of %.1f",
                  creature->role == Role::hunter ? "Hunter" : "Grazer",
                  tribe_origin(world, creature->tribe).c_str(), creature->generation,
                  static_cast<double>(creature->age), static_cast<double>(rules.lifespan),
                  static_cast<double>(creature->energy), static_cast<double>(rules.energy_limit));
    text += line;
    const int wood = creature->carried[static_cast<std::size_t>(Material::wood)],
              stone = creature->carried[static_cast<std::size_t>(Material::stone)];
    std::string carries;
    if (wood > 0)
        carries = std::to_string(wood) + " wood";
    if (stone > 0)
        carries += (carries.empty() ? "" : ", ") + std::to_string(stone) + " stone";
    if (creature->cart)
        carries += (carries.empty() ? "" : ", ") + std::string("a cart");
    text += ". Carries " + (carries.empty() ? std::string("nothing") : carries);
    if (rules.settling)
        text += ". Knows " + crafts_in_words(creature->know_how, "no craft");
    return text + ".";
}

void explain_screen(kinetra::ui::Frame &frame, Application &application,
                    const kinetra::SettingsOverlay &settings, const kinetra::DebugMenu &menu,
                    const kinetra::Camera2D &camera, bool naming, std::vector<LiveObject> *live,
                    const kinetra::ui::TouchControls<PlayAction> *controls) {
    const auto &world = application.world();
    const auto &rules = world.settings();
    const auto viewport = camera.viewport;
    const auto configuration = configuration_of(rules);
    const auto box = [&frame](kinetra::Aabb area, std::string_view card) {
        const std::array core{area.min, Vec2{area.max.x, area.min.y}, area.max, Vec2{area.min.x, area.max.y}};
        frame.explain_world(core, 0, card);
    };
    const auto circle = [&frame](Vec2 center, float radius, std::string_view card) {
        const std::array core{center};
        frame.explain_world(core, radius, card);
    };
    // As draw_meadow() draws them: the ground, which the habitat's card explains, and what lies
    // on it, then the creatures.
    box(world.open_terrain() ? camera_view(camera) : world.bounds(), configuration_card(configuration));
    if (const auto *terrain = world.open_terrain())
        terrain->each(camera_view(camera), [&](const OpenTile &tile) {
            if (tile.shaded)
                box(tile.area, "evo.object.square");
        });
    if (const auto beyond = world.beyond_rift())
        box(*beyond, "evo.object.rift_beyond");
    for (const auto &patch : world.patches())
        circle(patch.center, rules.patch_radius, "evo.object.patch");
    // The overlays' cells and lines lie over the ground, beneath what stands on it.
    if (application.debug && application.overlays.any()) {
        const auto shown = overlay_view(application, camera_view(camera));
        const auto cells = [&box](const Grid &grid, std::string_view card) {
            const Vec2 half{grid.cell_size() / 2, grid.cell_size() / 2};
            for (std::size_t index = 0; index < grid.size(); ++index)
                if (grid.values()[index] > 0) {
                    const auto center = grid.center(grid.cell(index));
                    box({center - half, center + half}, card);
                }
        };
        if (shown.territory)
            cells(shown.territory->freshness, "evo.overlay.territory");
        if (shown.food)
            cells(*shown.food, "evo.overlay.food");
        if (shown.light)
            cells(*shown.light, "evo.overlay.light");
        if (shown.smoke)
            cells(*shown.smoke, "evo.overlay.smoke");
        if (!shown.calls.empty()) {
            std::unordered_map<std::uint32_t, Vec2> drawn;
            for (const auto &creature : world.creatures())
                drawn.emplace(creature.id, application.drawn(creature).position);
            for (const auto &call : shown.calls) {
                const std::array core{drawn.at(call.listener_id), drawn.at(call.caller_id)};
                frame.explain_world(core, line_reach / camera.pixels_per_unit, "evo.overlay.hearing");
            }
        }
    }
    // The circles of the layers and the selection lie over the ground's areas and beneath what
    // lies on them, their lines over it (explain_discs(), explain_lines()).
    // As render(): the creature a line's camera follows by itself is not inspected.
    const auto *chosen = application.chosen();
    const bool of_line = application.one_line();
    const auto overlays = overlays_of(application, camera, chosen);
    explain_discs(frame, application, camera, overlays, chosen);
    if (const auto gate = world.rift_gate())
        box(*gate, "evo.object.rift_gate");
    explain_camp_grounds(frame, world, live);
    for (const auto &rock : world.rocks())
        circle(rock.position, rock.radius, "evo.object.rock");
    if (const auto *terrain = world.open_terrain())
        terrain->each(camera_view(camera), [&](const OpenTile &tile) {
            if (tile.rock.radius > 0)
                circle(tile.rock.position, tile.rock.radius, "evo.object.rock");
        });
    for (const auto &wall : world.walls())
        box(wall, "evo.object.wall");
    for (const auto piece : world.food())
        circle(piece, rules.food_radius, "evo.object.food");
    for (const auto stone : world.stones())
        circle(stone, 0.4f * rules.creature_radius, "evo.object.stone");
    if (const auto sites = world.work_sites())
        for (const auto site : *sites)
            circle(site, 1.2f * rules.creature_radius, "evo.object.work_site");
    for (const auto &piece : world.materials())
        if (piece.kind == Material::wood)
            box({piece.position - parts::loose_wood * rules.creature_radius,
                 piece.position + parts::loose_wood * rules.creature_radius},
                "evo.object.wood");
        else
            box({piece.position - parts::loose_stone * rules.creature_radius,
                 piece.position + parts::loose_stone * rules.creature_radius},
                "evo.object.cobble");
    explain_camps(frame, world, live);
    for (const auto &creature : world.creatures()) {
        const auto start = application.trail_start(creature.id);
        const auto end = application.drawn(creature).position;
        const float radius = rules.creature_radius;
        if (start && kinetra::distance(*start, end) > 2 * radius) {
            const std::array core{*start, end};
            frame.explain_world(core, trail_width * radius / 2, "evo.object.trail");
        }
    }
    explain_lines(frame, application, camera, overlays, chosen);
    for (const auto &creature : world.creatures()) {
        const auto pose = application.drawn(creature);
        const auto scale = scale_of(creature.body);
        const float radius = rules.creature_radius * creature.body.size * scale.width;
        const float core = rules.creature_radius * creature.body.size * scale.length - radius;
        const float outer = creature.role == Role::hunter ? hunter_ring : 1.f;
        if (creature.action.call > 0)
            circle(pose.position, (radius + core) * (call_circle + call_spread * creature.action.call),
                   "evo.object.call");
        const std::array spine{pose.position + pose.facing * std::max(0.f, core),
                               pose.position - pose.facing * std::max(0.f, core)};
        if (live)
            live->push_back({frame.explained().entries().size(), false, creature.id});
        frame.explain_world(spine, radius * outer,
                            creature.role == Role::hunter ? "evo.object.hunter" : "evo.object.grazer");
        explain_carried(frame, application, creature, radius, core);
    }
    if (chosen && !of_line)
        if (const auto name = application.selected_name(); !name.empty())
            frame.explain({kinetra::overlay::snapped(camera.world_to_screen(chosen->position) + name_offset),
                           {kinetra::text_width(name), 8}},
                          "evo.object.name");
    if (of_line) {
        // As draw_line() draws them: the ring, the names, the first child's mark.
        if (const auto *followed = application.selected()) {
            const float radius = rules.creature_radius * followed->body.size * line_ring_radii;
            const auto at = application.drawn(*followed).position;
            const std::array ring{at};
            frame.explain_world(ring, radius + line_ring_pixels / camera.pixels_per_unit, "evo.line.ring");
        }
        for (const auto &creature : world.creatures())
            if (const auto name = application.name_of(creature.id); !name.empty()) {
                const auto *followed = application.selected();
                const auto name_box =
                    line_name_box(camera, rules, application.drawn(creature).position, creature.body.size,
                                  name, followed && followed->id == creature.id);
                frame.explain(rect_of(name_box), "evo.object.name");
            }
        if (const auto age = first_child_age(application))
            frame.explain(rect_of(first_child_text(camera, application.first_child()->at, *age)),
                          "evo.line.first_child");
    }
    // The screen, as render() draws it.
    if (application.statistics) {
        const auto place = statistics_place(application, viewport, controls, frame.theme());
        for (const auto &line : statistics_text(application))
            frame.explain({{place.left, place.line_top(viewport, line.line)},
                           {kinetra::text_width(line.text) * place.scale,
                            kinetra::hud::line_height * place.scale / kinetra::hud::text_scale}},
                          line.card);
    }
    if (application.statistics && !touch_shown(controls)) {
        const auto counted = census_panel(application);
        const auto census = census_layout(counted, frame.theme(), kinetra::DebugMenu::scale(viewport),
                                          census_bottom(world, viewport));
        frame.explain(census.bounds, "evo.hud.census");
        for (std::size_t row = 0; row < counted.tribes.size(); ++row) {
            frame.explain(census.swatches[row], "evo.hud.tribe");
            frame.explain(census.bars[row], "evo.hud.tribe");
            for (const auto &rung : census.crafts[row])
                frame.explain(rung, "evo.hud.crafts");
        }
        if (census.hunters) {
            frame.explain(*census.hunters_swatch, "evo.hud.hunters");
            frame.explain(*census.hunters, "evo.hud.hunters");
        }
        for (std::size_t row = 0; row < census.rates.size(); ++row)
            frame.explain(census.rates[row], census_rate_cards[row]);
        frame.explain(rect_of(history_box(viewport)), "evo.hud.history");
        if (world.plants())
            if (const auto panel =
                    flows_panel(census.bounds.top(), map_clear_top(application, frame.theme(), viewport)))
                frame.explain(rect_of(panel->bounds), "evo.hud.flows");
        if (world.settings().settling && !world.chronicle().empty()) {
            const auto feed = chronicle_feed(world.chronicle(), static_cast<float>(world.seconds()),
                                             world.settings().tick_seconds, frame.theme().motion);
            if (const auto layout =
                    feed_layout(feed.size(), frame.theme(), kinetra::DebugMenu::scale(viewport), viewport,
                                chosen != nullptr)) {
                frame.explain(layout->bounds, "evo.hud.chronicle");
                for (std::size_t index = 0; index < feed.size(); ++index)
                    frame.explain(layout->rows[index], feed[index].card);
            }
        }
    }
    if (const auto map = map_layout(application, frame.theme(), viewport)) {
        frame.explain(map->bounds, "evo.hud.map");
        frame.explain(map->fold, "evo.hud.map_fold");
        if (!application.map_folded) {
            frame.explain(map->map, "evo.hud.map");
            frame.explain(map->button, "evo.hud.next_group");
        }
    }
    if (auto rows = overlay_legend_rows(application, frame.theme(), camera_view(camera)); !rows.empty()) {
        const auto legend = overlay_legend_rect(application, frame.theme(), viewport, rows);
        frame.explain(legend, "evo.overlay.legend");
        const kinetra::ui::LegendState state{application.legend_open};
        for (std::size_t row = 0; row < rows.size(); ++row)
            if (const auto at = kinetra::ui::legend_row(frame, legend, state, row); at.size.y > 0)
                frame.explain(at, rows[row].card);
    }
    if (chosen)
        explain_brain(frame, application, *chosen, viewport, naming);
    if (!settings.visible() && !naming) {
        frame.explain(rect_of(HandToolbar::label()), "evo.hand.toolbar");
        for (std::size_t index = 0; index < hand_tools.size(); ++index)
            frame.explain(rect_of(HandToolbar::button(index)),
                          hand_tool_card(hand_tools[index], application.tool_available(hand_tools[index])));
    }
    if (of_line) {
        const auto chips = ladder_chips(viewport);
        for (const auto rung : all_rungs)
            frame.explain(rect_of(chips.at(static_cast<std::size_t>(rung))), chip_card(rung));
        if (const auto clock = application.world().night_clock())
            frame.explain(rect_of(night_clock_rect(viewport, night_clock_text(*clock))),
                          "evo.hud.night_clock");
    } else {
        frame.explain(rect_of(habitat_title(viewport, configuration_label(configuration))),
                      configuration_card(configuration));
    }
    if (const auto text = application.fire_feedback(); !text.empty()) {
        const float width = kinetra::text_width(text);
        frame.explain({{viewport.x - width - 12, top_right_line(application, 0)}, {width, 8}},
                      "evo.hand.feedback");
    }
    if (const auto text = application.drought_countdown(); !text.empty()) {
        // Where draw_drought_countdown() puts it: under FIRE's feedback when that shows.
        const float width = kinetra::text_width(text);
        const float top = drought_countdown_top(application);
        frame.explain({{viewport.x - width - 12, top}, {width, 8}}, "evo.hand.drought_countdown");
    }
    if (application.frame_times)
        frame.explain({kinetra::FrameTimeGraph::origin(viewport) - Vec2{4, 4},
                       {kinetra::FrameTimeGraph::width + 8, kinetra::FrameTimeGraph::total_height}},
                      "evo.hud.frame_times");
    // The touch controls, over the statistics and under the menu, as render() draws them: the
    // move stick, then the tool buttons (touch_controls()).
    if (touch_shown(controls)) {
        constexpr std::array control_cards{"evo.hud.move_stick",      "evo.hand.food_button",
                                           "evo.hand.fire_button",    "evo.hand.stone_button",
                                           "evo.hand.drought_button", "evo.hand.hunters_button",
                                           "evo.hud.next_group"};
        const auto states = controls->states();
        // HUNTERS' button where the world does not offer it says why, as its toolbar cell does.
        constexpr std::size_t hunters_button = 5;
        static_assert(std::string_view(control_cards[hunters_button]) == "evo.hand.hunters_button");
        const bool hunters_offered = application.tool_available(HandTool::hunters);
        for (std::size_t i = 0; i < states.size() && i < control_cards.size(); ++i)
            frame.explain({states[i].center - Vec2{states[i].radius, states[i].radius},
                           Vec2{2 * states[i].radius, 2 * states[i].radius}},
                          i == hunters_button && !hunters_offered ? "evo.hand.hunters_absent"
                                                                  : control_cards[i]);
        // Each tool's name beside its button explains as the button does.
        std::size_t button = 1;
        for_each_tool_button(
            *controls, [&](const kinetra::ui::TouchControlState &state, std::string_view name) {
                frame.explain(tool_name_rect(frame.theme(), frame.scale(), state, name),
                              button == hunters_button && !hunters_offered ? "evo.hand.hunters_absent"
                                                                           : control_cards[button]);
                ++button;
            });
    }
    if (menu.visible)
        menu.explain(frame, viewport, application.debug_entries(), "evo.menu.panel");
    settings.explain(frame, viewport,
                     kinetra::SettingsCards{.panel = "evo.settings.panel",
                                            .settings_button = "evo.settings.settings_button",
                                            .debug_button = "evo.settings.debug_button",
                                            .leave = "evo.settings.habitats",
                                            .resume = "evo.settings.resume",
                                            .exit = "evo.settings.exit"});
}

} // namespace evo
