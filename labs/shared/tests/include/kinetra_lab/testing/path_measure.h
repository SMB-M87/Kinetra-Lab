#pragma once
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace kinetra_lab::testing {
class PathMeasure {
  public:
    void tick(kinetra::Vec2 velocity_before, kinetra::Vec2 velocity, kinetra::Vec2 moved, float slowest) {
        const float distance = kinetra::length(moved);
        if (!(kinetra::length(velocity_before) > slowest) || !(kinetra::length(velocity) > slowest) ||
            !(distance > 0))
            return;
        const float turn = std::abs(kinetra::atan2(kinetra::cross(velocity_before, velocity),
                                                   kinetra::dot(velocity_before, velocity)));
        turning_ += double(turn);
        distance_ += double(distance);
        curvatures_.push_back(turn / distance);
    }

    void leg(double travelled, double straight) {
        if (!(straight > 0))
            return;
        leg_travelled_ += travelled;
        leg_straight_ += straight;
        ++legs_;
    }

    double turning_per_length() const { return distance_ > 0 ? turning_ / distance_ : 0; }
    double peak_curvature() const {
        if (curvatures_.empty())
            return 0;
        auto sorted = curvatures_;
        const std::size_t rank = (sorted.size() * 95 + 99) / 100;
        std::nth_element(sorted.begin(), sorted.begin() + std::ptrdiff_t(rank - 1), sorted.end());
        return double(sorted[rank - 1]);
    }
    double path_length_ratio() const { return leg_straight_ > 0 ? leg_travelled_ / leg_straight_ : 0; }
    std::uint64_t legs() const { return legs_; }

  private:
    double turning_{}, distance_{};
    double leg_travelled_{}, leg_straight_{};
    std::uint64_t legs_{};
    std::vector<float> curvatures_;
};
}
