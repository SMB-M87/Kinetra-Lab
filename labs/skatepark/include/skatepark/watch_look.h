#pragma once

#include <kinetra/view/camera.h>
#include <kinetra/view/input.h>

#include <array>
#include <cstddef>

namespace skatepark::look {

inline constexpr std::array<std::size_t, 3> rider_choices{8, 4, 2};
inline constexpr std::size_t first_riders = 4;
inline constexpr std::size_t most_triangles = 150000;

inline constexpr float drone_away = 7, drone_tilt = 1.18f, drone_lowest = 1.62f, drone_highest = 0.12f;
inline constexpr kinetra::ZoomLimits drone_reach{2, 45};
inline constexpr float drone_place_seconds = 0.22f, drone_turn_seconds = 0.12f, drone_look_seconds = 0.12f;
inline constexpr float drag_turns = 3.2f, steer_turns = 1.6f, zoom_steps_each_second = 9;

inline constexpr float flying_speed = 9, flying_ease_seconds = 0.2f, zoom_flies_seconds = 0.12f;
inline constexpr float flying_lowest_tilt = 0.1f, flying_highest_tilt = 2.8f;
inline constexpr float room_around = 26, room_above = 40, wall_thickness = 2, overview_above = 12;

inline constexpr float click_reach = 6, finger_reach = 24;

inline constexpr float mark_above_head = 0.42f;
inline constexpr std::array rider_shirts{
    kinetra::Color{0.93f, 0.72f, 0.20f}, kinetra::Color{0.86f, 0.24f, 0.20f},
    kinetra::Color{0.20f, 0.45f, 0.86f}, kinetra::Color{0.92f, 0.92f, 0.90f},
    kinetra::Color{0.24f, 0.62f, 0.34f}, kinetra::Color{0.58f, 0.34f, 0.76f},
    kinetra::Color{0.10f, 0.11f, 0.13f}, kinetra::Color{0.94f, 0.48f, 0.66f},
};

}
