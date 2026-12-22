#pragma once
#include "i4sim/control/picking.h"
#include "i4sim/simulation/simulation.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/math3.h>
#include <kinetra/view/scene_camera.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

namespace i4sim::test {
using kinetra::flip_y;

struct Seen {
    enum class Kind { floor, cell, producer, product, mover } kind{Kind::floor};
    std::size_t index{};
    bool side{};
    bool operator==(const Seen &) const = default;
};

struct Solid {
    Vec2 center, half;
    float base, top;
    bool round;
    Seen seen;
};

inline std::optional<float> distance_along(const kinetra::Ray3 &ray, const Solid &solid) {
    const auto &[from, along] = ray;
    float enter = (solid.top - from.z) / along.z, leave = (solid.base - from.z) / along.z;
    if (solid.round) {
        const double x = double(from.x) - solid.center.x, y = double(from.y) - solid.center.y;
        const double a = double(along.x) * along.x + double(along.y) * along.y, b = x * along.x + y * along.y,
                     c = x * x + y * y - double(solid.half.x) * solid.half.x, inside = b * b - a * c;
        if (a == 0)
            return c <= 0 && enter <= leave ? std::optional{enter} : std::nullopt;
        if (inside < 0)
            return std::nullopt;
        enter = std::max(enter, float((-b - std::sqrt(inside)) / a));
        leave = std::min(leave, float((-b + std::sqrt(inside)) / a));
    } else {
        for (const auto &[start, step, center, half] :
             {std::array{from.x, along.x, solid.center.x, solid.half.x},
              std::array{from.y, along.y, solid.center.y, solid.half.y}}) {
            if (step == 0) {
                if (std::abs(start - center) > half)
                    return std::nullopt;
                continue;
            }
            const float one = (center - half - start) / step, other = (center + half - start) / step;
            enter = std::max(enter, std::min(one, other));
            leave = std::min(leave, std::max(one, other));
        }
    }
    return enter <= leave ? std::optional{enter} : std::nullopt;
}

inline std::vector<Solid> drawn_solids(const Simulation &simulation, bool with_movers) {
    namespace share = solid_share;
    const auto &blueprint = simulation.blueprint();
    const auto &grid = simulation.floor_plan().grid();
    const auto height = [&](float part) { return solid_height(blueprint, part); };
    std::vector<Solid> all;
    for (int cell = 0; cell < grid.width() * grid.height(); ++cell)
        if (grid.blocked(cell))
            all.push_back({flip_y(grid.center(cell)),
                           blueprint.cell_size / 2,
                           0,
                           height(share::blocked_cell),
                           false,
                           {Seen::Kind::cell, std::size_t(cell)}});
    const auto &producers = simulation.production().producers();
    const float radius = std::max(blueprint.cell_size.x, blueprint.cell_size.y) / 2;
    for (std::size_t i = 0; i < producers.size(); ++i)
        all.push_back({flip_y(producers[i].definition.position),
                       {radius, radius},
                       height(share::blocked_cell),
                       height(share::producer),
                       !producers[i].definition.rectangular,
                       {Seen::Kind::producer, i}});
    const Vec2 processing_spot{blueprint.mover_max_extent / 2, blueprint.mover_max_extent / 2};
    for (std::size_t i = 0; i < producers.size(); ++i)
        if (producers[i].product)
            all.push_back({flip_y(producers[i].definition.processing_position + processing_spot),
                           {radius / 4, radius / 4},
                           0,
                           height(share::product),
                           true,
                           {Seen::Kind::product, i}});
    if (with_movers)
        for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i) {
            const auto &body = simulation.fleet().movers[i].body;
            all.push_back({flip_y(body.position),
                           body.half_extents,
                           0,
                           height(share::mover),
                           false,
                           {Seen::Kind::mover, i}});
        }
    return all;
}

inline Seen seen_at(const std::vector<Solid> &all, const kinetra::SceneCamera &eye, Vec2 pixel) {
    const auto ray = eye.ray(pixel);
    Seen nearest;
    float best = -ray.origin.z / ray.direction.z;
    for (const auto &solid : all)
        if (const auto along = distance_along(ray, solid); along && *along < best) {
            best = *along;
            nearest = solid.seen;
            nearest.side = *along > (solid.top - ray.origin.z) / ray.direction.z;
        }
    return nearest;
}

inline std::optional<Seen> plainly_seen_at(const std::vector<Solid> &all, const kinetra::SceneCamera &eye,
                                           Vec2 pixel, float around) {
    const auto seen = seen_at(all, eye, pixel);
    for (const Vec2 aside : {Vec2{around, 0}, Vec2{-around, 0}, Vec2{0, around}, Vec2{0, -around}})
        if (seen_at(all, eye, pixel + aside) != seen)
            return std::nullopt;
    return seen;
}
}
