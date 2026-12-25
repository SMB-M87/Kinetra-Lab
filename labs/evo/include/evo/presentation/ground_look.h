#pragma once

#include <kinetra/view/input.h>

#include <algorithm>

namespace evo::ground_look {

inline constexpr kinetra::Color pale{0.55f, 0.46f, 0.31f};
inline constexpr float strength = 0.8f;
inline constexpr float pales_below = 1, palest_at = 0;

inline constexpr float blend_step = 0.015f, blend_pixels = 10;
inline constexpr int finest_blend = 32;

constexpr float pallor(float richness) {
    return strength * std::clamp((pales_below - richness) / (pales_below - palest_at), 0.f, 1.f);
}

}
