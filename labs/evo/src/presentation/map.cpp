#include "evo/picking.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/presentation.h"
#include "evo/regions.h"

#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/grip.h>
#include <kinetra/simulation/collision_grid.h>
#include <kinetra/view/gestures.h>
#include <kinetra/view/ui/placement.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <array>
#include <ranges>

namespace evo {

namespace {

using kinetra::Vec2;

constexpr std::string_view map_card = "evo.hud.map", next_group_card = "evo.hud.next_group",
                           fold_card = "evo.hud.map_fold";

std::string_view fold_glyph(const MapLayout &layout) {
    return layout.folded ? "+" : "-";
}
constexpr std::string_view next_group_label = "NEXT GROUP  G";
constexpr float smallest_dot = 2, dot_growth = 5;
constexpr float smallest_map_height = 60;
constexpr float below_map = 6, strip_gap = 4;
constexpr float name_gap = 2;
constexpr float reached_fill = 0.45f, waiting_outline = 0.6f;
constexpr std::array<kinetra::Color, region_count> place_colors{
    {{0.41f, 0.87f, 0.72f}, {0.79f, 0.71f, 0.47f}, {0.78f, 0.54f, 0.99f}, {0.34f, 0.62f, 0.90f}}};
constexpr std::array<std::string_view, region_count> place_names{"MEADOW", "MAZE", "RIFT", "RIVER"};
constexpr std::string_view home_name = "HOME";

struct OpenMapHeights {
    float shown, whole;
};

float panels_top(const Application &application, Vec2 viewport) {
    return std::max(flows_panel_clear_top, chrome_bottom(application, viewport) + strip_gap);
}

float below_clock(const Application &application, Vec2 viewport, float right) {
    const auto clock = application.world().night_clock();
    if (!clock || !application.one_line())
        return 0;
    const auto shown = night_clock_rect(application, viewport, night_clock_text(*clock));
    return shown.min.x < right ? shown.max.y + strip_gap : 0;
}

OpenMapHeights open_map_heights(const kinetra::ui::Theme &theme, kinetra::Vec2 viewport, float top) {
    const float scale = map_scale(theme, viewport);
    const float row = theme.metrics.row_height * scale, gap = theme.metrics.gap * scale,
                padding = theme.metrics.padding * scale;
    const float chrome = row + 2 * padding + gap + row;
    const float room = viewport.y / 2 - top - chrome;
    const float shown = std::clamp(room, smallest_map_height * scale, map_height * scale);
    return {shown, chrome + shown};
}

std::vector<kinetra::Aabb> explored_runs(const OpenTerrain &terrain) {
    std::vector<kinetra::Aabb> runs;
    for (const auto cell : terrain.revealed()) {
        const auto *tile = terrain.at(kinetra::grid_cell_center(cell, OpenTerrain::tile_size));
        if (!tile || !tile->explored)
            continue;
        const auto area = tile->area;
        if (!runs.empty() && runs.back().min.x == area.min.x && runs.back().max.y == area.min.y)
            runs.back().max.y = area.max.y;
        else
            runs.push_back(area);
    }
    return runs;
}

std::vector<MapPlace> map_places(const World &world) {
    std::vector<MapPlace> places;
    if (!world.has_regions())
        return places;
    for (const auto &place : region_places()) {
        const auto index = static_cast<std::size_t>(place.region);
        const bool home = place.region == Region::meadow && world.settings().start == Region::meadow;
        places.push_back({home ? home_name : place_names.at(index), place.area, place_colors.at(index),
                          world.reached(place.region)});
    }
    return places;
}

kinetra::Color faded(kinetra::Color color, float share) {
    color.a *= share;
    return color;
}

kinetra::Aabb box_of(kinetra::ui::Rect rect) {
    return {rect.corner, rect.corner + rect.size};
}

std::optional<Vec2> pressed_place(const MapContent &content, std::span<const MapName> names,
                                  const kinetra::ui::MinimapFit &fit, float scale, float density, Vec2 at) {
    for (const auto &mark : content.marks)
        if (kinetra::distance(fit.to_screen(mark.at), at) <= mark.radius * scale)
            return std::nullopt;
    for (const auto &name : names)
        if (name.rect.contains(at)) {
            const auto &area = content.places[name.place].area;
            const bool inside = kinetra::ui::distance_to(fit.to_screen(area), at) == 0;
            return inside ? std::nullopt : std::optional(area.center());
        }
    const MapPlace *nearest = nullptr;
    float least = map_place_reach * kinetra::ui::clamp_density(density);
    for (const auto &place : content.places) {
        const float away = kinetra::ui::distance_to(fit.to_screen(place.area), at);
        if (away == 0)
            return std::nullopt;
        if (away <= least) {
            least = away;
            nearest = &place;
        }
    }
    return nearest ? std::optional(nearest->area.center()) : std::nullopt;
}

void draw_places(kinetra::Runtime &runtime, const kinetra::ui::Theme &theme, float scale,
                 const kinetra::ui::MinimapFit &fit, std::span<const MapPlace> places,
                 std::span<const MapName> names) {
    for (const auto &place : places) {
        const auto box = kinetra::ui::snapped(fit.to_screen(place.area));
        kinetra::overlay::draw_outline(runtime, box.corner, box.size, std::max(1.f, scale),
                                       place.reached ? place.color : faded(place.color, waiting_outline));
    }
    const auto shade = theme.colors.surface;
    for (const auto &name : names) {
        const auto &place = places[name.place];
        kinetra::overlay::draw_rectangle(runtime, name.rect.corner, name.rect.size, shade);
        kinetra::ui::draw_text(runtime, theme, kinetra::ui::TextRole::body, place.name,
                               name.rect.corner + Vec2{name_gap, name_gap} * scale, scale,
                               place.reached ? theme.colors.bright : theme.colors.dim);
    }
}

void draw_marks_over_names(kinetra::Runtime &runtime, float scale, const kinetra::ui::MinimapFit &fit,
                           std::span<const kinetra::ui::MinimapMark> marks, std::span<const MapName> names) {
    const auto &camera = runtime.camera;
    for (const auto &mark : marks) {
        const Vec2 at = fit.to_screen(mark.at);
        const float radius = mark.radius * scale;
        const bool named = std::ranges::any_of(
            names, [&](const MapName &name) { return kinetra::ui::distance_to(name.rect, at) < radius; });
        if (named && fit.shows(at))
            runtime.renderer().circle(camera.screen_to_world(at), camera.world_length(radius), mark.color);
    }
}

}

float map_name_scale(const kinetra::ui::Theme &theme, Vec2 viewport) {
    return std::max(1.f, map_scale(theme, viewport));
}

std::vector<MapName> map_names(const kinetra::ui::Theme &theme, float scale,
                               const kinetra::ui::MinimapFit &fit, std::span<const MapPlace> places) {
    using kinetra::ui::TextRole;
    std::vector<MapName> names;
    const float margin = name_gap * scale;
    const auto free = [&](std::size_t place, kinetra::Aabb box, bool of_places) {
        const auto touches = [&](kinetra::Aabb other) { return other.overlaps(box); };
        for (const auto &name : names)
            if (touches(box_of(name.rect)))
                return false;
        for (std::size_t other = 0; of_places && other < places.size(); ++other)
            if (other != place && touches(box_of(fit.to_screen(places[other].area))))
                return false;
        return true;
    };
    for (std::size_t place = 0; place < places.size(); ++place) {
        const Vec2 size = Vec2{kinetra::ui::text_width(theme, TextRole::body, places[place].name),
                               kinetra::ui::text_height(theme, TextRole::body)} *
                              scale +
                          Vec2{margin, margin} * 2;
        const auto box = fit.to_screen(places[place].area);
        const Vec2 middle = box.center() - size / 2;
        const float under = box.bottom() + margin, over = box.top() - margin - size.y,
                    after = box.right() + margin, before = box.left() - margin - size.x;
        const float foot = box.bottom() - margin - size.y;
        const std::array<Vec2, 10> corners{{{middle.x, under},
                                            {middle.x, over},
                                            {middle.x, foot},
                                            {after, middle.y},
                                            {before, middle.y},
                                            {after, under},
                                            {after, over},
                                            {before, under},
                                            {before, over},
                                            middle}};
        const auto found = [&](bool strict) {
            for (const auto corner : corners) {
                const kinetra::ui::Rect wanted{corner, size},
                    rect = kinetra::ui::kept_inside(wanted, fit.inner);
                if ((strict && rect != wanted) || !free(place, box_of(rect), strict))
                    continue;
                names.push_back({place, rect});
                return true;
            }
            return false;
        };
        if (!found(true))
            found(false);
    }
    return names;
}

float map_scale(const kinetra::ui::Theme &theme, Vec2 viewport) {
    const float half = viewport.x / 2 - kinetra::hud::margin;
    return std::min(kinetra::DebugMenu::scale(viewport), half / (map_width + 2 * theme.metrics.padding));
}

std::optional<MapLayout> map_layout(const Application &application, const kinetra::ui::Theme &theme,
                                    Vec2 viewport) {
    if (!application.world().open_terrain())
        return std::nullopt;
    const float scale = map_scale(theme, viewport);
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, scale, state);
    const float row = theme.metrics.row_height * scale, padding = theme.metrics.padding * scale;
    const float width = map_width * scale + 2 * padding;
    const float top = std::max(panels_top(application, viewport),
                               below_clock(application, viewport, kinetra::hud::margin + width));
    const auto [shown_height, height] = open_map_heights(theme, viewport, top);
    MapLayout layout;
    layout.folded = application.map_folded;
    layout.bounds = {{kinetra::hud::margin, top}, {width, layout.folded ? row : height}};
    layout.fold = kinetra::ui::title_button_rect(frame, layout.bounds, 0);
    if (layout.folded)
        return layout;
    const auto content = kinetra::ui::panel(frame, layout.bounds, "Map", map_card);
    layout.map = {content.corner, {content.size.x, shown_height}};
    layout.button = {{content.left(), content.bottom() - row}, {content.size.x, row}};
    return layout;
}

