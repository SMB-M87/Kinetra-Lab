#include "world_drawing.h"

#include "evo/inspection.h"
#include "evo/newcomer.h"
#include "evo/overlays.h"
#include "evo/presentation/births_deaths.h"
#include "evo/presentation/brain_in_place.h"
#include "evo/presentation/creature_plate.h"
#include "evo/presentation/ground_look.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/newcomer_view.h"
#include "evo/presentation/road_look.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/scene.h>
#include <kinetra/runtime/solids.h>
#include <kinetra/simulation/math3.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace evo {
using kinetra::Color;
using kinetra::Runtime;
using kinetra::Vec2;

namespace {
constexpr Color border{0.25f, 0.30f, 0.22f}, rock_color{0.30f, 0.31f, 0.34f},
    range_color{0.45f, 0.55f, 0.70f}, graph_color{0.40f, 0.75f, 0.95f}, hunter_core{0.06f, 0.02f, 0.03f},
    rift_color{0.78f, 0.54f, 0.99f}, rift_floor{0.19f, 0.10f, 0.25f}, stone_color{0.94f, 0.71f, 0.36f},
    wedge_color{1.f, 0.92f, 0.57f}, patch_color{0.11f, 0.20f, 0.11f}, camp_floor{0.13f, 0.12f, 0.09f},
    glow_floor{0.20f, 0.13f, 0.06f}, soil_color{0.21f, 0.15f, 0.08f}, sprout_color{0.55f, 0.78f, 0.30f},
    hut_wall{0.56f, 0.38f, 0.20f}, hut_roof{0.36f, 0.22f, 0.11f}, wheel_color{0.20f, 0.15f, 0.10f},
    smoke_floor{0.11f, 0.11f, 0.12f}, smoke_color{0.52f, 0.52f, 0.56f}, brick_color{0.62f, 0.26f, 0.17f},
    metal_color{0.66f, 0.72f, 0.80f}, water_color{0.11f, 0.27f, 0.42f}, shallow_color{0.25f, 0.47f, 0.60f},
    far_floor{0.08f, 0.15f, 0.10f};
constexpr float ford_stone = 0.28f;
constexpr float flood_rises = 1.5f, flood_falls = 5, flood_shore = 0.93f, flood_least = 0.3f;
constexpr float flood_covers = 0.92f, wave_covers = 0.55f, wave_width = 0.12f, sunk_shows = 0.35f;
constexpr int flood_waves = 3, wave_ticks = 360;
constexpr float mark_brightness = 0.35f;
constexpr float limb_shade = 0.55f;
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
constexpr float smallest_detail = 1, smallest_beads = 4, soft_edge = 2;
constexpr float selection_ring = 1.5f;

Color by_night(const World &world, Vec2 point, Color color) {
    const auto clock = world.night_clock();
    if (!clock || !clock->night || world.lit(point))
        return color;
    return scaled(color, clock->moonlit ? moonlit_unlit : dark_unlit);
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

constexpr float walk_width = 2, family_width = 1.5f, own_family_width = 3;
constexpr Color family_color{0.55f, 0.60f, 0.70f};
constexpr float faintest_link = 1, familiar_link = 2.5f, bond_link = 5;

float link_width(const Link &link) {
    return link.kind == LinkKind::bond ? bond_link
                                       : kinetra::lerp(faintest_link, familiar_link, link.familiarity);
}
constexpr float beside_inspected = 0.4f;

constexpr Color density_color{0.62f, 0.45f, 0.95f};

constexpr double first_child_seconds = 2.5;

float split_share(const WorldSettings &settings, const Creature &creature) {
    return std::clamp(creature.energy / split_energy(creature, settings), 0.f, 1.f);
}

struct Run {
    bool floor, solids, over;
};

constexpr float tribe_name_scale = 2, ray_word_share = 0.3f, ray_word_scale = 1.4f, ray_word_step = 8,
                ray_word_gap = 4, call_dash_pixels = 8, softest_call = 0.5f;
constexpr Vec2 ray_word_padding{6, 4};
constexpr float land_strength = 0.4f, border_strength = 0.9f, border_pixels = 1.5f;
constexpr float whole_arrow_pixels = 100, smallest_arrow = 0.5f, thinnest_arrow = 2, thickest_arrow = 8,
                arrow_per_grazer = 0.5f, arrow_paleness = 0.45f, arrow_rim = 1.5f, arrow_rim_strength = 0.75f;
constexpr Color neighbor_ray{0.24f, 0.82f, 0.60f}, still_ray{0.45f, 0.47f, 0.52f};
constexpr Color camp_light{0.96f, 0.93f, 0.80f};
constexpr Color field_sign{0.36f, 0.25f, 0.12f};
constexpr std::array field_rows{-0.45f, 0.f, 0.45f};
constexpr float field_row_half = 0.6f, field_row_pixels = 1.5f, mine_foot = 0.8f, mine_mouth = 0.45f;

std::string_view ray_word(SenseRayKind kind) {
    switch (kind) {
    case SenseRayKind::nothing:
        break;
    case SenseRayKind::neighbor:
        return "NEIGHBOR";
    case SenseRayKind::rock:
        return "ROCK";
    case SenseRayKind::hunter:
        return "HUNTER";
    case SenseRayKind::goal:
        return "GOAL";
    case SenseRayKind::call:
        return "CALL";
    }
    return "";
}

kinetra::Aabb word_box(Vec2 at, Vec2 size, Vec2 from, std::span<const kinetra::Aabb> taken) {
    const auto place = [&] {
        const auto corner = kinetra::overlay::snapped(at - size / 2);
        return kinetra::Aabb{corner, corner + size};
    };
    const auto step = kinetra::normalized(at - from) * ray_word_step;
    auto box = place();
    const auto covers = [&](const kinetra::Aabb &other) {
        return box.overlaps(other.expanded({ray_word_gap, ray_word_gap}));
    };
    while (step != Vec2{} && std::ranges::any_of(taken, covers)) {
        at += step;
        box = place();
    }
    return box;
}

std::span<const Run> drawing_runs(kinetra::SceneView view) {
    static constexpr std::array in_order{Run{true, true, true}};
    static constexpr std::array by_height{Run{true, false, false}, Run{false, true, false},
                                          Run{false, false, true}};
    if (view.mode == kinetra::ViewMode::flat)
        return in_order;
    return by_height;
}

}

DebugLayers shown_layers(const Application &application) {
    return {application.debug && application.layers.velocity, application.sees(SeeLayer::senses),
            application.sees(SeeLayer::goals), application.debug && application.layers.terrain};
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

std::vector<CampLight> camp_lights(const World &world) {
    std::vector<CampLight> lights;
    for (const bool burns : {false, true})
        for (const auto &camp : world.camps())
            if (camp.fire == burns)
                lights.push_back({camp.center, burns});
    return lights;
}

std::vector<CampSign> camp_signs(const World &world) {
    std::vector<CampSign> signs;
    for (std::size_t index = 0; index < world.camps().size(); ++index) {
        const auto &camp = world.camps()[index];
        if (camp.fire)
            signs.push_back({CampSignKind::fire, camp.center, index});
        if (camp.field)
            signs.push_back({CampSignKind::field, camp.field->center, index});
        if (camp.mine)
            signs.push_back({CampSignKind::mine, camp.mine->center, index});
    }
    return signs;
}

std::string land_name(const Application &application, std::uint8_t tribe) {
    if (const auto line = newcomer_line_name(application.world(), tribe); !line.empty())
        return family_of(line);
    return feed_origin(application, tribe);
}

std::vector<TribeName> tribe_names(const Application &application, const kinetra::SceneCamera &eye) {
    std::vector<TribeName> names;
    if (!application.world().open_terrain() || zoom_shares(eye.camera().pixels_per_unit).territory <= 0)
        return names;
    for (const auto &land : application.tribe_lands().tribes) {
        const auto pixel = eye.screen(kinetra::at_height(land.heart, 0));
        if (!pixel)
            continue;
        auto words = land_name(application, land.tribe);
        const Vec2 size = Vec2{kinetra::text_width(words), 7} * tribe_name_scale;
        const auto corner =
            kinetra::overlay::snapped(*pixel - Vec2{size.x / 2, size.y + 2 * fire_light_pixels});
        const kinetra::Aabb box{corner, corner + size};
        if (std::ranges::none_of(names, [&](const TribeName &other) { return other.box.overlaps(box); }))
            names.push_back({std::move(words), box});
    }
    return names;
}

std::vector<MigrationArrow> migration_arrows(const Application &application,
                                             const kinetra::SceneCamera &eye) {
    std::vector<MigrationArrow> arrows;
    const auto &world = application.world();
    if (!world.open_terrain())
        return arrows;
    const float land = zoom_shares(eye.camera().pixels_per_unit).territory;
    for (const auto &migration : application.migrations().shown())
        if (const float strength = land * Migrations::strength(migration, world.seconds()); strength > 0)
            arrows.push_back({migration.from, migration.to, migration.tribe, migration.grazers, strength});
    return arrows;
}

std::optional<CreatureRays> creature_rays(const Application &application, const kinetra::SceneCamera &eye,
                                          const HandControls *controls) {
    const auto *creature = application.creature_up_close(eye.camera());
    if (!creature)
        return std::nullopt;
    const auto pose = application.drawn(*creature);
    const auto viewport = eye.camera().viewport;
    const auto brain = brain_place(application, eye);
    const float away = eye.camera().world_length(ray_word_share * std::min(viewport.x, viewport.y));
    CreatureRays shown{.rays = sense_rays(application.world(), *creature, pose.position, pose.facing),
                       .words = {}};
    const auto &world = application.world();
    if (const auto heard = creature_details(world, *creature).heard) {
        const auto &caller = *creature_with(world.creatures(), heard->caller);
        const auto there = application.drawn(caller).position;
        const float own = body_radius(*creature, world.settings()),
                    other = body_radius(caller, world.settings());
        if (const float gap = kinetra::distance(pose.position, there); gap > own + other) {
            const auto toward = (there - pose.position) / gap;
            shown.rays.push_back({SenseRayKind::call, pose.position + toward * own, there - toward * other});
            shown.caller = creature_title(application, caller);
            shown.loud = heard->loud;
        }
    }
    const auto from = eye.screen(kinetra::at_height(pose.position, 0));
    if (!from)
        return shown;
    const kinetra::Aabb room{{0, clock_bottom(application, viewport)}, viewport};
    std::vector<kinetra::Aabb> taken;
    if (const auto plate = creature_plate(application, eye, brain, controls))
        taken.push_back(plate->box);
    if (brain) {
        taken.push_back(brain->box());
        for (const auto &thing : {brain->carried, brain->spark})
            if (thing)
                taken.push_back(*thing);
    }
    for (const auto &ray : shown.rays) {
        if (ray.kind == SenseRayKind::nothing)
            continue;
        const auto along = ray.to - pose.position;
        const float length = kinetra::length(along);
        const auto pixel =
            eye.screen(kinetra::at_height(pose.position + along * (length > away ? away / length : 1.f), 0));
        if (!pixel)
            continue;
        auto word = std::string(ray_word(ray.kind));
        if (ray.kind == SenseRayKind::call) {
            word += " OF " + shown.caller;
            for (const auto &other : shown.words)
                taken.push_back(other.box);
        }
        const auto size_of = [](std::string_view words) {
            return Vec2{kinetra::text_width(words), 7} * ray_word_scale + ray_word_padding * 2;
        };
        const auto in_room = [&](const kinetra::Aabb &box) {
            return box.min.x >= room.min.x && box.min.y >= room.min.y && box.max.x <= room.max.x &&
                   box.max.y <= room.max.y;
        };
        auto box = word_box(*pixel, size_of(word), *from, taken);
        if (ray.kind == SenseRayKind::call && !in_room(box)) {
            word = ray_word(ray.kind);
            box = word_box(*pixel, size_of(word), *from, taken);
        }
        if (!in_room(box)) {
            const auto size = size_of(word);
            auto clear = taken;
            for (const auto &other : shown.words)
                clear.push_back(other.box);
            for (auto &other : clear)
                other = other.expanded({ray_word_gap, ray_word_gap});
            box = nearest_free(*pixel - size / 2, size, room, clear).value_or(box);
        }
        if (std::ranges::none_of(shown.words, [&](const RayWord &other) { return other.box.overlaps(box); }))
            shown.words.push_back({std::move(word), ray.kind, box});
    }
    return shown;
}

namespace {
kinetra::Aabb on_land(const World &world, const kinetra::Aabb &area) {
    if (world.open_terrain())
        return area;
    const auto land = world.bounds();
    return {{std::max(area.min.x, land.min.x), std::max(area.min.y, land.min.y)},
            {std::min(area.max.x, land.max.x), std::min(area.max.y, land.max.y)}};
}

std::optional<Grid> ground_cells(const Application &application, const kinetra::SceneCamera &eye) {
    if (!application.sees(SeeLayer::ground))
        return std::nullopt;
    const auto &world = application.world();
    float cell = world.settings().ground.cell;
    while (cell * eye.camera().pixels_per_unit < ground_look::narrowest_cell)
        cell *= 2;
    return richness_grid(world, visible_floor(eye), cell);
}
}

SoilParts soil_parts(const kinetra::SceneCamera &eye, const kinetra::Aabb &area,
                     const std::array<float, 4> &pallor) {
    const auto shown = kinetra::screen_bounds(eye, area, 0, 0);
    const kinetra::Aabb window{{-1, -1}, eye.camera().viewport + Vec2{1, 1}};
    if (!shown || !window.overlaps({shown->corner, shown->corner + shown->size}))
        return {};
    const auto parts = [](float one, float other, float pixels) {
        const float useful = std::min(std::max(std::abs(one), std::abs(other)) / ground_look::blend_step,
                                      pixels / ground_look::blend_pixels);
        return 1 + static_cast<int>(std::min(useful, ground_look::finest_blend - 1.f));
    };
    return {parts(pallor[1] - pallor[0], pallor[3] - pallor[2], shown->size.x),
            parts(pallor[2] - pallor[0], pallor[3] - pallor[1], shown->size.y)};
}

std::vector<ShownRoad> shown_roads(const Application &application, kinetra::Aabb floor) {
    std::vector<ShownRoad> roads;
    const auto view = floor.expanded({road_look::widest, road_look::widest});
    for (const auto &line : application.road_lines().at(application.world().seconds())) {
        auto points = line.points;
        const auto count = points.size();
        if (count < 2)
            continue;
        if (line.closed)
            points.push_back(points.front());
        const auto step = [&](std::size_t from, bool ahead) -> std::optional<std::size_t> {
            if (from == (ahead ? count - (line.closed ? 0 : 1) : 0))
                return line.closed ? std::optional(ahead ? 1 : count - 1) : std::nullopt;
            return ahead ? from + 1 : from - 1;
        };
        const auto beside = [&](std::size_t at, bool ahead) {
            auto other = step(at, ahead);
            if (other && points[*other].at == points[at].at)
                other = step(*other, ahead);
            return points[other.value_or(at)].at;
        };
        const auto side = [&](std::size_t at) {
            return kinetra::perpendicular(kinetra::normalized(beside(at, true) - beside(at, false)));
        };
        ShownRoad road;
        for (std::size_t at = 1; at < points.size(); ++at) {
            const auto &from = points[at - 1], &to = points[at];
            if (from.at == to.at)
                continue;
            const kinetra::Aabb covered{{std::min(from.at.x, to.at.x), std::min(from.at.y, to.at.y)},
                                        {std::max(from.at.x, to.at.x), std::max(from.at.y, to.at.y)}};
            if (from.shown + to.shown > 0 && covered.overlaps(view))
                road.parts.push_back({from, to, side(at - 1), side(at), !line.closed && at == 1,
                                      !line.closed && at + 1 == points.size()});
        }
        if (!road.parts.empty())
            roads.push_back(std::move(road));
    }
    return roads;
}

OverlayColors overlay_colors(const kinetra::ui::Theme &theme) {
    const auto &category = theme.colors.categories;
    return {category[2], category[3], category[7], category[1], theme.colors.danger, theme.colors.on};
}

bool overlays_shown(const Application &application) {
    return (application.debug && application.overlays.any()) || application.sees(SeeLayer::density);
}

bool hidden(const Application &application, std::string_view label) {
    return application.legend_hidden.contains(std::string(label));
}

std::optional<kinetra::Aabb> line_name_box(const kinetra::SceneCamera &eye, const WorldSettings &settings,
                                           Vec2 at, const Creature &creature, std::string_view name,
                                           bool followed) {
    const auto top = kinetra::at_height(at, creature_rise(creature, settings).top());
    const auto pixel = eye.screen(top);
    if (!pixel)
        return std::nullopt;
    const float scale = followed ? 2.f : 1.f;
    const float radius = settings.creature_radius * shown_size(creature, settings) * line_ring_radii *
                         eye.pixels_per_unit(top);
    const Vec2 size{kinetra::text_width(name) * scale, 7 * scale};
    const auto corner = kinetra::overlay::snapped(*pixel - Vec2{size.x / 2, radius + size.y + 8});
    return kinetra::Aabb{corner, corner + size};
}

std::optional<kinetra::Aabb> first_child_text(const kinetra::SceneCamera &eye, const Application &application,
                                              float age) {
    const auto pixel =
        eye.screen(kinetra::at_height(application.first_child()->at, first_child_height(application)));
    if (!pixel)
        return std::nullopt;
    const Vec2 size{kinetra::text_width(first_child_words), 7};
    const auto corner = kinetra::overlay::snapped(*pixel - Vec2{size.x / 2, 46 + 20 * age});
    return kinetra::Aabb{corner, corner + size};
}

WaterCorners water_corners(const World &world, Vec2 center, float radius) {
    WaterCorners corners;
    const kinetra::Rotation step{kinetra::radians(360.f / static_cast<float>(corners.size()))};
    const auto land = world.bounds();
    Vec2 arm{radius, 0};
    for (auto &corner : corners) {
        corner = center + arm;
        if (!world.open_terrain())
            corner = {std::clamp(corner.x, land.min.x, land.max.x),
                      std::clamp(corner.y, land.min.y, land.max.y)};
        arm = kinetra::rotated(arm, step);
    }
    return corners;
}

float first_child_height(const Application &application) {
    const auto &world = application.world();
    const auto *child = creature_with(world.creatures(), application.first_child()->id);
    return child ? creature_rise(*child, world.settings()).top() : 0;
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

namespace {
class WorldDrawing {
  public:
    WorldDrawing(Runtime &runtime, const Application &application, const kinetra::SceneCamera &eye,
                 TerrainLook &look, const OverlayView *overlays, const HandControls *controls)
        : runtime_(runtime), renderer_(runtime.renderer()), application_(application),
          world_(application.world()), settings_(world_.settings()), eye_(eye),
          flat_(eye.view().mode == kinetra::ViewMode::flat),
          floor_(visible_floor(eye, flat_ ? 0 : tallest_solid(settings_))), look_(look), overlays_(overlays),
          layers_(shown_layers(application)),
          shares_(world_.open_terrain() ? zoom_shares(eye.camera().pixels_per_unit)
                                        : ZoomShares{.rays = zoom_shares(eye.camera().pixels_per_unit).rays}),
          creatures_(creature_shares(world_, eye.camera().pixels_per_unit)),
          rays_(creature_rays(application, eye, controls)), brain_(brain_in_place(application, eye)),
          plate_(creature_plate(application, eye, brain_ ? std::optional{brain_->place} : std::nullopt,
                                controls)),
          names_(loose_names(application, eye)), ground_(ground_cells(application, eye)),
          inspected_(application.inspected()),
          solids_(flat_ ? solids_from_above(world_, look, floor_, pixels(soft_edge))
                        : ground_solids(world_, look, floor_)),
          camp_parts_(camp_parts(world_, flat_ ? CampLook::from_above : CampLook::standing,
                                 flame_flicker(world_.ticks(), runtime.theme().motion.flashes))) {}

    void draw() const {
        {
            const auto scene = runtime_.scene(eye_.view());
            for (const Run run : drawing_runs(eye_.view())) {
                draw_ground(run);
                if (run.floor && ground_)
                    draw_ground_lines();
                if (run.floor)
                    draw_rays();
                for (const auto &creature : world_.creatures())
                    draw_creature(run, creature);
                draw_debug_layers(run);
                if (run.floor)
                    draw_walks_and_family();
                if (run.floor && overlays_)
                    draw_overlay_cells();
                if (run.floor) {
                    draw_tribe_lands();
                    draw_migrations();
                    draw_camp_lights();
                }
                if (run.over) {
                    draw_camp_signs();
                    draw_dots();
                    if (overlays_ && application_.debug && application_.overlays.energy)
                        draw_energy();
                }
                if (inspected_)
                    draw_inspected(run);
                if (run.over && application_.one_line())
                    draw_split_ring();
            }
        }
        if (ground_)
            draw_ground_numbers();
        if (brain_)
            draw_brain_in_place(runtime_, *brain_);
        if (application_.one_line())
            draw_names();
        else
            draw_selected_name();
        draw_newcomer_names();
        if (application_.one_line())
            draw_first_child();
        draw_tribe_names();
        draw_ray_words();
        if (plate_)
            draw_creature_plate(runtime_, *plate_);
    }

  private:
    float pixels(float count) const { return count / runtime_.camera.pixels_per_unit; }
    bool in_view(Vec2 center, float radius) const {
        const float reach = radius + pixels(soft_edge);
        return floor_.expanded({reach, reach}).overlaps({center, center});
    }
    bool shows_detail(float radius) const {
        return 2 * radius * runtime_.camera.pixels_per_unit >= smallest_detail;
    }
    void box(const kinetra::Aabb &area, Color color) const {
        renderer_.box(area.center(), area.half_extents(), 0, color);
    }
    void disc(Vec2 center, float radius, Color color) const {
        if (in_view(center, radius))
            renderer_.circle(center, radius, color);
    }
    void detail(Vec2 center, float radius, Color color) const {
        if (shows_detail(radius))
            disc(center, radius, color);
    }
    void circle_line(Vec2 center, float radius, Color color) const {
        if (in_view(center, radius))
            kinetra::draw_debug_circle(runtime_, center, radius, color);
    }
    void solid_disc(Vec2 center, float radius, kinetra::SolidHeight rise, Color color) const {
        if (in_view(center, radius))
            runtime_.solids().circle(center, radius, rise, color);
    }
    void solid_detail(Vec2 center, float radius, kinetra::SolidHeight rise, Color color) const {
        if (shows_detail(radius))
            solid_disc(center, radius, rise, color);
    }
    template <class Visit> void each_tile(Visit visit) const {
        const auto &terrain = *world_.open_terrain();
        if (flat_)
            look_.each_from_above(terrain, floor_, visit);
        else
            look_.each(terrain, floor_, visit);
    }

    void draw_ground(Run run) const {
        if (run.floor) {
            if (world_.open_terrain())
                draw_open_ground();
            else
                draw_bounded_ground();
            if (const auto beyond = world_.beyond_rift())
                box(*beyond, world_.has_regions() ? ground_by_night(world_, rift_floor) : rift_floor);
        }
        const bool with_soil = world_.ground() && settings_.ground.mode == GroundMode::on;
        if (run.floor && with_soil) {
            draw_patches();
            draw_soil();
            draw_grass();
        }
        draw_solids(run, {GroundKind::gate});
        if (run.floor) {
            if (!with_soil)
                draw_patches();
            draw_camp_grounds();
            draw_river();
            draw_flood();
        }
        draw_solids(run, {GroundKind::rock});
        draw_solids(run, {GroundKind::wall});
        if (run.floor) {
            draw_bodies();
            draw_births();
        }
        draw_solids(run, {GroundKind::food});
        draw_solids(run, {GroundKind::tool_stone});
        if (run.floor)
            if (const auto sites = world_.work_sites())
                for (const auto site : *sites)
                    circle_line(site, 1.2f * settings_.creature_radius, stone_color);
        draw_solids(run, {GroundKind::wood, GroundKind::stone});
        if (run.solids)
            for (const auto &part : camp_parts_)
                draw_part(part);
        if (run.floor)
            draw_trails();
    }

    void draw_open_ground() const {
        box(floor_, ground_by_night(world_, floor_color));
        const auto shade = ground_by_night(world_, scaled(floor_color, 1.12f));
        each_tile([&](const OpenTile &tile) {
            if (tile.shaded)
                box(tile.area, shade);
        });
        if (world_.has_regions())
            draw_region_ground();
        draw_plants(floor_);
    }

    void draw_region_ground() const {
        auto far = world_.river()->far_bank();
        far.min.x = std::max(far.min.x, floor_.min.x);
        far.min.y = floor_.min.y;
        far.max = floor_.max;
        if (far.min.x < far.max.x)
            box(far, ground_by_night(world_, far_floor));
        const auto &rift = region_place(Region::rift).area;
        if (world_.rift_gate() && rift.overlaps(floor_))
            box(rift, ground_by_night(world_, scaled(rift_floor, shut_rift)));
    }

    void draw_bounded_ground() const {
        const auto bounds = world_.bounds();
        const float edge = pixels(4);
        renderer_.box(bounds.center(), bounds.half_extents() + Vec2{edge, edge}, 0, border);
        box(bounds, ground_by_night(world_, floor_color));
        if (const auto *river = world_.river())
            box(river->far_bank(), ground_by_night(world_, far_floor));
        draw_plants(bounds);
    }

    void draw_ground_lines() const {
        const auto area = on_land(world_, ground_->bounds());
        const auto first = ground_->bounds().min;
        const float cell = ground_->cell_size(), width = pixels(ground_look::line_pixels);
        for (int column = 0; column <= ground_->columns(); ++column) {
            const float x = std::clamp(first.x + static_cast<float>(column) * cell, area.min.x, area.max.x);
            renderer_.line({x, area.min.y}, {x, area.max.y}, width, ground_look::cell_line);
        }
        for (int row = 0; row <= ground_->rows(); ++row) {
            const float y = std::clamp(first.y + static_cast<float>(row) * cell, area.min.y, area.max.y);
            renderer_.line({area.min.x, y}, {area.max.x, y}, width, ground_look::cell_line);
        }
    }

    void draw_ground_numbers() const {
        const float half = ground_->cell_size() / 2;
        const Vec2 side{half, 0};
        for (std::size_t index = 0; index < ground_->size(); ++index) {
            const auto whole = ground_->center(ground_->cell(index));
            const auto center =
                on_land(world_, {whole - Vec2{half, half}, whole + Vec2{half, half}}).center();
            const auto left = eye_.screen(kinetra::at_height(center - side, 0)),
                       right = eye_.screen(kinetra::at_height(center + side, 0)),
                       middle = eye_.screen(kinetra::at_height(center, 0));
            if (!left || !right || !middle ||
                kinetra::distance(*left, *right) < ground_look::narrowest_number)
                continue;
            const float richness = ground_->values()[index];
            const auto number = ground_look::percent(richness);
            const Vec2 size = Vec2{kinetra::text_width(number), 7} * ground_look::number_scale;
            kinetra::draw_text(runtime_, number, kinetra::overlay::snapped(*middle - size / 2),
                               ground_look::number_scale, ground_look::number_color(richness));
        }
    }

    void draw_patches() const {
        for (const auto &patch : world_.patches())
            disc(patch.center, settings_.patch_radius, patch_color);
    }

    void draw_soil() const {
        const float cell = settings_.ground.cell;
        const auto soil = richness_grid(world_, floor_.expanded({cell, cell}), cell);
        if (!soil)
            return;
        const auto pallor = [&](int row, int column) {
            return ground_look::pallor(soil->at({.row = std::clamp(row, 0, soil->rows() - 1),
                                                 .column = std::clamp(column, 0, soil->columns() - 1)}));
        };
        const auto land = world_.open_terrain() ? floor_ : world_.bounds();
        const auto pale = ground_by_night(world_, ground_look::pale);
        const Vec2 first = soil->bounds().min - Vec2{cell / 2, cell / 2};
        for (int row = 0; row <= soil->rows(); ++row)
            for (int column = 0; column <= soil->columns(); ++column) {
                const Vec2 corner = first + Vec2{static_cast<float>(column), static_cast<float>(row)} * cell;
                blend_soil({corner, corner + Vec2{cell, cell}}, land, pale,
                           {pallor(row - 1, column - 1), pallor(row - 1, column), pallor(row, column - 1),
                            pallor(row, column)});
            }
    }

    void blend_soil(const kinetra::Aabb &area, const kinetra::Aabb &land, Color pale,
                    const std::array<float, 4> &corners) const {
        if (std::ranges::max(corners) <= 0 || !area.overlaps(land))
            return;
        const auto [across, up] = soil_parts(eye_, area, corners);
        if (across == 0 || up == 0)
            return;
        const auto size = area.max - area.min;
        const Vec2 step{size.x / static_cast<float>(across), size.y / static_cast<float>(up)};
        for (int row = 0; row < up; ++row)
            for (int column = 0; column < across; ++column) {
                const Vec2 low =
                    area.min + Vec2{static_cast<float>(column) * step.x, static_cast<float>(row) * step.y};
                const Vec2 share{(static_cast<float>(column) + .5f) / static_cast<float>(across),
                                 (static_cast<float>(row) + .5f) / static_cast<float>(up)};
                const kinetra::Aabb part{
                    {std::max(low.x, land.min.x), std::max(low.y, land.min.y)},
                    {std::min(low.x + step.x, land.max.x), std::min(low.y + step.y, land.max.y)}};
                if (part.min.x < part.max.x && part.min.y < part.max.y)
                    box(part, see_through(pale, kinetra::lerp(kinetra::lerp(corners[0], corners[1], share.x),
                                                              kinetra::lerp(corners[2], corners[3], share.x),
                                                              share.y)));
            }
    }

    void draw_grass() const {
        const auto color = ground_by_night(world_, births_deaths_look::grass_color);
        for (const auto &blade : grass_blades(world_, eye_, floor_))
            renderer_.line(blade.from, blade.to, blade.width, color);
    }

    void draw_capsule(const FallenBody &body, float inset, Color color) const {
        namespace look = births_deaths_look;
        const float half = body.half_width - inset;
        const auto ends = body.core();
        const kinetra::Rotation step{kinetra::radians(180.f / look::cap_parts)};
        std::array<Vec2, 2 * std::size_t{look::cap_parts + 1}> outline;
        std::size_t corner = 0;
        for (const float way : {1.f, -1.f}) {
            auto arm = body.side * (-half * way);
            for (int part = 0; part <= look::cap_parts; ++part, arm = kinetra::rotated(arm, step))
                outline[corner++] = ends[way > 0 ? 1 : 0] + arm;
        }
        renderer_.polygon(outline, color);
    }

    void draw_mark(const FallenBody &body, Color color) const {
        namespace look = births_deaths_look;
        const auto &mark = *body.mark;
        const auto strokes = [&](std::span<const look::Stroke> lines) {
            for (const auto &line : lines)
                renderer_.line(mark.at(line.from), mark.at(line.to), mark.width, color);
        };
        switch (body.carcass.cause) {
        case Cause::starved: {
            const kinetra::Rotation step{kinetra::radians(360.f / look::circle_parts)};
            Vec2 arm{look::circle_radius, 0};
            for (int part = 0; part < look::circle_parts; ++part) {
                const auto next = kinetra::rotated(arm, step);
                renderer_.line(mark.at(arm), mark.at(next), mark.width, color);
                arm = next;
            }
            return;
        }
        case Cause::aged:
            strokes(look::hourglass);
            return;
        case Cause::caught:
        case Cause::left:
            strokes(look::scratches);
            return;
        }
    }

    void draw_bodies() const {
        namespace look = births_deaths_look;
        const auto bodies = fallen_bodies(application_, eye_, floor_);
        for (const auto &body : bodies) {
            const auto &carcass = body.carcass;
            const auto rim = see_through(life_mark_color(life_end(carcass.cause)), body.strength);
            if (body.detailed)
                for (const float ahead : {look::leg_ahead, -look::leg_ahead}) {
                    const auto hip =
                        carcass.position + body.along * (ahead * body.half_length / look::half_length);
                    renderer_.line(hip + body.side * body.half_width,
                                   hip + body.side * (body.half_width + look::leg_length * body.radius),
                                   look::leg_width * body.radius, rim);
                }
            draw_capsule(body, 0, rim);
            const auto flesh = by_night(
                world_, carcass.position,
                scaled(mixed(creature_color(carcass.tribe, carcass.body), look::bone, look::paleness),
                       look::dimness));
            draw_capsule(body, look::rim * body.radius,
                         see_through(flesh, look::body_opacity * body.strength));
            if (!body.detailed)
                continue;
            if (carcass.role == Role::hunter)
                draw_capsule(body, look::hollow * body.radius, see_through(hunter_core, body.strength));
            const auto eye =
                carcass.position + body.along * (body.half_length - body.half_width) +
                body.along * ((look::eye_ahead - look::half_length + look::half_width) * body.radius);
            const auto across = (body.along + body.side) * (look::eye_half * body.radius);
            renderer_.line(eye - across, eye + across, look::eye_width * body.radius,
                           see_through(look::closed_eye, body.strength));
        }
        for (const auto &body : bodies)
            if (body.mark)
                draw_mark(body, see_through(life_mark_color(life_end(body.carcass.cause)), body.strength));
    }

    void draw_births() const {
        namespace look = births_deaths_look;
        if (shares_.creatures <= 0)
            return;
        const bool lines = !application_.sees(SeeLayer::family);
        for (const auto &child : young_children(application_, floor_)) {
            for (const auto &[from, linked] : child.parents)
                if (lines && !linked)
                    renderer_.line(
                        from, child.at, pixels(look::parent_line_pixels),
                        see_through(tribe_color(child.tribe), look::parent_line_opacity * shares_.creatures));
            if (child.ring)
                renderer_.ellipse_outline(child.at, {look::ring_radius, look::ring_radius}, 0,
                                          pixels(look::ring_pixels),
                                          see_through(look::ring_color, *child.ring * shares_.creatures));
        }
    }

    void draw_plants(kinetra::Aabb area) const {
        const auto *plants = world_.plants();
        if (!plants)
            return;
        const float daylight = daylight_of(world_);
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
                renderer_.box(center, Vec2{half, half}, 0, scaled(mixed(tone, plant_color, cover), daylight));
            }
        }
    }

    void draw_camp_grounds() const {
        for (const auto &camp : world_.camps())
            if (camp.kiln && camp.kiln->working) {
                if (!world_.plants())
                    disc(camp.kiln->center, settings_.smoke_reach, smoke_floor);
                circle_line(camp.kiln->center, settings_.smoke_reach, smoke_color);
            }
        for (const auto &camp : world_.camps()) {
            if (!camp.fire)
                continue;
            if (!world_.night()) {
                disc(camp.center, settings_.fire_glow, glow_floor);
                continue;
            }
            const float flame = flame_flicker(world_.ticks(), runtime_.theme().motion.flashes);
            disc(camp.center, settings_.fire_glow, scaled(glow_floor, glow_by_night));
            disc(camp.center, settings_.fire_glow * 0.66f, scaled(warm_glow, flame));
            disc(camp.center, settings_.fire_glow * 0.4f, scaled(hearth_glow, flame));
        }
        draw_roads();
        for (const auto &camp : world_.camps()) {
            disc(camp.center, settings_.camp_radius, camp_floor);
            circle_line(camp.center, settings_.camp_radius, tribe_color(camp.tribe));
            for (std::size_t hut = 0; hut < camp.hut_count; ++hut)
                disc(camp.huts[hut], settings_.hut_shelter, camp_floor);
            if (!camp.field)
                continue;
            disc(camp.field->center, settings_.field_radius, soil_color);
            circle_line(camp.field->center, settings_.field_radius, wood_color);
            for (int seed = 0; seed < camp.field->seeds; ++seed)
                detail(camp.field->center +
                           Vec2{(static_cast<float>(seed) - .5f * static_cast<float>(camp.field->seeds - 1)) *
                                    .5f * settings_.creature_radius,
                                -.7f * settings_.field_radius},
                       .12f * settings_.creature_radius, sprout_color);
        }
    }

    void road_band(const RoadPart &part, float low_from, float high_from, float low_to, float high_to,
                   Color color) const {
        const std::array corners{part.from.at + part.from_side * low_from, part.to.at + part.to_side * low_to,
                                 part.to.at + part.to_side * high_to,
                                 part.from.at + part.from_side * high_from};
        renderer_.polygon(corners, color);
    }

    void road_cap(Vec2 at, Vec2 side, float half, Color color) const {
        constexpr std::size_t most_parts = 8;
        constexpr float smallest_round_cap = 8;
        const bool small = flat_ && 2 * half * runtime_.camera.pixels_per_unit < smallest_round_cap;
        const auto parts = small ? most_parts / 2 : most_parts;
        const kinetra::Rotation step{kinetra::radians(180.f / static_cast<float>(parts))};
        std::array<Vec2, most_parts + 1> corners;
        const auto outline = std::span(corners).first(parts + 1);
        auto arm = side * half;
        for (auto &corner : outline) {
            corner = at + arm;
            arm = kinetra::rotated(arm, step);
        }
        renderer_.polygon(outline, color);
    }

    void draw_roads() const {
        namespace look = road_look;
        const auto roads = shown_roads(application_, floor_);
        const auto &rules = settings_.roads;
        const auto each = [&](auto draw) {
            for (const auto &road : roads)
                for (const auto &part : road.parts)
                    draw(part, (part.from.shown + part.to.shown) / 2, (part.from.wear + part.to.wear) / 2);
        };
        const auto dot = [&](Color color, float beyond) {
            const auto by_night = ground_by_night(world_, color);
            each([&](const RoadPart &part, float shown, float wear) {
                if (shown <= 0 || wear >= rules.road_from)
                    return;
                const float half = look::trace_width / 2 + beyond;
                const auto side = kinetra::perpendicular(kinetra::normalized(part.to.at - part.from.at));
                const auto shaded = see_through(by_night, shown * color.a);
                for (const auto dash : look::dashes) {
                    const auto from = kinetra::lerp(part.from.at, part.to.at, dash.x),
                               to = kinetra::lerp(part.from.at, part.to.at, dash.y);
                    renderer_.line(from, to, 2 * half, shaded);
                    road_cap(from, side, half, shaded);
                    road_cap(to, -side, half, shaded);
                }
            });
        };
        dot(look::trace_rim, look::trace_rim_width);
        dot(look::trace, 0);
        const auto half_widths = [&](const RoadPart &part, float beyond) {
            const auto half = [&](float wear) {
                return (look::width(wear, rules) / 2 + beyond) * look::road_share(wear, rules);
            };
            return std::pair{half(part.from.wear), half(part.to.wear)};
        };
        const auto pave = [&](float beyond, auto color_of_wear) {
            each([&](const RoadPart &part, float shown, float wear) {
                const auto [from, to] = half_widths(part, beyond);
                if (shown <= 0 || from + to <= 0)
                    return;
                const auto color = see_through(color_of_wear(wear), shown);
                road_band(part, -from, from, -to, to, color);
                if (part.starts)
                    road_cap(part.from.at, part.from_side, from, color);
                if (part.ends)
                    road_cap(part.to.at, -part.to_side, to, color);
            });
        };
        const auto rim = ground_by_night(world_, look::rim),
                   new_road = ground_by_night(world_, look::new_road),
                   busy_road = ground_by_night(world_, look::busy_road);
        pave(look::rim_width, [&](float) { return rim; });
        pave(0, [&](float wear) { return mixed(new_road, busy_road, look::use(wear, rules)); });
        if (!shows_detail(look::rut_width / 2))
            return;
        const auto rut = ground_by_night(world_, look::rut);
        each([&](const RoadPart &part, float shown, float) {
            const auto [from, to] = half_widths(part, 0);
            if (shown <= 0 || from + to <= 0)
                return;
            const float from_half = look::rut_width / 2 * look::road_share(part.from.wear, rules),
                        to_half = look::rut_width / 2 * look::road_share(part.to.wear, rules);
            for (const float aside : {-look::rut_aside, look::rut_aside})
                road_band(part, from * aside - from_half, from * aside + from_half, to * aside - to_half,
                          to * aside + to_half, see_through(rut, shown));
        });
    }

    void water_disc(Vec2 center, float radius, Color color) const {
        renderer_.polygon(water_corners(world_, center, radius), color);
    }

    void draw_flood() const {
        const auto &flood = world_.flood();
        if (!flood || !in_view(flood->center, flood->radius))
            return;
        const auto left = static_cast<float>(world_.flood_left());
        const float stood = settings_.flood_seconds - left;
        const float depth = std::clamp(std::min(stood / flood_rises, left / flood_falls), 0.f, 1.f);
        const float deep = flood->radius * kinetra::lerp(flood_least, flood_shore, depth);
        water_disc(flood->center, flood->radius,
                   see_through(shallow_color, kinetra::lerp(wave_covers, flood_covers, depth)));
        water_disc(flood->center, deep, see_through(water_color, flood_covers));
        for (int wave = 0; wave < flood_waves; ++wave) {
            const auto shift = static_cast<std::uint64_t>((2 * wave + 1) * wave_ticks / (2 * flood_waves));
            const auto phase = ((application_.calm ? 0 : world_.ticks()) + shift) % wave_ticks;
            const float share = static_cast<float>(phase) / wave_ticks, radius = deep * share;
            if (radius <= wave_width)
                continue;
            water_disc(flood->center, radius, see_through(shallow_color, wave_covers * (1 - share)));
            water_disc(flood->center, radius - wave_width, see_through(water_color, flood_covers));
        }
    }

    void draw_river() const {
        if (!world_.river())
            return;
        for (const auto &water : world_.walls())
            box(water, water_color);
        if (world_.has_regions())
            for (const auto &water : region_water(floor_))
                box(water, water_color);
        draw_fords();
    }

    void draw_fords() const {
        const auto &river = *world_.river();
        for (const auto ford : fords) {
            const auto slot = static_cast<std::size_t>(ford);
            const kinetra::Aabb area{{river.near_x, river.ford_low[slot]},
                                     {river.far_x, river.ford_high[slot]}};
            box(area, shallow_color);
            const auto size = area.max - area.min;
            const int columns = 4, rows = ford == Ford::narrow ? 2 : 5;
            for (int column = 0; column < columns; ++column)
                for (int row = 0; row < rows; ++row) {
                    if (ford == Ford::narrow && (column + row) % 2 == 1)
                        continue;
                    const Vec2 share{(static_cast<float>(column) + .5f) / columns,
                                     (static_cast<float>(row) + .5f) / static_cast<float>(rows)};
                    detail(area.min + Vec2{size.x * share.x, size.y * share.y}, ford_stone, cobble_color);
                }
        }
    }

    Color color_of(const GroundSolid &solid) const {
        const auto color = dry_color_of(solid);
        const bool lies = solid.kind != GroundKind::gate && solid.kind != GroundKind::rock &&
                          solid.kind != GroundKind::wall;
        return lies && world_.flooded(solid.center) ? mixed(water_color, color, sunk_shows) : color;
    }

    Color dry_color_of(const GroundSolid &solid) const {
        switch (solid.kind) {
        case GroundKind::gate:
            return scaled(rift_color,
                          .4f + .6f * (static_cast<float>(world_.rift_damage()) / rift_hits_to_open));
        case GroundKind::food:
            return by_night(world_, solid.center, food_color);
        case GroundKind::tool_stone:
            return stone_color;
        case GroundKind::wood:
            return wood_color;
        case GroundKind::stone:
            return cobble_color;
        case GroundKind::rock:
        case GroundKind::wall:
            break;
        }
        return rock_color;
    }

    void draw_solids(Run run, std::initializer_list<GroundKind> kinds) const {
        if (!run.solids)
            return;
        for (const auto &solid : solids_) {
            if (std::ranges::find(kinds, solid.kind) == kinds.end())
                continue;
            if (solid.is_round())
                runtime_.solids().circle(solid.center, solid.half_extents.x, solid.rise, color_of(solid));
            else
                runtime_.solids().box(solid.center, solid.half_extents, 0, solid.rise, color_of(solid));
        }
    }

    static Color color_of(const CampPart &part) {
        switch (part.kind) {
        case PartKind::pile_wood:
        case PartKind::post:
        case PartKind::cart_bed:
            return wood_color;
        case PartKind::pile_stone:
        case PartKind::hearth:
            return cobble_color;
        case PartKind::pile_metal:
        case PartKind::engine:
        case PartKind::engine_hub:
            return metal_color;
        case PartKind::flame:
            return flame_color;
        case PartKind::flame_core:
            return flame_core;
        case PartKind::hut:
            return hut_wall;
        case PartKind::roof:
            return hut_roof;
        case PartKind::kiln:
            return brick_color;
        case PartKind::kiln_mouth:
            return part.working ? flame_color : wheel_color;
        case PartKind::smoke:
            return smoke_color;
        case PartKind::mine:
            return rock_color;
        case PartKind::shaft:
            return background;
        case PartKind::beam:
            return part.working ? wood_color : wheel_color;
        case PartKind::store:
            return road_look::store_wall;
        case PartKind::store_roof:
            return road_look::store_roof;
        case PartKind::store_door:
            return road_look::store_door;
        case PartKind::store_empty:
            return road_look::store_empty;
        case PartKind::store_full:
            return road_look::store_full;
        case PartKind::spark:
            return flame_color;
        case PartKind::held_wedge:
            return wedge_color;
        case PartKind::held_stone:
            return stone_color;
        case PartKind::load_wood:
            return wood_color;
        case PartKind::load_stone:
            return cobble_color;
        case PartKind::engine_wheel:
        case PartKind::cart_wheel:
            break;
        }
        return wheel_color;
    }

    void draw_part(const CampPart &part, float share = 1) const {
        if (part.detail_radius > 0 && !shows_detail(part.detail_radius))
            return;
        if (!in_view(part.center, std::max(part.half_extents.x, part.half_extents.y)))
            return;
        const auto whole = color_of(part);
        const auto color = see_through(whole, whole.a * share);
        if (part.is_round)
            runtime_.solids().circle(part.center, part.half_extents.x, part.rise, color);
        else if (part.is_gable)
            runtime_.solids().polygon(part.gable(), part.rise, color);
        else
            runtime_.solids().box(part.center, part.half_extents, 0, part.rise, color);
    }

    void draw_tribe_lands() const {
        if (shares_.territory <= 0)
            return;
        const auto &theme = kinetra::ui::overlay_theme(runtime_);
        const auto &lands = application_.tribe_lands().tribes;
        const float cell =
            lands.empty() ? 0 : application_.tribe_lands().influence.front().strength.cell_size();
        for (const auto &land : lands) {
            const auto color =
                see_through(census_color(theme, land.tribe), land_strength * shares_.territory);
            for (const auto &area : land.whole)
                if (area.overlaps(floor_))
                    box(area, color);
            for (const auto &piece : land.pieces)
                if (in_view(piece.corners.front(), 2 * cell))
                    renderer_.polygon(piece.outline(), color);
        }
        for (const auto &land : lands) {
            const auto color =
                see_through(census_color(theme, land.tribe), border_strength * shares_.territory);
            for (const auto &[from, to] : land.border)
                if (in_view(from, cell))
                    renderer_.line(from, to, pixels(border_pixels), color);
        }
    }

    void draw_migrations() const {
        const auto &theme = kinetra::ui::overlay_theme(runtime_);
        for (const auto &arrow : migration_arrows(application_, eye_)) {
            const float length = kinetra::distance(arrow.from, arrow.to);
            const auto along = kinetra::normalized(arrow.to - arrow.from);
            const auto aside = kinetra::perpendicular(along);
            const float size = std::clamp(length / pixels(whole_arrow_pixels), smallest_arrow, 1.f);
            const float width =
                size * std::min(thickest_arrow,
                                thinnest_arrow + arrow_per_grazer * static_cast<float>(arrow.grazers));
            const float head = size * 10 + 1.5f * width;
            const auto draw_one = [&](float rim, Color color) {
                const auto tip = arrow.to + along * pixels(2 * rim);
                const auto neck = tip - along * pixels(head + 3 * rim);
                const auto wing = aside * pixels(0.6f * head + 2 * rim);
                renderer_.line(arrow.from - along * pixels(rim), neck, pixels(width + 2 * rim), color);
                renderer_.polygon(std::array{tip, neck + wing, neck - wing}, color);
            };
            draw_one(arrow_rim, see_through(background, arrow_rim_strength * arrow.strength));
            draw_one(0, see_through(mixed(census_color(theme, arrow.tribe), Color{1, 1, 1}, arrow_paleness),
                                    arrow.strength));
        }
    }

    void draw_camp_lights() const {
        const float shown = camp_light_share(world_, eye_.camera().pixels_per_unit);
        if (shown <= 0)
            return;
        for (const auto &light : camp_lights(world_)) {
            const auto glow = [&](float radius, Color color, float strength) {
                disc(light.at, pixels(radius), see_through(color, strength * shown));
            };
            if (light.burns) {
                glow(fire_light_pixels, flame_color, 0.3f);
                glow(fire_light_pixels * 0.6f, flame_color, 0.6f);
            }
            glow(light.burns ? fire_light_pixels * 0.35f : camp_light_pixels,
                 light.burns ? flame_core : camp_light, 1);
        }
    }

    void draw_camp_signs() const {
        if (creatures_.dot <= 0)
            return;
        const auto over_solids = runtime_.raised(0);
        const auto shown = [&](Color color) { return see_through(color, creatures_.dot); };
        const float unit = pixels(camp_sign_pixels);
        for (const auto &sign : camp_signs(world_)) {
            if (!in_view(sign.at, unit))
                continue;
            if (sign.kind == CampSignKind::field) {
                disc(sign.at, unit, shown(field_sign));
                for (const float row : field_rows) {
                    const Vec2 middle = sign.at + Vec2{0, row * unit}, half{field_row_half * unit, 0};
                    renderer_.line(middle - half, middle + half, pixels(field_row_pixels),
                                   shown(sprout_color));
                }
            }
            if (sign.kind == CampSignKind::mine) {
                const auto hill = [&](float size, Color color) {
                    const std::array corners{sign.at + Vec2{-size, -mine_foot * unit},
                                             sign.at + Vec2{size, -mine_foot * unit},
                                             sign.at + Vec2{0, 2 * size - mine_foot * unit}};
                    renderer_.polygon(corners, shown(color));
                };
                hill(unit, cobble_color);
                hill(mine_mouth * unit, background);
            }
        }
    }

    void draw_tribe_names() const {
        const auto &colors = runtime_.theme().colors;
        for (const auto &name : tribe_names(application_, eye_)) {
            kinetra::draw_text(runtime_, name.words, name.box.min + Vec2{1, 1} * tribe_name_scale,
                               tribe_name_scale, see_through(background, shares_.territory));
            kinetra::draw_text(runtime_, name.words, name.box.min, tribe_name_scale,
                               see_through(colors.bright, shares_.territory));
        }
    }

    Color ray_color(SenseRayKind kind) const {
        switch (kind) {
        case SenseRayKind::nothing:
            break;
        case SenseRayKind::neighbor:
            return neighbor_ray;
        case SenseRayKind::rock:
            return cobble_color;
        case SenseRayKind::hunter:
            return runtime_.theme().colors.danger;
        case SenseRayKind::goal:
            return attractor_color;
        case SenseRayKind::call:
            return call_color;
        }
        return still_ray;
    }

    void draw_rays() const {
        if (!rays_)
            return;
        for (const bool sensed : {false, true})
            for (const auto &ray : rays_->rays)
                if (ray.kind == SenseRayKind::call) {
                    if (sensed)
                        draw_heard(ray);
                } else if (sensed == (ray.kind != SenseRayKind::nothing))
                    renderer_.line(ray.from, ray.to, pixels(sensed ? ray_pixels : still_ray_pixels),
                                   see_through(ray_color(ray.kind), shares_.rays));
    }

    void draw_heard(const SenseRay &ray) const {
        const float length = kinetra::distance(ray.from, ray.to), dash = pixels(call_dash_pixels);
        const auto toward = kinetra::normalized(ray.to - ray.from);
        const auto color =
            see_through(ray_color(ray.kind), shares_.rays * kinetra::lerp(softest_call, 1.f, rays_->loud));
        for (float at = 0; at < length; at += 2 * dash) {
            const auto from = ray.from + toward * at, to = ray.from + toward * std::min(at + dash, length);
            if (in_view(from, dash))
                renderer_.line(from, to, pixels(ray_pixels), color);
        }
    }

    void draw_ray_words() const {
        if (!rays_)
            return;
        for (const auto &word : rays_->words) {
            const auto size = word.box.max - word.box.min;
            kinetra::overlay::draw_rectangle(runtime_, word.box.min, size,
                                             see_through(background, 0.9f * shares_.rays));
            kinetra::overlay::draw_outline(runtime_, word.box.min, size, 1,
                                           see_through(ray_color(word.kind), shares_.rays));
            kinetra::draw_text(runtime_, word.word, word.box.min + ray_word_padding, ray_word_scale,
                               see_through(runtime_.theme().colors.bright, shares_.rays));
        }
    }

    Color faded(Color color) const { return see_through(color, color.a * shares_.creatures); }
    Color of_body(Color color) const { return see_through(color, color.a * creatures_.body); }

    void draw_dots() const {
        if (creatures_.dot <= 0)
            return;
        const auto &theme = kinetra::ui::overlay_theme(runtime_);
        for (const auto &creature : world_.creatures()) {
            const auto place = dot_place(application_, creature);
            const auto on_top = runtime_.raised(place.z);
            disc({place.x, place.y}, pixels(dot_pixels),
                 see_through(creature.role == Role::hunter ? theme.colors.danger
                                                           : census_color(theme, creature.tribe),
                             creatures_.dot));
        }
    }

    void draw_trails() const {
        if (creatures_.body <= 0)
            return;
        const float radius = settings_.creature_radius;
        for (const auto &creature : world_.creatures()) {
            const auto start = application_.trail_start(creature.id);
            const auto end = application_.drawn(creature).position;
            if (!start || kinetra::distance(*start, end) <= 2 * radius)
                continue;
            renderer_.line(*start, end, trail_width * radius,
                           of_body(scaled(rim_color(runtime_.theme(), creature), trail_brightness)));
        }
    }

    void draw_creature(Run run, const Creature &creature) const {
        const bool calls = creature.action.call > 0;
        if (creatures_.body <= 0)
            return;
        if (!run.solids && !(run.over && calls))
            return;
        const auto shape = creature_shape(application_, creature);
        constexpr float reach = 4;
        if (!in_view(shape.pose.position, reach * (shape.radius + shape.core)))
            return;
        if (run.solids)
            draw_body(creature, shape);
        if (run.over && calls) {
            const auto on_top = runtime_.raised(shape.rise.top());
            circle_line(shape.pose.position,
                        (shape.radius + shape.core) * (call_circle + call_spread * creature.action.call),
                        of_body(scaled(call_color, 0.5f + 0.5f * creature.action.call)));
        }
        if (run.solids)
            draw_belongings(creature, shape);
    }

    void draw_layer(const CreatureShape &shape, float half, kinetra::SolidHeight rise, Color shade) const {
        const auto &spine = shape.spine;
        const auto color = of_body(shade);
        if (shape.core <= 0) {
            solid_disc(spine.front(), half, rise, color);
            return;
        }
        const bool beads = half * runtime_.camera.pixels_per_unit >= smallest_beads;
        for (std::size_t bead = 0; bead < spine.size(); ++bead) {
            if (beads || bead == 0 || bead + 1 == spine.size())
                solid_disc(spine[bead], half, rise, color);
            if (bead == 0)
                continue;
            const auto from = spine[bead - 1], to = spine[bead];
            if (!flat_) {
                runtime_.solids().line(from, to, 2 * half, rise, color);
                continue;
            }
            const auto across = kinetra::perpendicular(kinetra::normalized(from - to)) * half;
            const std::array corners{from + across, to + across, to - across, from - across};
            renderer_.polygon(corners, color);
        }
    }

    void draw_body(const Creature &creature, const CreatureShape &shape) const {
        const float brightness = 0.4f + 0.6f * split_share(settings_, creature);
        auto rim = scaled(rim_color(runtime_.theme(), creature), brightness);
        auto body = scaled(creature_color(creature.tribe, creature.body), brightness);
        if (shape.hunter && world_.night()) {
            rim = hunter_by_night;
        } else if (!shape.hunter) {
            rim = by_night(world_, creature.position, rim);
            body = by_night(world_, creature.position, body);
        }
        const float radius = shape.radius;
        const float bare = brain_ && brain_->place.creature == &creature ? 1 - brain_->place.share : 1;
        const auto below_brain = [&](Color color) {
            return see_through(of_body(color), of_body(color).a * bare);
        };
        for (const auto &limb : shape.limbs)
            solid_detail(limb, radius * parts::limb, shape.rise.limb, of_body(scaled(rim, limb_shade)));
        draw_layer(shape, shape.outer(), shape.rise.rim, rim);
        draw_layer(shape, shape.outer() * parts::body_fill, shape.rise.body, body);
        if (shape.hunter)
            draw_layer(shape, radius * parts::hunter_hollow, shape.rise.hollow, hunter_core);
        if (creature.body.pattern > 0)
            solid_detail(shape.spine[shape.spine.size() / 2], radius * parts::mark * creature.body.pattern,
                         shape.rise.mark, below_brain(scaled(body, mark_brightness)));
        solid_detail(shape.eye(), radius * parts::eye, shape.rise.eye, below_brain(eye_color));
    }

    void draw_belongings(const Creature &creature, const CreatureShape &shape) const {
        for (const auto &part : belongings(creature, shape, flat_ ? CampLook::from_above : CampLook::standing,
                                           brain_ ? moved_aside(brain_->place, creature) : MovedAside{}))
            draw_part(part, creatures_.body);
    }

    void draw_debug_layers(Run run) const {
        const float reach = (1 + settings_.sense.radii) * settings_.creature_radius;
        if (run.floor && layers_.terrain)
            draw_terrain_outlines();
        if (shares_.creatures <= 0 || (!layers_.velocity && !layers_.senses && !layers_.goals))
            return;
        const auto *chosen = application_.lab() ? inspected_ : nullptr;
        const auto visible = floor_.expanded({reach * size_range[1], reach * size_range[1]});
        for (const auto &creature : world_.creatures()) {
            if (!visible.overlaps({creature.position, creature.position}))
                continue;
            const float own = reach * creature.body.size * scale_of(creature, settings_).grown;
            if (run.over && layers_.velocity) {
                const auto on_top = runtime_.raised(creature_rise(creature, settings_).top());
                kinetra::draw_debug_arrow(
                    runtime_, creature.position,
                    kinetra::arrow_vector(creature.velocity,
                                          settings_.max_speed * scale_of(creature.body).speed, own),
                    own, faded(graph_color), kinetra::velocity_arrow);
            }
            if (!run.floor)
                continue;
            const float strength = (chosen && chosen != &creature ? beside_inspected : 1) * shares_.creatures;
            if (layers_.senses)
                circle_line(creature.position, own, see_through(range_color, strength));
            if (layers_.goals)
                if (const auto goal = world_.goal_of(creature))
                    renderer_.line(creature.position, *goal, pixels(1),
                                   see_through(attractor_color, strength));
        }
    }

    void draw_terrain_outlines() const {
        const auto outline = [&](const kinetra::Aabb &area) {
            kinetra::draw_debug_box(runtime_, area.center(), area.half_extents(), 0, graph_color);
        };
        if (world_.open_terrain()) {
            each_tile([&](const OpenTile &tile) { outline(tile.area); });
            if (world_.has_regions())
                for (const auto &wall : region_walls(floor_))
                    outline(wall);
            return;
        }
        for (const auto &wall : world_.walls())
            outline(wall);
        for (const auto &rock : world_.rocks())
            circle_line(rock.position, rock.radius, graph_color);
    }

    void draw_walks_and_family() const {
        if (shares_.creatures <= 0)
            return;
        if (application_.sees(SeeLayer::trails))
            each_walk(application_, floor_, [&](const Creature &creature, const std::vector<Vec2> &path) {
                const auto color = mixed(tribe_color(creature.tribe), selection_color, 0.25f);
                for (std::size_t step = 1; step < path.size(); ++step) {
                    const float fresh = static_cast<float>(step) / static_cast<float>(path.size());
                    renderer_.line(path[step - 1], path[step], pixels(walk_width),
                                   see_through(color, (0.15f + 0.75f * fresh) * shares_.creatures));
                }
            });
        if (application_.sees(SeeLayer::family))
            each_family(application_, [&](Vec2 parent, Vec2 child, bool own) {
                renderer_.line(parent, child, (own ? own_family_width : family_width) * pixels(1),
                               faded(own ? kin_color : family_color));
            });
        each_link(application_, [&](Vec2 from, Vec2 to, const Link &link) {
            const float shown = (link.own ? 0.9f : 0.5f) * shares_.creatures;
            if (link.kind == LinkKind::family)
                renderer_.line(from, to, pixels(link.own ? own_family_width : family_width),
                               see_through(kin_color, shown));
            else
                renderer_.line(from, to, pixels(link_width(link)), see_through(bond_color, shown));
        });
    }

    template <class ColorOf> void fill_cells(const Grid &grid, ColorOf color_of) const {
        const float half = grid.cell_size() / 2;
        for (std::size_t index = 0; index < grid.size(); ++index) {
            const float value = grid.values()[index];
            if (value <= 0)
                continue;
            const Color color = color_of(index, value);
            if (color.a > 0)
                renderer_.box(grid.center(grid.cell(index)), {half, half}, 0, color);
        }
    }

    void draw_overlay_cells() const {
        const auto &theme = kinetra::ui::overlay_theme(runtime_);
        const auto colors = overlay_colors(theme);
        const auto &shown = *overlays_;
        if (shown.territory) {
            std::array<bool, 256> off{};
            for (const auto tribe : shown.territory->shown)
                off[tribe] = hidden(application_, tribe_origin(world_, tribe));
            const auto &tribes = shown.territory->tribes;
            fill_cells(shown.territory->freshness, [&](std::size_t index, float fresh) {
                const auto tribe = tribes.values()[index];
                return see_through(census_color(theme, tribe), off[tribe] ? 0.f : 0.1f + 0.3f * fresh);
            });
        }
        if (shown.food && !hidden(application_, food_row)) {
            const float most = largest(*shown.food);
            fill_cells(*shown.food, [&](std::size_t, float pieces) {
                return see_through(colors.food, 0.15f + 0.45f * pieces / most);
            });
        }
        if (shown.density) {
            const float most = largest(*shown.density);
            fill_cells(*shown.density, [&](std::size_t, float living) {
                return see_through(density_color, 0.1f + 0.3f * living / most);
            });
        }
        if (shown.light && !hidden(application_, light_row))
            fill_cells(*shown.light, [&](std::size_t, float) { return see_through(colors.light, 0.3f); });
        if (shown.smoke && !hidden(application_, smoke_row))
            fill_cells(*shown.smoke, [&](std::size_t, float) { return see_through(colors.smoke, 0.3f); });
        if (shares_.creatures <= 0 || shown.calls.empty() || hidden(application_, hearing_row))
            return;
        std::unordered_map<std::uint32_t, Vec2> drawn;
        for (const auto &creature : world_.creatures())
            drawn.emplace(creature.id, application_.drawn(creature).position);
        for (const auto &call : shown.calls)
            renderer_.line(drawn.at(call.listener_id), drawn.at(call.caller_id), pixels(1.5f),
                           see_through(colors.hearing, 0.8f * shares_.creatures));
    }

    void draw_energy() const {
        if (shares_.creatures <= 0)
            return;
        const auto colors = overlay_colors(kinetra::ui::overlay_theme(runtime_));
        const bool low_off = hidden(application_, low_row), full_off = hidden(application_, full_row);
        const float radius = settings_.creature_radius;
        const auto visible = floor_.expanded({radius * size_range[1], radius * size_range[1]});
        for (const auto &creature : world_.creatures()) {
            if (!visible.overlaps({creature.position, creature.position}))
                continue;
            const float share = energy_share(creature, settings_);
            if (share < 0.5f ? low_off : full_off)
                continue;
            const auto on_top = runtime_.raised(creature_rise(creature, settings_).top());
            disc(application_.drawn(creature).position,
                 std::max(0.4f * radius * shown_size(creature, settings_),
                          pixels(energy_dot_pixels) * creatures_.dot),
                 faded(mixed(colors.low, colors.full, share)));
        }
    }

    void draw_inspected(Run run) const {
        const auto at = application_.drawn(*inspected_).position;
        const float radius = settings_.creature_radius * inspected_->body.size;
        const float shown = settings_.creature_radius * shown_size(*inspected_, settings_);
        if (shares_.creatures > 0 && (application_.lab() || application_.debug)) {
            draw_listeners(run);
            if (run.floor) {
                if (const auto goal = world_.goal_of(*inspected_))
                    renderer_.line(at, *goal, pixels(1.5f), faded(attractor_color));
                circle_line(at, radius * scale_of(*inspected_, settings_).grown * (1 + settings_.sense.radii),
                            faded(range_color));
            }
        }
        if (run.over) {
            const auto on_top = runtime_.raised(creature_rise(*inspected_, settings_).top());
            circle_line(at, shown * selection_ring, selection_color);
        }
    }

    void draw_listeners(Run run) const {
        const float radius = settings_.creature_radius, width = runtime_.camera.world_length(2);
        const float ring = listener_ring * radius, arrow_length = listener_arrow * radius;
        auto arrow_style = kinetra::velocity_arrow;
        arrow_style.width = width / arrow_length;
        for (const auto &creature : world_.creatures()) {
            if (creature.heard_from != inspected_->id)
                continue;
            if (run.floor)
                renderer_.line(inspected_->position, creature.position, width,
                               faded(scaled(call_color, 0.6f)));
            if (!run.over)
                continue;
            const auto on_top = runtime_.raised(creature_rise(creature, settings_).top());
            circle_line(creature.position, ring, faded(call_color));
            const auto direction = kinetra::normalized(creature.velocity);
            kinetra::draw_debug_arrow(runtime_, creature.position + direction * ring,
                                      direction * arrow_length, arrow_length, faded(call_color), arrow_style);
        }
    }

    void draw_split_ring() const {
        const auto *ringed = application_.selected();
        if (!ringed)
            return;
        const auto &colors = runtime_.theme().colors;
        const auto on_top = runtime_.raised(creature_rise(*ringed, settings_).top());
        draw_ring(runtime_, application_.drawn(*ringed).position,
                  settings_.creature_radius * shown_size(*ringed, settings_) * line_ring_radii,
                  split_share(settings_, *ringed), line_ring_pixels, colors.accent,
                  scaled(colors.border, 0.8f));
    }

    void draw_selected_name() const {
        const auto name = application_.selected_name();
        if (!inspected_ || name.empty() || !carried_name(world_, inspected_->id).empty())
            return;
        const auto top =
            kinetra::at_height(inspected_->position, creature_rise(*inspected_, settings_).top());
        if (const float share = names_.share(inspected_->id); share > 0)
            kinetra::draw_debug_label(runtime_, eye_, top, name, see_through(selection_color, share),
                                      name_offset);
    }

    void draw_newcomer_names() const {
        each_newcomer_name(
            application_, eye_,
            [&](std::string_view name, const kinetra::Aabb &box, bool followed, std::uint32_t bearer) {
                kinetra::draw_text(runtime_, name, box.min, followed ? 2.f : 1.f,
                                   see_through(runtime_.theme().colors.bright, names_.share(bearer)));
            });
    }

    void draw_names() const {
        const auto *ringed = application_.selected();
        for (const auto &creature : world_.creatures()) {
            const auto name = application_.name_of(creature.id);
            const float share = names_.share(creature.id);
            if (name.empty() || share <= 0)
                continue;
            const bool followed = ringed && ringed->id == creature.id;
            if (const auto box = line_name_box(eye_, settings_, application_.drawn(creature).position,
                                               creature, name, followed))
                kinetra::draw_text(runtime_, name, box->min, followed ? 2.f : 1.f,
                                   see_through(runtime_.theme().colors.bright, share));
        }
    }

    void draw_first_child() const {
        const auto age = first_child_age(application_);
        if (!age)
            return;
        const auto &colors = runtime_.theme().colors;
        {
            const auto scene = runtime_.scene(eye_.view());
            const auto on_top = runtime_.raised(first_child_height(application_));
            circle_line(application_.first_child()->at, settings_.creature_radius * (1.5f + 4 * *age),
                        scaled(colors.accent, 1 - *age));
        }
        if (const auto text = first_child_text(eye_, application_, *age))
            kinetra::draw_text(runtime_, first_child_words, text->min, 1, colors.accent);
    }

    Runtime &runtime_;
    kinetra::Renderer &renderer_;
    const Application &application_;
    const World &world_;
    const WorldSettings &settings_;
    const kinetra::SceneCamera &eye_;
    bool flat_;
    kinetra::Aabb floor_;
    TerrainLook &look_;
    const OverlayView *overlays_;
    DebugLayers layers_;
    ZoomShares shares_;
    CreatureShares creatures_;
    std::optional<CreatureRays> rays_;
    std::optional<BrainInPlace> brain_;
    std::optional<CreaturePlate> plate_;
    LooseNames names_;
    std::optional<Grid> ground_;
    const Creature *inspected_;
    std::vector<GroundSolid> solids_;
    std::vector<CampPart> camp_parts_;
};
}

void draw_world(Runtime &runtime, const Application &application, const kinetra::SceneCamera &eye,
                TerrainLook &look, const OverlayView *overlays, const HandControls *controls) {
    WorldDrawing(runtime, application, eye, look, overlays, controls).draw();
}

}
