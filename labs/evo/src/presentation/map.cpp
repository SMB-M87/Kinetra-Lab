#include "evo/presentation/lab_view.h"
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

std::string_view fold_glyph(const MapLayout &layout) {
    return layout.folded ? "+" : "-";
}
constexpr std::string_view next_group_label = "NEXT GROUP  G";
constexpr float smallest_dot = 2, dot_growth = 5;
constexpr float smallest_map_height = 60;
constexpr float below_map = 6, strip_gap = 4;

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
    kinetra::ui::Frame frame(input, theme, map_scale(theme, camera.viewport), state);
    kinetra::ui::panel(frame, layout->bounds, "Map", map_card);
    press.fold = kinetra::ui::title_button(frame, layout->bounds, 0, fold_glyph(*layout), fold_card);
    if (!layout->folded && !press.fold) {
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
    kinetra::ui::Frame frame(none, theme, map_scale(theme, viewport), state, &runtime);
    kinetra::ui::panel(frame, layout->bounds, "Map", map_card);
    kinetra::ui::title_button(frame, layout->bounds, 0, fold_glyph(*layout), fold_card);
    if (layout->folded)
        return;
    kinetra::ui::minimap(frame, layout->map, content.view(), map_card);
    kinetra::ui::button(frame, layout->button, next_group_label, next_group_card);
}

}
