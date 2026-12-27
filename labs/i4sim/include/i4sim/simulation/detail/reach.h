#pragma once
#include "i4sim/simulation/model.h"

#include <kinetra/simulation/weighted_grid.h>

#include <cstddef>
#include <deque>
#include <vector>

namespace i4sim::detail {
class FloorPlan;

std::vector<int> open_cells_around(const kinetra::WeightedGrid &grid, Vec2 point, float rounding, int beyond);

class CellRegions {
  public:
    CellRegions(const kinetra::WeightedGrid &grid, Vec2 half_extents);

    Vec2 half_extents() const { return half_extents_; }
    int region_from(const kinetra::WeightedGrid &grid, int cell);
    int region(int cell) const { return regions_[std::size_t(cell)]; }

  private:
    Vec2 half_extents_;
    std::vector<int> regions_;
    int count_{};
};

class FloorRegions {
  public:
    CellRegions &of(const kinetra::WeightedGrid &grid, Vec2 half_extents);

  private:
    std::deque<CellRegions> sizes_;
};

class PlacesInReach {
  public:
    PlacesInReach(const FloorPlan &floor, FloorRegions &regions, Vec2 from, Vec2 half_extents);

    bool may_reach_center(int cell) const;
    bool may_reach(Vec2 place) const;

  private:
    const FloorPlan &floor_;
    const CellRegions &cells_;
    Vec2 from_;
    std::vector<int> regions_;
};
}
