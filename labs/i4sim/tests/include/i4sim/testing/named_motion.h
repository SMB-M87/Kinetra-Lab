#pragma once
#include "i4sim/simulation/model.h"

namespace i4sim::test {
inline MotionSettings with_planner_off(MotionSettings motion = {}) {
    motion.profile = SteeringProfile::reciprocal;
    motion.path_planning = motion.heatmap = false;
    motion.parking_traffic = motion.make_way = motion.departure_check = true;
    motion.numerics.route_ties_by_travel = true;
    motion.geometry.guaranteed_avoidance = true;
    motion.planning = {.wait_for_graph = true,
                       .detour_clearance = true,
                       .assignment = WorkAssignment::together,
                       .reservations = false,
                       .demand_parking = true};
    return motion;
}

inline MotionSettings with_plain_reciprocal(MotionSettings motion = {}) {
    motion.profile = SteeringProfile::reciprocal;
    motion.path_planning = motion.heatmap = true;
    motion.parking_traffic = motion.make_way = motion.departure_check = false;
    motion.numerics.route_ties_by_travel = false;
    motion.geometry.guaranteed_avoidance = false;
    motion.planning = {.wait_for_graph = false,
                       .detour_clearance = false,
                       .assignment = WorkAssignment::nearest,
                       .reservations = false,
                       .demand_parking = false};
    return motion;
}

inline MotionSettings with_original(MotionSettings motion = {}) {
    motion.profile = SteeringProfile::original;
    motion.path_planning = motion.heatmap = true;
    motion.parking_traffic = motion.make_way = motion.departure_check = false;
    motion.numerics.route_ties_by_travel = false;
    motion.geometry.guaranteed_avoidance = false;
    motion.planning = {.wait_for_graph = false,
                       .detour_clearance = false,
                       .assignment = WorkAssignment::nearest,
                       .reservations = false,
                       .demand_parking = false};
    return motion;
}

inline MotionSettings with_reservations_off(MotionSettings motion = {}) {
    motion.planning.reservations = false;
    return motion;
}

inline MotionSettings with_ties_by_index(MotionSettings motion = {}) {
    motion.numerics.route_ties_by_travel = false;
    return motion;
}
}
