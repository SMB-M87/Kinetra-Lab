#pragma once

namespace skatepark::feel {

inline constexpr int ticks_per_second = 120;
inline constexpr float tick_seconds = 1.f / static_cast<float>(ticks_per_second);

inline constexpr float help = 1;
inline constexpr float balance_help = 400, settle_help = 1000, landing_help = 300, landing_sight = 0.8f;

inline constexpr float push_force = 520, push_seconds = 0.6f, push_rest = 0.45f;
inline constexpr float push_top_speed = 5.5f;
inline constexpr float push_flatness = 0.94f;
inline constexpr float brake_grip = 0.3f;
inline constexpr float back_off_speed = 0.15f, back_off_wait = 0.5f, back_off_top_speed = 1.5f;
inline constexpr float back_off_force = 150;

inline constexpr float turn_speed_slow = 2.5f, turn_speed_fast = 7;
inline constexpr float lean_slow = 0.45f, lean_fast = 0.22f;
inline constexpr float travel_speed = 0.3f;

inline constexpr float stand = 0.6f, crouch = 0.42f, crouch_enough = 0.5f, stretch = 0.9f, stretch_enough = 0.87f;
inline constexpr float weight_speed = 1.2f, weight_acceleration = 8;
inline constexpr float pop_speed = 3.8f, pop_acceleration = 45, pop_seconds = 0.25f, tuck_speed = 2;

inline constexpr float pump_low = 0.45f, pump_high = 0.85f;
inline constexpr float pump_turning = 0.8f;
inline constexpr float pump_speed = 2.5f, pump_acceleration = 14;

inline constexpr float look_ahead = 0.25f, least_look_ahead = 0.4f, look_height = 0.05f;
inline constexpr float steepest_brace = 0.4f, flattest_brace = 0.97f;
inline constexpr float brace_back = 0.15f, brace_low = 0.45f, brace_seconds = 0.12f;
inline constexpr float brace_speed = 2, brace_acceleration = 9;

inline constexpr float air_turn = 5, left_the_ground = 0.15f;

inline constexpr float bump_speed = 2.5f, bump_lean = 0.6f;
inline constexpr float lie_seconds = 1.2f;
inline constexpr float hung_up_speed = 0.25f, hung_up_seconds = 1;
inline constexpr float lost_seconds = 2;
inline constexpr float safe_flatness = 0.97f, safe_seconds = 0.5f;

}
