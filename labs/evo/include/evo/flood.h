#pragma once

#include <kinetra/simulation/distance_field.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/weighted_grid.h>

#include <cstdint>
#include <functional>

namespace evo {

struct Flood {
    kinetra::Vec2 center;
    float radius{};
    std::uint64_t ticks_left{};

    bool covers(kinetra::Vec2 point, float margin = 0) const {
        return kinetra::distance(point, center) < radius + margin;
    }
    kinetra::Aabb box(float margin = 0) const {
        const kinetra::Vec2 reach{radius + margin, radius + margin};
        return {center - reach, center + reach};
    }
};

class WayOut {
  public:
    using Land = std::function<bool(kinetra::Vec2 point, float radius)>;

    WayOut(const Flood &flood, float body, const Land &land);

    static float body_class(float radius);
    float body() const { return body_; }
    kinetra::Vec2 direction(kinetra::Vec2 position) const;

  private:
    kinetra::Vec2 center_, origin_;
    float radius_{}, body_{}, cell_{};
    kinetra::WeightedGrid grid_;
    kinetra::DistanceField field_;
};

}
