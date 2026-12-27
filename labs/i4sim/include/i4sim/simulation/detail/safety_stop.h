#pragma once
#include "i4sim/simulation/detail/carried_pieces.h"
#include "i4sim/simulation/detail/motion_tick.h"

#include <cstddef>
#include <cstdint>
#include <kinetra/simulation/state_text.h>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
inline constexpr int most_pair_rounds = 16;

class SafetyStop {
  public:
    void run(MoverStep &step);
    void plan(MotionTick &tick, std::span<const MoverStep> steps);

    std::uint64_t stops() const { return stops_; }
    std::uint64_t stop_ticks() const { return stop_ticks_; }
    std::uint64_t cuts() const { return cuts_; }
    std::uint64_t negligible_cuts() const { return negligible_cuts_; }
    std::uint64_t border_stop_ticks() const { return border_stop_ticks_; }
    std::uint64_t infeasible_stop_ticks() const { return infeasible_stop_ticks_; }
    void carry_over(const SafetyStop &before, const CarriedUnits &movers);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    std::uint64_t stops_{}, stop_ticks_{}, cuts_{}, negligible_cuts_{};
    std::uint64_t border_stop_ticks_{}, infeasible_stop_ticks_{};
    std::vector<std::uint64_t> stopped_until_;
    std::vector<Vec2> planned_, next_;
    std::vector<std::optional<std::size_t>> planned_by_;
    std::vector<bool> has_plan_;
    std::vector<std::vector<std::size_t>> pairs_;
    std::vector<std::size_t> changed_;
};
}
