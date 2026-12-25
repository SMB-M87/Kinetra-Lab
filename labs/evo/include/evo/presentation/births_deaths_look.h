#pragma once

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/input.h>

#include <algorithm>
#include <array>

namespace evo::births_deaths_look {

inline constexpr float faintest = 0.2f, whole_until = 0.75f;
constexpr float strength(float share_left) {
    return share_left <= 0 ? 0 : std::clamp(share_left / whole_until, faintest, 1.f);
}

inline constexpr float half_length = 1.3f, half_width = 0.82f, rim = 0.18f;
inline constexpr float leg_ahead = 0.38f, leg_length = 0.55f, leg_width = 0.18f;
inline constexpr float eye_ahead = 0.85f, eye_half = 0.22f, eye_width = 0.13f;
inline constexpr float hollow = 0.45f;
inline constexpr kinetra::Color bone{0.62f, 0.66f, 0.66f}, closed_eye{0.02f, 0.03f, 0.04f};
inline constexpr float paleness = 0.35f, dimness = 0.7f, body_opacity = 0.85f;

inline constexpr float mark_above = 0.45f, mark_half = 0.45f, mark_width = 0.13f;
inline constexpr float least_mark_pixels = 7, least_mark_width_pixels = 1.2f;
inline constexpr float most_stretch = 1.6f;
inline constexpr float marked_from_pixels = 5, detailed_from_pixels = 12, drawn_from_pixels = 1;
inline constexpr int circle_parts = 14, cap_parts = 6;
struct Stroke {
    kinetra::Vec2 from, to;
};
inline constexpr std::array<Stroke, 3> scratches{
    {{{-0.95f, -1}, {-0.45f, 1}}, {{-0.25f, -1}, {0.25f, 1}}, {{0.45f, -1}, {0.95f, 1}}}};
inline constexpr std::array<Stroke, 4> hourglass{{{{-0.75f, 1}, {0.75f, 1}},
                                                  {{0.75f, 1}, {-0.75f, -1}},
                                                  {{-0.75f, -1}, {0.75f, -1}},
                                                  {{0.75f, -1}, {-0.75f, 1}}}};
inline constexpr float circle_radius = 0.9f;

inline constexpr kinetra::Color ring_color{0.92f, 0.86f, 0.62f};
inline constexpr float ring_seconds = 3, ring_radius = 0.95f, ring_pixels = 2.5f;
inline constexpr float parent_line_pixels = 1.5f, parent_line_opacity = 0.75f;
inline constexpr float line_card = 0.2f;

inline constexpr kinetra::Color grass_color{0.27f, 0.50f, 0.20f};
inline constexpr int most_blades = 40;
inline constexpr float richest = 1.5f;
inline constexpr float blade_length = 0.55f, blade_width = 0.11f, blade_lean = 0.35f,
                       shortest_blade_pixels = 3, least_blade_pixels = 1;

inline constexpr std::array<kinetra::Glyph, 3> cause_glyphs{
    {{0, 14, 17, 17, 17, 14, 0}, {31, 17, 10, 4, 10, 17, 31}, {5, 5, 10, 10, 20, 20, 0}}};

}
