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
class SnapshotBodies {
  public:
    void run(MotionTick &tick);

  private:
    std::vector<kinetra::Body> bodies_;
    std::vector<kinetra::Aabb> boxes_;
    std::optional<kinetra::SpatialGrid> index_;
    float index_cell_{};
    kinetra::BoundsCache boxes_of_;
};

class NeighborQuery {
  public:
    void begin_tick(std::size_t movers);
    void run(MoverStep &step);
    std::span<const Surroundings> surroundings() const { return around_; }

  private:
    std::vector<Surroundings> around_;
    std::vector<std::size_t> ids_;
    std::vector<kinetra::WideQuery> borders_;
    std::vector<kinetra::ValidBody> valid_;
    std::vector<std::uint64_t> valid_in_;
    std::uint64_t tick_{};
};
}
