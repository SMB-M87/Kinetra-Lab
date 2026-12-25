#pragma once
#include <kinetra/simulation/math.h>

#include <cstddef>
#include <cstdint>

namespace i4sim::detail {
inline constexpr float clearance_mm = 2;

inline constexpr float border_gap_mm = 0.001f;

inline constexpr double stop_speed_mm_s = 10;
inline constexpr float same_point_mm = 0.05f;
inline constexpr float same_point_epsilons = 32;
inline constexpr float arrival_distance_mm = 0.1f;
inline constexpr float final_approach_mm = 10;
inline constexpr float waypoint_reach_mm = 3;
inline constexpr float border_search_margin_mm = 10;
inline constexpr float border_slack_mm = 32;

inline constexpr double obstruction_seconds = 0.5;
inline constexpr double replan_seconds = 0.5;
inline constexpr double stall_seconds = 0.6;
inline constexpr double route_recovery_backoff_seconds = 0.15;
inline constexpr unsigned route_recovery_backoff_limit = 10;
inline constexpr double departure_wait_seconds = 10 * stall_seconds;
inline constexpr double corridor_retry_seconds = 0.6;
inline constexpr double passing_retry_seconds = 0.6;
inline constexpr double passing_timeout_seconds = 1.2;
inline constexpr double passing_resume_seconds = 0.1;
inline constexpr double passing_sample_seconds = 0.02;
inline constexpr double processing_seconds = 5;
inline constexpr double heatmap_period_seconds = 0.05;
inline constexpr double right_of_way_seconds = 4 * stall_seconds;
inline constexpr double stranded_seconds = 2 * stall_seconds;
inline constexpr double make_way_timeout_seconds = 10 * stall_seconds, make_way_retry_seconds = 0.15;
inline constexpr double wait_retry_seconds = 0.15, yield_timeout_seconds = 3;
inline constexpr double response_seconds = 0.005;
inline constexpr double reaction_seconds = 0.005;
inline constexpr double passing_bias_share = 0.05;
inline constexpr double generation_seconds = 0.005;
inline constexpr double travel_speed_mm_s = 40;
inline constexpr double push_acceleration_mm_s2 = 40000;
inline constexpr double border_strength_mm_s = 2000;
inline constexpr float border_distance_mm = 2;
inline constexpr double negligible_cut_mm_s = 2;
inline constexpr double passing_progress_seconds = 0.00025;
inline constexpr double border_lookahead_seconds = 0.01;
inline constexpr double plan_interval_seconds = 0.5;
inline constexpr double planning_horizon_seconds = 4;
inline constexpr double plan_wait_seconds = 2.1;
inline constexpr std::size_t planning_expansions = 4000;
inline constexpr float progress_step_fraction = 0.05f;

constexpr float braking_distance(float speed, float force) {
    return speed * speed / force;
}
}
