#include "skatepark/presentation/murals.h"

#include <kinetra/runtime/renderer.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/math3.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace skatepark {
namespace {

using kinetra::Color;
using kinetra::Vec2;
using kinetra::Vec3;

constexpr Color coral{0.95f, 0.35f, 0.26f}, sun{0.99f, 0.74f, 0.20f}, teal{0.06f, 0.58f, 0.59f},
    navy{0.10f, 0.17f, 0.38f}, cream{0.97f, 0.92f, 0.80f}, pink{0.95f, 0.55f, 0.63f},
    sky{0.36f, 0.70f, 0.90f}, bare{0, 0, 0, 0}, soot{0.13f, 0.12f, 0.12f};

float cover(float inside, float soft) {
    return std::clamp(inside / soft + 0.5f, 0.f, 1.f);
}

Color over(Color under, Color paint, float share) {
    const Vec3 mixed = kinetra::lerp(Vec3{under.r, under.g, under.b}, Vec3{paint.r, paint.g, paint.b}, share);
    return {mixed.x, mixed.y, mixed.z, std::max(under.a, share)};
}

Color faded(Color color, float alpha) {
    return {color.r, color.g, color.b, std::clamp(alpha, 0.f, 1.f)};
}

struct Band {
    float from;
    Color color;
};

Color bands(float value, Color first, std::initializer_list<Band> then, float soft) {
    for (const auto &[from, color] : then)
        first = over(first, color, cover(value - from, soft));
    return first;
}

float ripple(float x) {
    return (kinetra::sin(3.1f * x + 0.4f) + kinetra::sin(7.3f * x + 1.9f) + kinetra::sin(17.9f * x) +
            kinetra::sin(41.3f * x + 2.6f)) /
           4;
}

float zigzag(float x) {
    return std::abs(kinetra::asin(kinetra::sin(x))) / kinetra::asin(1);
}

Color ribbon(Vec2 at, float soft) {
    const float wave = at.y + 0.13f * kinetra::sin(2.1f * at.x) + 0.06f * kinetra::sin(4.7f * at.x + 1);
    auto color = bands(wave, navy,
                       {{0.16f, teal},
                        {0.33f, cream},
                        {0.37f, sky},
                        {0.52f, sun},
                        {0.68f, cream},
                        {0.72f, coral},
                        {0.90f, pink}},
                       soft);
    for (const Vec2 dot : {Vec2{0.55f, 0.82f}, Vec2{1.75f, 0.2f}, Vec2{2.65f, 0.78f}, Vec2{3.5f, 0.24f}}) {
        const float away = kinetra::distance(at, dot);
        color = over(color, cream, cover(0.13f - away, soft));
        color = over(color, navy, cover(0.09f - away, soft));
    }
    return color;
}

Color sunburst(Vec2 at, float soft) {
    constexpr Vec2 middle{0.5f, 0.42f};
    const Vec2 out = at - middle;
    const float away = kinetra::length(out);
    const float ray = kinetra::sin(12 * kinetra::atan2(out.y, out.x)) * away / 12;
    auto color = over(sun, coral, cover(ray, soft));
    color = over(color, cream, cover(0.27f - away, soft));
    color = over(color, pink, cover(0.235f - away, soft));
    const float far_hills = 0.40f + 0.07f * kinetra::sin(9 * at.x) - at.y;
    const float near_hills = 0.26f + 0.06f * kinetra::sin(7 * at.x + 2) - at.y;
    const float water = 0.12f + 0.02f * kinetra::sin(26 * at.x) - at.y;
    color = over(color, teal, cover(far_hills, soft));
    color = over(color, navy, cover(near_hills, soft));
    color = over(color, cream, cover(water + 0.025f, soft));
    return over(color, sky, cover(water, soft));
}

Color bowl(Vec2 at, float soft) {
    const float inside = 0.49f - kinetra::distance_to_segment(at, {0.5f, 0.5f}, {1.5f, 0.5f});
    const auto rings = bands(
        inside, teal,
        {{0.08f, cream}, {0.11f, navy}, {0.20f, sun}, {0.28f, cream}, {0.31f, coral}, {0.42f, pink}}, soft);
    return faded(rings, cover(inside, soft));
}

Color chevrons(Vec2 at, float soft) {
    const float value = at.y + 0.45f * zigzag(3.1415f * at.x);
    return bands(value, navy,
                 {{0.20f, coral},
                  {0.42f, cream},
                  {0.48f, sun},
                  {0.70f, teal},
                  {0.92f, cream},
                  {0.98f, sky},
                  {1.20f, navy}},
                 soft);
}

Color board(Vec2 at, float soft) {
    auto color = bands(at.x + 0.6f * at.y, coral,
                       {{0.9f, cream}, {1.0f, sun}, {1.3f, cream}, {1.4f, teal}, {3.3f, cream}, {3.4f, navy}},
                       1.2f * soft);
    const float away = kinetra::distance(at, {2.45f, 0.5f});
    color = over(color, cream, cover(0.38f - away, soft));
    color = over(color, coral, cover(0.31f - away, soft));
    return over(color, sun, cover(0.17f - away, soft));
}

Color disc(Vec2 at, float soft) {
    const Vec2 out = at - Vec2{0.5f, 0.5f};
    const float away = kinetra::length(out);
    const float star = 0.35f - 0.2f * zigzag(2.5f * (kinetra::atan2(out.y, out.x) - kinetra::asin(1))) - away;
    auto color = bands(0.49f - away, coral, {{0.06f, cream}, {0.09f, navy}}, soft);
    color = over(color, sun, cover(star, soft));
    const float worn = 0.86f + 0.14f * ripple(3 * at.x) * ripple(3 * at.y + 5);
    return faded(color, cover(0.49f - away, soft) * worn);
}

Color wax(Vec2 at, float) {
    const float edge = std::abs(2 * at.y - 1);
    const float rubbed = std::clamp((edge - 0.45f) / 0.4f, 0.f, 1.f);
    return faded(soot, rubbed * (0.42f + 0.5f * ripple(at.x) + 0.18f * ripple(9 * at.x + 3 * at.y)));
}

Color worn_paint(Vec2 at, float) {
    const float left = ripple(1.4f * at.x) + 0.35f * ripple(11 * at.x) + 0.55f * std::abs(2 * at.y - 1);
    return faded(sun, 0.9f * cover(left - 0.22f, 0.1f));
}

Color blocks(Vec2 at, float soft) {
    const float along = at.x + 0.35f * at.y;
    return bands(along, coral,
                 {{0.70f, cream},
                  {0.76f, teal},
                  {1.60f, sun},
                  {2.05f, navy},
                  {2.90f, cream},
                  {2.96f, pink},
                  {3.50f, sky},
                  {4.30f, coral},
                  {4.75f, cream},
                  {4.81f, teal},
                  {5.60f, sun}},
                 soft);
}

}

