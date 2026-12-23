#pragma once
#include "i4sim/simulation/detail/event_log.h"
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/model.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/passing_coordinator.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace i4sim::detail {
class PredictivePassing {
  public:
    static bool enabled(const MotionSettings &settings);
    std::size_t pairs() const { return coordinator_.size(); }
    std::optional<Vec2> target(std::size_t mover) const;
    std::optional<PassingDetails> details(std::size_t mover) const;
    void cancel(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion, std::size_t mover,
                std::uint64_t tick, EventLog &log);
    void disable(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion, std::uint64_t tick,
                 EventLog &log);
    void coordinate(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion, std::uint64_t tick,
                    EventLog &log);
    void carry_over(const PredictivePassing &before);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    kinetra::PassingCoordinator coordinator_;

    static void apply(std::span<const kinetra::PassingEvent> events, PassingEnd cancelled,
                      const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion, std::uint64_t tick,
                      EventLog &log);
};
}
