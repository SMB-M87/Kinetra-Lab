#pragma once
#include "i4sim/simulation/detail/event_log.h"
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/predictive_passing.h"
#include "i4sim/simulation/detail/traffic.h"
#include "i4sim/simulation/model.h"

#include <cstdint>
#include <vector>

namespace i4sim::detail {
struct Goals {
    const FloorPlan &floor;
    Fleet &fleet;
    Traffic &traffic;
    PredictivePassing &passing;
    EventLog &log;
    const PerTickSettings &motion;
    std::uint64_t tick;

    void set(Mover &mover, Vec2 destination);
    void set(Mover &mover, Vec2 destination, std::vector<Vec2> route);
    void resume(Mover &mover, Vec2 destination);

    bool reaches(const Mover &mover, Vec2 destination) const;
    Vec2 holding_position(const Mover &mover, Vec2 destination) const;

    bool parking_conflict(const Mover &mover, Vec2 position) const;

    void coordinate_parking();

  private:
    Vec2 approach(const Mover &mover, Vec2 destination) const;
    std::vector<Vec2> route_over_own_cell(const Mover &mover, Vec2 destination) const;
};
}
