#pragma once

#include <kinetra/simulation/math.h>
#include <kinetra/view/trail.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace dotio {
class Simulation;

/// The trails of the AIDS layer: where each aided enemy was drawn in the last few simulated
/// seconds, by its pool slot and lifetime, in legacy pixels with the window's offset, so
/// streaming does not move them.
class AidTrails {
  public:
    /// Trails that keep `seconds` of simulated time.
    explicit AidTrails(double seconds) : seconds_(seconds) {}
    /// Adds where every active, aided enemy of `simulation` is drawn at simulated `time` to its
    /// trail, keeping the trail of the same slot and lifetime, and forgets every other trail;
    /// with `shown` false it forgets them all. The drawn point blends `before` and `after`,
    /// the positions of moving_positions() around the last tick, by `interpolation` when the
    /// enemy still stands where `after` has it.
    void update(bool shown, Simulation &simulation, double time,
                const std::vector<std::optional<kinetra::Vec2>> &before,
                const std::vector<std::optional<kinetra::Vec2>> &after, double interpolation);
    /// The trail of pool slot `slot`, or null.
    const kinetra::Trail *find(std::size_t slot) const;

  private:
    struct Kept {
        std::size_t slot;
        std::uint64_t generation;
        kinetra::Trail trail;
    };
    double seconds_;
    std::vector<Kept> trails_;
};
} // namespace dotio
