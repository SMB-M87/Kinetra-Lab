#include "demo/world/tuning.h"

#include <cmath>
#include <initializer_list>
#include <stdexcept>

namespace demo {
void validate(const Tuning &tuning) {
    const MotionTuning &motion = tuning.motion;
    const WanderTuning &wander = tuning.wander;
    for (const float value : {motion.max_speed, motion.max_acceleration, motion.response_time, motion.horizon,
                              wander.range, wander.reach})
        if (!std::isfinite(value) || value <= 0)
            throw std::invalid_argument("Demo tuning: speed, acceleration, response time, horizon, home "
                                        "range and wander reach must be finite and positive");
    for (const float value : {motion.lookahead, motion.clearance, motion.separation_radius,
                              motion.separation_weight, motion.passing_bias, wander.jitter})
        if (!std::isfinite(value) || value < 0)
            throw std::invalid_argument("Demo tuning: lookahead, clearance, separation, passing bias and "
                                        "wander jitter must be finite and not negative");
    if (wander.mode != WanderMode::steering && wander.mode != WanderMode::route)
        throw std::invalid_argument("Demo tuning: unknown wander mode");
    if (int(tuning.paths.smoothing) < int(kinetra::PathSmoothing::none) ||
        int(tuning.paths.smoothing) > int(kinetra::PathSmoothing::fillet))
        throw std::invalid_argument("Demo tuning: unknown path smoothing");
    if (tuning.paths.flow_field_agents < 2 || !std::isfinite(tuning.paths.flow_field_radius) ||
        tuning.paths.flow_field_radius < 0 || !std::isfinite(tuning.paths.flow_field_walk) ||
        tuning.paths.flow_field_walk <= 0)
        throw std::invalid_argument("Demo tuning: a flow field needs at least two agents, a finite radius of "
                                    "zero or more and a finite walk above zero");
}
}
