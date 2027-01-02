#pragma once
#include "i4sim/simulation/simulation.h"

#include <cstddef>
#include <cstdint>

namespace i4sim::test {
struct PolicyWork {
    std::uint64_t junction_stops{}, corridor_stops{}, corridor_retreats{}, passing{}, right_of_way{},
        yields{}, route_recoveries{};

    void observe(const Simulation &simulation) {
        const auto &fleet = simulation.fleet();
        for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
            const auto &at_work = fleet.movers[i].coordination;
            junction_stops += at_work.junction_waiting || at_work.exit_waiting;
            corridor_stops += at_work.corridor_waiting;
            corridor_retreats += at_work.corridor_retreating;
            passing += at_work.passing;
            right_of_way += at_work.right_of_way;
            yields += fleet.yields_to_cycle(i);
        }
        const std::uint64_t recoveries = fleet.timers.route_recoveries;
        route_recoveries += recoveries > recoveries_seen_ ? recoveries - recoveries_seen_ : 0;
        recoveries_seen_ = recoveries;
    }

  private:
    std::uint64_t recoveries_seen_{};
};
}
