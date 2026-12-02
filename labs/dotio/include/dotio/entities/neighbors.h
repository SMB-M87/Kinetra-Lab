#pragma once

#include "dotio/ai/tracker.h"
#include "dotio/entities/enemy.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/spatial_grid.h>

#include <cstddef>
#include <vector>

namespace dotio {
/// The broad phase of enemy separation: a kinetra::SpatialGrid over the bodies of the
/// simulated enemies, which are the active enemies that are not frozen.
///
/// Simulation::update_enemies() indexes them once before it moves them, and reports every
/// move through moved(). A query widens its area by the farthest an indexed enemy has moved
/// since, so it finds every indexed enemy whose body overlaps the area where it stands now,
/// without indexing again after each move. The result is pool slots in ascending order, the
/// order in which separation pushes an enemy out of its neighbors; it does not depend on the
/// cell size or on when the index was rebuilt. Borrowed: the pool it indexed must outlive it.
class Neighbors {
  public:
    /// Edge of a cell of the grid, in legacy pixels: an enemy's diameter, the size
    /// SpatialGrid asks for.
    static constexpr float cell_size = 40;

    /// Indexes the simulated enemies of `enemies` where they stand now; one with a nonfinite
    /// position is left out.
    void index(Tracker<Enemy> &enemies);
    /// Records that `enemy` moved. Nothing for an enemy outside the index. Once an indexed
    /// enemy stands more than a cell from where it was indexed, the index is rebuilt where
    /// the indexed enemies stand, so the widening of a query stays below a cell.
    void moved(const Enemy &enemy);
    /// Pool slots, ascending and unique, of the indexed enemies whose body may overlap
    /// `area`: a superset of those that overlap it now. Touching counts. Empty for a
    /// nonfinite area. The result stays valid until the next query or index().
    const std::vector<std::size_t> &query(kinetra::Aabb area);

  private:
    void rebuild();

    kinetra::SpatialGrid grid_{cell_size};
    /// The pool of the last index() and its size.
    Enemy *pool_{};
    std::size_t capacity_{};
    /// The pool slot of each indexed body, ascending, where it stood when indexed, and its box.
    std::vector<std::size_t> slots_;
    std::vector<kinetra::Vec2> positions_;
    std::vector<kinetra::Aabb> boxes_;
    /// For each pool slot its entry in slots_, or npos when it is not indexed.
    std::vector<std::size_t> entries_;
    /// The farthest an indexed enemy has moved from where it was indexed, on either axis.
    float drift_{};
    std::vector<std::size_t> found_, result_;
};
} // namespace dotio
