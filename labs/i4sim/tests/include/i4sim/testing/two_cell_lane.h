#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/simulation.h"

#include <doctest/doctest.h>

namespace i4sim::test {
inline Simulation swapping_in_a_two_cell_lane(const MotionSettings &motion) {
    const kinetra::Vec2 west{100, 100}, east{300, 100}, half = mover_spec(Model::apm4220).dimension / 2;
    Blueprint floor;
    floor.name = "a lane of two cells";
    floor.dimension = {400, 200};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.movers = {{"west", Model::apm4220, west - half}, {"east", Model::apm4220, east - half}};
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(motion);
    REQUIRE(simulation.move_to(0, east));
    REQUIRE(simulation.move_to(1, west));
    simulation.run();
    return simulation;
}
}
