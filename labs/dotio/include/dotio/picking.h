#pragma once

#include "dotio/simulation.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/scene_camera.h>

#include <cstddef>
#include <optional>

namespace dotio {

namespace solid_height {
inline constexpr float wall = 1, crate = 0.9f, enemy = 1.1f, player = 1.2f, between_states = 0.02f,
                       ally = 1.05f, cage = 0.8f, hunter = 1.22f, tallest = hunter;
}

float standing_height(const Enemy &enemy);

inline constexpr float farthest_floor = 1000;

kinetra::Aabb visible_floor(const kinetra::SceneCamera &eye, float tallest = 0);

struct Pointed {
    std::optional<std::size_t> enemy;
    kinetra::Vec2 at;
    kinetra::Vec2 aim;
};

Pointed pointed_at(Simulation &simulation, const kinetra::SceneCamera &eye, kinetra::Vec2 pixel);

}
