#pragma once
#include "i4sim/simulation/detail/event_log.h"
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/motion_tick.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/right_of_way.h>
#include <kinetra/simulation/stall_detector.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace i4sim::detail {
/// RIGHT OF WAY in the factory, the first system of a motion tick: it tells Kinetra's
/// `RightOfWay` what each mover is in the factory, logs the rights of way it grants and ends,
/// and decides how the neighbor of a head-on holder clears the holder's leg.
///
/// It decides from the state the last tick left, before any route preparation of this tick,
/// and hands the tick its grants and clearing directions (`MotionTick::right_of_way`,
/// `MotionTick::clearing`); the systems after it apply them. The grants stay from tick to
/// tick, so a copy of the adapter carries them along.
class RightOfWayAdapter {
  public:
    /// Grants and ends rights of way, with an event for each, and finds the clearing
    /// directions; with RIGHT OF WAY off, or under a profile that ignores it, ends them all.
    void run(MotionTick &tick);
    /// Ends every right of way at once, with an event per holder; for turning RIGHT OF WAY off
    /// or choosing a profile that ignores it.
    void end(Fleet &fleet, std::uint64_t tick, EventLog &log);

    /// What changes while it runs, as lines of state text (kinetra/simulation/state_text.h), and
    /// back into one built from the same blueprint and settings (Simulation::store()).
    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t movers);

  private:
    /// Which pushed-back movers the others do not count on to make room.
    kinetra::RightOfWay right_of_way_;
    /// Whether right_of_way_ may hold a grant: it has stepped since it was last cleared. With
    /// RIGHT OF WAY off, as by default, it never does, and the tick skips asking per mover.
    bool stepped_{};
    /// Per mover, the direction in which it clears the leg of a head-on holder that RIGHT OF
    /// WAY names it for, decided at the start of the tick; empty when it yields to none.
    std::vector<std::optional<kinetra::Vec2>> clearing_;
    /// The movers as RIGHT OF WAY sees them, refilled every tick.
    std::vector<kinetra::StallMover> movers_;
};
} // namespace i4sim::detail
