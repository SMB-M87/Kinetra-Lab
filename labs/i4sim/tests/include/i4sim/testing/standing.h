#pragma once
#include "i4sim/simulation/simulation.h"

#include <kinetra/simulation/math.h>

namespace i4sim::test {
inline bool is_on(const Mover &mover, kinetra::Vec2 place) {
    return kinetra::distance(mover.body.position, place) < 1;
}

inline bool stands_on(const Mover &mover, kinetra::Vec2 place) {
    return !mover.moving() && is_on(mover, place);
}
}
