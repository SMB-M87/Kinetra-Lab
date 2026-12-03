#pragma once
#include "i4sim/simulation/detail/motion_tick.h"

#include <cstdint>
#include <vector>

namespace i4sim::detail {
/// SAFETY STOP, a step of a mover's move in a motion tick: after the mover took its new
/// velocity and before it moves, it cuts the move short where that would bring the mover
/// closer than a small gap to a neighbor, where that one stands now, or across a border.
///
/// The mover brakes at once, harder than its force allows, and may slide along what it
/// stopped short of. `MotionSettings::safety_stop` is its switch: with the setting off the
/// step does nothing and says so (`MoverStep::safety_stopped` stays false). It keeps the
/// counters of the run and, per mover, when it last stopped it, so a stop that goes on over
/// consecutive ticks counts once.
class SafetyStop {
  public:
    /// Cuts mover `step.mover`'s move of this tick, its velocity and the leftover of its
    /// earlier moves, to the part it can travel without touching; counts a cut of more than
    /// `PerTickSettings::negligible_cut` and logs a `safety_stop` event when a stop starts.
    void run(MoverStep &step);

    /// Stops that started, over the whole run: a mover stopped in consecutive ticks counts
    /// once; each stop is a tick in which steering would have let it touch.
    std::uint64_t stops() const { return stops_; }
    /// Ticks summed over every mover that the safety stop shortened.
    std::uint64_t stop_ticks() const { return stop_ticks_; }

  private:
    std::uint64_t stops_{}, stop_ticks_{};
    /// Per mover, the last tick in which the safety stop shortened its move, plus one; zero
    /// before the first.
    std::vector<std::uint64_t> stopped_until_;
};
} // namespace i4sim::detail
