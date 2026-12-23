#pragma once

#include "demo/world/motion_aids.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/view/trail.h>

#include <cstddef>
#include <functional>
#include <vector>

namespace demo {
class Simulation;

class AidTrails {
  public:
    explicit AidTrails(double seconds) : seconds_(seconds) {}

    void update(kinetra::AidedBodies aids, const Simulation &simulation, double time,
                const std::function<kinetra::Vec2(kinetra::BodyHandle)> &drawn);
    const kinetra::Trail *find(kinetra::BodyHandle body) const;

  private:
    struct Kept {
        kinetra::BodyHandle body{};
        kinetra::Trail trail;
    };
    double seconds_;
    std::vector<Kept> trails_;
};

}
