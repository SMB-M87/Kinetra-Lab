#include "dotio/presentation/hunter_view.h"

#include "dotio/presentation/feedback.h"
#include "dotio/presentation/ghost_view.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/font.h>
#include <kinetra/runtime/renderer.h>

#include <algorithm>
#include <cstdio>

namespace dotio {

namespace {
constexpr float mark_turn = 2.26f;
constexpr float time_scale = 0.75f, time_below = 2.35f;

std::string seconds_text(double seconds) {
    char text[16];
    std::snprintf(text, sizeof text, "%.0f S", seconds);
    return text;
}

WarningLine centered(std::string text, kinetra::Vec2 center, float width, float scale) {
    const kinetra::Vec2 size = kinetra::Vec2{width, kinetra::font::cap_height} * scale;
    return {std::move(text), {center - size / 2, size}, scale};
}
}

std::array<kinetra::Vec2, 3> HunterWarning::corners() const {
    const auto tip = mark.direction * mark_size;
    return {mark.place + tip, mark.place + kinetra::rotated(tip, mark_turn),
            mark.place + kinetra::rotated(tip, -mark_turn)};
}

std::optional<HunterWarning> hunter_warning(Application &application, const kinetra::ui::Theme &theme,
                                            const kinetra::Camera2D &camera, const TextWidth &text_width,
                                            bool inspecting,
                                            const kinetra::ui::TouchControls<Action> *controls,
                                            const HudPlaces &places, kinetra::SceneView view,
                                            const Feedback *feedback) {
    const auto &world = application.simulation();
    const auto &call = world.hunts().call();
    if (!call || world.round_over())
        return std::nullopt;
    const kinetra::Vec2 viewport = camera.viewport;
    const float scale = std::min({2.f, viewport.x / 270, viewport.y / 240});
    const float inset = hunter_mark_inset * scale;
    const kinetra::SceneCamera eye{camera, view};
    const auto from = kinetra::at_height(to_world(world.place_of(call->from)), 0);
    const auto pixel = eye.screen(from);
    const auto mark = kinetra::edge_mark_toward(viewport, {inset, inset},
                                                pixel ? *pixel - viewport / 2 : eye.screen_direction(from));
    if (!mark)
        return std::nullopt;
    HunterWarning warning{.mark = *mark, .mark_size = hunter_mark_size * scale, .lines = {}};
    if (feedback && feedback->pop().started())
        return warning;
    const float width = text_width(hunter_text);
    const auto title = moment_text_layout(application, theme, camera, width, inspecting, controls, places,
                                          view, hunter_text_style);
    auto time = seconds_text(std::max(call->arrives - world.survival_seconds(), 0.0));
    const float time_width = text_width(time);
    warning.lines = {
        centered(std::string(hunter_text), title.center, width, title.scale),
        centered(std::move(time),
                 title.center + kinetra::Vec2{0, time_below * kinetra::font::cap_height * title.scale},
                 time_width, time_scale * title.scale)};
    return warning;
}

void draw_hunter_warning(kinetra::Runtime &runtime, const HunterWarning &warning) {
    std::array<kinetra::Vec2, 3> corners;
    std::ranges::transform(warning.corners(), corners.begin(),
                           [&](kinetra::Vec2 pixel) { return runtime.camera.screen_to_world(pixel); });
    runtime.renderer().polygon(corners, state_color::hunt);
    if (!warning.lines)
        return;
    const std::array colors{hunter_text_color, runtime.theme().colors.bright};
    for (std::size_t i = 0; i < colors.size(); ++i) {
        const auto &line = (*warning.lines)[i];
        kinetra::draw_text(runtime, line.text, line.area.corner, line.scale, colors[i],
                           {.outline = state_color::floor, .outline_width = ghost_outline});
    }
}

void explain_hunter_warning(kinetra::ui::Frame &frame, const HunterWarning &warning) {
    const kinetra::Vec2 reach{warning.mark_size, warning.mark_size};
    frame.explain({warning.mark.place - reach, reach * 2}, "dotio.hud.hunter");
    if (!warning.lines)
        return;
    for (const auto &line : *warning.lines)
        frame.explain(line.area, "dotio.hud.hunter");
}

}
