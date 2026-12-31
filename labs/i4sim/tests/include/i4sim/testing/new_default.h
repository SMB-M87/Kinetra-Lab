#pragma once
#include "i4sim/simulation/simulation.h"

namespace i4sim::test {
inline MotionSettings new_default() {
    MotionSettings motion;
    motion.profile = SteeringProfile::reciprocal;
    motion.heatmap = false;
    motion.parking_traffic = motion.make_way = motion.departure_check = true;
    motion.numerics.route_ties_by_travel = true;
    motion.geometry.guaranteed_avoidance = true;
    motion.planning = {.wait_for_graph = true,
                       .detour_clearance = true,
                       .assignment = WorkAssignment::together,
                       .reservations = true,
                       .demand_parking = true};
    return motion;
}
}
