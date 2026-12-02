#pragma once
#include "i4sim/simulation/detail/motion_tick.h"

#include <kinetra/simulation/broad_phase.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/spatial_grid.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
/// The snapshot of a motion tick, a system of the tick: every mover's body before any mover
/// moves, its bounds, and a spatial index over those bounds.
///
/// Every mover steers against this one snapshot, so what a mover steers around does not
/// depend on mover order. In it a held or standing mover is a fixed body without velocity,
/// and a mover that holds the right of way is a fixed body too: the others stop counting on
/// it to make room. It keeps its storage from tick to tick, so a tick allocates no snapshot,
/// bounds or index, and hands the tick views of it (`MotionTick::snapshot`, `boxes`, `index`).
class SnapshotBodies {
  public:
    /// Takes the snapshot of the fleet as it stands and hands it to the tick.
    void run(MotionTick &tick);

  private:
    std::vector<kinetra::Body> bodies_;
    std::vector<kinetra::Aabb> boxes_;
    /// The index over `boxes_`, made for the floor's cell size.
    std::optional<kinetra::SpatialGrid> index_;
    float index_cell_{};
    /// The movers' bounds before they move, by mover index.
    kinetra::BoundsCache boxes_of_;
};

/// The neighbor query, the first step of a mover's move: what the mover steers around, from
/// the tick's snapshot and the floor's borders.
///
/// It takes the movers of the snapshot in a square around the mover, each validated once a
/// tick, the same movers as avoidance agents under Reciprocal, and the borders within reach
/// followed by the mover's stop lines. Each mover has its own lists, which its next step
/// replaces: it keeps their storage, the valid bodies and each mover's border candidates from
/// tick to tick, so a tick allocates no lists per mover, and the lists of the last tick stay
/// for MoverSteering::refill().
class NeighborQuery {
  public:
    /// Starts a tick over a fleet of `movers`: the valid bodies of the last tick stay, each
    /// to be assigned again when this tick first reads it. Call it once before the first
    /// mover of a tick.
    void begin_tick(std::size_t movers);
    /// Finds mover `step.mover`'s surroundings and hands them to its step (`MoverStep::around`).
    void run(MoverStep &step);
    /// What each mover steered around in the last tick it moved, by mover index; for a mover
    /// that did not move in the last tick, an older tick's or nothing.
    std::span<const Surroundings> surroundings() const { return around_; }

  private:
    /// Per mover, its surroundings.
    std::vector<Surroundings> around_;
    /// The buffer of the spatial queries.
    std::vector<std::size_t> ids_;
    /// Per mover, the candidates of its steering borders: the floor's border index asked over a
    /// square `border_slack_mm` wider than the mover's area.
    std::vector<kinetra::WideQuery> borders_;
    /// The snapshot's bodies as valid bodies, kept from tick to tick: each is assigned once in
    /// a tick, when it first becomes a neighbor, with assign_valid(), which checks only what
    /// changed since the tick it was last read in. `valid_in_` holds the tick of that
    /// assignment, counted by `tick_` from one, so a new mover's zero matches none.
    std::vector<kinetra::ValidBody> valid_;
    std::vector<std::uint64_t> valid_in_;
    std::uint64_t tick_{};
};
} // namespace i4sim::detail
