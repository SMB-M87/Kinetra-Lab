#pragma once

#include "dotio/ai/tracker.h"
#include "dotio/entities/enemy.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/spatial_grid.h>

#include <cstddef>
#include <vector>

namespace dotio {
class Neighbors {
  public:
    static constexpr float cell_size = 40;

    void index(Tracker<Enemy> &enemies);
    void moved(const Enemy &enemy);
    const std::vector<std::size_t> &query(kinetra::Aabb area);

  private:
    void rebuild();

    kinetra::SpatialGrid grid_{cell_size};
    Enemy *pool_{};
    std::size_t capacity_{};
    std::vector<std::size_t> slots_;
    std::vector<kinetra::Vec2> positions_;
    std::vector<kinetra::Aabb> boxes_;
    std::vector<std::size_t> entries_;
    float drift_{};
    std::vector<std::size_t> found_, result_;
};
}
