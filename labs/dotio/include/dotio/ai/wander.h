#pragma once

#include <array>
#include <cstddef>
#include <kinetra/simulation/math.h>

namespace dotio {
class Enemy;

inline constexpr float wander_drift_limit_rad = 0.35f;
inline constexpr float wander_forward_feeler_cells = 0.9f;
inline constexpr float wander_side_feeler_cells = 0.6f;
inline constexpr float wander_side_feeler_angle_rad = 0.6f;
inline constexpr float wander_side_turn_rad_per_update = 0.15f;
inline constexpr std::array<float, 3> wander_fan_rad{0.8f, 1.6f, 2.4f};

inline constexpr std::size_t wander_forward_feeler = 0, wander_positive_feeler = 1,
                             wander_negative_feeler = 2;

std::array<kinetra::Segment, 3> wander_feelers(const Enemy &enemy);

void randomize_wander(Enemy &enemy);

void drift_wander_heading(Enemy &enemy);

void steer_wander(Enemy &enemy, float delta);
}
