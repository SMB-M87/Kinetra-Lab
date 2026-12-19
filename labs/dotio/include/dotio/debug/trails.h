#pragma once

#include <kinetra/simulation/math.h>
#include <kinetra/view/trail.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace dotio {
class Simulation;

class AidTrails {
  public:
    explicit AidTrails(double seconds) : seconds_(seconds) {}
    void update(bool shown, Simulation &simulation, double time,
                const std::vector<std::optional<kinetra::Vec2>> &before,
                const std::vector<std::optional<kinetra::Vec2>> &after, double interpolation);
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
}
