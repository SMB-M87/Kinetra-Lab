#include "dotio/presentation/hud_grips.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/ui/placement.h>

#include <algorithm>

namespace dotio {

namespace {

namespace ui = kinetra::ui;
using kinetra::Vec2;

constexpr std::string_view opacity_glyph = "%";

} // namespace

HudGripLayout hud_grip_layout(Application &application, const ui::Theme &theme, Vec2 viewport,
                              bool inspecting, const ui::TouchControls<Action> *controls,
                              const HudPlaces &places) {
    HudGripLayout layout;
    layout.scale = kinetra::DebugMenu::scale(viewport);
    // GripArea takes panel pixels; the HUD's margin is in logical pixels, where today's map
    // stands, so a drop beside today's place snaps back onto it.
    layout.area = {hud_area(viewport), hud_bounds(viewport), kinetra::hud::margin / layout.scale, 12};
    const auto map = map_layout(application, theme, viewport, inspecting, places);
    if (map.corner && !map.minimized)
        layout.map = *map.corner;
    if (!map.large)
        layout.bars = hud_layout(
                          application, viewport, [](std::string_view text) { return hud_text_width(text); },
                          controls, places)
                          .bars_group;
    return layout;
}

ui::Rect bars_opacity_rect(ui::Rect grip) {
    return {grip.corner + Vec2{0, grip.size.y}, grip.size};
}

HudPress press_hud(Application &application, const ui::Theme &theme, const kinetra::Input &input,
                   Vec2 viewport, bool inspecting, const ui::TouchControls<Action> *controls, HudGrips &grips,
                   HudPlaces &places) {
    HudPress press;
    const auto layout = hud_grip_layout(application, theme, viewport, inspecting, controls, places);
    ui::Frame frame(input, theme, layout.scale, grips.frame);
    // Where the pointer of `state`'s drag is this frame: its finger while one drags, else the
    // mouse; none once that finger is gone.
    const auto pointer = [&input](const ui::GripState &state) -> std::optional<Vec2> {
        if (!state.finger)
            return input.mouse;
        for (const auto &finger : input.fingers)
            if (finger.id == *state.finger)
                return finger.position;
        return std::nullopt;
    };
    // A grip whose element hides lets go of its drag without a drop.
    const auto run = [&](const std::optional<ui::Rect> &element, ui::GripState &state,
                         HudGrips::Travel &travel, HudPlace &place,
                         std::string_view card) -> std::optional<ui::Rect> {
        if (!element) {
            state = {};
            return std::nullopt;
        }
        const bool was_dragging = state.dragging;
        // Read before the grip: a release forgets the drag's finger.
        const auto at = pointer(state);
        const auto drag = ui::grip(frame, state, *element, layout.area, card);
        press.taken = press.taken || drag.held;
        // A finger that drags, or went down on the grip, is the HUD's until it lifts.
        if (state.finger)
            press.fingers.push_back(*state.finger);
        for (const auto &finger : input.fingers)
            if (finger.down && drag.grip.contains(finger.start))
                press.fingers.push_back(finger.id);
        if (drag.held && !was_dragging)
            travel = {state.grab + element->corner, 0};
        else if (was_dragging && at)
            travel.farthest = std::max(travel.farthest, kinetra::length(*at - travel.from));
        // A press that never left the dead zone (a click or a tap on the grip) drops nothing,
        // also where the kit snapped the element, so it never saves an automatic place.
        if (drag.released && travel.farthest >= grip_dead_zone && drag.element != *element) {
            place.placement = ui::placement_of(drag.element, layout.area.area, layout.scale);
            press.changed = true;
        }
        return drag.grip;
    };
    run(layout.map, grips.map, grips.map_travel, places.map, map_grip_card);
    if (const auto grip = run(layout.bars, grips.bars, grips.bars_travel, places.bars, bars_grip_card)) {
        const auto button = bars_opacity_rect(*grip);
        for (const auto &finger : input.fingers)
            if (finger.down && button.contains(finger.start))
                press.fingers.push_back(finger.id);
        if (ui::button(frame, button, opacity_glyph, bars_opacity_card)) {
            places.bars.opacity = next_hud_opacity(places.bars.opacity);
            press.changed = true;
            press.taken = true;
        }
    }
    return press;
}

HudPlaces shown_places(const HudGrips &grips, const HudPlaces &places, Vec2 viewport) {
    HudPlaces shown = places;
    const float scale = kinetra::DebugMenu::scale(viewport);
    const auto area = hud_area(viewport);
    if (grips.map.dragging)
        shown.map.placement = ui::placement_of(grips.map.dragged, area, scale);
    if (grips.bars.dragging)
        shown.bars.placement = ui::placement_of(grips.bars.dragged, area, scale);
    return shown;
}

void draw_hud_grips(kinetra::Runtime &runtime, Application &application, bool inspecting,
                    const ui::TouchControls<Action> *controls, const HudPlaces &places) {
    const auto viewport = runtime.camera.viewport;
    const auto layout = hud_grip_layout(application, runtime.theme(), viewport, inspecting, controls, places);
    const kinetra::Input none{};
    ui::FrameState state;
    ui::Frame frame(none, runtime.theme(), layout.scale, state, &runtime);
    // A grip without a drag of its own draws where its element is; the session's drag is
    // already in `places`.
    if (layout.map) {
        ui::GripState idle;
        ui::grip(frame, idle, *layout.map, layout.area, map_grip_card);
    }
    if (layout.bars) {
        ui::GripState idle;
        const auto drag = ui::grip(frame, idle, *layout.bars, layout.area, bars_grip_card);
        ui::button(frame, bars_opacity_rect(drag.grip), opacity_glyph, bars_opacity_card);
    }
}

void explain_hud_grips(ui::Frame &frame, Application &application, Vec2 viewport, bool inspecting,
                       const ui::TouchControls<Action> *controls, const HudPlaces &places) {
    const auto layout = hud_grip_layout(application, frame.theme(), viewport, inspecting, controls, places);
    // Measured at the HUD's scale, as press_hud() and draw_hud_grips() lay the grips out.
    const kinetra::Input none{};
    ui::FrameState state;
    const ui::Frame measure(none, frame.theme(), layout.scale, state);
    if (layout.map)
        frame.explain(ui::grip_rect(measure, *layout.map, layout.area.area), map_grip_card);
    if (layout.bars) {
        const auto grip = ui::grip_rect(measure, *layout.bars, layout.area.area);
        frame.explain(grip, bars_grip_card);
        frame.explain(bars_opacity_rect(grip), bars_opacity_card);
    }
}

} // namespace dotio
