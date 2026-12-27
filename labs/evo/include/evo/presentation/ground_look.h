#pragma once

#include <kinetra/view/input.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <string_view>

namespace evo::ground_look {

inline constexpr kinetra::Color pale{0.55f, 0.46f, 0.31f};
inline constexpr float strength = 0.8f;
inline constexpr float pales_below = 1, palest_at = 0;

inline constexpr float blend_step = 0.015f, blend_pixels = 10;
inline constexpr int finest_blend = 32;

struct Mark {
    std::string_view name;
    float richness;
};
inline constexpr std::string_view legend_title = "GROUND, %";
inline constexpr std::array<Mark, 5> marks{
    {{"WORN OUT", 0}, {"WORN", 0.33f}, {"THIN", 0.67f}, {"ORDINARY", 1}, {"RICH", 1.5f}}};
inline constexpr kinetra::Color cell_line{0.80f, 0.78f, 0.66f, 0.22f}, worn_number{0.96f, 0.88f, 0.70f},
    ordinary_number{0.50f, 0.56f, 0.52f}, rich_number{0.55f, 0.88f, 0.40f};
inline constexpr float line_pixels = 1, number_scale = 1, narrowest_cell = 36, narrowest_number = 24;
inline constexpr float swatch_size = 9, swatch_gap = 4, mark_gap = 10, mark_line = 13, strip_legend_gap = 3;

inline std::string percent(float richness) {
    char text[16];
    std::snprintf(text, sizeof text, "%.0f", static_cast<double>(100 * richness));
    return text;
}

constexpr kinetra::Color number_color(float richness) {
    constexpr float half_a_percent = 0.005f;
    return richness < pales_below - half_a_percent   ? worn_number
           : richness > pales_below + half_a_percent ? rich_number
                                                     : ordinary_number;
}

constexpr float pallor(float richness) {
    return strength * std::clamp((pales_below - richness) / (pales_below - palest_at), 0.f, 1.f);
}

}
