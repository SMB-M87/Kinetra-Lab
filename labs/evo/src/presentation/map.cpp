// The open world's map and the jump to the next group (#631): where the panel sits, what the
// map shows and what a press on it does. The map itself is the UI kit's minimap
// (kinetra/runtime/ui/minimap.h); the groups are Application::clusters().

#include "evo/presentation/presentation.h"

#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/grip.h>
#include <kinetra/simulation/collision_grid.h>

#include <algorithm>
#include <ranges>

namespace evo {

namespace {

using kinetra::Vec2;

constexpr std::string_view map_card = "evo.hud.map", next_group_card = "evo.hud.next_group",
                           fold_card = "evo.hud.map_fold";

/// The glyph of the map's fold button: `-` folds the open map, `+` opens the folded one.
std::string_view fold_glyph(const Application &application) {
    return application.map_folded ? "+" : "-";
}
constexpr std::string_view next_group_label = "NEXT GROUP  G";
/// The radius of a group's dot, in panel pixels: smallest_dot for one creature among many, and
/// dot_growth more for the largest group, in proportion to the count between.
constexpr float smallest_dot = 2, dot_growth = 5;
/// The lowest the map gets in a low window, in panel pixels.
constexpr float smallest_map_height = 60;
/// Room between the map's panel and the panels below it, in screen pixels.
constexpr float below_map = 6;

/// The explored squares of `terrain` as boxes, the squares of one column that touch merged into
/// one box: a map of a long trail draws a few boxes instead of every square.
std::vector<kinetra::Aabb> explored_runs(const OpenTerrain &terrain) {
    std::vector<kinetra::Aabb> runs;
    // revealed() orders the squares by column, then by row, so a run is a stretch of the list.
    for (const auto cell : terrain.revealed()) {
        const auto *tile = terrain.at(kinetra::grid_cell_center(cell, OpenTerrain::tile_size));
        if (!tile)
            continue;
        const auto area = tile->area;
        if (!runs.empty() && runs.back().min.x == area.min.x && runs.back().max.y == area.min.y)
            runs.back().max.y = area.max.y;
        else
            runs.push_back(area);
    }
    return runs;
}

} // namespace

std::optional<MapLayout> map_layout(const Application &application, const kinetra::ui::Theme &theme,
                                    Vec2 viewport) {
    if (!application.statistics || !application.world().open_terrain())
        return std::nullopt;
    const float scale = kinetra::DebugMenu::scale(viewport);
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, scale, state);
    const float row = theme.metrics.row_height * scale, gap = theme.metrics.gap * scale,
                padding = theme.metrics.padding * scale;
    // A title row, the map and the button, inside the panel's padding; the map gives up height
    // to keep the panel in the window's upper half, above the touch controls of a low window.
    const float chrome = row + 2 * padding + gap + row;
    const float room = viewport.y / 2 - flows_panel_clear_top - chrome;
    const float shown_height = std::clamp(room, smallest_map_height * scale, map_height * scale);
    const float height = chrome + shown_height;
    MapLayout layout;
    layout.bounds = {{kinetra::hud::margin, flows_panel_clear_top},
                     {map_width * scale + 2 * padding, application.map_folded ? row : height}};
    layout.fold = kinetra::ui::title_button_rect(frame, layout.bounds, 0);
    if (application.map_folded)
        return layout;
    const auto content = kinetra::ui::panel(frame, layout.bounds, "Map", map_card);
    layout.map = {content.corner, {content.size.x, shown_height}};
    layout.button = {{content.left(), content.bottom() - row}, {content.size.x, row}};
    return layout;
}

float map_clear_top(const Application &application, const kinetra::ui::Theme &theme, Vec2 viewport) {
    if (const auto layout = map_layout(application, theme, viewport))
        return layout->bounds.bottom() + below_map;
    return flows_panel_clear_top;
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
    // Largest first in clusters(): drawn backwards, so the largest dot lies on top.
    for (const auto &cluster : std::views::reverse(clusters)) {
        const float share = static_cast<float>(cluster.count) / largest;
        // The census panel's colors: a tribe's category, the danger color for hunters.
        const auto &categories = theme.colors.categories;
        const auto color =
            cluster.tribes.empty() ? theme.colors.danger : categories[cluster.tribe % categories.size()];
        content.marks.push_back({cluster.center, smallest_dot + dot_growth * share, color});
    }
    content.world = world;
    content.camera = view;
    return content;
}

MapPress press_map(const Application &application, const kinetra::Input &input,
                   const kinetra::Camera2D &camera, const kinetra::ui::Theme &theme,
                   kinetra::ui::FrameState &state) {
    MapPress press;
    const auto layout = map_layout(application, theme, camera.viewport);
    if (!layout) {
        state = {};
        return press;
    }
    const auto content = map_content(application, theme, camera_view(camera));
    kinetra::ui::Frame frame(input, theme, kinetra::DebugMenu::scale(camera.viewport), state);
    kinetra::ui::panel(frame, layout->bounds, "Map", map_card);
    press.fold = kinetra::ui::title_button(frame, layout->bounds, 0, fold_glyph(application), fold_card);
    if (!application.map_folded && !press.fold) {
        press.look_at = kinetra::ui::minimap(frame, layout->map, content.view(), map_card);
        press.next_cluster = kinetra::ui::button(frame, layout->button, next_group_label, next_group_card);
    }
    const auto actions = kinetra::ui_actions(input);
    press.taken = press.fold || press.look_at.has_value() || press.next_cluster ||
                  (actions.point.started && layout->bounds.contains(actions.point.position));
    return press;
}

void draw_map(kinetra::Runtime &runtime, const Application &application) {
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const auto viewport = runtime.camera.viewport;
    const auto layout = map_layout(application, theme, viewport);
    if (!layout)
        return;
    const auto content = map_content(application, theme, camera_view(runtime.camera));
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(viewport), state, &runtime);
    kinetra::ui::panel(frame, layout->bounds, "Map", map_card);
    kinetra::ui::title_button(frame, layout->bounds, 0, fold_glyph(application), fold_card);
    if (application.map_folded)
        return;
    kinetra::ui::minimap(frame, layout->map, content.view(), map_card);
    kinetra::ui::button(frame, layout->button, next_group_label, next_group_card);
}

} // namespace evo
