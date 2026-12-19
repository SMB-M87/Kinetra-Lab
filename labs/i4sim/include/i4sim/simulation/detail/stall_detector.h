#pragma once
#include "i4sim/simulation/detail/event_log.h"
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/per_tick_settings.h"

#include <kinetra/simulation/stall_detector.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace i4sim::detail {
kinetra::StallObservation stall_observation(const PerTickSettings &motion);

class StallDetector {
  public:
    explicit StallDetector(std::size_t movers) : movers_(movers) {}
    void observe(const Fleet &fleet, const PerTickSettings &motion, std::uint64_t tick, EventLog &log);
    std::optional<StallDetails> details(std::size_t mover) const;

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t movers);

  private:
    std::size_t movers_;
    kinetra::StallDetector detector_;
    std::vector<kinetra::StallProgress> progress_;
    std::vector<kinetra::StallMover> observed_;
};
}
