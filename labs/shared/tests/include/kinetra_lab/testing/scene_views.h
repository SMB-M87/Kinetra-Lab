#pragma once

#include <kinetra/simulation/math3.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/theme.h>
#include <kinetra/view/view_mode.h>
#include <kinetra/view/view_switch.h>

#include <array>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace kinetra_lab::testing {

struct NamedView {
    std::string_view name;
    kinetra::SceneView view;
};

inline constexpr std::array scene_views{NamedView{"2D", {}}, NamedView{"2.5D", kinetra::angled_view},
                                        NamedView{"3D", kinetra::perspective_view}};
inline constexpr std::array tilted_views{scene_views[1], scene_views[2]};

inline std::vector<kinetra::SceneView> views_on_the_way(int every_frames = 6) {
    std::vector<kinetra::SceneView> passed;
    for (const auto from : kinetra::view_modes)
        for (const auto to : kinetra::view_modes) {
            if (from == to)
                continue;
            kinetra::ViewSwitch tipping{from};
            tipping.follow(to);
            for (int frame = 0; !tipping.settled(); ++frame) {
                tipping.advance(1.0 / 60, kinetra::ui::Motion{});
                if (frame % every_frames == 0 && !tipping.settled())
                    passed.push_back(tipping.view());
            }
        }
    return passed;
}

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
