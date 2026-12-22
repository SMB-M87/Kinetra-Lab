#pragma once

#include "skatepark/presentation/skateboard.h"
#include "skatepark/tricks.h"

#include <kinetra/simulation/quaternion.h>

namespace skatepark {

class BoardTurn {
  public:
    void put() { *this = {}; }
    void ticked(const TrickState &tricks);

    SeenBoard shown(SeenBoard board, float share) const;

  private:
    kinetra::Pose pose() const;

    TrickState trick_{};
    float turned_{};
    kinetra::Pose before_{}, now_{};
};

}
