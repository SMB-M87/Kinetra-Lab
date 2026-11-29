#include "i4sim/simulation/detail/step_motion.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace i4sim {
// The conversions run in double and round once to float: 400 / 200, 24,000 / 200² and
// 0.16 * 200 then give the floats 2, 0.6 and 32 that the factory used before the physical
// time step, where float arithmetic would give 31.999999 for the horizon.
float speed_per_step(const MotionSettings &settings) {
    return float(settings.speed / settings.steps_per_second);
}
float force_per_step(const MotionSettings &settings) {
    const double rate = settings.steps_per_second;
    return float(settings.force / (rate * rate));
}
float horizon_steps(const MotionSettings &settings) {
    return float(settings.horizon * settings.steps_per_second);
}
std::uint64_t steps_in(double seconds, const MotionSettings &settings) {
    const double steps = seconds * settings.steps_per_second;
    // llround is undefined past its range; a duration that long never ends in a run anyway.
    if (!(steps < 9e18))
        return std::numeric_limits<std::uint64_t>::max();
    return std::max<std::uint64_t>(1, std::uint64_t(std::llround(steps)));
}
} // namespace i4sim

namespace i4sim::detail {
StepMotion step_motion(const MotionSettings &settings) {
    const auto steps = [&](double seconds) { return steps_in(seconds, settings); };
    const double rate = settings.steps_per_second;
    return {.settings = settings,
            .speed = speed_per_step(settings),
            .force = force_per_step(settings),
            .horizon = horizon_steps(settings),
            .stop_speed = float(stop_speed_mm_s / rate),
            .response_time = float(response_seconds * rate),
            .border_lookahead = float(border_lookahead_seconds * rate),
            .obstruction = steps(obstruction_seconds),
            .replan = steps(replan_seconds),
            .stall = steps(stall_seconds),
            .recovery_backoff = steps(recovery_backoff_seconds),
            .departure_wait = steps(departure_wait_seconds),
            .corridor_retry = steps(corridor_retry_seconds),
            .passing_retry = steps(passing_retry_seconds),
            .passing_timeout = steps(passing_timeout_seconds),
            .passing_resume = steps(passing_resume_seconds),
            .passing_sample = steps(passing_sample_seconds),
            .processing = steps(processing_seconds),
            .heatmap_period = steps(heatmap_period_seconds),
            .right_of_way = steps(right_of_way_seconds),
            .stranded = steps(stranded_seconds),
            .make_way_timeout = steps(make_way_timeout_seconds),
            .make_way_retry = steps(make_way_retry_seconds)};
}
} // namespace i4sim::detail
