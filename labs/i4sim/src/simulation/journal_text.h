#pragma once
// The words of i4sim's journal (Simulation::store()): exact numbers as text
// (kinetra/simulation/exact_text.h), and the line of a motion setting. Private to the simulation's sources.

#include "i4sim/simulation/model.h"

#include <kinetra/simulation/exact_text.h>

#include <string>

namespace i4sim::detail {

using kinetra::double_of;
using kinetra::double_text;
using kinetra::flag_of;
using kinetra::flag_text;
using kinetra::float_of;
using kinetra::float_text;
using kinetra::number_of;
using kinetra::point_text;

/// The journal line of `motion`: `motion` and every field of MotionSettings, in declaration
/// order. A new field of MotionSettings, NumericsSettings or GeometrySettings joins it and
/// motion_of(), and the journal's version goes up.
inline std::string motion_line(const MotionSettings &motion) {
    const auto flag = flag_text;
    return "motion " + std::to_string(int(motion.profile)) + flag(motion.path_planning) +
           flag(motion.heatmap) + flag(motion.route_recovery) + flag(motion.parking_traffic) +
           flag(motion.junction_traffic) + flag(motion.corridor_traffic) + flag(motion.predictive_passing) +
           ' ' + double_text(motion.speed) + ' ' + double_text(motion.acceleration_limit) + ' ' +
           double_text(motion.horizon) + ' ' + std::to_string(motion.steps_per_second) +
           flag(motion.make_way) + flag(motion.departure_check) + flag(motion.right_of_way) +
           flag(motion.safety_stop) + flag(motion.geometry.exact_predicates) +
           flag(motion.geometry.guaranteed_avoidance) + ' ' +
           std::to_string(int(motion.geometry.guarantee_mutation));
}

} // namespace i4sim::detail
