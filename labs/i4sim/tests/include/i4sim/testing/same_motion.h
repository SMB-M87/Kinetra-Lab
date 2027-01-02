#pragma once
#include "i4sim/simulation/model.h"

#include <doctest/doctest.h>

namespace i4sim::test {
inline void check_same_motion(const MotionSettings &a, const MotionSettings &b) {
    CHECK(a.profile == b.profile);
    CHECK(a.path_planning == b.path_planning);
    CHECK(bool(a.heatmap) == bool(b.heatmap));
    CHECK(a.route_recovery == b.route_recovery);
    CHECK(bool(a.parking_traffic) == bool(b.parking_traffic));
    CHECK(a.junction_traffic == b.junction_traffic);
    CHECK(a.corridor_traffic == b.corridor_traffic);
    CHECK(a.predictive_passing == b.predictive_passing);
    CHECK(a.speed == b.speed);
    CHECK(a.acceleration_limit == b.acceleration_limit);
    CHECK(a.horizon == b.horizon);
    CHECK(a.steps_per_second == b.steps_per_second);
    CHECK(bool(a.make_way) == bool(b.make_way));
    CHECK(bool(a.departure_check) == bool(b.departure_check));
    CHECK(a.right_of_way == b.right_of_way);
    CHECK(a.numerics.route_ties_by_travel == b.numerics.route_ties_by_travel);
    CHECK(a.geometry.exact_predicates == b.geometry.exact_predicates);
    CHECK(a.geometry.guaranteed_avoidance == b.geometry.guaranteed_avoidance);
    CHECK(a.geometry.guarantee_mutation == b.geometry.guarantee_mutation);
    CHECK(a.planning.wait_for_graph == b.planning.wait_for_graph);
    CHECK(a.planning.detour_clearance == b.planning.detour_clearance);
    CHECK(WorkAssignment(a.planning.assignment) == WorkAssignment(b.planning.assignment));
    CHECK(a.planning.reservations == b.planning.reservations);
    CHECK(a.planning.demand_parking == b.planning.demand_parking);
    CHECK(a.planning.reservation_mutation == b.planning.reservation_mutation);
}
}
