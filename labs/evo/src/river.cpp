#include "evo/river.h"

#include "evo/world.h"

#include <algorithm>
#include <stdexcept>

namespace evo {

namespace {

constexpr float near_share = 0.4375f, far_share = 0.53125f;
constexpr std::array<float, 2> ford_center_share{0.45f, -0.65f};
constexpr std::array<float, 2> ford_half_radii{2, 5};
constexpr int shortest_samples = 16;
constexpr kinetra::Vec2 stone_center_share{0.78f, 0.45f}, stone_half_share{0.12f, 0.2f};

std::size_t slot(Ford ford) {
    return static_cast<std::size_t>(ford);
}

}

River river_of(const WorldSettings &settings) {
    const auto half = settings.half_extents;
    River river;
    river.bounds = {-half, half};
    river.near_x = half.x * near_share;
    river.far_x = half.x * far_share;
    for (const auto ford : fords) {
        const float center = half.y * ford_center_share[slot(ford)];
        const float reach = settings.creature_radius * ford_half_radii[slot(ford)];
        river.ford_low[slot(ford)] = center - reach;
        river.ford_high[slot(ford)] = center + reach;
    }
    const kinetra::Vec2 stone{half.x * stone_center_share.x, half.y * stone_center_share.y};
    const kinetra::Vec2 reach{half.x * stone_half_share.x, half.y * stone_half_share.y};
    river.stone_ground = {stone - reach, stone + reach};
    if (!(river.ford_low[slot(Ford::wide)] > -half.y &&
          river.ford_high[slot(Ford::wide)] < river.ford_low[slot(Ford::narrow)] &&
          river.ford_high[slot(Ford::narrow)] < half.y &&
          river.far_x + settings.creature_radius * 4 < half.x))
        throw std::invalid_argument("The river needs room for its fords and its far bank");
    return river;
}

std::array<kinetra::Aabb, 3> River::walls() const {
    const auto lower = slot(Ford::wide), upper = slot(Ford::narrow);
    return {kinetra::Aabb{{near_x, bounds.min.y}, {far_x, ford_low[lower]}},
            kinetra::Aabb{{near_x, ford_high[lower]}, {far_x, ford_low[upper]}},
            kinetra::Aabb{{near_x, ford_high[upper]}, {far_x, bounds.max.y}}};
}

kinetra::Vec2 River::ford_center(Ford ford) const {
    return {(near_x + far_x) / 2, (ford_low[slot(ford)] + ford_high[slot(ford)]) / 2};
}

kinetra::Vec2 River::ford_beyond(Ford ford, bool to_far) const {
    const float step = far_x - near_x;
    const auto center = ford_center(ford);
    return {to_far ? far_x + step : near_x - step, center.y};
}

std::optional<Ford> River::ford_at(kinetra::Vec2 point) const {
    if (point.x < near_x || point.x > far_x)
        return std::nullopt;
    for (const auto ford : fords)
        if (point.y >= ford_low[slot(ford)] && point.y <= ford_high[slot(ford)])
            return ford;
    return std::nullopt;
}

kinetra::Aabb River::near_bank() const {
    return {bounds.min, {near_x, bounds.max.y}};
}

kinetra::Aabb River::far_bank() const {
    return {{far_x, bounds.min.y}, bounds.max};
}

float River::shortest(kinetra::Vec2 from, kinetra::Vec2 to) const {
    if (across(from) == across(to))
        return kinetra::distance(from, to);
    float best = kinetra::polyline_length(std::array{from, ford_center(Ford::narrow), to});
    const float middle = (near_x + far_x) / 2;
    for (const auto ford : fords)
        for (int sample = 0; sample <= shortest_samples; ++sample) {
            const auto crossing = kinetra::lerp(kinetra::Vec2{middle, ford_low[slot(ford)]},
                                                kinetra::Vec2{middle, ford_high[slot(ford)]},
                                                static_cast<float>(sample) / shortest_samples);
            best = std::min(best, kinetra::polyline_length(std::array{from, crossing, to}));
        }
    return best;
}

}
