#include "evo/presentation/hand_menu_view.h"

#include "evo/presentation/lab_view.h"
#include "evo/presentation/newcomer_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/zoom_bar.h"
#include "world_drawing.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/scene.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace evo {
namespace {
namespace ui = kinetra::ui;
using kinetra::Color;
using kinetra::Runtime;
using kinetra::Vec2;
using ui::Rect;
using ui::TextRole;

constexpr float edge = 6, line_height = 24, least_width = 184, mark = 7, inset = 7, charge_gap = 3;
constexpr float dot = 2, dot_step = 7, least_clear = 28, window_slack = 1, clear_share = 0.2f,
                sentence_step = 13, least_ring = 7;

HandMenuRoom room_of(const Application &application, const kinetra::SceneCamera &eye,
                     const HandControls &controls, const ui::Theme &theme) {
    const auto viewport = eye.camera().viewport;
    const float top = clock_bottom(application, viewport) + edge;
    HandMenuRoom room{{{edge, top}, {viewport.x - 2 * edge, viewport.y - edge - top}},
                      panel_places(application, eye, &controls, theme)};
    if (const auto lines = newcomer_panel(application, eye, &controls, theme))
        room.taken.push_back(lines->bounds);
    if (application.whole_brain()) {
        const auto brain = brain_panel(viewport, brain_lowered(application, viewport));
        for (const auto &button : {brain.name_button, brain.camera_button})
            room.taken.push_back({button.min, button.max - button.min});
    }
    return room;
}

void draw_charges(Runtime &runtime, const Application &application, HandTool tool, Rect line, float scale,
                  Color color) {
    const auto &charges = application.charges();
    const float size = mark * scale, step = size + charge_gap * scale;
    const float left =
        line.right() - inset * scale - static_cast<float>(HandCharges::full) * step + charge_gap * scale;
    for (int charge = 0; charge < HandCharges::full; ++charge) {
        const auto at = kinetra::overlay::snapped(
            Vec2{left + static_cast<float>(charge) * step, line.center().y - size / 2});
        kinetra::overlay::draw_outline(runtime, at, {size, size}, 1, color);
        const float full = charge < charges.left(tool)    ? 1
                           : charge == charges.left(tool) ? charges.filled(tool)
                                                          : 0;
        if (full > 0)
            kinetra::overlay::draw_rectangle(runtime, at + Vec2{0, size * (1 - full)}, {size, size * full},
                                             color);
    }
}

void draw_line(Runtime &runtime, const Application &application, HandTool tool, Rect line, float scale,
               bool lit, bool ready) {
    const auto &theme = ui::overlay_theme(runtime);
    const auto own = hand_tool_color(theme, tool);
    auto style = ui::control_frame(theme, false);
    if (lit)
        style.fill = style.border = ready ? own : theme.colors.border;
    ui::draw_frame(runtime, line, style, scale);
    const bool filled = lit && ready;
    const Color sign = filled ? theme.colors.surface : ready ? own : theme.colors.dim;
    const Color words = filled ? theme.colors.surface : ready ? theme.colors.bright : theme.colors.dim;
    const float size = mark * scale, left = line.left() + inset * scale;
    kinetra::overlay::draw_rectangle(
        runtime, kinetra::overlay::snapped(Vec2{left, line.center().y - size / 2}), {size, size}, sign);
    ui::draw_text(
        runtime, theme, TextRole::heading, hand_tool_label(tool),
        kinetra::overlay::snapped({left + size + inset * scale,
                                   line.center().y - ui::text_height(theme, TextRole::heading) * scale / 2}),
        scale, words);
    if (play_tool(tool))
        draw_charges(runtime, application, tool, line, scale, sign);
}

void draw_tie(Runtime &runtime, Rect box, Vec2 anchor, float scale, Color color) {
    const Vec2 from{std::clamp(anchor.x, box.left(), box.right()),
                    std::clamp(anchor.y, box.top(), box.bottom())};
    const float far = kinetra::distance(from, anchor);
    const Vec2 size{dot * scale, dot * scale};
    for (float along = dot_step * scale; along < far; along += dot_step * scale)
        kinetra::overlay::draw_rectangle(
            runtime, kinetra::overlay::snapped(kinetra::lerp(from, anchor, along / far) - size / 2), size,
            color);
    kinetra::overlay::draw_rectangle(runtime, kinetra::overlay::snapped(anchor - size), size * 2, color);
}

void draw_pack(Runtime &runtime, const Application &application, const HandPreview &preview, Color color) {
    const float body = application.world().settings().creature_radius;
    const float spacing = std::min(2.5f * footprint_in_radii::hunter_ring * body,
                                   1.6f * preview.radius / static_cast<float>(preview.pack));
    for (int hunter = 0; hunter < preview.pack; ++hunter) {
        const float across =
            (static_cast<float>(hunter) - static_cast<float>(preview.pack - 1) / 2) * spacing;
        const Vec2 at = preview.center + Vec2{across, 0.45f * preview.radius};
        kinetra::draw_debug_circle(runtime, at, body * footprint_in_radii::hunter_ring, color);
        kinetra::draw_debug_circle(runtime, at, body * footprint_in_radii::hunter_hollow, color);
    }
}
}

