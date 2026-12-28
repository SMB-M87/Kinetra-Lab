#include "evo/presentation/zoom_bar.h"

#include "drawing.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/newcomer_view.h"
#include "evo/presentation/presentation.h"

#include <kinetra/runtime/overlay_style.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <string_view>
#include <vector>

namespace evo {
namespace {
namespace ui = kinetra::ui;
using kinetra::Vec2;
using ui::Rect;

constexpr float margin = 10, inset = 5, gap = 4, step = 8;
constexpr Vec2 cell{84, 28}, touch_cell{84, 38};
constexpr float text = 1.4f;
constexpr std::array<std::string_view, zoom_levels.size()> cards{"evo.zoom.world", "evo.zoom.region",
                                                                 "evo.zoom.camp", "evo.zoom.creature"};

bool overlap(const Rect &one, const Rect &other) {
    return kinetra::Aabb{one.corner, one.corner + one.size}.overlaps(
        {other.corner, other.corner + other.size});
}

std::optional<Vec2> free_place(const std::vector<Rect> &taken, Vec2 viewport, float top, Vec2 size,
                               bool low_first) {
    const auto clear = [&](Vec2 corner) {
        const auto box = kinetra::Aabb{corner, corner + size}.expanded({gap, gap});
        return std::ranges::none_of(taken, [&](const Rect &other) {
            return kinetra::Aabb{other.corner, other.corner + other.size}.overlaps(box);
        });
    };
    std::vector<float> columns{viewport.x - margin - size.x};
    for (const auto &other : taken)
        columns.push_back(other.left() - margin - size.x);
    std::ranges::sort(columns, std::greater{});
    const float low = viewport.y - margin - size.y;
    const float first = low_first ? low : std::max(top, (viewport.y - size.y) / 2);
    for (const float left : columns) {
        if (left <= viewport.x / 2 || left > viewport.x - margin - size.x)
            continue;
        for (float away = 0; first - away >= top || first + away <= low; away += step)
            for (const float at : {first - away, first + away})
                if (at >= top && at <= low && clear({left, at}))
                    return Vec2{left, at};
    }
    return std::nullopt;
}
}

std::optional<ZoomBar> zoom_bar(const Application &application, const kinetra::SceneCamera &eye,
                                const HandControls *controls, const ui::Theme &theme, const HandMenu *hand) {
    if (!application.world().open_terrain())
        return std::nullopt;
    const auto viewport = eye.camera().viewport;
    auto taken = panel_places(application, eye, controls, theme);
    if (const auto lines = newcomer_panel(application, eye, controls, theme))
        taken.push_back(lines->bounds);
    const bool touch = controls && controls->shown();
    const Vec2 each = touch ? touch_cell : cell;
    const auto many = static_cast<float>(zoom_levels.size());
    const Vec2 size{each.x + 2 * inset, many * each.y + (many - 1) * gap + 2 * inset};
    const float top =
        std::max(chrome_bottom(application, viewport), clock_bottom(application, viewport)) + margin;
    const auto corner = free_place(taken, viewport, top, size, touch);
    if (!corner)
        return std::nullopt;
    ZoomBar bar{.bounds = {kinetra::overlay::snapped(*corner), size}, .cells = {}};
    if (const auto menu = hand ? hand->layout() : std::nullopt; menu && overlap(menu->bounds, bar.bounds))
        return std::nullopt;
    for (std::size_t level = 0; level < bar.cells.size(); ++level)
        bar.cells[level] = {
            bar.bounds.corner + Vec2{inset, inset + static_cast<float>(level) * (each.y + gap)}, each};
    return bar;
}

ZoomPress press_zoom_bar(const Application &application, Vec2 at, float minimum,
                         const kinetra::SceneCamera &eye, const HandControls *controls,
                         const ui::Theme &theme, const HandMenu *hand) {
    ZoomPress press;
    const auto bar = zoom_bar(application, eye, controls, theme, hand);
    if (!bar || !bar->bounds.contains(at))
        return press;
    press.taken = true;
    if (const auto hit = ui::touch_hit(bar->cells, at, minimum))
        press.level = zoom_levels[*hit];
    return press;
}

void draw_zoom_bar(kinetra::Runtime &runtime, const Application &application, const kinetra::SceneCamera &eye,
                   const HandControls *controls, const HandMenu *hand) {
    const auto bar = zoom_bar(application, eye, controls, ui::overlay_theme(runtime), hand);
    if (!bar)
        return;
    const auto &colors = runtime.theme().colors;
    kinetra::overlay::draw_rectangle(runtime, bar->bounds.corner, bar->bounds.size, colors.surface);
    kinetra::overlay::draw_outline(runtime, bar->bounds.corner, bar->bounds.size, 1, colors.border);
    const auto here = zoom_level_at(eye.camera().pixels_per_unit);
    for (std::size_t level = 0; level < bar->cells.size(); ++level)
        draw_cell(runtime, bar->cells[level], zoom_level_label(zoom_levels[level]), text,
                  zoom_levels[level] == here);
}

void explain_zoom_bar(ui::Frame &frame, const Application &application, const kinetra::SceneCamera &eye,
                      const HandControls *controls, const HandMenu *hand) {
    const auto bar = zoom_bar(application, eye, controls, frame.theme(), hand);
    if (!bar)
        return;
    frame.explain(bar->bounds, "evo.zoom.bar");
    for (std::size_t level = 0; level < bar->cells.size(); ++level)
        frame.explain(bar->cells[level], cards[level]);
}

}
