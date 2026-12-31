#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/showcase.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace i4sim::test {
inline MotionSettings planned_motion() {
    MotionSettings motion;
    motion.heatmap = false;
    motion.parking_traffic = motion.make_way = motion.departure_check = true;
    motion.geometry.guaranteed_avoidance = true;
    motion.planning = {.wait_for_graph = true,
                       .detour_clearance = true,
                       .assignment = WorkAssignment::together,
                       .reservations = true,
                       .demand_parking = true};
    return motion;
}

inline Simulation planned_run(std::string_view floor, std::uint32_t seed = 42) {
    Simulation simulation(load_blueprint(blueprint_directory() / (std::string(floor) + ".json")), seed);
    simulation.configure_motion(planned_motion());
    simulation.run();
    return simulation;
}

inline Simulation busy_planned_run(std::string_view floor = "3840x2400", std::size_t sent_movers = 12) {
    auto simulation = planned_run(floor);
    simulation.set_workload(false);
    const auto &grid = simulation.floor_plan().grid();
    int cell = 0;
    for (std::size_t mover = 0; mover < sent_movers; ++mover)
        do
            cell = (cell + 37) % (grid.width() * grid.height());
        while (!simulation.move_to(mover, grid.center(cell)));
    return simulation;
}
}
