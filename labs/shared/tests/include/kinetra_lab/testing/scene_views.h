#pragma once

#include <kinetra/simulation/math3.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>

#include <array>
#include <stdexcept>
#include <string_view>

namespace kinetra_lab::testing {

struct NamedView {
    std::string_view name;
    kinetra::SceneView view;
};

inline constexpr std::array scene_views{NamedView{"2D", {}}, NamedView{"2.5D", kinetra::angled_view},
                                        NamedView{"3D", kinetra::perspective_view}};
inline constexpr std::array tilted_views{scene_views[1], scene_views[2]};

inline kinetra::Vec2 pixel_at(const kinetra::Camera2D &camera, kinetra::SceneView view, kinetra::Vec2 world,
                              float height = 0) {
    const auto pixel = kinetra::SceneCamera{camera, view}.screen(kinetra::at_height(world, height));
    if (!pixel)
        throw std::runtime_error("The point lies behind the eye");
    return *pixel;
}

inline bool in_window(const kinetra::Camera2D &camera, kinetra::Vec2 pixel) {
    return pixel.x >= 0 && pixel.y >= 0 && pixel.x < camera.viewport.x && pixel.y < camera.viewport.y;
}

}