Color hand_tool_color(const ui::Theme &theme, HandTool tool) {
    switch (tool) {
    case HandTool::food:
        break;
    case HandTool::wood:
        return wood_color;
    case HandTool::fire:
        return flame_color;
    case HandTool::stone:
        return cobble_color;
    case HandTool::flood:
        return flood_color;
    case HandTool::drought:
        return drought_color;
    case HandTool::hunters:
        return theme.colors.danger;
    case HandTool::move:
        return theme.colors.accent;
    }
    return food_color;
}

std::string_view hand_tool_card(HandTool tool, bool offered) {
    switch (tool) {
    case HandTool::food:
        break;
    case HandTool::wood:
        return "evo.hand.wood";
    case HandTool::fire:
        return "evo.hand.fire";
    case HandTool::stone:
        return "evo.hand.stone";
    case HandTool::flood:
        return "evo.hand.flood";
    case HandTool::drought:
        return "evo.hand.drought";
    case HandTool::hunters:
        return offered ? "evo.hand.hunters" : "evo.hand.hunters_absent";
    case HandTool::move:
        return "evo.hand.move";
    }
    return "evo.hand.food";
}

float hand_menu_room(Vec2 viewport) {
    return least_width * kinetra::DebugMenu::scale(viewport) + 2 * edge;
}

std::string hand_menu_title(const Application &application, const HandThing &thing) {
    const auto &world = application.world();
    if (thing.target == HandTarget::camp) {
        const auto camp = std::ranges::find(world.camps(), thing.place, &Camp::center);
        return camp == world.camps().end() ? "CAMP"
                                           : "CAMP OF " + capitals(feed_origin(application, camp->tribe));
    }
    if (thing.target == HandTarget::creature) {
        const auto creature = std::ranges::find(world.creatures(), thing.creature, &Creature::id);
        if (creature != world.creatures().end())
            return creature_title(application, *creature);
    }
    return "GROUND";
}

std::optional<Vec2> hand_menu_anchor(const Application &application, const kinetra::SceneCamera &eye,
                                     const HandMenu &menu) {
    const auto place = place_of(application, menu.thing());
    if (!place)
        return std::nullopt;
    if (menu.thing().target == HandTarget::creature)
        return spot_in_window(application, eye, menu.thing().creature);
    const bool of_camp = menu.thing().target == HandTarget::camp;
    return eye.screen(kinetra::at_height(of_camp ? menu.clicked() : *place, 0));
}

bool place_hand_menu(const Application &application, const kinetra::SceneCamera &eye,
                     const HandControls &controls, const ui::Theme &theme, float density,
                     const std::optional<Rect> &above, HandMenu &menu) {
    const auto viewport = eye.camera().viewport;
    menu.offer(application.lab());
    auto anchor = hand_menu_anchor(application, eye, menu);
    if (anchor && !ui::inset(Rect{{}, viewport}, -window_slack).contains(*anchor))
        anchor.reset();
    if (!anchor && menu.lifted() && place_of(application, menu.thing()))
        anchor = menu.anchor();
    if (!anchor)
        return false;
    HandMenuSize size;
    size.scale = kinetra::DebugMenu::scale(viewport);
    size.lines = menu.tools().size();
    size.line = std::max(line_height * size.scale,
                         controls.shown() ? ui::touch_minimum(kinetra::Device::touch, density) : 0.f);
    const float title =
        ui::text_width(theme, TextRole::body, hand_menu_title(application, menu.thing())) + 2 * inset;
    size.width = std::min(std::max(least_width, title) * size.scale, viewport.x - 2 * edge);
    const auto &rules = application.world().settings();
    const float reach = menu.thing().target == HandTarget::camp ? rules.camp_radius : rules.hand_radius;
    const float most = std::max(least_clear, clear_share * std::min(viewport.x, viewport.y));
    const float clear = std::clamp(reach * eye.camera().pixels_per_unit, least_clear, most);
    auto room = room_of(application, eye, controls, theme);
    if (above)
        room.taken.push_back(*above);
    if (const auto bar = zoom_bar(application, eye, &controls, theme)) {
        const Vec2 whole{size.width, size.height()};
        auto beside_bar = room;
        beside_bar.taken.push_back(bar->bounds);
        if (beside_bar.free({hand_menu_corner(whole, *anchor, clear, beside_bar), whole}))
            room = std::move(beside_bar);
    }
    menu.place(size, *anchor, clear, std::move(room));
    return true;
}