float map_clear_top(const Application &application, const kinetra::ui::Theme &theme, Vec2 viewport) {
    if (const auto layout = map_layout(application, theme, viewport))
        return layout->bounds.bottom() + below_map;
    return panels_top(application, viewport);
}

MapContent map_content(const Application &application, const kinetra::ui::Theme &theme, kinetra::Aabb view) {
    MapContent content;
    const auto *terrain = application.world().open_terrain();
    if (!terrain)
        return content;
    kinetra::Aabb world = view;
    for (const auto &run : explored_runs(*terrain)) {
        content.areas.push_back({run, theme.colors.band});
        world = world.merged(run);
    }
    const auto &clusters = application.clusters();
    const float largest = clusters.empty() ? 1.f : static_cast<float>(clusters.front().count);
    for (const auto &cluster : std::views::reverse(clusters)) {
        const float share = static_cast<float>(cluster.count) / largest;
        const auto &categories = theme.colors.categories;
        const auto color =
            cluster.tribes.empty() ? theme.colors.danger : categories[cluster.tribe % categories.size()];
        content.marks.push_back({cluster.center, smallest_dot + dot_growth * share, color});
    }
    content.places = map_places(application.world());
    for (const auto &place : content.places)
        world = world.merged(place.area);
    if (!content.places.empty())
        world = world.merged(application.world().bounds());
    content.world = world;
    content.camera = view;
    return content;
}

