#include "dotio/presentation/presentation.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/renderer.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/simulation/math3.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/scene_camera.h>

#include <algorithm>

namespace dotio {

namespace {

using kinetra::Aabb;
using kinetra::Vec2;
namespace ui = kinetra::ui;

constexpr std::string_view map_card = "dotio.hud.map", large_map_card = "dotio.hud.large_map",
                           minimize_card = "dotio.hud.map_minimize", opacity_card = "dotio.hud.map_opacity";
constexpr std::string_view large_title = "Map of this life  M closes";

std::string_view corner_title(const MapStyle &style) {
    return style.placement == MapPlacement::corner_and_large ? "Map  M" : "Map";
}
std::string_view minimize_label(const MapLayout &layout) {
    return layout.minimized ? "+" : "-";
}
constexpr std::string_view opacity_glyph = "%";
constexpr float corner_width = 200, corner_height = 140;
constexpr Vec2 corner_window_share{0.4f, 0.35f};
constexpr float large_share = 0.8f;
constexpr kinetra::Color large_backdrop{0, 0, 0, 0.6f};
constexpr float enemy_dot = 2.5f, player_dot = 3.5f;
constexpr float cell_units = Grid::cell_size / world_units;

Aabb cell_box(const Simulation &world, int row, int first_column, int columns) {
    const auto corner = world.window_corner();
    const Vec2 from{float(first_column - corner.column) * Grid::cell_size,
                    float(row - corner.row) * Grid::cell_size};
    const auto a = to_world(from),
               b = to_world(from + Vec2{float(columns) * Grid::cell_size, Grid::cell_size});
    return {{std::min(a.x, b.x), std::min(a.y, b.y)}, {std::max(a.x, b.x), std::max(a.y, b.y)}};
}

math::GridEntry absolute_cell(const Simulation &world, Vec2 point) {
    math::GridEntry cell;
    math::GridEntry::from_world(from_world(point), {}, Grid::cell_size, Grid::grid_size, cell);
    const auto corner = world.window_corner();
    return {corner.row + cell.row, corner.column + cell.column};
}

ExploredMap::CellRange cells_of(const Simulation &world, Aabb box) {
    const auto first = absolute_cell(world, {box.min.x, box.max.y}),
               last = absolute_cell(world, {box.max.x, box.min.y});
    return {first.row, first.column, last.row, last.column};
}

Aabb camera_view(const kinetra::Camera2D &camera) {
    const auto a = camera.screen_to_world({0, 0}), b = camera.screen_to_world(camera.viewport);
    return {{std::min(a.x, b.x), std::min(a.y, b.y)}, {std::max(a.x, b.x), std::max(a.y, b.y)}};
}

bool inside(Aabb box, Vec2 point) {
    return point.x >= box.min.x && point.x <= box.max.x && point.y >= box.min.y && point.y <= box.max.y;
}

struct Shades {
    kinetra::Color floor, wall, old_floor, old_wall;
};
Shades shades(const ui::Theme &theme) {
    return {theme.colors.text, theme.colors.border, theme.colors.dim, theme.colors.rule};
}

void add_cells(MapContent &content, Application &application, const ui::Theme &theme, Vec2 viewport,
               ExploredMap::CellRange range, const MapStyle &style) {
    const auto &world = application.simulation();
    const auto shade = shades(theme);
    const auto player = absolute_cell(world, to_world(application.simulation().get_player().body.position));
    const auto half = Application::explored_half(viewport);
    const ExploredMap::CellRange view{player.row - half.row, player.column - half.column,
                                      player.row + half.row, player.column + half.column};
    const auto add = [&](int row, int first, int count, bool wall, bool seen_now) {
        if (count <= 0)
            return;
        kinetra::Color color = wall ? shade.wall : shade.floor;
        if (style.fog == MapFog::fading && !seen_now)
            color = wall ? shade.old_wall : shade.old_floor;
        else if (style.fog == MapFog::maze_colors)
            color = wall ? wall_color(row, first) : kinetra::Color{0, 0, 0};
        content.areas.push_back({cell_box(world, row, first, count), color});
    };
    application.explored().for_each_run(range, [&](const ExploredMap::Run &run) {
        const int end = run.first_column + run.count;
        if (style.fog != MapFog::fading || run.row < view.first_row || run.row > view.last_row) {
            add(run.row, run.first_column, run.count, run.wall, false);
            return;
        }
        const int in_first = std::clamp(view.first_column, run.first_column, end),
                  in_end = std::clamp(view.last_column + 1, run.first_column, end);
        add(run.row, run.first_column, in_first - run.first_column, run.wall, false);
        add(run.row, in_first, in_end - in_first, run.wall, true);
        add(run.row, in_end, end - in_end, run.wall, false);
    });
}

}

MapLayout map_layout(const Application &application, const ui::Theme &theme, Vec2 viewport, bool inspecting,
                     const HudPlaces &places, const MapStyle &style) {
    MapLayout layout;
    const float scale = kinetra::DebugMenu::scale(viewport);
    const float title = theme.metrics.row_height * scale, padding = theme.metrics.padding * scale;
    const bool corner = style.placement != MapPlacement::large;
    const bool large = style.placement != MapPlacement::corner && application.large_map;
    if (large) {
        const Vec2 size = viewport * large_share;
        layout.large = ui::Rect{(viewport - size) / 2, size};
        layout.large_map = {layout.large->corner + Vec2{padding, title + padding},
                            layout.large->size - Vec2{2 * padding, title + 2 * padding}};
    }
    if (corner && !large && !inspecting) {
        const float fit = std::min({1.f, viewport.x * corner_window_share.x / (corner_width * scale),
                                    viewport.y * corner_window_share.y / (corner_height * scale)});
        const Vec2 map = Vec2{corner_width, corner_height} * (scale * fit);
        layout.minimized = places.map_minimized;
        const Vec2 size = layout.minimized ? Vec2{map.x + 2 * padding, title}
                                           : map + Vec2{2 * padding, title + 2 * padding};
        const Vec2 full = map + Vec2{2 * padding, title + 2 * padding};
        ui::Rect place;
        if (places.map.placement) {
            place = ui::placed(*places.map.placement, full, hud_area(viewport), scale, hud_bounds(viewport));
        } else {
            const float top = application.frame_times
                                  ? kinetra::FrameTimeGraph::origin(viewport).y +
                                        kinetra::FrameTimeGraph::total_height + kinetra::inspector_margin
                                  : kinetra::SettingsOverlay::toolbar_height + kinetra::hud::margin;
            place = ui::Rect{{viewport.x - kinetra::hud::margin - full.x, top}, full};
        }
        layout.name_right = place.center().x >= viewport.x / 2;
        if (layout.minimized) {
            const float x =
                layout.name_right ? viewport.x - kinetra::hud::margin - size.x : kinetra::hud::margin;
            const float y = place.center().y > viewport.y / 2 ? place.bottom() - size.y : place.top();
            layout.corner = ui::kept_inside(ui::Rect{{x, y}, size}, hud_bounds(viewport));
        } else {
            layout.corner = ui::Rect{place.corner, size};
        }
        layout.corner_map = {layout.corner->corner + Vec2{padding, title + padding},
                             layout.minimized ? Vec2{} : map};
        layout.minimize = {{layout.corner->right() - title, layout.corner->top()}, {title, title}};
        layout.opacity = {layout.minimize.corner - Vec2{title, 0}, {title, title}};
    }
    return layout;
}

MapContent map_content(Application &application, const ui::Theme &theme, const kinetra::Camera2D &camera,
                       bool large, const MapStyle &style, kinetra::SceneView scene) {
    MapContent content;
    const auto &world = application.simulation();
    const kinetra::SceneCamera eye{camera, scene};
    const bool flat = scene.mode == kinetra::ViewMode::flat;
    const auto view = flat ? camera_view(camera) : visible_floor(eye);
    const auto on_screen = [&](Vec2 at) {
        if (flat)
            return inside(view, at);
        const auto pixel = eye.screen(kinetra::at_height(at, 0));
        return pixel && inside({{}, camera.viewport}, *pixel);
    };
    content.camera = view;
    if (large) {
        Aabb box = view;
        if (const auto bounds = application.explored().bounds()) {
            const auto first = cell_box(world, bounds->first_row, bounds->first_column, 1),
                       last = cell_box(world, bounds->last_row, bounds->last_column, 1);
            box = box.merged(first).merged(last);
        }
        content.world = box;
    } else {
        const Vec2 half{float(corner_columns) * cell_units / 2, float(corner_rows) * cell_units / 2};
        content.world = {camera.position - half, camera.position + half};
    }
    add_cells(content, application, theme, camera.viewport, cells_of(world, content.world), style);
    if (style.enemies != MapEnemies::none) {
        for (auto &enemy : application.simulation().get_enemies()) {
            if (!enemy.is_active)
                continue;
            const auto at = to_world(enemy.body.position);
            if (style.enemies == MapEnemies::on_screen && !on_screen(at))
                continue;
            content.marks.push_back({at, enemy_dot, enemy.state_traits().color});
        }
        const auto &ally = application.simulation().ally();
        if (const auto at = to_world(ally.body.position);
            ally.is_active && (style.enemies != MapEnemies::on_screen || on_screen(at)))
            content.marks.push_back({at, enemy_dot, ally_color::ally});
    }
    content.marks.push_back(
        {to_world(application.simulation().get_player().body.position), player_dot, player_color});
    return content;
}

MapPress press_map(Application &application, const ui::Theme &theme, const kinetra::Input &input,
                   const kinetra::Camera2D &camera, bool inspecting, ui::FrameState &state,
                   const HudPlaces &places, const MapStyle &style) {
    MapPress press;
    const auto layout = map_layout(application, theme, camera.viewport, inspecting, places, style);
    const auto actions = kinetra::ui_actions(input);
    if (layout.large) {
        press.toggle = actions.point.started;
        press.taken = true;
        state = {};
        return press;
    }
    if (!layout.corner) {
        state = {};
        return press;
    }
    ui::Frame frame(input, theme, kinetra::DebugMenu::scale(camera.viewport), state);
    ui::panel(frame, *layout.corner, corner_title(style), map_card);
    const bool on_button = ui::button(frame, layout.minimize, minimize_label(layout), minimize_card);
    const bool on_opacity = ui::button(frame, layout.opacity, opacity_glyph, opacity_card);
    const bool on_panel = actions.point.started && layout.corner->contains(actions.point.position);
    if (on_opacity) {
        press.fade = true;
        press.taken = true;
        return press;
    }
    if (on_button || layout.minimized) {
        press.minimize = on_button || on_panel;
        press.taken = on_button || on_panel;
        return press;
    }
    const auto content = map_content(application, theme, camera, false, style);
    const bool on_map = ui::minimap(frame, layout.corner_map, content.view(), map_card).has_value();
    press.toggle = style.placement == MapPlacement::corner_and_large && on_panel;
    press.taken = on_map || on_panel;
    return press;
}

void draw_map(kinetra::Runtime &runtime, Application &application, bool inspecting, const HudPlaces &places,
              const MapStyle &style, kinetra::SceneView scene) {
    const auto &theme = runtime.theme();
    const auto viewport = runtime.camera.viewport;
    const auto layout = map_layout(application, theme, viewport, inspecting, places, style);
    const kinetra::Input none{};
    ui::FrameState state;
    ui::Frame frame(none, theme, kinetra::DebugMenu::scale(viewport), state, &runtime);
    if (layout.corner) {
        {
            const kinetra::ScopedOpacity faded(runtime.renderer(), places.map.opacity);
            const auto name = corner_title(style);
            if (layout.minimized && layout.name_right) {
                ui::panel(frame, *layout.corner, " ", map_card);
                const float scale = frame.scale();
                const float width = ui::drawn_text_width(runtime, theme, ui::TextRole::heading, name) * scale;
                const float height = ui::text_height(theme, ui::TextRole::heading) * scale;
                ui::draw_text(runtime, theme, ui::TextRole::heading, name,
                              {layout.opacity.left() - theme.metrics.padding * scale - width,
                               layout.corner->top() + (layout.minimize.size.y - height) / 2},
                              scale);
            } else {
                ui::panel(frame, *layout.corner, name, map_card);
            }
            if (!layout.minimized) {
                const auto content = map_content(application, theme, runtime.camera, false, style, scene);
                ui::minimap(frame, layout.corner_map, content.view(), map_card);
            }
        }
        ui::button(frame, layout.opacity, opacity_glyph, opacity_card);
        ui::button(frame, layout.minimize, minimize_label(layout), minimize_card);
    }
    if (layout.large) {
        const auto view = camera_view(runtime.camera);
        runtime.renderer().box(view.center(), (view.max - view.min) / 2, 0, large_backdrop);
        ui::panel(frame, *layout.large, large_title, large_map_card);
        const auto content = map_content(application, theme, runtime.camera, true, style, scene);
        ui::minimap(frame, layout.large_map, content.view(), large_map_card);
    }
}

}