Canvas canvas(Art art) {
    switch (art) {
    case Art::ribbon:
        return {0, 0, 1024, 256};
    case Art::sunburst:
        return {0, 256, 512, 512};
    case Art::bowl:
        return {512, 256, 512, 256};
    case Art::chevrons:
        return {512, 512, 512, 128};
    case Art::board:
        return {512, 640, 512, 128};
    case Art::disc:
        return {0, 768, 256, 256};
    case Art::wax:
        return {256, 768, 768, 64};
    case Art::worn_paint:
        return {256, 832, 768, 64};
    case Art::blocks:
    case Art::count:
        break;
    }
    return {256, 896, 768, 128};
}

Color painted(Art art, Vec2 at) {
    const float soft = 1.4f / static_cast<float>(canvas(art).height);
    switch (art) {
    case Art::ribbon:
        return ribbon(at, soft);
    case Art::sunburst:
        return sunburst(at, soft);
    case Art::bowl:
        return bowl(at, soft);
    case Art::chevrons:
        return chevrons(at, soft);
    case Art::board:
        return board(at, soft);
    case Art::disc:
        return disc(at, soft);
    case Art::wax:
        return wax(at, soft);
    case Art::worn_paint:
        return worn_paint(at, soft);
    case Art::blocks:
        return blocks(at, soft);
    case Art::count:
        break;
    }
    return bare;
}

std::shared_ptr<const kinetra::RgbaImage> mural_image() {
    constexpr std::size_t channels = 4, side = mural_pixels;
    std::vector<std::uint8_t> pixels(side * side * channels);
    for (std::size_t each = 0; each < static_cast<std::size_t>(Art::count); ++each) {
        const auto art = static_cast<Art>(each);
        const auto [left, top, width, height] = canvas(art);
        for (int row = 0; row < height; ++row)
            for (int column = 0; column < width; ++column) {
                const Vec2 at{(static_cast<float>(column) + 0.5f) / static_cast<float>(height),
                              1 - (static_cast<float>(row) + 0.5f) / static_cast<float>(height)};
                const auto [r, g, b, a] = painted(art, at);
                auto pixel =
                    (static_cast<std::size_t>(top + row) * side + static_cast<std::size_t>(left + column)) *
                    channels;
                for (const float value : {r, g, b, a})
                    pixels[pixel++] = static_cast<std::uint8_t>(std::clamp(value, 0.f, 1.f) * 255 + 0.5f);
            }
    }
    return std::make_shared<const kinetra::RgbaImage>(mural_pixels, mural_pixels, pixels);
}

kinetra::Mural mural(Art art, Vec3 center, Vec3 across, Vec3 up, float depth) {
    const auto [left, top, width, height] = canvas(art);
    constexpr auto whole = static_cast<float>(mural_pixels);
    return {.center = center,
            .across = across,
            .up = up,
            .depth = depth,
            .image_corner = Vec2{static_cast<float>(left), static_cast<float>(top)} / whole,
            .image_size = Vec2{static_cast<float>(width), static_cast<float>(height)} / whole};
}

}
