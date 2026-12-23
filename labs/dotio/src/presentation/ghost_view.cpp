#include "dotio/presentation/ghost_view.h"

#include "dotio/entities/bolt.h"
#include "dotio/picking.h"
#include "dotio/presentation/end_screen.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/font.h>
#include <kinetra/runtime/scene.h>
#include <kinetra/runtime/solids.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>

namespace dotio {

namespace {
constexpr float trail_opacity = 0.4f, ring_gap = 5;
constexpr float trail_width = 9;
constexpr kinetra::Color ring_color{1, 1, 1, 0.6f};
constexpr kinetra::Color shot_color{1, 0.5f, 0.3f, 0.4f};
constexpr kinetra::SolidHeight shot_rise{solid_height::player / 2 - world_length(Bolt::radius),
                                         2 * world_length(Bolt::radius)};

kinetra::Color faded(kinetra::Color color, float opacity) {
    color.a = opacity;
    return color;
}
}

std::string ghost_label(const Ghost &ghost) {
    return "BEST " + survival_time(ghost.best_seconds());
}

std::string ghost_standing(int kills_ahead) {
    if (kills_ahead == 0)
        return {};
    const int kills = std::abs(kills_ahead);
    return std::to_string(kills) + (kills == 1 ? " KILL " : " KILLS ") +
           (kills_ahead > 0 ? "AHEAD OF" : "BEHIND") + " YOUR BEST";
}

void draw_ghost_trail(kinetra::Runtime &runtime, const Ghost &ghost, kinetra::Vec2 offset) {
    if (!ghost.shown())
        return;
    const float pixels = world_length(trail_width) * runtime.camera.pixels_per_unit;
    kinetra::draw_debug_trail(runtime, ghost.trail(), faded(ghost_color, trail_opacity), pixels,
                              [offset](kinetra::Vec2 point) { return to_world(point - offset); });
}

void draw_ghost_body(kinetra::Runtime &runtime, const Ghost &ghost, kinetra::Vec2 offset) {
    if (!ghost.shown())
        return;
    const auto at = to_world(ghost.position() - offset);
    runtime.solids().circle(at, world_length(ghost.radius()), {0, solid_height::player},
                            faded(ghost_color, ghost_opacity));
    for (const auto &bolt : ghost.bolts())
        runtime.solids().circle(to_world(bolt - offset), world_length(Bolt::radius), shot_rise, shot_color);
}

void draw_ghost_ring(kinetra::Runtime &runtime, const Ghost &ghost, kinetra::Vec2 offset) {
    if (!ghost.shown())
        return;
    const auto on_top = runtime.raised(solid_height::player);
    kinetra::draw_debug_circle(runtime, to_world(ghost.position() - offset),
                               world_length(ghost.radius() + ring_gap), ring_color);
}

std::optional<GhostText> ghost_label_place(const kinetra::SceneCamera &eye, const Ghost &ghost,
                                           kinetra::Vec2 offset, float text_width) {
    const auto at = kinetra::at_height(to_world(ghost.position() - offset), 0);
    const auto on_screen = eye.screen(at);
    if (!ghost.shown() || !on_screen)
        return std::nullopt;
    const auto &viewport = eye.camera().viewport;
    const float scale = std::min({1.5f, viewport.x / 270, viewport.y / 240});
    const float above = world_length(2 * ghost.radius()) * eye.pixels_per_unit(at);
    const float width = text_width * scale;
    return GhostText{
        {*on_screen - kinetra::Vec2{width / 2, above}, {width, kinetra::font::cap_height * scale}}, scale};
}

void draw_ghost_label(kinetra::Runtime &runtime, const Ghost &ghost, kinetra::Vec2 offset,
                      kinetra::SceneView view) {
    const auto text = ghost_label(ghost);
    if (const auto place = ghost_label_place(kinetra::SceneCamera{runtime.camera, view}, ghost, offset,
                                             kinetra::drawn_text_width(runtime, text)))
        kinetra::draw_text(runtime, text, place->area.corner, place->scale, ghost_text_color,
                           {.outline = state_color::floor, .outline_width = ghost_outline});
}

void explain_ghost(kinetra::ui::Frame &frame, const Ghost &ghost, kinetra::Vec2 offset) {
    if (!ghost.shown())
        return;
    constexpr std::size_t stride = 10;
    const auto trail = ghost.trail().points();
    for (std::size_t from = 0; from + 1 < trail.size(); from += stride) {
        const std::array core{to_world(trail[from] - offset),
                              to_world(trail[std::min(from + stride, trail.size() - 1)] - offset)};
        frame.explain_world(core, world_length(trail_width / 2), "dotio.object.best_run_trail");
    }
    for (const auto &bolt : ghost.bolts()) {
        const std::array core{to_world(bolt - offset)};
        frame.explain_world(core, world_length(Bolt::radius), shot_rise, "dotio.object.best_run_shot");
    }
    const std::array core{to_world(ghost.position() - offset)};
    frame.explain_world(core, world_length(ghost.radius() + ring_gap), {0, solid_height::player},
                        "dotio.object.best_run");
}

}
