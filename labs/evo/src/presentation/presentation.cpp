#include "evo/presentation/presentation.h"

#include "drawing.h"
#include "evo/configuration.h"
#include "evo/inspection.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/rule_panel.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/settings.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/grip.h>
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
                brain_buttons = 21, brain_node = 9;
constexpr std::array<std::string_view, output_count> action_names{"FWD", "LEFT", "CALL"};
constexpr std::string_view naming_keys = "ENTER SAVE   ESC CANCEL";
constexpr Vec2 name_offset{8, -20};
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
    brick_color{0.62f, 0.26f, 0.17f}, metal_color{0.66f, 0.72f, 0.80f}, drought_color{0.86f, 0.74f, 0.42f},
    water_color{0.11f, 0.27f, 0.42f}, shallow_color{0.25f, 0.47f, 0.60f}, far_floor{0.08f, 0.15f, 0.10f};
constexpr float ford_stone = 0.28f;
constexpr float call_circle = 1.6f, call_spread = 1.6f;
constexpr float hunter_ring = 1.4f, hunter_hollow = 0.85f;
constexpr float body_fill = 0.8f, mark_radius = 0.5f, mark_brightness = 0.35f;
constexpr float limb_radius = 0.24f, limb_shade = 0.55f, leg_reach = 0.4f, tail_swing = 0.6f;
constexpr float lean_shift = 0.3f, tail_bend = 0.8f;
constexpr float history_width = 300, history_height = 48, history_pad = 10;
constexpr float trail_width = 0.5f, trail_brightness = 0.45f;

constexpr auto tribe_colors = kinetra::ui::default_theme().colors.categories;

Color see_through(Color color, float alpha) {
    return {color.r, color.g, color.b, alpha};
}

Color mixed(Color from, Color to, float share) {
    const auto red_green = kinetra::lerp({from.r, from.g}, {to.r, to.g}, share);
    const auto blue = kinetra::lerp({from.b, from.a}, {to.b, from.a}, share);
    return {red_green.x, red_green.y, blue.x, from.a};
}

constexpr float moonlit_floor = 0.7f, moonlit_unlit = 0.5f, dark_floor = 0.3f, dark_unlit = 0.22f;
constexpr Color moon_silver{0.30f, 0.34f, 0.42f};
constexpr float moon_share = 0.3f;
constexpr float shut_rift = 0.5f;
constexpr Color hunter_by_night{0.95f, 0.25f, 0.20f};
constexpr Color clock_by_night{0.95f, 0.75f, 0.35f};
constexpr float glow_by_night = 1.4f;
constexpr Color warm_glow{0.34f, 0.17f, 0.05f}, hearth_glow{0.48f, 0.24f, 0.06f};

Color by_night(const World &world, Vec2 point, Color color) {
    const auto clock = world.night_clock();
    if (!clock || !clock->night || world.lit(point))
        return color;
    return scaled(color, clock->moonlit ? moonlit_unlit : dark_unlit);
}

constexpr Color poor_soil{0.17f, 0.15f, 0.10f}, plant_color{0.10f, 0.34f, 0.09f};
constexpr float night_share = 0.45f;

namespace parts {
constexpr int shown = 12;
constexpr float hearth_ring = 1.1f, hearth_stone = .26f;
constexpr float flame = .80f;
constexpr Vec2 hut_walls{1.5f, 1.2f}, hut_roof{1.7f, .7f};
constexpr float roof_rise = .5f;
constexpr Vec2 kiln{.9f, 1.1f}, mine{1.7f, 1.25f}, engine{.9f, .7f};
constexpr float cart_bed = .40f, wheel = .20f, wheels = .42f;
constexpr float spark_behind = .45f, spark = .22f, cart_behind = 1.7f, carried_above = 1.4f;
constexpr Vec2 wedge{.65f, .22f}, carried{.65f, .24f};
constexpr float stone = .24f, stone_side = .3f;
constexpr float load_start = .3f, load_step = .6f, load_reach = .37f;
constexpr Vec2 load_wood{.34f, .14f}, load_stone{.22f, .22f};
constexpr Vec2 loose_wood{.50f, .16f}, loose_stone{.28f, .28f};
}

constexpr float smallest_detail = 1, smallest_beads = 4;

bool in_view(const Runtime &runtime, Vec2 center, float radius) {
    const float reach = radius + 2 / runtime.camera.pixels_per_unit;
    return camera_view(runtime.camera).expanded({reach, reach}).overlaps({center, center});
}

void draw_disc(Runtime &runtime, Vec2 center, float radius, Color color) {
    if (in_view(runtime, center, radius))
        runtime.renderer().circle(center, radius, color);
}

void draw_circle_line(Runtime &runtime, Vec2 center, float radius, Color color) {
    if (in_view(runtime, center, radius))
        kinetra::draw_debug_circle(runtime, center, radius, color);
}

void draw_detail(Runtime &runtime, Vec2 center, float radius, Color color) {
    if (radius * runtime.camera.pixels_per_unit >= smallest_detail)
        draw_disc(runtime, center, radius, color);
}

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
    draw_detail(runtime, at - Vec2{parts::stone_side * radius, 0}, parts::stone * radius, stone_color);
    if (materials == Materials::two_stones)
        draw_detail(runtime, at + Vec2{parts::stone_side * radius, 0}, parts::stone * radius, stone_color);
}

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

void draw_camp_grounds(Runtime &runtime, const World &world) {
    const auto &settings = world.settings();
    for (const auto &camp : world.camps())
        if (camp.kiln && camp.kiln->working) {
            if (!world.plants())
                draw_disc(runtime, camp.kiln->center, settings.smoke_reach, smoke_floor);
            draw_circle_line(runtime, camp.kiln->center, settings.smoke_reach, smoke_color);
        }
    for (const auto &camp : world.camps()) {
        if (!camp.fire)
            continue;
        if (!world.night()) {
            draw_disc(runtime, camp.center, settings.fire_glow, glow_floor);
            continue;
        }
        const float flame = flame_flicker(world.ticks(), runtime.theme().motion.flashes);
        draw_disc(runtime, camp.center, settings.fire_glow, scaled(glow_floor, glow_by_night));
        draw_disc(runtime, camp.center, settings.fire_glow * 0.66f, scaled(warm_glow, flame));
        draw_disc(runtime, camp.center, settings.fire_glow * 0.4f, scaled(hearth_glow, flame));
    }
    for (const auto &camp : world.camps()) {
        draw_disc(runtime, camp.center, settings.camp_radius, camp_floor);
        draw_circle_line(runtime, camp.center, settings.camp_radius, tribe_color(camp.tribe));
        for (std::size_t hut = 0; hut < camp.hut_count; ++hut)
            draw_disc(runtime, camp.huts[hut], settings.hut_shelter, camp_floor);
        if (!camp.field)
            continue;
        draw_disc(runtime, camp.field->center, settings.field_radius, soil_color);
        draw_circle_line(runtime, camp.field->center, settings.field_radius, wood_color);
        for (int seed = 0; seed < camp.field->seeds; ++seed)
            draw_detail(runtime,
                        camp.field->center + Vec2{(static_cast<float>(seed) -
                                                   .5f * static_cast<float>(camp.field->seeds - 1)) *
                                                      .5f * settings.creature_radius,
                                                  -.7f * settings.field_radius},
                        .12f * settings.creature_radius, sprout_color);
    }
}

Vec2 pile_corner(const Camp &camp, const WorldSettings &settings) {
    return camp.center + Vec2{-settings.camp_radius * .8f, -settings.camp_radius * .55f};
}

struct PileRow {
    float rise, step;
    Vec2 half;
    Color color;
};
constexpr std::array<PileRow, 3> pile_rows{{{.32f, .28f, {.10f, .26f}, wood_color},
                                            {-.30f, .44f, {.18f, .18f}, cobble_color},
                                            {.95f, .44f, {.20f, .12f}, metal_color}}};

std::array<int, 3> pile_counts(const Camp &camp) {
    return {std::min(parts::shown, camp.stock[0]), std::min(parts::shown, camp.stock[1]),
            std::min(parts::shown, camp.metal)};
}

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

std::optional<Vec2> engine_center(const Camp &camp, const WorldSettings &settings) {
    if (!camp.engine || !camp.field)
        return std::nullopt;
    return camp.field->center + Vec2{0, .75f * settings.field_radius};
}

Vec2 cart_center(const Camp &camp, const WorldSettings &settings, int cart) {
    return camp.center +
           Vec2{settings.camp_radius * .6f, settings.camp_radius * (.55f - .5f * static_cast<float>(cart))};
}

struct Back {
    Vec2 at, behind;
};
Back back_of(const std::array<Vec2, spine_beads> &spine, float core, Vec2 facing) {
    const auto tail = kinetra::normalized(spine.back() - spine[spine.size() - 2]);
    return {spine.back(), core > 0 && tail != Vec2{} ? tail : -facing};
}

void draw_cart(Runtime &runtime, Vec2 center, Vec2 along, float unit) {
    const auto side = kinetra::perpendicular(along) * (parts::wheels * unit);
    draw_disc(runtime, center, parts::cart_bed * unit, wood_color);
    draw_detail(runtime, center + side, parts::wheel * unit, wheel_color);
    draw_detail(runtime, center - side, parts::wheel * unit, wheel_color);
}

void draw_kiln(Runtime &runtime, Vec2 center, bool working, std::uint64_t ticks, float unit) {
    auto &renderer = runtime.renderer();
    renderer.box(center, parts::kiln * unit, 0, brick_color);
    draw_disc(runtime, center + Vec2{0, -.5f * unit}, .45f * unit, working ? flame_color : wheel_color);
    if (!working)
        return;
    const auto phase = static_cast<float>((ticks / 20) % 3);
    for (int puff = 0; puff < 3; ++puff) {
        const float height = 1.6f + .9f * static_cast<float>(puff) + .3f * phase;
        draw_disc(runtime, center + Vec2{.25f * static_cast<float>(puff), height} * unit,
                  (.38f + .14f * static_cast<float>(puff)) * unit, smoke_color);
    }
}

void draw_engine(Runtime &runtime, Vec2 center, bool running, std::uint64_t ticks, float unit) {
    auto &renderer = runtime.renderer();
    renderer.box(center, Vec2{.9f, .6f} * unit, 0, metal_color);
    draw_detail(runtime, center + Vec2{-.4f, -.3f} * unit, .38f * unit, wheel_color);
    draw_detail(runtime, center + Vec2{-.4f, -.3f} * unit, .14f * unit, metal_color);
    if (running)
        draw_disc(runtime, center + Vec2{.5f, 1.f + .3f * static_cast<float>((ticks / 20) % 2)} * unit,
                  .28f * unit, smoke_color);
}

