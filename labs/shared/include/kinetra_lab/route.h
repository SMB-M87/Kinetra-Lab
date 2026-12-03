#pragma once

#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/engine.h>

#include <span>

/// How the Lab applications draw a PATHS layer without hiding the bodies under it. Needs the
/// runtime, so only presentations include it.
///
/// Each application draws every route before its moving bodies, so no route hides a player
/// or an agent, and draws the start of a body's own route, kinetra::polyline_within(), right
/// after that body and before the next one. The start shows whose route it is; a neighbor
/// drawn later covers it again where the two bodies overlap. The same holds for a body's own
/// lines and arrows (kinetra::draw_debug_line_within, kinetra::draw_debug_arrow_within).
namespace kinetra_lab {

/// Width in screen pixels of a route line of a PATHS layer, the same in every Lab
/// application and at every zoom. Divide by the camera's pixels per unit for a world width.
inline constexpr float route_line_pixels = 2.5f;

/// Draws the polyline from `start` through `route` in `color`, route_line_pixels wide on screen
/// at every zoom: a route of a PATHS layer (kinetra::draw_debug_route). `to_world` maps a point
/// of the application's own space (Dotio's legacy pixels, i4sim's factory with y down) to the
/// runtime's world; std::identity when they are the same.
template <typename ToWorld>
void draw_route(kinetra::Runtime &runtime, kinetra::Vec2 start, std::span<const kinetra::Vec2> route,
                kinetra::Color color, ToWorld to_world) {
    kinetra::draw_debug_route(runtime, start, route, route_line_pixels, color, to_world);
}

} // namespace kinetra_lab
