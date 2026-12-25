#pragma once
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/production.h"

#include <kinetra/simulation/avoidance.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/right_of_way.h>
#include <kinetra/simulation/spatial_grid.h>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
class Planning;

struct MotionTick {
    Goals &goals;
    Production &production;
    const Planning *planning{};

    bool routes_prepared{};
    const kinetra::RightOfWay *right_of_way{};
    std::span<const std::optional<Vec2>> clearing{};

    std::span<const kinetra::Body> snapshot{};
    std::span<const kinetra::Aabb> boxes{};
    const kinetra::SpatialGrid *index{};
    float guarantee_reach{};

    bool holds_right_of_way(std::size_t mover) const { return right_of_way && right_of_way->granted(mover); }
};

struct Surroundings {
    std::vector<kinetra::ValidBody> neighbors;
    std::vector<std::size_t> neighbor_ids;
    std::vector<Vec2> neighbor_goals;
    std::vector<kinetra::AvoidanceAgent> agents;
    std::vector<kinetra::Segment> edges;
    std::vector<std::size_t> border_ids;
    float reach{}, border_limit{};
};

struct MoverStep {
    MotionTick &tick;
    std::size_t mover;

    const Surroundings *around{};
    Vec2 target{};
    bool arrival{};
    bool controlled{};
    bool infeasible{};
    bool safety_stopped{};
};
}