void draw_mine(Runtime &runtime, const Mine &mine, float unit) {
    auto &renderer = runtime.renderer();
    renderer.box(mine.center, parts::mine * unit, 0, rock_color);
    renderer.box(mine.center, Vec2{1.2f, .85f} * unit, 0, background);
    renderer.box(mine.center + Vec2{0, .85f} * unit, Vec2{1.45f, .25f} * unit, 0,
                 mine.remaining > 0 ? wood_color : wheel_color);
    for (const float side : {-1.f, 1.f})
        renderer.box(mine.center + Vec2{side * 1.25f, -.15f} * unit, Vec2{.18f, .8f} * unit, 0, wood_color);
}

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
                draw_detail(runtime, camp.center + direction * (parts::hearth_ring * unit),
                            parts::hearth_stone * unit, cobble_color);
        if (camp.fire) {
            const float flicker = flame_flicker(world.ticks(), runtime.theme().motion.flashes);
            draw_disc(runtime, camp.center, parts::flame * unit * flicker, flame_color);
            draw_detail(runtime, camp.center, .40f * unit * flicker, flame_core);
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

float daylight_of(const World &world) {
    if (world.plants())
        return night_share + (1 - night_share) * world.plants()->star().light;
    const auto clock = world.night_clock();
    if (!clock || !clock->night)
        return 1;
    return clock->moonlit ? moonlit_floor : dark_floor;
}

Color ground_by_night(const World &world, Color color) {
    const auto clock = world.night_clock();
    const auto ground = scaled(color, daylight_of(world));
    return clock && clock->moonlit ? mixed(ground, moon_silver, moon_share) : ground;
}

void draw_region_ground(Runtime &runtime, const World &world, kinetra::Aabb view) {
    auto &renderer = runtime.renderer();
    auto far = world.river()->far_bank();
    far.min.x = std::max(far.min.x, view.min.x);
    far.min.y = view.min.y;
    far.max = view.max;
    if (far.min.x < far.max.x)
        renderer.box(far.center(), far.half_extents(), 0, ground_by_night(world, far_floor));
    const auto &rift = region_place(Region::rift).area;
    if (world.rift_gate() && rift.overlaps(view))
        renderer.box(rift.center(), rift.half_extents(), 0, scaled(rift_floor, shut_rift));
}

void draw_open_ground(Runtime &runtime, const World &world) {
    auto &renderer = runtime.renderer();
    const auto view = camera_view(runtime.camera);
    renderer.box(view.center(), view.half_extents(), 0, ground_by_night(world, floor_color));
    const auto shade = ground_by_night(world, scaled(floor_color, 1.12f));
    world.open_terrain()->each(view, [&](const OpenTile &tile) {
        if (tile.shaded)
            renderer.box(tile.area.center(), tile.area.half_extents(), 0, shade);
    });
    if (world.has_regions())
        draw_region_ground(runtime, world, view);
    draw_plants(runtime, world, view);
}

void draw_bounded_ground(Runtime &runtime, const World &world) {
    auto &renderer = runtime.renderer();
    const auto bounds = world.bounds();
    const float edge = 4 / runtime.camera.pixels_per_unit;
    renderer.box(bounds.center(), bounds.half_extents() + Vec2{edge, edge}, 0, border);
    renderer.box(bounds.center(), bounds.half_extents(), 0, ground_by_night(world, floor_color));
    if (const auto *river = world.river()) {
        const auto far = river->far_bank();
        renderer.box(far.center(), far.half_extents(), 0, ground_by_night(world, far_floor));
    }
    draw_plants(runtime, world, bounds);
}

void draw_region_walls(Runtime &runtime) {
    const auto view = camera_view(runtime.camera);
    const auto draw = [&runtime](const std::vector<kinetra::Aabb> &boxes, Color color) {
        for (const auto &box : boxes)
            runtime.renderer().box(box.center(), box.half_extents(), 0, color);
    };
    draw(region_stone_walls(view), rock_color);
    draw(region_water(view), water_color);
}

void draw_meadow(Runtime &runtime, const Application &application) {
    const auto &world = application.world();
    auto &renderer = runtime.renderer();
    const auto &settings = world.settings();
    if (world.open_terrain())
        draw_open_ground(runtime, world);
    else
        draw_bounded_ground(runtime, world);
    if (const auto beyond = world.beyond_rift())
        renderer.box(beyond->center(), beyond->half_extents(), 0, rift_floor);
    if (const auto gate = world.rift_gate()) {
        const float damage = static_cast<float>(world.rift_damage()) / rift_hits_to_open;
        renderer.box(gate->center(), gate->half_extents(), 0, scaled(rift_color, .4f + .6f * damage));
    }
    for (const auto &patch : world.patches())
        draw_disc(runtime, patch.center, settings.patch_radius, patch_color);
    draw_camp_grounds(runtime, world);
    for (const auto &rock : world.rocks())
        draw_disc(runtime, rock.position, rock.radius, rock_color);
    if (const auto *terrain = world.open_terrain())
        terrain->each(camera_view(runtime.camera), [&](const OpenTile &tile) {
            if (tile.rock.radius > 0)
                draw_disc(runtime, tile.rock.position, tile.rock.radius, rock_color);
        });
    for (const auto &wall : world.walls())
        renderer.box(wall.center(), wall.half_extents(), 0, world.river() ? water_color : rock_color);
    if (world.has_regions())
        draw_region_walls(runtime);
    if (const auto *river = world.river())
        for (const auto ford : fords) {
            const auto slot = static_cast<std::size_t>(ford);
            const kinetra::Aabb area{{river->near_x, river->ford_low[slot]},
                                     {river->far_x, river->ford_high[slot]}};
            renderer.box(area.center(), area.half_extents(), 0, shallow_color);
            const auto size = area.max - area.min;
            const int columns = 4, rows = ford == Ford::narrow ? 2 : 5;
            for (int column = 0; column < columns; ++column)
                for (int row = 0; row < rows; ++row) {
                    if (ford == Ford::narrow && (column + row) % 2 == 1)
                        continue;
                    const Vec2 share{(static_cast<float>(column) + .5f) / columns,
                                     (static_cast<float>(row) + .5f) / static_cast<float>(rows)};
                    draw_detail(runtime, area.min + Vec2{size.x * share.x, size.y * share.y}, ford_stone,
                                cobble_color);
                }
        }
    for (const auto piece : world.food())
        draw_disc(runtime, piece, settings.food_radius, by_night(world, piece, food_color));
    for (const auto stone : world.stones())
        renderer.box(stone, Vec2{.40f, .30f} * settings.creature_radius, 0, stone_color);
    if (const auto sites = world.work_sites())
        for (const auto site : *sites)
            draw_circle_line(runtime, site, 1.2f * settings.creature_radius, stone_color);
    for (const auto &piece : world.materials()) {
        if (piece.kind == Material::wood)
            renderer.box(piece.position, parts::loose_wood * settings.creature_radius, 0, wood_color);
        else
            renderer.box(piece.position, parts::loose_stone * settings.creature_radius, 0, cobble_color);
    }
    draw_camps(runtime, world);
    draw_trails(runtime, application);
    for (const auto &creature : world.creatures()) {
        const auto scale = scale_of(creature.body);
        const float share = std::clamp(creature.energy / (settings.breed_energy * scale.mass), 0.f, 1.f);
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
        const auto pose = application.drawn(creature);
        const auto facing = pose.facing;
        const float phase = application.gait_phase(creature.id).value_or(0);
        const float radius = settings.creature_radius * creature.body.size * scale.width;
        const float core = settings.creature_radius * creature.body.size * scale.length - radius;
        const auto spine = body_spine(pose, core, radius, phase);
        for (const auto &limb : limbs(pose, core, radius, phase))
            draw_detail(runtime, limb, radius * limb_radius, scaled(rim, limb_shade));
        const auto blob = [&](float half, Color color) {
            if (core <= 0) {
                draw_disc(runtime, spine.front(), half, color);
                return;
            }
            const bool beads = half * runtime.camera.pixels_per_unit >= smallest_beads;
            for (std::size_t bead = 0; bead < spine.size(); ++bead) {
                if (beads || bead == 0 || bead + 1 == spine.size())
                    draw_disc(runtime, spine[bead], half, color);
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
            draw_detail(runtime, middle, radius * mark_radius * creature.body.pattern,
                        scaled(body, mark_brightness));
        const auto front = spine.front();
        const auto [back, behind] = back_of(spine, core, facing);
        draw_detail(runtime, front + facing * (radius * 0.55f), radius * 0.28f, eye_color);
        if (creature.action.call > 0)
            draw_circle_line(runtime, pose.position,
                             (radius + core) * (call_circle + call_spread * creature.action.call),
                             scaled(call_color, 0.5f + 0.5f * creature.action.call));
        if ((creature.know_how & static_cast<std::uint8_t>(Craft::fire)) != 0)
            draw_detail(runtime, back + behind * (radius * parts::spark_behind), radius * parts::spark,
                        flame_color);
        if (creature.cart)
            draw_cart(runtime, back + behind * (parts::cart_behind * radius), -behind, radius);
        draw_carried(runtime, creature, pose.position, radius);
        draw_load(runtime, creature, pose.position, radius);
    }
}

std::optional<std::size_t> most_attended(const std::array<float, objects::slots> &attention) {
    std::optional<std::size_t> most;
    for (std::size_t slot = 0; slot < objects::slots; ++slot)
        if (attention[slot] > 0 && (!most || attention[slot] > attention[*most]))
            most = slot;
    return most;
}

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
    const auto &object = objects[*most];
    const float radius = world.settings().creature_radius * creature.body.size;
    const float gap = (1 - object[objects::near]) * world.settings().sense.radii * radius;
    const bool body = object[objects::food] == 0 && object[objects::fire] == 0;
    const auto direction = to_world({object[objects::forward], object[objects::left]}, creature.facing);
    return AttentionLine{creature.position, creature.position + direction * (gap + (body ? radius : 0)),
                         attention[*most]};
}

struct BrainRows {
    float first{}, sense_x{}, action_x{};
    std::array<Vec2, output_count> actions{};
    Vec2 sense_at(std::size_t sense) const {
        return {sense_x, first + brain_row * static_cast<float>(sense)};
    }
};

BrainRows brain_rows(Vec2 viewport, float lowered) {
    const auto corner = brain_panel(viewport, lowered).bounds.min;
    BrainRows rows;
    rows.first = corner.y + brain_header + 12;
    rows.sense_x = corner.x + 64;
    rows.action_x = corner.x + 215;
    const float middle = rows.first + brain_row * static_cast<float>(senses::count - 1) / 2;
    rows.actions = {Vec2{rows.action_x, middle - brain_row * 6}, Vec2{rows.action_x, middle},
                    Vec2{rows.action_x, middle + brain_row * 6}};
    return rows;
}

std::string brain_title(const Creature &creature) {
    char title[64];
    std::snprintf(title, sizeof title, "%s %u  GEN %u  E %.1f",
                  creature.role == Role::hunter ? "HUNTER" : "BRAIN", creature.id, creature.generation,
                  static_cast<double>(creature.energy));
    return title;
}

std::string heard_by(const Creature &creature, std::size_t listeners) {
    if (listeners == 0 && creature.action.call <= 0)
        return {};
    return "HEARD BY " + std::to_string(listeners);
}

std::string surprise_text(const World &world, const Creature &creature) {
    const float surprise = creature.mind.surprise;
    if (creature.learned.kind() != BrainKind::mind || world.settings().reward_rate <= 0 || surprise == 0)
        return {};
    char text[24];
    std::snprintf(text, sizeof text, "TD %+.2f", static_cast<double>(surprise));
    return text;
}

void draw_attention(Runtime &runtime, const World &world, const Creature &creature, const Objects &objects,
                    const std::array<float, objects::slots> &attention, float lowered) {
    constexpr std::array<std::string_view, objects::count - objects::food> kinds{"FOOD", "KIN", "STRANGER",
                                                                                 "HUNTER", "FIRE"};
    const auto most = most_attended(attention);
    if (const auto line = attention_line(world, creature, objects, attention))
        screen_line(runtime, runtime.camera.world_to_screen(line->from),
                    runtime.camera.world_to_screen(line->to), 1 + 6 * line->weight, attention_color);
    const auto box = attention_panel(runtime.camera.viewport, lowered);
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

void draw_brain(Runtime &runtime, const Application &application, const Creature &creature,
                std::size_t listeners, std::optional<std::string_view> name_draft) {
    constexpr float node = brain_node, pad = brain_pad;
    constexpr float heavy = 0.35f;
    constexpr std::array<std::string_view, senses::count> labels{
        "GOAL F", "GOAL L", "GOAL N", "SPEED",  "HUNGER", "NB 0",   "NB 1",   "NB 2",
        "NB 3",   "NB 4",   "NB 5",   "NB 6",   "NB 7",   "ROCK 0", "ROCK 1", "ROCK 2",
        "ROCK 3", "ROCK 4", "ROCK 5", "ROCK 6", "ROCK 7", "HUNT 0", "HUNT 1", "HUNT 2",
        "HUNT 3", "HUNT 4", "HUNT 5", "HUNT 6", "HUNT 7", "HEAR F", "HEAR L", "HEAR N"};
    const float lowered = brain_lowered(application, runtime.camera.viewport);
    const auto panel = brain_panel(runtime.camera.viewport, lowered);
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

    const auto state = brain_state(application.world(), creature);
    const bool mind = state.mind;
    const auto &objects = state.objects;
    const auto &felt = state.felt;
    const auto &thought = state.thought;
    const auto held = mind ? hidden_values(creature.mind) : thought.hidden;
    const auto &genome = creature.learned.genome();
    const auto rows = brain_rows(runtime.camera.viewport, lowered);
    const auto sense_at = [&rows](std::size_t s) { return rows.sense_at(s); };
    const auto hidden_at = [&](std::size_t h) { return brain_unit(runtime.camera.viewport, h, lowered); };
    const auto &action_at = rows.actions;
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
    for (std::size_t o = 0; o < output_count; ++o)
        kinetra::draw_text(runtime, action_names[o],
                           action_at[o] + Vec2{-kinetra::drawn_text_width(runtime, action_names[o]) / 2, 9},
                           1, runtime.theme().colors.dim);
    if (mind)
        draw_attention(runtime, application.world(), creature, objects, thought.attention, lowered);
    if (const auto text = surprise_text(application.world(), creature); !text.empty()) {
        const auto flash = surprise_color(creature.mind.surprise, runtime.theme().motion.flashes);
        kinetra::overlay::draw_outline(runtime, corner, size, 3, flash);
        kinetra::draw_text(runtime, text, action_at[2] + Vec2{-24, 24}, 1, flash);
    }
}

std::size_t draw_call_listeners(Runtime &runtime, const World &world, const Creature &caller) {
    const float radius = world.settings().creature_radius;
    const float width = runtime.camera.world_length(2);
    const float ring = listener_ring * radius, arrow_length = listener_arrow * radius;
    auto arrow_style = kinetra::velocity_arrow;
    arrow_style.width = width / arrow_length;
    std::size_t listeners = 0;
    for (const auto &creature : world.creatures()) {
        if (creature.heard_from != caller.id)
            continue;
        ++listeners;
        runtime.renderer().line(caller.position, creature.position, width, scaled(call_color, 0.6f));
        draw_circle_line(runtime, creature.position, ring, call_color);
        const auto direction = kinetra::normalized(creature.velocity);
        kinetra::draw_debug_arrow(runtime, creature.position + direction * ring, direction * arrow_length,
                                  arrow_length, call_color, arrow_style);
    }
    return listeners;
}

void draw_inspected(Runtime &runtime, const World &world, const Creature &creature, Vec2 at) {
    const auto &settings = world.settings();
    const float radius = settings.creature_radius * creature.body.size;
    if (const auto attractor = world.attractor_of(creature))
        runtime.renderer().line(at, *attractor, 1.5f / runtime.camera.pixels_per_unit, attractor_color);
    draw_circle_line(runtime, at, radius * (1 + settings.sense.radii), range_color);
}

DebugLayers shown_layers(const Application &application) {
    return {application.debug && application.layers.velocity, application.sees(SeeLayer::senses),
            application.sees(SeeLayer::goals), application.debug && application.layers.terrain};
}

constexpr float walk_width = 2, family_width = 1.5f, own_family_width = 3;
constexpr Color family_color{0.55f, 0.60f, 0.70f};

template <class Each> void each_walk(const Application &application, kinetra::Aabb view, Each each) {
    const float body = 2 * application.world().settings().creature_radius * size_range[1];
    const auto visible = view.expanded({body, body});
    for (const auto &creature : application.world().creatures()) {
        const auto at = application.drawn(creature).position;
        if (!visible.overlaps({at, at}))
            continue;
        auto path = application.walks().of(creature.id);
        path.push_back(at);
        each(creature, path);
    }
}

void draw_walks(Runtime &runtime, const Application &application) {
    const float width = walk_width / runtime.camera.pixels_per_unit;
    each_walk(application, camera_view(runtime.camera),
              [&](const Creature &creature, const std::vector<Vec2> &path) {
                  const auto color = mixed(tribe_color(creature.tribe), selection_color, 0.25f);
                  for (std::size_t step = 1; step < path.size(); ++step) {
                      const float fresh = static_cast<float>(step) / static_cast<float>(path.size());
                      runtime.renderer().line(path[step - 1], path[step], width,
                                              {color.r, color.g, color.b, 0.15f + 0.75f * fresh});
                  }
              });
}

template <class Each> void each_family(const Application &application, Each each) {
    std::unordered_map<std::uint32_t, Vec2> drawn;
    for (const auto &creature : application.world().creatures())
        drawn.emplace(creature.id, application.drawn(creature).position);
    const auto *inspected = application.inspected();
    for (const bool own : {false, true})
        for (const auto &link : family_links(application.world()))
            if (own == (inspected && (link.parent == inspected->id || link.child == inspected->id)))
                each(drawn.at(link.parent), drawn.at(link.child), own);
}

void draw_family(Runtime &runtime, const Application &application) {
    const float pixel = 1 / runtime.camera.pixels_per_unit;
    each_family(application, [&](Vec2 parent, Vec2 child, bool own) {
        runtime.renderer().line(parent, child, (own ? own_family_width : family_width) * pixel,
                                own ? attractor_color : family_color);
    });
}

constexpr float beside_inspected = 0.4f;

void draw_debug_layers(Runtime &runtime, const Application &application) {
    const auto &world = application.world();
    const auto layers = shown_layers(application);
    const auto *inspected = application.lab() ? application.inspected() : nullptr;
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
            if (world.has_regions())
                for (const auto &wall : region_walls(view))
                    kinetra::draw_debug_box(runtime, wall.center(), wall.half_extents(), 0, graph_color);
        } else {
            for (const auto wall : world.walls())
                kinetra::draw_debug_box(runtime, wall.center(), wall.half_extents(), 0, graph_color);
            for (const auto &rock : world.rocks())
                draw_circle_line(runtime, rock.position, rock.radius, graph_color);
        }
    }
    if (!layers.velocity && !layers.senses && !layers.goals)
        return;
    const auto visible = view.expanded({reach * size_range[1], reach * size_range[1]});
    for (const auto &creature : world.creatures()) {
        if (!visible.overlaps({creature.position, creature.position}))
            continue;
        const float own = reach * creature.body.size;
        if (layers.velocity)
            kinetra::draw_debug_arrow(
                runtime, creature.position,
                kinetra::arrow_vector(creature.velocity, settings.max_speed * scale_of(creature.body).speed,
                                      own),
                own, graph_color, kinetra::velocity_arrow);
        const float strength = inspected && inspected != &creature ? beside_inspected : 1;
        if (layers.senses)
            draw_circle_line(runtime, creature.position, own, see_through(range_color, strength));
        if (layers.goals)
            if (const auto goal = world.attractor_of(creature))
                runtime.renderer().line(creature.position, *goal, 1 / runtime.camera.pixels_per_unit,
                                        see_through(attractor_color, strength));
    }
}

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
        const float hunters = height * std::min(1.f, static_cast<float>(history[index].hunters) / most);
        if (hunters > 0)
            kinetra::overlay::draw_rectangle(runtime, {x, corner.y + height - hunters},
                                             {std::max(1.f, bar), hunters}, runtime.theme().colors.danger);
    }
    kinetra::draw_text(runtime, "CREATURES, LAST 10 MIN", corner + Vec2{4, 4}, 1, runtime.theme().colors.dim);
}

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

