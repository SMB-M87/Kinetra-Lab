#pragma once

#include "skatepark/park.h"

#include <kinetra/simulation/quaternion.h>
#include <kinetra/simulation/solid3.h>

#include <vector>

namespace skatepark {

struct Tree {
    kinetra::Vec3 foot;
    float height, crown;
    bool slender;
    int ring;

    float trunk() const { return height * trunk_share; }
    float trunk_radius() const { return height * thickness; }

    static constexpr float trunk_share = 0.42f, thickness = 0.022f;
};

struct House {
    kinetra::Pose pose;
    kinetra::Vec3 half;
};

struct Surroundings {
    std::vector<Tree> trees;
    std::vector<House> houses;
};

Surroundings surroundings(const Park &park);
std::vector<kinetra::Solid> solids(const Surroundings &around);

}
