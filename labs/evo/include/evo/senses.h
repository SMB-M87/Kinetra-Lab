#pragma once

#include "evo/brain.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/math.h>

#include <cstdint>
#include <optional>
#include <span>

namespace evo {

struct Neighbor {
    kinetra::Vec2 position;
    float radius{};
    bool hunter{};
    float call{};
    std::optional<std::uint32_t> id{};
    kinetra::Vec2 velocity{};
    bool kin{};
    bool close{};
};

struct Sensor {
    kinetra::Vec2 position, velocity;
    kinetra::Vec2 facing{1, 0};
    float radius{0.5f};
    float max_speed{1};
    float hunger{};
    std::optional<kinetra::Vec2> attractor;
};

struct SenseRange {
    float radii{12}, hearing_radii{24};
};

kinetra::Vec2 facing(kinetra::Vec2 velocity, float max_speed, kinetra::Vec2 previous);

kinetra::Vec2 to_body(kinetra::Vec2 world, kinetra::Vec2 facing);
kinetra::Vec2 to_world(kinetra::Vec2 body, kinetra::Vec2 facing);

std::size_t sector_of(kinetra::Vec2 direction);

Senses sense(const Sensor &sensor, std::span<const Neighbor> neighbors,
             std::span<const kinetra::ConvexShape> obstacles, SenseRange range = {},
             std::optional<std::uint32_t> *heard_from = nullptr, Objects *objects = nullptr,
             std::span<const kinetra::Vec2> fires = {});

}