std::string one_in(std::optional<double> share) {
    if (!share || *share <= 0)
        return "-";
    char text[24];
    std::snprintf(text, sizeof text, "1/%.0f", 1 / *share);
    return text;
}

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
        const float wide_died = band(died[box - 1]), wide_burnt = band(burnt[box - 1]);
        if (wide_died > 0)
            kinetra::overlay::draw_rectangle(runtime, {area.min.x + 10, area.max.y},
                                             {wide_died, panel.litter.min.y - area.max.y}, litter_flow_color);
        if (wide_burnt > 0)
            kinetra::overlay::draw_rectangle(runtime, {area.max.x - 10 - wide_burnt, area.max.y},
                                             {wide_burnt, panel.heat.min.y - area.max.y}, heat_flow_color);
        const auto died_text = short_amount(died[box - 1]), burnt_text = short_amount(burnt[box - 1]);
        kinetra::draw_text(
            runtime, died_text,
            {area.min.x + 8 - kinetra::drawn_text_width(runtime, died_text), panel.litter.min.y - 12}, 1,
            litter_flow_color);
        kinetra::draw_text(runtime, burnt_text, {area.max.x - 8, panel.litter.max.y + 4}, 1, heat_flow_color);
    }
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

struct StatisticsLine {
    std::string text;
    int line{};
    Color color{};
    std::string_view card;
};

std::vector<StatisticsLine> statistics_text(const Application &application) {
    std::vector<StatisticsLine> lines;
    const auto &world = application.world();
    const auto count = census(world);
    const auto &tally = world.tally();
    char line[224];
    std::string hunted;
    if (count.hunters > 0 || tally.caught > 0)
        hunted = "  CAUGHT " + std::to_string(tally.caught);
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
    if (world.rift_gate() && (!world.has_regions() || world.reached(Region::rift))) {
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

bool touch_shown(const HandControls *controls) {
    return controls && controls->shown();
}

kinetra::ui::Rect tool_name_rect(const kinetra::ui::Theme &theme, float scale,
                                 const kinetra::ui::TouchControlState &button, std::string_view name) {
    const Vec2 size{kinetra::ui::text_width(theme, kinetra::ui::TextRole::small, name) * scale,
                    kinetra::ui::text_height(theme, kinetra::ui::TextRole::small) * scale};
    const float gap = theme.metrics.gap * scale;
    return {{button.center.x - button.radius - gap - size.x, button.center.y - size.y / 2}, size};
}

template <class Each> void for_each_tool_button(const HandControls &controls, Each each) {
    const auto states = controls.states();
    for (std::size_t index = 0; index < play_tool_count && index < states.size(); ++index)
        each(states[index], hand_tool_label(hand_tools[index]));
    const auto second = controls.lab_states();
    for (std::size_t index = 0; index < second.size(); ++index)
        each(second[index], hand_tool_label(hand_tools[play_tool_count + index]));
}

constexpr std::string_view statistics_card = "evo.hud.statistics",
                           statistics_close_card = "evo.hud.statistics_close", stats_card = "evo.hud.stats";

void draw_statistics(Runtime &runtime, const Application &application, const HandControls *controls) {
    const auto viewport = runtime.camera.viewport;
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const auto sheet = statistics_sheet(application, viewport, controls, theme);
    if (!sheet)
        return;
    const float scale = kinetra::DebugMenu::scale(viewport);
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, scale, state, &runtime);
    auto backdrop = theme.colors.surface;
    backdrop.a = 1;
    kinetra::overlay::draw_rectangle(runtime, sheet->bounds.corner, sheet->bounds.size, backdrop);
    kinetra::ui::panel(frame, sheet->bounds, "Statistics", statistics_card);
    kinetra::ui::draw_icon_button(runtime, theme, sheet->close, kinetra::ui::Icon::close, scale, false);
    for (const auto &row : sheet->rows)
        kinetra::draw_text(runtime, row.text, kinetra::overlay::snapped(row.corner), sheet->scale, row.color);
    if (touch_shown(controls))
        return;
    const auto place = statistics_place();
    for (const auto &line : statistics_text(application))
        kinetra::draw_text(runtime, line.text, {place.left, place.line_top(viewport, line.line)}, place.scale,
                           line.color);
}

void draw_stats_button(Runtime &runtime, const Application &application) {
    kinetra::ui::draw_text_button(runtime, kinetra::ui::overlay_theme(runtime),
                                  stats_button(application.debug), "STATS", 1, application.statistics);
}

constexpr std::array<kinetra::Glyph, craft_count> craft_icons{{{4, 12, 14, 27, 17, 27, 14},
                                                               {4, 14, 31, 17, 17, 21, 31},
                                                               {21, 21, 31, 0, 21, 21, 31},
                                                               {0, 14, 21, 31, 21, 14, 0},
                                                               {2, 2, 15, 31, 17, 17, 31},
                                                               {10, 31, 17, 27, 17, 31, 10},
                                                               {14, 17, 4, 4, 4, 4, 4}}};

Color census_color(const kinetra::ui::Theme &theme, std::uint8_t tribe) {
    return theme.colors.categories[tribe % theme.colors.categories.size()];
}

float census_bottom(const World &world, Vec2 viewport) {
    return kinetra::hud::line_top(viewport, statistics_lines(world)) - 6;
}

}

