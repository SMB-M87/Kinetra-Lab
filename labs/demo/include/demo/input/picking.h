#pragma once

#include "demo/simulation.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/view/scene_camera.h>

#include <cstddef>
#include <optional>

namespace demo {

namespace solid_height {
inline constexpr float fixed = 0.9f, loose = 1, agent = 1.05f, player = 1.1f;
}

float height_of(const kinetra::Body &body, bool is_player);

inline constexpr float farthest_floor = 1000;

kinetra::Aabb visible_floor(const kinetra::SceneCamera &eye);

std::optional<std::size_t> picked_agent(const Simulation &simulation, const kinetra::SceneCamera &eye,
                                        kinetra::Vec2 pixel);

}
