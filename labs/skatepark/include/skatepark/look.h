#pragma once

#include "skatepark/parts.h"

#include <kinetra/view/input.h>

#include <array>
#include <chrono>
#include <cstddef>

namespace skatepark::look {

inline constexpr kinetra::Color toward_sun_color{1, 0.93f, 0.80f};
inline constexpr float sun_east = 0.66f, sun_north = 0.48f, sun_up = 0.58f;
inline constexpr float sun_strength = 1.15f, sky_strength = 0.75f;
inline constexpr kinetra::Color zenith{0.25f, 0.47f, 0.78f}, horizon{0.83f, 0.87f, 0.90f},
    ground_light{0.50f, 0.48f, 0.44f};
inline constexpr float haze_begins = 70, haze_full = 320;

inline constexpr kinetra::Color asphalt{0.33f, 0.34f, 0.36f}, concrete{0.68f, 0.67f, 0.64f},
    metal{0.80f, 0.82f, 0.85f}, wood{0.66f, 0.49f, 0.31f}, grass{0.36f, 0.50f, 0.24f},
    sand{0.79f, 0.70f, 0.51f};

constexpr kinetra::Color color(Surface surface) {
    switch (surface) {
    case Surface::asphalt:
        return asphalt;
    case Surface::metal:
        return metal;
    case Surface::wood:
        return wood;
    case Surface::grass:
        return grass;
    case Surface::sand:
        return sand;
    case Surface::concrete:
    case Surface::count:
        break;
    }
    return concrete;
}

inline constexpr float slab_shade = 0.90f;
inline constexpr float map_margin_pixels = 40;
inline constexpr float detail = 0.003f, shade_every = 0.5f, grass_shade_every = 1.5f;
inline constexpr std::size_t sky_directions = 32, shaded_at_once = 4;
inline constexpr std::chrono::microseconds shading_each_frame{1500};

inline constexpr float change_shades = 6;
inline constexpr float middle = 0.6f;
inline constexpr float camera_back = 4.5f, camera_above_board = 2.4f, camera_ahead = 1.4f;
inline constexpr float lens = 0.995f, lens_at_speed = 1.134f, lens_full_speed = 10;
inline constexpr float upright_lens = 0.55f, widest_lens = 1.5f;
inline constexpr float camera_radius = 0.3f;
inline constexpr float camera_place_seconds = 0.16f, camera_turn_seconds = 0.35f, camera_look_seconds = 0.12f;
inline constexpr float turns_from_speed = 1.7f;
inline constexpr float jump = 2.5f;
inline constexpr float nearest_sight = 0.05f, farthest_sight = 700;

inline constexpr kinetra::Color grip{0.10f, 0.10f, 0.11f}, plies{0.80f, 0.60f, 0.38f},
    underside{0.93f, 0.33f, 0.24f}, trucks{0.74f, 0.76f, 0.80f}, bushings{0.16f, 0.55f, 0.62f},
    wheels{0.95f, 0.92f, 0.84f}, hubs{0.93f, 0.33f, 0.24f};
inline constexpr kinetra::Color fits_here{0.16f, 0.58f, 0.95f, 0.55f},
    refused_here{0.96f, 0.32f, 0.16f, 0.55f}, in_the_way{0.96f, 0.32f, 0.16f, 0.35f},
    pointed_at{0.98f, 0.80f, 0.22f, 0.45f}, start_flag{0.96f, 0.44f, 0.30f};
inline constexpr float build_near = 9, build_middle = 16, build_far = 30, build_tilt = 0.85f;
inline constexpr float build_lens = 0.9f, build_upright_lens = 1.2f;
inline constexpr kinetra::Color skin{0.78f, 0.56f, 0.42f}, shirt{0.93f, 0.72f, 0.20f},
    trousers{0.16f, 0.22f, 0.34f}, shoes{0.90f, 0.88f, 0.84f}, helmet{0.12f, 0.45f, 0.50f};
inline constexpr kinetra::Color board_shadow{0.02f, 0.02f, 0.03f};
inline constexpr std::array shadow_strengths{0.36f, 0.29f, 0.21f, 0.13f, 0.06f};

}