float draw_census(Runtime &runtime, const Application &application, kinetra::ui::FrameState &state) {
    const auto viewport = runtime.camera.viewport;
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const float scale = kinetra::DebugMenu::scale(viewport);
    const auto panel = census_panel(application);
    const auto layout = census_layout(panel, theme, scale, census_bottom(application.world(), viewport));
    const kinetra::Input none{};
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

namespace {

struct OverlayView {
    float cell{overlay_cell};
    std::optional<TerritoryGrid> territory;
    std::optional<Grid> food, light, smoke, density;
    std::vector<HeardCall> calls;
};

OverlayView overlay_view(const Application &application, kinetra::Aabb view) {
    const auto &world = application.world();
    const auto on = application.debug ? application.overlays : OverlayChoice{};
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
    if (application.sees(SeeLayer::density))
        shown.density = density_grid(world, view, shown.cell);
    return shown;
}

struct OverlayColors {
    Color food, light, smoke, hearing, low, full;
};
OverlayColors overlay_colors(const kinetra::ui::Theme &theme) {
    const auto &category = theme.colors.categories;
    return {category[2], category[3], category[7], category[1], theme.colors.danger, theme.colors.on};
}

constexpr Color density_color{0.62f, 0.45f, 0.95f};

bool overlays_shown(const Application &application) {
    return (application.debug && application.overlays.any()) || application.sees(SeeLayer::density);
}

constexpr std::string_view food_row = "Food", light_row = "Fire light", smoke_row = "Kiln smoke",
                           hearing_row = "Heard calls", low_row = "Energy low", full_row = "Energy full",
                           territory_row = "Territory";

bool hidden(const Application &application, std::string_view label) {
    return application.legend_hidden.contains(std::string(label));
}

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
    if (shown.density) {
        const float most = largest(*shown.density);
        fill_cells(runtime, *shown.density, [&](std::size_t, float living) {
            return see_through(density_color, 0.1f + 0.3f * living / most);
        });
    }
    if (shown.light && !hidden(application, light_row))
        fill_cells(runtime, *shown.light,
                   [&](std::size_t, float) { return see_through(colors.light, 0.3f); });
    if (shown.smoke && !hidden(application, smoke_row))
        fill_cells(runtime, *shown.smoke,
                   [&](std::size_t, float) { return see_through(colors.smoke, 0.3f); });
    if (!shown.calls.empty() && !hidden(application, hearing_row)) {
        std::unordered_map<std::uint32_t, Vec2> drawn;
        for (const auto &creature : world.creatures())
            drawn.emplace(creature.id, application.drawn(creature).position);
        for (const auto &call : shown.calls)
            runtime.renderer().line(drawn.at(call.listener_id), drawn.at(call.caller_id),
                                    1.5f / runtime.camera.pixels_per_unit, see_through(colors.hearing, 0.8f));
    }
    if (!application.debug || !application.overlays.energy)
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
        draw_disc(runtime, application.drawn(creature).position, 0.4f * radius * creature.body.size,
                  mixed(colors.low, colors.full, share));
    }
}

constexpr float legend_least_width = 160;
}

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
        const float rise = std::clamp(std::min(at, 4 - at), 0.f, 1.f);
        return most - range * rise;
    };
    return {channel(5), channel(3), channel(1), color.a};
}

