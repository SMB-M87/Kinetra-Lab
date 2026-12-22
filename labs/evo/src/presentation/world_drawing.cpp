#include "world_drawing.h"

#include "evo/inspection.h"
#include "evo/presentation/lab_view.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/overlay_style.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace evo {
using kinetra::Color;
using kinetra::Runtime;
using kinetra::Vec2;

namespace {
constexpr Color border{0.25f, 0.30f, 0.22f}, floor_color{0.07f, 0.11f, 0.08f},
    rock_color{0.30f, 0.31f, 0.34f}, eye_color{0.96f, 0.97f, 0.92f}, range_color{0.45f, 0.55f, 0.70f},
    graph_color{0.40f, 0.75f, 0.95f}, hunter_core{0.06f, 0.02f, 0.03f}, rift_color{0.78f, 0.54f, 0.99f},
    rift_floor{0.19f, 0.10f, 0.25f}, stone_color{0.94f, 0.71f, 0.36f}, wedge_color{1.f, 0.92f, 0.57f},
    patch_color{0.11f, 0.20f, 0.11f}, camp_floor{0.13f, 0.12f, 0.09f}, glow_floor{0.20f, 0.13f, 0.06f},
    soil_color{0.21f, 0.15f, 0.08f}, sprout_color{0.55f, 0.78f, 0.30f}, hut_wall{0.56f, 0.38f, 0.20f},
    hut_roof{0.36f, 0.22f, 0.11f}, wheel_color{0.20f, 0.15f, 0.10f}, smoke_floor{0.11f, 0.11f, 0.12f},
    smoke_color{0.52f, 0.52f, 0.56f}, brick_color{0.62f, 0.26f, 0.17f}, metal_color{0.66f, 0.72f, 0.80f},
    water_color{0.11f, 0.27f, 0.42f}, shallow_color{0.25f, 0.47f, 0.60f}, far_floor{0.08f, 0.15f, 0.10f};
constexpr float ford_stone = 0.28f;
constexpr float body_fill = 0.8f, mark_radius = 0.5f, mark_brightness = 0.35f;
constexpr float limb_radius = 0.24f, limb_shade = 0.55f;
constexpr float trail_brightness = 0.45f;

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
constexpr float glow_by_night = 1.4f;
constexpr Color warm_glow{0.34f, 0.17f, 0.05f}, hearth_glow{0.48f, 0.24f, 0.06f};
constexpr Color poor_soil{0.17f, 0.15f, 0.10f}, plant_color{0.10f, 0.34f, 0.09f};
constexpr float night_share = 0.45f;
constexpr float smallest_detail = 1, smallest_beads = 4;

Color by_night(const World &world, Vec2 point, Color color) {
    const auto clock = world.night_clock();
    if (!clock || !clock->night || world.lit(point))
        return color;
    return scaled(color, clock->moonlit ? moonlit_unlit : dark_unlit);
}

bool in_view(const Runtime &runtime, Vec2 center, float radius) {
    const float reach = radius + 2 / runtime.camera.pixels_per_unit;
    return camera_view(runtime.camera).expanded({reach, reach}).overlaps({center, center});
}

void draw_disc(Runtime &runtime, Vec2 center, float radius, Color color) {
    if (in_view(runtime, center, radius))
        runtime.renderer().circle(center, radius, color);
}

}

void draw_circle_line(Runtime &runtime, Vec2 center, float radius, Color color) {
    if (in_view(runtime, center, radius))
        kinetra::draw_debug_circle(runtime, center, radius, color);
}

namespace {
bool shows_detail(const Runtime &runtime, float radius) {
    return 2 * radius * runtime.camera.pixels_per_unit >= smallest_detail;
}

void draw_detail(Runtime &runtime, Vec2 center, float radius, Color color) {
    if (shows_detail(runtime, radius))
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

Back back_of(const std::array<Vec2, spine_beads> &spine, float core, Vec2 facing) {
    const auto tail = kinetra::normalized(spine.back() - spine[spine.size() - 2]);
    return {spine.back(), core > 0 && tail != Vec2{} ? tail : -facing};
}

namespace {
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
                draw_disc(runtime, camp.center + direction * (parts::hearth_ring * unit),
                          parts::hearth_stone * unit, cobble_color);
        if (camp.fire) {
            const float flicker = flame_flicker(world.ticks(), runtime.theme().motion.flashes);
            draw_disc(runtime, camp.center, parts::flame * unit * flicker, flame_color);
            if (shows_detail(runtime, .40f * unit))
                draw_disc(runtime, camp.center, .40f * unit * flicker, flame_core);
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
        renderer.box(rift.center(), rift.half_extents(), 0,
                     ground_by_night(world, scaled(rift_floor, shut_rift)));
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
        renderer.box(beyond->center(), beyond->half_extents(), 0,
                     world.has_regions() ? ground_by_night(world, rift_floor) : rift_floor);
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
            draw_disc(runtime, back + behind * (radius * parts::spark_behind), radius * parts::spark,
                      flame_color);
        if (creature.cart)
            draw_cart(runtime, back + behind * (parts::cart_behind * radius), -behind, radius);
        draw_carried(runtime, creature, pose.position, radius);
        draw_load(runtime, creature, pose.position, radius);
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

namespace {
constexpr float walk_width = 2, family_width = 1.5f, own_family_width = 3;
constexpr Color family_color{0.55f, 0.60f, 0.70f};
constexpr float beside_inspected = 0.4f;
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

void draw_family(Runtime &runtime, const Application &application) {
    const float pixel = 1 / runtime.camera.pixels_per_unit;
    each_family(application, [&](Vec2 parent, Vec2 child, bool own) {
        runtime.renderer().line(parent, child, (own ? own_family_width : family_width) * pixel,
                                own ? attractor_color : family_color);
    });
}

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

OverlayColors overlay_colors(const kinetra::ui::Theme &theme) {
    const auto &category = theme.colors.categories;
    return {category[2], category[3], category[7], category[1], theme.colors.danger, theme.colors.on};
}

namespace {
constexpr Color density_color{0.62f, 0.45f, 0.95f};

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

}

bool overlays_shown(const Application &application) {
    return (application.debug && application.overlays.any()) || application.sees(SeeLayer::density);
}

bool hidden(const Application &application, std::string_view label) {
    return application.legend_hidden.contains(std::string(label));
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

namespace {
constexpr double first_child_seconds = 2.5;

float split_share(const WorldSettings &settings, const Creature &creature) {
    return std::clamp(creature.energy / (settings.breed_energy * scale_of(creature.body).mass), 0.f, 1.f);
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

}
