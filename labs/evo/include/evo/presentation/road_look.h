#pragma once

#include "evo/roads.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/input.h>

#include <algorithm>
#include <array>

namespace evo::road_look {

inline constexpr kinetra::Color rim{0.31f, 0.25f, 0.16f}, new_road{0.52f, 0.42f, 0.27f},
    busy_road{0.62f, 0.51f, 0.33f}, rut{0.37f, 0.30f, 0.19f};
inline constexpr kinetra::Color trace{0.36f, 0.29f, 0.17f, 0.75f};

inline constexpr float narrowest = 0.7f, widest = 1.4f;
inline constexpr float rim_width = 0.12f;
inline constexpr float rut_aside = 0.44f, rut_width = 0.09f;
inline constexpr kinetra::Color trace_rim{0.11f, 0.09f, 0.05f, 0.75f};
inline constexpr float trace_width = 0.34f, trace_rim_width = 0.06f;
inline constexpr std::array<kinetra::Vec2, 2> dashes{{{0.16f, 0.32f}, {0.66f, 0.82f}}};

inline constexpr float narrows_below = 0.25f;
inline constexpr float busy_after = 7;

inline float road_share(float wear, const RoadSettings &settings) {
    return std::clamp((wear - settings.road_from) / narrows_below + 1, 0.f, 1.f);
}
inline float use(float wear, const RoadSettings &settings) {
    return std::clamp((wear - settings.road_from) / (busy_after * settings.road_from), 0.f, 1.f);
}
inline float width(float wear, const RoadSettings &settings) {
    return kinetra::lerp(narrowest, widest, use(wear, settings));
}

inline constexpr kinetra::Color store_wall{0.50f, 0.31f, 0.20f}, store_roof{0.63f, 0.41f, 0.26f},
    store_door{0.16f, 0.11f, 0.07f}, store_full{0.93f, 0.68f, 0.33f}, store_empty{0.10f, 0.13f, 0.19f};

}
