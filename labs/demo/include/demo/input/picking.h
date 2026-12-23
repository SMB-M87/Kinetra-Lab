#pragma once

#include "demo/simulation.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/view/scene_camera.h>

#include <optional>

namespace demo {

namespace solid_height {
inline constexpr float fixed = 0.9f, loose = 1, agent = 1.05f, player = 1.1f;
}

float height_of(const kinetra::Body &body, bool is_player);

inline constexpr float farthest_floor = 1000;

kinetra::Aabb visible_floor(const kinetra::SceneCamera &eye);

struct Pointed {
    std::optional<kinetra::BodyHandle> body;
    kinetra::Vec2 at;
};

Pointed pointed_at(const Simulation &simulation, const kinetra::SceneCamera &eye, kinetra::Vec2 pixel);

}
