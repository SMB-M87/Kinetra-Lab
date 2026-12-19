#pragma once
#include "i4sim/simulation/simulation.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace i4sim::test {
enum class Invariant {
    overlap,
    motion,
    conservation,
};
inline constexpr std::array<Invariant, 3> invariants{Invariant::overlap, Invariant::motion,
                                                     Invariant::conservation};
std::string_view invariant_name(Invariant invariant);

inline constexpr double limit_tolerance = 1e-5;

class InvariantChecker {
  public:
    InvariantChecker(const MotionSettings &expected, kinetra::Vec2 floor);

    void observe(const Simulation &simulation);

    std::uint64_t violations(Invariant invariant) const { return counts_[std::size_t(invariant)]; }
    std::uint64_t violations() const;
    std::optional<std::uint64_t> first_tick() const { return first_tick_; }
    const std::string &first_violation() const { return first_; }

  private:
    void violate(Invariant invariant, std::uint64_t tick, std::uint64_t count, const std::string &what);
    void check_overlap(const Simulation &simulation);
    void check_motion(const Simulation &simulation);
    void check_conservation(const Simulation &simulation);

    bool safety_stop_;
    float speed_, acceleration_;
    double top_speed_, top_acceleration_;
    kinetra::Vec2 floor_;
    std::array<std::uint64_t, invariants.size()> counts_{};
    std::optional<std::uint64_t> first_tick_;
    std::string first_;
    std::uint64_t contact_ticks_{};
    std::uint64_t opened_{};
    std::vector<std::pair<std::uint64_t, std::size_t>> open_;
    std::vector<bool> queued_;
};
}
