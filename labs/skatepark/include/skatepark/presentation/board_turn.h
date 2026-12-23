#pragma once

#include "skatepark/presentation/skateboard.h"
#include "skatepark/tricks.h"

#include <kinetra/simulation/quaternion.h>
#include <kinetra/simulation/solid_scene.h>

namespace skatepark {

inline constexpr float far_above_ground = 1;

float clearance_under(const kinetra::SolidScene &scene, const kinetra::Pose &board);

class BoardTurn {
  public:
    void put() { *this = {}; }
    void ticked(const TrickState &tricks, float clearance = far_above_ground);

    SeenBoard shown(SeenBoard board, float share) const;

  private:
    kinetra::Pose pose(float clearance) const;
    kinetra::Pose pressed(float share) const;

    TrickState trick_{};
    float turned_{};
    kinetra::Pose before_{}, now_{};
};

}
