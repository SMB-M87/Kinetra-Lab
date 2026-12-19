#pragma once

#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/engine.h>

#include <span>

namespace kinetra_lab {

inline constexpr float route_line_pixels = 2.5f;

template <typename ToWorld>
void draw_route(kinetra::Runtime &runtime, kinetra::Vec2 start, std::span<const kinetra::Vec2> route,
                kinetra::Color color, ToWorld to_world) {
    kinetra::draw_debug_route(runtime, start, route, route_line_pixels, color, to_world);
}

}
