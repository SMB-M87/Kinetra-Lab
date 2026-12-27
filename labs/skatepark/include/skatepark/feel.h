#pragma once

namespace skatepark::feel {

inline constexpr int ticks_per_second = 120;
inline constexpr float tick_seconds = 1.f / static_cast<float>(ticks_per_second);

inline constexpr float help = 1;
inline constexpr float balance_help = 400, settle_help = 1000, landing_help = 500, landing_sight = 0.8f;

inline constexpr float stick_held = 0.35f;

inline constexpr float push_force = 520, push_seconds = 0.6f, push_rest = 0.45f;
inline constexpr float push_top_speed = 5;
inline constexpr float push_flatness = 0.94f;
inline constexpr float brake_grip = 0.3f;
inline constexpr float back_off_speed = 0.15f, back_off_wait = 0.5f, back_off_top_speed = 1.5f;
inline constexpr float back_off_force = 150;

inline constexpr float turn_speed_slow = 2.5f, turn_speed_fast = 7;
inline constexpr float lean_slow = 0.45f, lean_fast = 0.22f;
inline constexpr float travel_speed = 0.3f;

inline constexpr float stand = 0.6f, crouch = 0.42f, crouch_enough = 0.5f, stretch = 0.9f,
                       stretch_enough = 0.87f;
inline constexpr float weight_speed = 1.2f, weight_acceleration = 8;
inline constexpr float pop_speed = 3.4f, pop_acceleration = 45, pop_seconds = 0.25f, tuck_speed = 2;

inline constexpr float lean_back = 0.3f, nose_down = 0.5f, nose_thrown = 2.5f, tucked = 0.35f;

inline constexpr float pump_low = 0.45f, pump_high = 0.75f;
inline constexpr float pump_turning = 0.8f;
inline constexpr float pump_speed = 3, pump_acceleration = 50;

inline constexpr float air_turn = 5, left_the_ground = 0.15f, light_wheels_seconds = 0.03f;

inline constexpr float trick_air_seconds = 0.03f, flip_seconds = 0.4f, grab_seconds = 0.2f;
inline constexpr float trick_begun = 0.25f, catch_help = 0.25f;
inline constexpr float grind_seconds = 0.15f, grind_lean = 0.2f, grind_catch = 1, grind_again_seconds = 0.1f,
                       grind_break_seconds = 0.15f, grind_slowest = 0.4f, slide_grip = 0.1f;
inline constexpr float grind_pop_aside = 0.25f, edge_end_stand = 0.7f;
inline constexpr float landing_air_seconds = 0.08f;
inline constexpr float slip_start_speed = 2, slip_speed = 1.25f, slip_grip = 0.55f;

inline constexpr float bump_speed = 2.5f, bump_lean = 0.6f;
inline constexpr float edge_catch_speed = 5.5f, edge_seen = 0.02f, edge_feeler = 0.02f, edge_climbed = 0.15f,
                       edge_crouch_lift = 0.15f;
inline constexpr float edge_steepness = 0.5f, edge_corner = 0.7f, edge_facing = 0.5f, edge_tipping = 5;
inline constexpr float edge_slowest = 0.3f, edge_back_share = 0.25f, edge_back_speed = 1,
                       off_the_edge_speed = 1;
inline constexpr float lie_seconds = 1.2f;
inline constexpr float hung_up_speed = 0.25f, hung_up_seconds = 1, hung_up_flatness = 0.5f,
                       hung_up_facing = -0.3f;
inline constexpr float lost_seconds = 2;
inline constexpr float safe_flatness = 0.97f, safe_seconds = 0.5f;

}
