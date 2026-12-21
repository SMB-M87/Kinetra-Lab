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
class RightOfWayAdapter {
  public:
    void run(MotionTick &tick);
    void end(Fleet &fleet, std::uint64_t tick, EventLog &log);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t movers);

  private:
    kinetra::RightOfWay right_of_way_;
    bool stepped_{};
    std::vector<std::optional<kinetra::Vec2>> clearing_;
    std::vector<kinetra::StallMover> movers_;
};
}