std::optional<HandTool> hand_menu_line(const HandMenu &menu, Vec2 at) {
    const auto layout = menu.layout();
    if (!layout)
        return std::nullopt;
    const auto line =
        std::ranges::find_if(layout->lines, [&](const Rect &each) { return each.contains(at); });
    if (line == layout->lines.end())
        return std::nullopt;
    return menu.tools()[static_cast<std::size_t>(line - layout->lines.begin())];
}

bool on_hand_menu(const HandMenu &menu, Vec2 at) {
    const auto layout = menu.layout();
    return layout && layout->bounds.contains(at);
}

void draw_hand_reach(Runtime &runtime, const Application &application, const kinetra::SceneCamera &eye,
                     const HandMenu &menu) {
    const auto place = place_of(application, menu.thing());
    if (!place)
        return;
    const bool ready = hand_sentence(application, menu, menu.lit()).ready;
    const bool moves = menu.lit() == HandTool::move;
    const auto of_mover = moves ? std::optional{menu.thing().creature} : std::nullopt;
    auto preview = application.hand_preview(menu.lit(), menu.aim().value_or(*place), of_mover);
    if (moves)
        preview.radius = std::max(preview.radius, eye.camera().world_length(least_ring));
    const auto color =
        ready ? hand_tool_color(runtime.theme(), menu.lit()) : ui::overlay_theme(runtime).colors.dim;
    {
        const auto scene = runtime.scene(eye.view());
        if (preview.radius > 0)
            kinetra::draw_debug_circle(runtime, preview.center, preview.radius, color);
        if (preview.pack > 0)
            draw_pack(runtime, application, preview, color);
    }
    const auto layout = menu.layout();
    if (const auto anchor = hand_menu_anchor(application, eye, menu); layout && anchor)
        draw_tie(runtime, layout->bounds, *anchor, menu.size().scale,
                 ui::overlay_theme(runtime).colors.accent);
}

void draw_hand_menu(Runtime &runtime, const Application &application, const HandMenu &menu) {
    const auto layout = menu.layout();
    const auto place = place_of(application, menu.thing());
    if (!layout || !place)
        return;
    const auto &theme = ui::overlay_theme(runtime);
    const float scale = menu.size().scale;
    auto frame = ui::panel_frame(theme);
    frame.border = theme.colors.accent;
    ui::draw_frame(runtime, layout->bounds, frame, scale);
    ui::draw_text(runtime, theme, TextRole::body, hand_menu_title(application, menu.thing()),
                  kinetra::overlay::snapped(layout->title.corner + Vec2{0, 2 * scale}), scale,
                  theme.colors.value);
    for (std::size_t index = 0; index < layout->lines.size(); ++index) {
        const auto tool = menu.tools()[index];
        draw_line(runtime, application, tool, layout->lines[index], scale, tool == menu.lit(),
                  hand_sentence(application, menu, tool).ready);
    }
    const auto sentence = hand_sentence(application, menu, menu.lit());
    Vec2 at = layout->sentence.corner + Vec2{0, 5 * scale};
    for (const auto &row :
         ui::wrap_text(theme, TextRole::body, sentence.text, layout->sentence.size.x / scale)) {
        ui::draw_text(runtime, theme, TextRole::body, row, kinetra::overlay::snapped(at), scale,
                      sentence.ready ? theme.colors.text : theme.colors.warning);
        at.y += sentence_step * scale;
    }
}

void explain_hand_menu(ui::Frame &frame, const Application &application, const HandMenu &menu) {
    const auto layout = menu.layout();
    if (!layout)
        return;
    frame.explain(layout->bounds, "evo.hand.menu");
    for (std::size_t index = 0; index < layout->lines.size(); ++index) {
        const auto tool = menu.tools()[index];
        frame.explain(layout->lines[index], hand_tool_card(tool, application.tool_available(tool)));
    }
}

}
