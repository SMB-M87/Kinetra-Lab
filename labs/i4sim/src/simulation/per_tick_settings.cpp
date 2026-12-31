#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <kinetra/simulation/clock.h>
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cmath>

namespace i4sim {
float speed_per_step(const MotionSettings &settings) {
    return float(settings.speed / settings.steps_per_second);
}
float acceleration_limit_per_step(const MotionSettings &settings) {
    const double rate = settings.steps_per_second;
    return float(settings.acceleration_limit / (rate * rate));
}
float horizon_steps(const MotionSettings &settings) {
    return float(settings.horizon * settings.steps_per_second);
}
std::uint64_t steps_in(double seconds, const MotionSettings &settings) {
    return kinetra::ticks_in(seconds, settings.steps_per_second);
}
}

namespace i4sim::detail {
MotionSettings policies_in_force(MotionSettings settings) {
    if (plans_drive(settings))
        settings.route_recovery = settings.junction_traffic = settings.corridor_traffic =
            settings.predictive_passing = settings.right_of_way = false;
    return settings;
}
PerTickSettings per_tick_settings(const MotionSettings &settings, float length_scale) {
    const auto steps = [&](double seconds) { return steps_in(seconds, settings); };
    const double rate = settings.steps_per_second;
    return {.settings = policies_in_force(settings),
            .speed = speed_per_step(settings),
            .acceleration_limit = acceleration_limit_per_step(settings),
            .horizon = horizon_steps(settings),
            .stop_speed = float(stop_speed_mm_s * length_scale / rate),
            .response_time = float(response_seconds * rate),
            .border_lookahead = float(border_lookahead_seconds * rate),
            .reaction = float(reaction_seconds * rate),
            .travel_speed = float(travel_speed_mm_s * length_scale / rate),
            .border_strength = float(border_strength_mm_s * length_scale / rate),
            .push_acceleration = float(push_acceleration_mm_s2 * length_scale / (rate * rate)),
            .negligible_cut = float(negligible_cut_mm_s * length_scale / rate),
            .passing_progress = float(settings.speed * passing_progress_seconds),
            .passing_bias = float(passing_bias_share / (reaction_seconds * rate)),
            .length_scale = length_scale,
            .obstruction = steps(obstruction_seconds),
            .replan = steps(replan_seconds),
            .stall = steps(stall_seconds),
            .route_recovery_backoff = steps(route_recovery_backoff_seconds),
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
            .make_way_retry = steps(make_way_retry_seconds),
            .wait_retry = steps(wait_retry_seconds),
            .yield_timeout = steps(yield_timeout_seconds),
            .generation = steps(generation_seconds)};
}

float PerTickSettings::linear_response_time() const {
    return std::max(response_time, 1.0f);
}

float PerTickSettings::same_point(Vec2 a, Vec2 b) const {
    const float magnitude = std::max({std::abs(a.x), std::abs(a.y), std::abs(b.x), std::abs(b.y)});
    return kinetra::rounding_guard(same_point_epsilons, magnitude);
}
}
