#pragma once

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <cstddef>
#include <vector>

namespace demo {

struct Pose {
    kinetra::Vec2 position;
    float angle{};
};

class TickSnapshots {
  public:
    void take_before(const kinetra::World &world);
    void take_after(const kinetra::World &world);
    void restart(const kinetra::World &world);

    Pose presented(const kinetra::World &world, kinetra::BodyHandle body, float blend) const;

  private:
    struct Taken {
        kinetra::BodyHandle body;
        Pose pose;
    };
    std::vector<Taken> before_, after_;
    static std::vector<Taken> poses(const kinetra::World &world);
};

}
