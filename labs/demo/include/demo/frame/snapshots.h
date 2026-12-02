#pragma once
// The poses of the world's bodies around the last fixed tick, which drawing blends between,
// as Dotio's dotio/frame/snapshots.h. Presentation only: the simulation never reads them.

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <cstddef>
#include <vector>

namespace demo {

/// Position and angle of a body as drawn, in world units and radians.
struct Pose {
    kinetra::Vec2 position;
    float angle{};
};

/// Every world body's pose before and after the last fixed tick, by body id, so that a frame
/// can draw a body between the two by how much of the next tick has accumulated and motion
/// stays even when frames run different numbers of ticks. Empty until the first snapshot.
/// A value type; it holds no reference to the world it was taken from.
class TickSnapshots {
  public:
    /// Records every body of `world` as it stands before the tick that will be drawn.
    void take_before(const kinetra::World &world);
    /// Records every body of `world` as it stands after the tick that will be drawn.
    void take_after(const kinetra::World &world);
    /// Starts both snapshots from `world` as it stands, so the next frames blend from the
    /// current state: after a pause, snapshots from before it would draw the first running
    /// frames behind the state shown while paused.
    void restart(const kinetra::World &world);

    /// Pose of body `id` of `world` for drawing: between its poses before and after the last
    /// tick by `blend` (the share of the next tick, in [0, 1]). A body that changed since that
    /// tick (a teleport, streaming that renumbered the bodies) or that a snapshot lacks shows
    /// its exact state. Throws std::out_of_range for an id `world` does not have.
    Pose presented(const kinetra::World &world, std::size_t id, float blend) const;

  private:
    std::vector<Pose> before_, after_;
};

} // namespace demo
