#pragma once

#include <kinetra/runtime/engine.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/ui/layout.h>

namespace evo {

inline kinetra::Color scaled(kinetra::Color color, float share) {
    return {color.r * share, color.g * share, color.b * share, color.a};
}

inline void screen_line(kinetra::Runtime &runtime, kinetra::Vec2 from, kinetra::Vec2 to, float width,
                        kinetra::Color color) {
    const auto &camera = runtime.camera;
    runtime.renderer().line(camera.screen_to_world(from), camera.screen_to_world(to),
                            width / camera.pixels_per_unit, color);
}

inline kinetra::ui::Rect rect_of(kinetra::Aabb box) {
    return {box.min, box.max - box.min};
}

}
