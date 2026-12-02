#pragma once
// The steps that move one mover once its steering chose an acceleration: what was one
// integrate() function, in its order. SAFETY STOP (safety_stop.h) runs between Accelerate
// and Advance. Each step is stateless; private to the i4sim library.
#include "i4sim/simulation/detail/motion_tick.h"

namespace i4sim::detail {
/// The mover takes the acceleration its steering chose: its new velocity, limited to the top
/// speed.
struct Accelerate {
    void run(MoverStep &step) const;
};

/// The mover moves by its velocity, with what its float position could not hold of earlier
/// moves (`RouteProgress::carry`), and the distance it travelled is added to the mover's and
/// to its product's.
struct Advance {
    void run(MoverStep &step) const;
};

/// What the move brought: route progress resets the mover's count of steps without progress
/// once its remaining route shrank by a progress step, and a mover with a product counts a
/// transport tick.
struct TrackProgress {
    void run(MoverStep &step) const;
};

/// The end of a trip: a make-way mover that braked to a standstill under a control stops
/// where it is, and a mover on its own route that is at its destination and slow snaps to it
/// and becomes idle, when the snap touches nothing.
struct Arrive {
    void run(MoverStep &step) const;
};
} // namespace i4sim::detail