namespace {
kinetra::Aabb part_on_map(const kinetra::Aabb &floor, const kinetra::Aabb &map) {
    return {{std::max(floor.min.x, map.min.x), std::max(floor.min.y, map.min.y)},
            {std::min(floor.max.x, map.max.x), std::min(floor.max.y, map.max.y)}};
}
}

MapPress press_map(const Application &application, const kinetra::Input &input,
                   const kinetra::Camera2D &camera, const kinetra::ui::Theme &theme, MapState &state) {
    MapPress press;
    const auto layout = map_layout(application, theme, camera.viewport);
    if (!layout) {
        state = {};
        return press;
    }
    const auto content = map_content(application, theme, camera_view(camera));
    const float scale = map_scale(theme, camera.viewport);
    kinetra::ui::Frame frame(input, theme, scale, state.frame);
    kinetra::ui::panel(frame, layout->bounds, "Map", map_card);
    press.fold = kinetra::ui::title_button(frame, layout->bounds, 0, fold_glyph(*layout), fold_card);
    const auto actions = kinetra::ui_actions(input);
    if (!layout->folded && !press.fold) {
        const auto at = actions.point.position;
        press.look_at = kinetra::ui::minimap(frame, layout->map, content.view(), map_card);
        if (actions.point.started) {
            const auto fit = kinetra::ui::minimap_fit(frame, layout->map, content.world);
            state.pressed_at = at;
            const auto names = map_names(theme, map_name_scale(theme, camera.viewport), fit, content.places);
            state.place = pressed_place(content, names, fit, scale, input.density, at);
        }
        if (kinetra::distance(at, state.pressed_at) > kinetra::GestureThresholds{}.click_slop)
            state.place.reset();
        if (press.look_at && state.place)
            press.look_at = state.place;
        press.next_cluster = kinetra::ui::button(frame, layout->button, next_group_label, next_group_card);
    }
    press.taken = press.fold || press.look_at.has_value() || press.next_cluster ||
                  (actions.point.started && layout->bounds.contains(actions.point.position));
    return press;
}

void draw_map(kinetra::Runtime &runtime, const Application &application, const kinetra::SceneCamera &eye) {
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const auto viewport = runtime.camera.viewport;
    const auto layout = map_layout(application, theme, viewport);
    if (!layout)
        return;
    const auto content = map_content(application, theme, camera_view(runtime.camera));
    const auto shown = part_on_map(visible_floor(eye), content.world);
    const kinetra::Input none{};
    const float scale = map_scale(theme, viewport);
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, scale, state, &runtime);
    kinetra::ui::panel(frame, layout->bounds, "Map", map_card);
    kinetra::ui::title_button(frame, layout->bounds, 0, fold_glyph(*layout), fold_card);
    if (layout->folded)
        return;
    auto areas = content.areas;
    for (const auto &place : content.places)
        if (place.reached)
            areas.push_back({place.area, faded(place.color, reached_fill)});
    if (application.world().has_regions() && application.world().reached(Region::river))
        for (const auto &water : region_water(content.world))
            areas.push_back({water, place_colors.at(static_cast<std::size_t>(Region::river))});
    const kinetra::ui::MinimapView view{content.world, areas, content.marks, shown};
    kinetra::ui::minimap(frame, layout->map, view, map_card);
    const auto fit = kinetra::ui::minimap_fit(frame, layout->map, content.world);
    const float name_scale = map_name_scale(theme, viewport);
    const auto names = map_names(theme, name_scale, fit, content.places);
    draw_places(runtime, theme, name_scale, fit, content.places, names);
    draw_marks_over_names(runtime, scale, fit, content.marks, names);
    kinetra::ui::button(frame, layout->button, next_group_label, next_group_card);
}

}
