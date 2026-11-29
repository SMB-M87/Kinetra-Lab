#pragma once

#include "kinetra_lab/route.h"

#include <kinetra/runtime/debug_view.h>
#include <kinetra/runtime/engine.h>

#include <array>
#include <cstddef>
#include <span>

/// The part of a body's own debug line or arrow that a Lab application draws over that body.
/// Needs the runtime, so only presentations include it.
///
/// Lines and arrows that start at a body (its vectors, i4sim's forces) are drawn under every
/// moving body, as the routes are (route.h), so none hides a neighbor. Right after a body, its
/// own line is drawn again up to the body's edge, so a line shorter than the body still shows
/// and it stays visible whose line it is; the bodies drawn later cover it again.
namespace kinetra_lab {

/// Draws the polyline from `start` through `route` in `color`, route_line_pixels wide on screen
/// at every zoom: a route of a PATHS layer. `to_world` maps a point of the application's own
/// space (Dotio's legacy pixels, i4sim's factory with y down) to the runtime's world;
/// std::identity when they are the same.
template <typename ToWorld>
void draw_route(kinetra::Runtime &runtime, kinetra::Vec2 start, std::span<const kinetra::Vec2> route,
                kinetra::Color color, ToWorld to_world) {
    const float width = route_line_pixels / runtime.camera.pixels_per_unit;
    for (const auto waypoint : route) {
        runtime.line(to_world(start), to_world(waypoint), width, color);
        start = waypoint;
    }
}

/// Draws the part of `line` (a line `width` world units wide from `line[0]` to `line[1]`) that
/// lies within `radius` of its start, edges included.
inline void draw_line_start(kinetra::Runtime &runtime, std::array<kinetra::Vec2, 2> line, float width,
                            float radius, kinetra::Color color) {
    const std::array<kinetra::Vec2, 1> end{line[1]};
    const auto points = route_start(line[0], end, radius - width / 2);
    for (std::size_t i = 1; i < points.size(); ++i)
        runtime.line(points[i - 1], points[i], width, color);
}

/// Draws the part of the arrow in `style` (kinetra::vector_arrow, as draw_debug_vector draws it,
/// or kinetra::force_arrow, as draw_debug_force does) for `position` and `vector` that lies
/// within `radius` of `position`: the whole arrow when it ends inside, otherwise its shaft up to
/// the edge.
inline void draw_vector_start(kinetra::Runtime &runtime, kinetra::Vec2 position, kinetra::Vec2 vector,
                              float radius, kinetra::Color color,
                              const kinetra::ArrowStyle &style = kinetra::vector_arrow) {
    const auto arrow = kinetra::debug_arrow(position, vector, runtime.camera.pixels_per_unit, style);
    if (!arrow)
        return;
    if (arrow->length() <= radius - arrow->width / 2) {
        kinetra::draw_debug_arrow(runtime, *arrow, color);
        return;
    }
    draw_line_start(runtime, {arrow->start, arrow->tip}, arrow->width, radius, color);
}

} // namespace kinetra_lab
