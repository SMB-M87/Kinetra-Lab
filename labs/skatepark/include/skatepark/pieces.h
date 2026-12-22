#pragma once

#include "skatepark/park.h"

#include <kinetra/simulation/quaternion.h>
#include <kinetra/simulation/solid3.h>
#include <kinetra/simulation/solid_scene.h>

#include <optional>
#include <string>
#include <vector>

namespace skatepark {

inline constexpr float ground_depth = 0.3f, ground_spread = 0.03f;
inline constexpr float coping_radius = 0.03f, coping_rise = 0.009f;
inline constexpr float post_spacing = 2;

struct PartSolid {
    kinetra::Solid solid;
    Surface surface;
};

kinetra::Pose pose(const Part &part);
std::vector<PartSolid> solids(const Part &part);
std::optional<std::string> build_problem(const Part &part);

struct ParkScene {
    kinetra::SolidScene scene;
    std::vector<std::vector<kinetra::SolidHandle>> parts;
};

ParkScene park_scene(const Park &park);

}
