#pragma once
// How the paths of a run's movers look, for the bench columns of Optimization 5 (#247,
// https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-paths-smoothing#acceptance):
// turning per length, peak curvature and path length per leg. A lab's bench adapter feeds it
// every mover's tick and every completed leg; it changes nothing it observes.
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace kinetra_lab::testing {
/// The path shape of every mover of one run. Deterministic: angles come from kinetra::atan2,
/// lengths from kinetra::length, and every sum is a double in the order of the calls.
class PathMeasure {
  public:
    /// One tick of one mover: its velocity before and after the tick, its displacement in the
    /// tick, and a tenth of its top speed in the velocity's units. The tick counts when both
    /// velocities exceed `slowest` and the mover moved: it adds the absolute change of the
    /// velocity's heading, in radians, to the turning, the displacement's length to the
    /// distance, and their quotient to the curvature samples.
    void tick(kinetra::Vec2 velocity_before, kinetra::Vec2 velocity, kinetra::Vec2 moved, float slowest) {
        const float distance = kinetra::length(moved);
        if (!(kinetra::length(velocity_before) > slowest) || !(kinetra::length(velocity) > slowest) ||
            !(distance > 0))
            return;
        // The signed angle from the heading before to the heading after, in [-pi, pi].
        const float turn = std::abs(kinetra::atan2(kinetra::cross(velocity_before, velocity),
                                                   kinetra::dot(velocity_before, velocity)));
        turning_ += double(turn);
        distance_ += double(distance);
        curvatures_.push_back(turn / distance);
    }

    /// A completed leg: the distance the mover travelled on it and the straight line from its
    /// start to its end. A leg whose straight line is zero (a slot the mover never left) adds
    /// nothing.
    void leg(double travelled, double straight) {
        if (!(straight > 0))
            return;
        leg_travelled_ += travelled;
        leg_straight_ += straight;
        ++legs_;
    }

    /// Radians of heading change per unit travelled, over the counted ticks; zero without one.
    double turning_per_length() const { return distance_ > 0 ? turning_ / distance_ : 0; }
    /// The 95th percentile of the counted ticks' heading change per unit travelled, by nearest
    /// rank; zero without a counted tick.
    double peak_curvature() const {
        if (curvatures_.empty())
            return 0;
        auto sorted = curvatures_;
        const std::size_t rank = (sorted.size() * 95 + 99) / 100;
        std::nth_element(sorted.begin(), sorted.begin() + std::ptrdiff_t(rank - 1), sorted.end());
        return double(sorted[rank - 1]);
    }
    /// The distance travelled on the completed legs over their straight lines, one or more on
    /// a leg that ends where it aimed; zero without a measured leg.
    double path_length_ratio() const { return leg_straight_ > 0 ? leg_travelled_ / leg_straight_ : 0; }
    /// Completed legs with a straight line above zero.
    std::uint64_t legs() const { return legs_; }

  private:
    double turning_{}, distance_{};
    double leg_travelled_{}, leg_straight_{};
    std::uint64_t legs_{};
    std::vector<float> curvatures_;
};
} // namespace kinetra_lab::testing