Vec2 brain_unit(Vec2 viewport, std::size_t unit, float lowered) {
    const auto corner = brain_panel(viewport, lowered).bounds.min;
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
    const float inner_left = left + pad, inner_width = width - 2 * pad;
    float top = bottom - height + row + pad;
    const float swatch = row - 6 * scale;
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

kinetra::Aabb attention_panel(Vec2 viewport, float lowered) {
    const auto below = brain_panel(viewport, lowered).bounds;
    const Vec2 corner{below.min.x, below.max.y + 4};
    return {corner, corner + Vec2{brain_width, 24 + brain_row * static_cast<float>(objects::slots) + 4}};
}

float brain_lowered(const Application &application, Vec2 viewport) {
    if (!application.whole_brain() || !application.lab())
        return 0;
    constexpr float two_rows = 2 * HandToolbar::cell_height + HandToolbar::gap + 2 * HandToolbar::inset;
    const float hand_bottom = chrome_bottom(application, viewport) + HandToolbar::margin + two_rows;
    return std::max(0.f, hand_bottom - (brain_top + brain_buttons));
}

BrainPanel brain_panel(Vec2 viewport, float lowered) {
    const Vec2 corner{std::max(brain_pad, viewport.x - brain_width - brain_pad), brain_top + lowered};
    const Vec2 size{brain_width, brain_header + brain_row * static_cast<float>(senses::count) + brain_pad};
    const Vec2 button = corner + Vec2{brain_pad, brain_buttons};
    const Vec2 name = corner + Vec2{brain_pad, 44};
    return {{corner, corner + size},
            {button, button + Vec2{96, 18}},
            {name, name + Vec2{brain_width - 2 * brain_pad, 18}}};
}

std::array<Vec2, spine_beads> body_spine(const Pose &pose, float core, float radius, float phase) {
    const auto left = kinetra::perpendicular(pose.facing);
    const auto middle = pose.position + left * (lean_shift * radius * pose.lean);
    std::array<Vec2, spine_beads> spine;
    spine.fill(middle);
    if (core <= 0)
        return spine;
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

Color hand_tool_color(const kinetra::ui::Theme &theme, HandTool tool) {
    switch (tool) {
    case HandTool::food:
        break;
    case HandTool::wood:
        return wood_color;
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

const char *hand_tool_card(HandTool tool, bool offered) {
    switch (tool) {
    case HandTool::food:
        break;
    case HandTool::wood:
        return offered ? "evo.hand.wood" : "evo.hand.after_camp";
    case HandTool::fire:
        return "evo.hand.fire";
    case HandTool::stone:
        return offered ? "evo.hand.stone" : "evo.hand.after_camp";
    case HandTool::drought:
        return "evo.hand.drought";
    case HandTool::hunters:
        return offered ? "evo.hand.hunters" : "evo.hand.hunters_absent";
    }
    return "evo.hand.food";
}

const char *tool_button_card(HandTool tool, bool offered) {
    switch (tool) {
    case HandTool::food:
        break;
    case HandTool::wood:
        return offered ? "evo.hand.wood_button" : "evo.hand.after_camp";
    case HandTool::fire:
        return "evo.hand.fire_button";
    case HandTool::stone:
        return offered ? "evo.hand.stone_button" : "evo.hand.after_camp";
    case HandTool::drought:
        return "evo.hand.drought_button";
    case HandTool::hunters:
        return offered ? "evo.hand.hunters_button" : "evo.hand.hunters_absent";
    }
    return "evo.hand.food_button";
}

constexpr Vec2 charge_dot{8, 6};
constexpr float charge_gap = 4, charge_line = 8, hand_text = 1.4f, hand_bar = 3, hand_pad = 3;

float charge_dots_width(float dot, float gap) {
    return static_cast<float>(HandCharges::full) * dot + (HandCharges::full - 1) * gap;
}

std::string hand_cell_text(std::size_t index) {
    return std::to_string(index + 1) + " " + std::string(hand_tool_label(hand_tools[index]));
}

static_assert(kinetra::text_width("6 HUNTERS") * hand_text <= HandToolbar::cell_width - 2 * hand_pad,
              "a tool's cell holds its digit and its name");
static_assert(7 * hand_text + charge_line + charge_dot.y + 2 * charge_line + hand_bar + hand_pad <=
                  HandToolbar::cell_height,
              "a play tool's charges fit under its name, above the refill bar");

void draw_charge_dots(Runtime &runtime, Vec2 start, Vec2 dot, float gap, int left, Color color) {
    for (int charge = 0; charge < HandCharges::full; ++charge) {
        const auto at =
            kinetra::overlay::snapped(start + Vec2{static_cast<float>(charge) * (dot.x + gap), 0});
        if (charge < left)
            kinetra::overlay::draw_rectangle(runtime, at, dot, color);
        else
            kinetra::overlay::draw_outline(runtime, at, dot, 1, color);
    }
}

void draw_hand_bar(Runtime &runtime, kinetra::Aabb cell, float share, Color color) {
    const float room = cell.max.x - cell.min.x - 2 * hand_pad;
    kinetra::overlay::draw_rectangle(runtime, {cell.min.x + hand_pad, cell.max.y - hand_pad - hand_bar},
                                     {room * std::clamp(share, 0.f, 1.f), hand_bar}, color);
}

void draw_hand_cell(Runtime &runtime, const Application &application, std::size_t index, kinetra::Aabb cell) {
    const auto &colors = runtime.theme().colors;
    const auto tool = hand_tools[index];
    const auto own = hand_tool_color(runtime.theme(), tool);
    const auto size = cell.max - cell.min;
    const bool selected = tool == application.hand_tool, offered = application.tool_available(tool);
    kinetra::overlay::draw_rectangle(runtime, cell.min, size, selected ? own : colors.button);
    kinetra::overlay::draw_outline(runtime, cell.min, size, 1, selected ? own : colors.border);
    const auto label = hand_cell_text(index);
    const float text_height = 7 * hand_text, block = text_height + charge_line + charge_dot.y;
    const float middle = (cell.min.x + cell.max.x) / 2, top = cell.min.y + (size.y - block) / 2;
    const float width = kinetra::drawn_text_width(runtime, label) * hand_text;
    kinetra::draw_text(runtime, label, kinetra::overlay::snapped({middle - width / 2, top}), hand_text,
                       selected  ? colors.surface
                       : offered ? colors.text
                                 : colors.dim);
    const Color mark = selected ? colors.surface : own;
    if (!play_tool(tool)) {
        kinetra::overlay::draw_rectangle(
            runtime, kinetra::overlay::snapped({middle - charge_dot.x / 2, top + text_height + charge_line}),
            charge_dot, offered ? mark : colors.rule);
    } else if (offered) {
        const auto &charges = application.charges();
        const float dots = charge_dots_width(charge_dot.x, charge_gap);
        draw_charge_dots(runtime, {middle - dots / 2, top + text_height + charge_line}, charge_dot,
                         charge_gap, charges.left(tool), mark);
        if (const float filled = charges.filled(tool); filled > 0)
            draw_hand_bar(runtime, cell, filled, mark);
    }
    if (tool == HandTool::drought && application.world().drought_ticks() > 0) {
        const auto &settings = application.world().settings();
        draw_hand_bar(runtime, cell,
                      static_cast<float>(application.world().drought_left()) /
                          std::max(settings.drought_seconds, settings.tick_seconds),
                      selected ? colors.surface : drought_color);
    }
}

void draw_hand_toolbar(Runtime &runtime, const Application &application, const HandControls *controls) {
    const auto toolbar =
        placed_hand(application, runtime.camera.viewport, controls, kinetra::ui::overlay_theme(runtime));
    const auto bounds = toolbar.bounds();
    kinetra::overlay::draw_rectangle(runtime, bounds.min, bounds.max - bounds.min,
                                     runtime.theme().colors.surface);
    kinetra::overlay::draw_outline(runtime, bounds.min, bounds.max - bounds.min, 1,
                                   runtime.theme().colors.border);
    for (std::size_t index = 0; index < toolbar.tools; ++index)
        draw_hand_cell(runtime, application, index, toolbar.button(index));
}

void draw_tool_column(Runtime &runtime, const Application &application, const HandControls &controls) {
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const float scale = kinetra::DebugMenu::scale(runtime.camera.viewport);
    std::size_t index = 0;
    for_each_tool_button(controls, [&](const kinetra::ui::TouchControlState &button, std::string_view name) {
        const auto tool = hand_tools[index++];
        const bool offered = application.tool_available(tool);
        const auto name_color = offered ? theme.colors.text : theme.colors.dim;
        const float dot = 4.5f * scale, gap = 3 * scale;
        const float dots = charge_dots_width(dot, gap);
        Vec2 dots_at{};
        if (controls.lab()) {
            const float fitting = button.radius / kinetra::text_width(name);
            const float letters = std::clamp(1.7f * fitting, std::clamp(2 * fitting, 0.8f, 1.f), 1.4f);
            const Vec2 size{kinetra::drawn_text_width(runtime, name) * letters, 7 * letters};
            kinetra::draw_text(runtime, name, kinetra::overlay::snapped(button.center - size / 2), letters,
                               name_color);
            dots_at = button.center + Vec2{-dots / 2, size.y / 2 + gap};
        } else {
            const auto name_rect = tool_name_rect(theme, scale, button, name);
            kinetra::ui::draw_text(runtime, theme, kinetra::ui::TextRole::small, name, name_rect.corner,
                                   scale, name_color);
            dots_at = {name_rect.right() - dots, name_rect.bottom() + gap};
        }
        if (offered && play_tool(tool))
            draw_charge_dots(runtime, dots_at, {dot, dot}, gap, application.charges().left(tool),
                             hand_tool_color(runtime.theme(), tool));
        if (tool != application.hand_tool)
            return;
        constexpr float ring = 3;
        const float radius = button.radius + ring;
        kinetra::ui::FrameStyle style;
        style.fill = {0, 0, 0, 0};
        style.border = hand_tool_color(runtime.theme(), tool);
        style.border_width = ring;
        style.radius = radius;
        kinetra::ui::draw_frame(runtime, {button.center - Vec2{radius, radius}, {2 * radius, 2 * radius}},
                                style, 1);
    });
}

bool pointer_on_world(Runtime &runtime, const Application &application, const HandControls *controls,
                      bool brain_shown) {
    const auto mouse = runtime.input().mouse;
    const kinetra::Aabb pointer{mouse, mouse};
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const auto sheet = statistics_sheet(application, runtime.camera.viewport, controls, theme);
    const bool on_hand = !touch_shown(controls) &&
                         placed_hand(application, runtime.camera.viewport, controls, theme).over(mouse);
    return !on_hand && !(sheet && sheet->bounds.contains(mouse)) &&
           !on_lab_chrome(application, mouse, runtime.camera.viewport, controls, theme) &&
           !(brain_shown &&
             brain_panel(runtime.camera.viewport, brain_lowered(application, runtime.camera.viewport))
                 .bounds.overlaps(pointer));
}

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

Vec2 frame_times_origin(const Application &application, Vec2 viewport) {
    auto origin = kinetra::FrameTimeGraph::origin(viewport);
    const auto bar = top_bar(application, viewport);
    if (bar.two_rows || application.one_line())
        origin.y += clock_bottom(application, viewport);
    return origin;
}

float top_right_line(const Application &application, Vec2 viewport, int line) {
    const auto bar = top_bar(application, viewport);
    const float first = application.frame_times ? frame_times_origin(application, viewport).y +
                                                      kinetra::FrameTimeGraph::total_height + 4
                        : bar.two_rows || application.one_line() ? clock_bottom(application, viewport) + 6
                                                                 : 12.f;
    return first + 12.f * static_cast<float>(line);
}

float drought_countdown_top(const Application &application, Vec2 viewport) {
    return top_right_line(application, viewport, application.fire_feedback().empty() ? 0 : 1);
}

void draw_drought_countdown(Runtime &runtime, const Application &application) {
    const auto text = application.drought_countdown();
    if (text.empty())
        return;
    const float left = runtime.camera.viewport.x - kinetra::drawn_text_width(runtime, text) - 12;
    const float top = drought_countdown_top(application, runtime.camera.viewport);
    kinetra::draw_text(runtime, text, {left, top}, 1, drought_color);
}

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
            const Vec2 at = preview.center + Vec2{across, 0.45f * preview.radius};
            draw_circle_line(runtime, at, body * hunter_ring, color);
            draw_circle_line(runtime, at, body * hunter_hollow, color);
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

bool pointer_known(const kinetra::Input &input) {
    return input.touch_events == 0 && (input.mouse.x != 0 || input.mouse.y != 0);
}

void draw_hand_preview(Runtime &runtime, const Application &application, const HandControls *controls,
                       bool brain_shown) {
    const auto mouse = runtime.input().mouse;
    if (!pointer_known(runtime.input()) || !pointer_on_world(runtime, application, controls, brain_shown))
        return;
    const auto preview = application.hand_preview(runtime.camera.screen_to_world(mouse));
    const auto color =
        preview.ready ? hand_tool_color(runtime.theme(), application.hand_tool) : runtime.theme().colors.dim;
    if (preview.radius > 0)
        draw_circle_line(runtime, preview.center, preview.radius, color);
    const auto hint_at = kinetra::overlay::snapped(mouse + Vec2{16, 8});
    if (preview.pack > 0) {
        draw_pack(runtime, application, preview, color, hint_at);
        if (pack_look == PackLook::hint)
            return;
    }
    if (!preview.hint.empty())
        kinetra::draw_text(runtime, preview.hint, hint_at, 1, color);
}

void draw_habitat_title(Runtime &runtime, const Application &application) {
    const auto label = configuration_label(configuration_of(application.world().settings()));
    const auto box = top_bar(application, runtime.camera.viewport).title;
    const auto size = box.max - box.min;
    kinetra::overlay::draw_rectangle(runtime, box.min, size, runtime.theme().colors.surface);
    kinetra::overlay::draw_outline(runtime, box.min, size, 1, runtime.theme().colors.border);
    kinetra::draw_text(runtime, label, kinetra::overlay::snapped(box.min + Vec2{8, (size.y - 7) / 2}), 1,
                       runtime.theme().colors.text);
}

constexpr float line_ring_radii = 1.9f, line_ring_pixels = 3;
constexpr double first_child_seconds = 2.5;

float split_share(const WorldSettings &settings, const Creature &creature) {
    return std::clamp(creature.energy / (settings.breed_energy * scale_of(creature.body).mass), 0.f, 1.f);
}

bool chips_hold_times(std::span<const kinetra::Aabb> chips) {
    return chips.front().max.x - chips.front().min.x >= kinetra::text_width("ACROSS 10:00") + 14;
}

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

std::string_view chip_card(Rung rung) {
    constexpr std::array<std::string_view, rung_count> cards{"evo.line.child", "evo.line.camp",
                                                             "evo.line.fire",  "evo.line.hut",
                                                             "evo.line.field", "evo.line.across"};
    return cards.at(static_cast<std::size_t>(rung));
}

void draw_night_clock(Runtime &runtime, const Application &application) {
    const auto clock = application.world().night_clock();
    if (!clock)
        return;
    const auto text = night_clock_text(*clock);
    const auto rect = night_clock_rect(application, runtime.camera.viewport, text);
    kinetra::draw_text(runtime, text, kinetra::overlay::snapped(rect.min), 1,
                       clock->night ? clock_by_night : runtime.theme().colors.text);
}

void draw_ladder(Runtime &runtime, const Application &application) {
    const auto &colors = runtime.theme().colors;
    const auto &ladder = application.ladder();
    const auto rungs = rungs_of(application.world().settings().habitat);
    const auto chips = top_bar(application, runtime.camera.viewport).chips;
    const bool timed = chips_hold_times(chips);
    const auto next = ladder.next();
    for (const auto rung : rungs) {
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

kinetra::Aabb line_name_box(const kinetra::Camera2D &camera, const WorldSettings &settings, Vec2 at,
                            float body_size, std::string_view name, bool followed) {
    const float scale = followed ? 2.f : 1.f;
    const float radius = settings.creature_radius * body_size * line_ring_radii * camera.pixels_per_unit;
    const Vec2 size{kinetra::text_width(name) * scale, 7 * scale};
    const auto corner =
        kinetra::overlay::snapped(camera.world_to_screen(at) - Vec2{size.x / 2, radius + size.y + 8});
    return {corner, corner + size};
}

kinetra::Aabb first_child_text(const kinetra::Camera2D &camera, Vec2 at, float age) {
    constexpr std::string_view text = "FIRST CHILD";
    const Vec2 size{kinetra::text_width(text), 7};
    const auto corner =
        kinetra::overlay::snapped(camera.world_to_screen(at) - Vec2{size.x / 2, 46 + 20 * age});
    return {corner, corner + size};
}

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
        draw_circle_line(runtime, at, settings.creature_radius * (1.5f + 4 * *age),
                         scaled(colors.accent, 1 - *age));
        kinetra::draw_text(runtime, "FIRST CHILD", first_child_text(runtime.camera, at, *age).min, 1,
                           colors.accent);
    }
}

kinetra::Aabb history_box(Vec2 viewport) {
    const Vec2 corner{viewport.x - history_width - history_pad, viewport.y - history_height - history_pad};
    return {corner, corner + Vec2{history_width, history_height}};
}

}

void draw_hold_ring(Runtime &runtime, Vec2 at, float share) {
    constexpr float radius_pixels = 34, width_pixels = 5;
    const auto &colors = runtime.theme().colors;
    const auto &camera = runtime.camera;
    draw_ring(runtime, camera.screen_to_world(at), radius_pixels / camera.pixels_per_unit, share,
              width_pixels, colors.accent, scaled(colors.border, 0.8f));
}

bool on_tool_name(const HandControls &controls, const kinetra::ui::Theme &theme, Vec2 viewport, Vec2 at) {
    if (!controls.shown() || controls.lab())
        return false;
    const float scale = kinetra::DebugMenu::scale(viewport);
    bool on = false;
    for_each_tool_button(controls, [&](const kinetra::ui::TouchControlState &button, std::string_view name) {
        on = on || tool_name_rect(theme, scale, button, name).contains(at);
    });
    return on;
}

namespace {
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
}

std::vector<kinetra::ui::LegendRow> overlay_legend_rows(const Application &application,
                                                        const kinetra::ui::Theme &theme, kinetra::Aabb view) {
    if (!application.debug || !application.overlays.any())
        return {};
    return legend_rows(application, theme, overlay_view(application, view));
}

float overlay_legend_width(const kinetra::ui::Theme &theme, std::span<const kinetra::ui::LegendRow> rows) {
    using kinetra::ui::TextRole;
    const auto &metrics = theme.metrics;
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
                                      Vec2 viewport, std::span<const kinetra::ui::LegendRow> rows,
                                      const HandControls *controls) {
    const float scale = kinetra::DebugMenu::scale(viewport);
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    const kinetra::ui::Frame frame(none, theme, scale, state);
    const kinetra::ui::LegendState legend{application.legend_open};
    float top = map_clear_top(application, theme, viewport);
    float bottom =
        std::min(statistics_top(application, viewport, controls, theme), viewport.y - 34 - 22 * scale);
    if (touch_shown(controls))
        for (const auto &control : controls->states())
            if (control.center.x < viewport.x / 2)
                bottom = std::min(bottom, control.center.y - control.radius);
    const float width = overlay_legend_width(theme, rows) * scale;
    if (const auto rules = rule_panel(application, viewport, controls, theme);
        rules && !rules->sheet && rules->bounds.left() < kinetra::hud::margin + width)
        top = std::max(top, rules->bounds.bottom() + 6);
    const auto stop_above = [&](float edge) {
        if (edge - 6 - top >= kinetra::ui::legend_height(frame, 1, legend))
            bottom = std::min(bottom, edge);
    };
    if (!touch_shown(controls))
        if (const auto hand = placed_hand(application, viewport, controls, theme).bounds();
            hand.min.x < kinetra::hud::margin + width)
            stop_above(hand.min.y);
    if (const auto see = see_row(application, viewport, controls, theme); see && !see->strip)
        stop_above(see->bounds.top());
    bottom -= 6;
    const float height = std::min(kinetra::ui::legend_height(frame, rows.size(), legend), bottom - top);
    return {{kinetra::hud::margin, top}, {width, std::max(0.f, height)}};
}

bool press_overlay_legend(Application &application, const kinetra::Input &input,
                          const kinetra::Camera2D &camera, const kinetra::ui::Theme &theme,
                          const HandControls *controls) {
    const auto point = kinetra::ui_actions(input).point;
    if (!point.started && !input.right_clicked)
        return false;
    auto rows = overlay_legend_rows(application, theme, camera_view(camera));
    if (rows.empty())
        return false;
    const auto rect = overlay_legend_rect(application, theme, camera.viewport, rows, controls);
    if (!rect.contains(point.started ? point.position : input.mouse))
        return false;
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
void draw_overlay_legend(Runtime &runtime, const Application &application, const OverlayView &shown,
                         const HandControls *controls) {
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    auto rows = legend_rows(application, theme, shown);
    if (rows.empty())
        return;
    const auto viewport = runtime.camera.viewport;
    const auto rect = overlay_legend_rect(application, theme, viewport, rows, controls);
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(viewport), state, &runtime);
    kinetra::ui::LegendState legend{application.legend_open};
    kinetra::ui::legend(frame, rect, "Overlays", rows, legend, "evo.overlay.legend");
}
void draw_chronicle(Runtime &runtime, const Application &application, bool brain_shown) {
    const auto &world = application.world();
    if (!world.settings().settling || world.chronicle().empty())
        return;
    const auto viewport = runtime.camera.viewport;
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const float scale = kinetra::DebugMenu::scale(viewport);
    const auto feed = chronicle_feed(world.chronicle(), static_cast<float>(world.seconds()),
                                     world.settings().tick_seconds, theme.motion);
    const auto layout =
        feed_layout(feed.size(), theme, scale, viewport, brain_shown, brain_lowered(application, viewport));
    if (!layout)
        return;
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, scale, state, &runtime);
    kinetra::ui::panel(frame, layout->bounds, "Chronicle", "evo.hud.chronicle");
    const auto role = kinetra::ui::TextRole::body;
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
}

std::vector<kinetra::SettingsRow> settings_panel_rows(Application &application,
                                                      kinetra::Accessibility &accessibility,
                                                      kinetra::SoundSettings &sound,
                                                      std::vector<kinetra::ActionRow> my_data) {
    std::vector<std::string> sim_controls{"CLICK  FOLLOW A CREATURE", "1 / 2  PICK HAND TOOL",
                                          "RIGHT CLICK  USE HAND TOOL", "DRAG  FREE CAMERA", "G  NEXT GROUP"};
    return kinetra_lab::with_cards(kinetra_lab::settings_rows(application.statistics, application.debug,
                                                              application.frame_times, accessibility, sound,
                                                              sim_controls, {}, std::move(my_data)),
                                   "evo");
}

kinetra::SettingsOverlay make_settings(Application &application, kinetra::Accessibility &accessibility,
                                       kinetra::SoundSettings &sound,
                                       std::vector<kinetra::ActionRow> my_data) {
    return kinetra::SettingsOverlay(
        settings_panel_rows(application, accessibility, sound, std::move(my_data)), &application.debug,
        {"HABITATS", kinetra::SessionRequest::configurations});
}

void render(Runtime &runtime, Application &application, const kinetra::SettingsOverlay &settings,
            const kinetra::DebugMenu &menu, kinetra::ui::FrameState &census,
            std::optional<std::string_view> name_draft, bool explaining,
            const std::function<void(const kinetra::Camera2D &)> &on_top, const HandControls *controls,
            std::optional<LiveRule> chosen_rule) {
    runtime.begin(background);
    const auto &world = application.world();
    draw_meadow(runtime, application);
    std::optional<OverlayView> shown;
    if (overlays_shown(application))
        shown = overlay_view(application, camera_view(runtime.camera));
    draw_debug_layers(runtime, application);
    if (application.sees(SeeLayer::trails))
        draw_walks(runtime, application);
    if (application.sees(SeeLayer::family))
        draw_family(runtime, application);
    if (shown)
        draw_overlays(runtime, application, *shown);
    const auto *chosen = application.inspected(), *whole = application.whole_brain();
    const bool of_line = application.one_line();
    std::size_t listeners = 0;
    if (chosen) {
        const auto at = application.drawn(*chosen).position;
        if (application.lab() || application.debug) {
            listeners = draw_call_listeners(runtime, world, *chosen);
            draw_inspected(runtime, world, *chosen, at);
        }
        draw_circle_line(runtime, at, world.settings().creature_radius * chosen->body.size * 1.5f,
                         selection_color);
        const auto name = application.selected_name();
        if (!name.empty() && !of_line)
            kinetra::draw_debug_label(runtime, chosen->position, name, selection_color, name_offset);
    }
    if (of_line)
        draw_line(runtime, application);
    const bool hand_shown = !settings.visible() && !name_draft && !explaining;
    draw_drought_mark(runtime, application,
                      hand_shown && application.hand_tool == HandTool::drought &&
                          application.world().drought_ticks() == 0 &&
                          pointer_on_world(runtime, application, controls, whole != nullptr));
    const bool toolbar = !touch_shown(controls);
    if (application.statistics && toolbar) {
        draw_statistics(runtime, application, controls);
        const float census_top = draw_census(runtime, application, census);
        draw_history(runtime, application);
        draw_flows(runtime, application, census_top);
        draw_chronicle(runtime, application, whole != nullptr);
    }
    if (whole)
        draw_brain(runtime, application, *whole, listeners, name_draft);
    draw_lab_panel(runtime, application, controls, name_draft);
    draw_rule_panel(runtime, application, controls, chosen_rule);
    if (hand_shown)
        draw_hand_preview(runtime, application, controls, whole != nullptr);
    if (!settings.visible()) {
        draw_stats_button(runtime, application);
        draw_rules_button(runtime, application, controls);
        draw_view_switch(runtime, application);
    }
    if (of_line) {
        draw_ladder(runtime, application);
        draw_night_clock(runtime, application);
    } else
        draw_habitat_title(runtime, application);
    draw_map(runtime, application);
    if (shown)
        draw_overlay_legend(runtime, application, *shown, controls);
    if (!settings.visible())
        draw_see_row(runtime, application, controls);
    if (const auto text = application.fire_feedback(); !text.empty()) {
        const float left = runtime.camera.viewport.x - kinetra::drawn_text_width(runtime, text) - 12;
        kinetra::draw_text(runtime, text, {left, top_right_line(application, runtime.camera.viewport, 0)}, 1,
                           flame_core);
    }
    draw_drought_countdown(runtime, application);
    if (application.frame_times)
        kinetra::draw_frame_times(runtime, runtime.pacer().frame_times(),
                                  frame_times_origin(application, runtime.camera.viewport));
    if (toolbar && !settings.visible() && !name_draft)
        draw_hand_toolbar(runtime, application, controls);
    if (controls) {
        controls->draw(runtime, runtime.theme());
        if (controls->shown())
            draw_tool_column(runtime, application, *controls);
    }
    if (application.statistics && !toolbar)
        draw_statistics(runtime, application, controls);
    if (menu.visible)
        menu.draw(runtime, application.debug_entries());
    settings.draw(runtime);
    if (on_top)
        on_top(runtime.camera);
    runtime.end();
}

namespace {
constexpr float line_reach = 3;

struct Overlays {
    std::vector<const Creature *> drawn;
    std::vector<const Creature *> listeners;
    std::optional<Vec2> at;
    float reach{};
    bool inspected{};
};

Overlays overlays_of(const Application &application, const kinetra::Camera2D &camera,
                     const Creature *chosen) {
    const auto &world = application.world();
    const auto &settings = world.settings();
    const auto layers = shown_layers(application);
    Overlays overlays;
    overlays.reach = (1 + settings.sense.radii) * settings.creature_radius;
    const auto visible =
        camera_view(camera).expanded({overlays.reach * size_range[1], overlays.reach * size_range[1]});
    if (layers.velocity || layers.senses || layers.goals) {
        if (chosen && visible.overlaps({chosen->position, chosen->position}))
            overlays.drawn.push_back(chosen);
        for (const auto &creature : world.creatures())
            if (&creature != chosen && visible.overlaps({creature.position, creature.position}))
                overlays.drawn.push_back(&creature);
    }
    if (chosen) {
        overlays.at = application.drawn(*chosen).position;
        overlays.inspected = application.lab() || application.debug;
    }
    if (overlays.inspected) {
        for (const auto &creature : world.creatures())
            if (creature.heard_from == chosen->id)
                overlays.listeners.push_back(&creature);
    }
    return overlays;
}

void explain_discs(kinetra::ui::Frame &frame, const Application &application, const kinetra::Camera2D &camera,
                   const Overlays &overlays, const Creature *chosen) {
    const auto &world = application.world();
    const auto &settings = world.settings();
    const auto disc = [&frame](Vec2 center, float radius, std::string_view card) {
        const std::array core{center};
        frame.explain_world(core, radius, card);
    };
    const auto layers = shown_layers(application);
    if (layers.senses)
        for (const auto *creature : overlays.drawn)
            disc(creature->position, overlays.reach * creature->body.size, "evo.layer.senses");
    for (const auto *listener : overlays.listeners)
        disc(listener->position, listener_ring * settings.creature_radius, "evo.object.listener");
    if (chosen) {
        const float own = settings.creature_radius * chosen->body.size;
        if (overlays.inspected)
            disc(*overlays.at, own * (1 + settings.sense.radii), "evo.object.reach");
        disc(*overlays.at, own * 1.5f, "evo.object.selection");
    }
    if (layers.terrain && !world.open_terrain())
        for (const auto &rock : world.rocks())
            disc(rock.position, rock.radius + camera.world_length(line_reach), "evo.layer.terrain");
}

void explain_lines(kinetra::ui::Frame &frame, const Application &application, const kinetra::Camera2D &camera,
                   const Overlays &overlays, const Creature *chosen) {
    const auto &world = application.world();
    const auto &settings = world.settings();
    const auto layers = shown_layers(application);
    const float width = camera.world_length(line_reach);
    const auto segment = [&frame, width](Vec2 from, Vec2 to, std::string_view card) {
        const std::array core{from, to};
        frame.explain_world(core, width, card);
    };
    if (layers.terrain) {
        const auto outline = [&segment](kinetra::Aabb area) {
            const std::array corners{area.min, Vec2{area.max.x, area.min.y}, area.max,
                                     Vec2{area.min.x, area.max.y}};
            for (std::size_t corner = 0; corner < corners.size(); ++corner)
                segment(corners[corner], corners[(corner + 1) % corners.size()], "evo.layer.terrain");
        };
        if (const auto *terrain = world.open_terrain()) {
            const auto view = camera_view(camera);
            terrain->each(view, [&](const OpenTile &tile) { outline(tile.area); });
            if (world.has_regions())
                for (const auto &wall : region_walls(view))
                    outline(wall);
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
    if (application.sees(SeeLayer::trails))
        each_walk(application, camera_view(camera), [&](const Creature &, const std::vector<Vec2> &path) {
            for (std::size_t step = 1; step < path.size(); ++step)
                segment(path[step - 1], path[step], "evo.object.walk");
        });
    if (application.sees(SeeLayer::family))
        each_family(application,
                    [&](Vec2 parent, Vec2 child, bool) { segment(parent, child, "evo.object.family"); });
    if (chosen && overlays.inspected)
        if (const auto attractor = world.attractor_of(*chosen))
            segment(*overlays.at, *attractor, "evo.object.goal");
    if (application.whole_brain()) {
        const auto state = brain_state(application.world(), *chosen);
        if (state.mind)
            if (const auto line = attention_line(world, *chosen, state.objects, state.thought.attention))
                segment(line->from, line->to, "evo.brain.attention");
    }
}

void explain_box(kinetra::ui::Frame &frame, kinetra::Aabb area, std::string_view card) {
    const std::array core{area.min, Vec2{area.max.x, area.min.y}, area.max, Vec2{area.min.x, area.max.y}};
    frame.explain_world(core, 0, card);
}

void explain_disc(kinetra::ui::Frame &frame, Vec2 center, float radius, std::string_view card) {
    const std::array core{center};
    frame.explain_world(core, radius, card);
}

void note_camp(const kinetra::ui::Frame &frame, std::vector<LiveObject> *live, std::size_t first,
               std::size_t camp) {
    if (live)
        for (auto entry = first; entry < frame.explained().entries().size(); ++entry)
            live->push_back({entry, true, static_cast<std::uint32_t>(camp)});
}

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

constexpr std::array<std::string_view, sense_groups.size()> sense_group_cards{
    "evo.brain.goal",  "evo.brain.speed",   "evo.brain.hunger", "evo.brain.neighbors",
    "evo.brain.rocks", "evo.brain.hunters", "evo.brain.hear"};

void explain_brain(kinetra::ui::Frame &frame, const Application &application, const Creature &creature,
                   Vec2 viewport, bool naming) {
    const auto &world = application.world();
    const float lowered = brain_lowered(application, viewport);
    const auto panel = brain_panel(viewport, lowered);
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

    const auto rows = brain_rows(viewport, lowered);
    constexpr float half_row = brain_row / 2, half_node = brain_node / 2;
    const float last_row = rows.sense_at(senses::count - 1).y + half_row;
    frame.explain(
        {{rows.sense_x + half_node + 2, rows.first - half_row},
         {rows.action_x - half_node - rows.sense_x - half_node - 4, last_row - rows.first + half_row}},
        "evo.brain.weights");
    for (std::size_t group = 0; group < sense_groups.size(); ++group)
        frame.explain({{corner.x + brain_pad - 2, rows.sense_at(sense_groups[group].first).y - half_row},
                       {rows.sense_x + half_node + 2 - corner.x - brain_pad,
                        brain_row * static_cast<float>(sense_groups[group].count)}},
                      sense_group_cards[group]);
    const auto top = brain_unit(viewport, 0, lowered),
               bottom = brain_unit(viewport, hidden_count - 1, lowered);
    frame.explain(
        {{top.x - 32, top.y - half_node - 2}, {32 + brain_node + 4, bottom.y - top.y + brain_node + 4}},
        "evo.brain.hidden");
    constexpr std::array<std::string_view, output_count> action_cards{"evo.brain.forward", "evo.brain.left",
                                                                      "evo.brain.call"};
    for (std::size_t o = 0; o < output_count; ++o) {
        const float width = std::max(brain_node, kinetra::text_width(action_names[o]));
        const auto at = rows.actions[o];
        frame.explain({{at.x - width / 2, at.y - half_node}, {width, half_node + 17}}, action_cards[o]);
    }
    if (creature.learned.kind() == BrainKind::mind)
        frame.explain(rect_of(attention_panel(viewport, lowered)), "evo.brain.attention");
    if (const auto surprise = surprise_text(world, creature); !surprise.empty())
        text(rows.actions[2] + Vec2{-24, 24}, surprise, "evo.brain.surprise");
}
}

PlayAction tool_action(HandTool tool) {
    switch (tool) {
    case HandTool::food:
        break;
    case HandTool::wood:
        return PlayAction::wood;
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
        result.move = {};
        result.pan = {};
        result.point = {};
        result.drag = {{}, {kinetra::MouseButton::left}};
        for (std::size_t index = 0; index < hand_tools.size(); ++index)
            result[tool_action(hand_tools[index])] = {{{tool_keys[index]}}, {}};
        result[PlayAction::next_cluster] = {{{Key::g}}, {}};
        return result;
    }();
    return evo;
}

HandControls touch_controls() {
    return {};
}

float StatisticsPlace::line_top(Vec2 viewport, int line) const {
    if (scale == kinetra::hud::text_scale)
        return kinetra::hud::line_top(viewport, line);
    return viewport.y -
           static_cast<float>(line) * kinetra::hud::line_height * scale / kinetra::hud::text_scale;
}

StatisticsPlace statistics_place() {
    return {kinetra::hud::margin, kinetra::hud::text_scale};
}

namespace {
std::vector<std::string> wrapped(std::string_view line, float width) {
    std::vector<std::string> rows;
    std::string row;
    const auto add = [&](std::string_view word, std::string_view between) {
        std::string longer = row.empty() ? std::string(word) : row + std::string(between) + std::string(word);
        if (!row.empty() && kinetra::text_width(longer) > width) {
            rows.push_back(std::move(row));
            row = std::string(word);
        } else {
            row = std::move(longer);
        }
    };
    constexpr std::string_view between = "  ";
    while (!line.empty()) {
        const auto end = line.find(between);
        auto piece = line.substr(0, end);
        line = end == std::string_view::npos ? std::string_view{} : line.substr(end + between.size());
        if (kinetra::text_width(piece) <= width) {
            add(piece, between);
            continue;
        }
        std::string_view gap = between;
        while (!piece.empty()) {
            const auto space = piece.find(' ');
            add(piece.substr(0, space), gap);
            gap = " ";
            piece = space == std::string_view::npos ? std::string_view{} : piece.substr(space + 1);
        }
    }
    if (!row.empty())
        rows.push_back(row);
    return rows;
}
}

kinetra::ui::Rect stats_button(bool debug) {
    using Overlay = kinetra::SettingsOverlay;
    const float left = debug ? Overlay::debug_button_right : Overlay::help_button_right;
    return {{left + Overlay::toolbar_inset, Overlay::toolbar_inset},
            {stats_button_width - 2 * Overlay::toolbar_inset,
             Overlay::toolbar_height - 2 * Overlay::toolbar_inset}};
}

namespace {
constexpr float least_thumb_room = 130;

float desktop_statistics_top(const Application &application, Vec2 viewport) {
    const auto &world = application.world();
    const auto &theme = kinetra::ui::default_theme();
    const float scale = kinetra::DebugMenu::scale(viewport);
    const float census =
        census_layout(census_panel(application), theme, scale, census_bottom(world, viewport)).bounds.top();
    float top = std::min({census, history_box(viewport).min.y,
                          statistics_place().line_top(viewport, statistics_lines(world))});
    if (world.plants())
        if (const auto panel = flows_panel(census, map_clear_top(application, theme, viewport)))
            top = std::min(top, panel->bounds.min.y);
    if (world.settings().settling && !world.chronicle().empty()) {
        const auto feed = chronicle_feed(world.chronicle(), static_cast<float>(world.seconds()),
                                         world.settings().tick_seconds, theme.motion);
        if (const auto layout =
                feed_layout(feed.size(), theme, scale, viewport, application.whole_brain() != nullptr,
                            brain_lowered(application, viewport)))
            top = std::min(top, layout->bounds.top());
    }
    return top;
}
}

std::optional<StatisticsSheet> statistics_sheet(const Application &application, Vec2 viewport,
                                                const HandControls *controls,
                                                const kinetra::ui::Theme &theme) {
    if (!application.statistics)
        return std::nullopt;
    const float chrome_scale = kinetra::DebugMenu::scale(viewport);
    const float padding = theme.metrics.padding * chrome_scale, bar = theme.metrics.row_height * chrome_scale;
    const bool lifts_thumbs = application.lab() && touch_shown(controls);
    const float ceiling =
        chrome_bottom(application, viewport) + kinetra::hud::margin + (lifts_thumbs ? least_thumb_room : 0);
    StatisticsSheet sheet;
    std::vector<std::pair<std::string, StatisticsLine>> rows;
    float top = 0;
    if (touch_shown(controls)) {
        auto lines = statistics_text(application);
        std::ranges::stable_sort(lines, {}, &StatisticsLine::line);
        float widest = 0;
        for (const auto &line : lines)
            widest = std::max(widest, kinetra::text_width(line.text));
        const float room = viewport.x - 2 * padding;
        sheet.scale = widest > 0
                          ? std::clamp(room / widest, statistics_smallest_scale, kinetra::hud::text_scale)
                          : kinetra::hud::text_scale;
        for (const auto &line : lines)
            for (auto &row : wrapped(line.text, room / sheet.scale))
                rows.emplace_back(std::move(row), line);
        const float row_height = kinetra::hud::line_height * sheet.scale / kinetra::hud::text_scale;
        const float needed = bar + 2 * padding + static_cast<float>(rows.size()) * row_height;
        top = viewport.y - std::max(needed, viewport.y * statistics_sheet_share);
    } else {
        top = desktop_statistics_top(application, viewport) - bar - padding;
    }
    top = std::max(ceiling, top);
    sheet.bounds = {{0, top}, {viewport.x, viewport.y - top}};
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, chrome_scale, state);
    sheet.close = kinetra::ui::title_button_rect(frame, sheet.bounds, 0);
    const auto content = kinetra::ui::panel(frame, sheet.bounds, "Statistics", statistics_card);
    const float row_height = kinetra::hud::line_height * sheet.scale / kinetra::hud::text_scale;
    const float fitting = (sheet.bounds.bottom() - content.top()) / row_height;
    constexpr int kept_lines = 2;
    while (static_cast<float>(rows.size()) > fitting && !rows.empty() &&
           rows.back().second.line > kept_lines) {
        const int last = rows.back().second.line;
        std::erase_if(rows, [&](const auto &row) { return row.second.line == last; });
    }
    float at = content.top();
    for (auto &[text, line] : rows) {
        sheet.rows.push_back({std::move(text), {content.left(), at}, line.color, line.card});
        at += row_height;
    }
    return sheet;
}

HandToolbar placed_hand(const Application &application, Vec2 viewport, const HandControls *controls,
                        const kinetra::ui::Theme &theme) {
    constexpr float margin = HandToolbar::margin;
    const float ceiling = chrome_bottom(application, viewport) + margin;
    const auto see = see_row(application, viewport, controls, theme);
    const float left = see && !see->strip ? see->bounds.right() : margin;
    const auto sheet = statistics_sheet(application, viewport, controls, theme);
    const auto map = map_layout(application, theme, viewport);
    const float floor = sheet ? sheet->bounds.top() : viewport.y;
    const auto placed = [&](Vec2 far) {
        const auto on_sheet = [&](const HandToolbar &toolbar) {
            return sheet && toolbar.bounds().max.y > floor;
        };
        const auto on_map = [&](const HandToolbar &toolbar) {
            return map && toolbar.corner.x < map->bounds.right() && toolbar.corner.y < map->bounds.bottom();
        };
        Vec2 near{left, ceiling};
        auto toolbar = hand_toolbar(near, far, application.lab());
        for (int obstacle = 0; obstacle < 2; ++obstacle) {
            if (on_sheet(toolbar)) {
                far.x = std::min(far.x, sheet->close.left());
                toolbar = hand_toolbar(near, far, application.lab());
            }
            if (on_map(toolbar)) {
                near.x = std::max(left, map->bounds.right() + margin);
                toolbar = hand_toolbar(near, far, application.lab());
            }
        }
        return toolbar;
    };
    const auto corner = placed({viewport.x, floor});
    if (!application.whole_brain())
        return corner;
    const float lowered = brain_lowered(application, viewport);
    auto brain = brain_panel(viewport, lowered).bounds;
    if (application.whole_brain()->learned.kind() == BrainKind::mind)
        brain = brain.merged(attention_panel(viewport, lowered));
    if (!corner.bounds().overlaps(brain))
        return corner;
    const auto beside = placed({brain.min.x, floor});
    if (!beside.bounds().overlaps(brain))
        return beside;
    return placed({viewport.x, std::min(floor, brain.min.y)});
}

StatisticsPress press_statistics(const Application &application, const kinetra::Input &input, Vec2 viewport,
                                 const HandControls *controls, const kinetra::ui::Theme &theme) {
    const auto actions = kinetra::ui_actions(input);
    StatisticsPress press;
    if (!actions.point.started)
        return press;
    const auto at = actions.point.position;
    const float minimum = kinetra::ui::touch_minimum(actions.device, input.density);
    const auto sheet = statistics_sheet(application, viewport, controls, theme);
    const std::array button{stats_button(application.debug)};
    press.toggle = kinetra::ui::touch_hit(button, at, minimum).has_value();
    if (sheet && !press.toggle)
        press.toggle = kinetra::ui::touch_hit(std::array{sheet->close}, at, minimum).has_value();
    press.taken = press.toggle || (sheet && sheet->bounds.contains(at));
    return press;
}

float statistics_top(const Application &application, Vec2 viewport, const HandControls *controls,
                     const kinetra::ui::Theme &theme) {
    const auto sheet = statistics_sheet(application, viewport, controls, theme);
    return sheet ? sheet->bounds.top() : viewport.y;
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
    case EventKind::crossed:
        return "evo.chronicle.crossed";
    case EventKind::reached:
        return "evo.chronicle.reached";
    }
    return "evo.hud.chronicle";
}

namespace {
constexpr std::array<std::string_view, craft_count> craft_words{
    "fire", "building", "farming", "the wheel", "smelting", "the engine", "mining"};

std::string crafts_in_words(std::uint8_t known, std::string_view none) {
    std::string words;
    for (std::size_t rung = 0; rung < craft_count; ++rung)
        if ((known & static_cast<std::uint8_t>(ladder[rung])) != 0)
            words += (words.empty() ? "" : ", ") + std::string(craft_words[rung]);
    return words.empty() ? std::string(none) : words;
}
}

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
        case EventKind::crossed:
            words = "brought stone across the river";
            break;
        case EventKind::reached:
            words = "reached the " + std::string(region_name(event.region));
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

kinetra::Aabb night_clock_rect(const Application &application, Vec2 viewport, std::string_view text) {
    const auto chips = top_bar(application, viewport).chips;
    const float width = kinetra::text_width(text);
    const float center = chips.empty() ? viewport.x / 2 : (chips.front().min.x + chips.back().max.x) / 2;
    const float top = chrome_bottom(application, viewport) + 3;
    return {{center - width / 2, top}, {center + width / 2, top + 8}};
}

float clock_bottom(const Application &application, Vec2 viewport) {
    const auto clock = application.world().night_clock();
    return application.one_line() && clock
               ? night_clock_rect(application, viewport, night_clock_text(*clock)).max.y
               : chrome_bottom(application, viewport);
}

float top_right_bottom(const Application &application, Vec2 viewport) {
    const int lines =
        (application.fire_feedback().empty() ? 0 : 1) + (application.drought_countdown().empty() ? 0 : 1);
    if (lines == 0 && !application.frame_times)
        return 0;
    return top_right_line(application, viewport, lines);
}

std::string feed_time(float seconds) {
    char text[32];
    std::snprintf(text, sizeof text, "%.0f s", static_cast<double>(seconds));
    return text;
}

std::optional<FeedLayout> feed_layout(std::size_t entries, const kinetra::ui::Theme &theme, float scale,
                                      Vec2 viewport, bool brain_shown, float lowered) {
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
    if (brain_shown && layout.bounds.top() < attention_panel(viewport, lowered).max.y + 6 &&
        layout.bounds.left() < attention_panel(viewport, lowered).max.x)
        return std::nullopt;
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
                  static_cast<double>(creature->energy), static_cast<double>(most_energy(*creature, rules)));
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
                    const HandControls *controls) {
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
    if (overlays_shown(application)) {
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
        if (shown.density)
            cells(*shown.density, "evo.overlay.density");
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
    const auto *chosen = application.inspected(), *whole = application.whole_brain();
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
        box(wall, world.river() ? "evo.object.river" : "evo.object.wall");
    if (world.has_regions()) {
        const auto view = camera_view(camera);
        for (const auto &wall : region_stone_walls(view))
            box(wall, "evo.object.wall");
        for (const auto &water : region_water(view))
            box(water, "evo.object.river");
    }
    if (const auto *river = world.river())
        for (const auto ford : fords) {
            const auto slot = static_cast<std::size_t>(ford);
            box({{river->near_x, river->ford_low[slot]}, {river->far_x, river->ford_high[slot]}},
                ford == Ford::narrow ? "evo.object.narrow_ford" : "evo.object.wide_ford");
        }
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
    const auto sheet = statistics_sheet(application, viewport, controls, frame.theme());
    if (sheet) {
        frame.explain(sheet->bounds, statistics_card);
        frame.explain(sheet->close, statistics_close_card);
        for (const auto &row : sheet->rows)
            frame.explain({row.corner,
                           {kinetra::text_width(row.text) * sheet->scale,
                            kinetra::hud::line_height * sheet->scale / kinetra::hud::text_scale}},
                          row.card);
    }
    if (sheet && !touch_shown(controls)) {
        const auto place = statistics_place();
        for (const auto &line : statistics_text(application))
            frame.explain({{place.left, place.line_top(viewport, line.line)},
                           {kinetra::text_width(line.text) * place.scale,
                            kinetra::hud::line_height * place.scale / kinetra::hud::text_scale}},
                          line.card);
    }
    if (sheet && !touch_shown(controls)) {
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
                                whole != nullptr, brain_lowered(application, viewport))) {
                frame.explain(layout->bounds, "evo.hud.chronicle");
                for (std::size_t index = 0; index < feed.size(); ++index)
                    frame.explain(layout->rows[index], feed[index].card);
            }
        }
    }
    if (const auto map = map_layout(application, frame.theme(), viewport)) {
        frame.explain(map->bounds, "evo.hud.map");
        frame.explain(map->fold, "evo.hud.map_fold");
        if (!map->folded) {
            frame.explain(map->map, "evo.hud.map");
            frame.explain(map->button, "evo.hud.next_group");
        }
    }
    if (auto rows = overlay_legend_rows(application, frame.theme(), camera_view(camera)); !rows.empty()) {
        const auto legend = overlay_legend_rect(application, frame.theme(), viewport, rows, controls);
        frame.explain(legend, "evo.overlay.legend");
        const kinetra::ui::LegendState state{application.legend_open};
        for (std::size_t row = 0; row < rows.size(); ++row)
            if (const auto at = kinetra::ui::legend_row(frame, legend, state, row); at.size.y > 0)
                frame.explain(at, rows[row].card);
    }
    if (whole)
        explain_brain(frame, application, *whole, viewport, naming);
    explain_lab_panel(frame, application, viewport, controls, naming);
    explain_rule_panel(frame, application, viewport, controls);
    if (application.frame_times)
        frame.explain({frame_times_origin(application, viewport) - Vec2{4, 4},
                       {kinetra::FrameTimeGraph::width + 8, kinetra::FrameTimeGraph::total_height}},
                      "evo.hud.frame_times");
    if (!settings.visible() && !naming && !touch_shown(controls)) {
        const auto toolbar = placed_hand(application, viewport, controls, frame.theme());
        frame.explain(rect_of(toolbar.bounds()), "evo.hand.toolbar");
        for (std::size_t index = 0; index < toolbar.tools; ++index)
            frame.explain(rect_of(toolbar.button(index)),
                          hand_tool_card(hand_tools[index], application.tool_available(hand_tools[index])));
    }
    if (!settings.visible()) {
        frame.explain(stats_button(application.debug), stats_card);
        explain_rules_button(frame, application, viewport);
        explain_view_switch(frame, application, viewport);
        explain_see_row(frame, application, viewport, controls);
    }
    if (of_line) {
        const auto rungs = rungs_of(application.world().settings().habitat);
        const auto chips = top_bar(application, viewport).chips;
        for (const auto rung : rungs)
            frame.explain(rect_of(chips.at(static_cast<std::size_t>(rung))), chip_card(rung));
        if (const auto clock = application.world().night_clock())
            frame.explain(rect_of(night_clock_rect(application, viewport, night_clock_text(*clock))),
                          "evo.hud.night_clock");
    } else {
        frame.explain(rect_of(top_bar(application, viewport).title), configuration_card(configuration));
    }
    if (const auto text = application.fire_feedback(); !text.empty()) {
        const float width = kinetra::text_width(text);
        frame.explain({{viewport.x - width - 12, top_right_line(application, viewport, 0)}, {width, 8}},
                      "evo.hand.feedback");
    }
    if (const auto text = application.drought_countdown(); !text.empty()) {
        const float width = kinetra::text_width(text);
        const float top = drought_countdown_top(application, viewport);
        frame.explain({{viewport.x - width - 12, top}, {width, 8}}, "evo.hand.drought_countdown");
    }
    if (touch_shown(controls)) {
        const auto button = [&](const kinetra::ui::TouchControlState &state, std::string_view card) {
            frame.explain(
                {state.center - Vec2{state.radius, state.radius}, Vec2{2 * state.radius, 2 * state.radius}},
                card);
        };
        std::size_t index = 0;
        for_each_tool_button(
            *controls, [&](const kinetra::ui::TouchControlState &state, std::string_view name) {
                const auto tool = hand_tools[index++];
                const auto card = tool_button_card(tool, application.tool_available(tool));
                button(state, card);
                if (!controls->lab())
                    frame.explain(tool_name_rect(frame.theme(), frame.scale(), state, name), card);
            });
        if (const auto states = controls->states(); states.size() > play_tool_count)
            button(states[play_tool_count], "evo.hud.next_group");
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

}
