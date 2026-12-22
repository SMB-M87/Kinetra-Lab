#pragma once

#include "skatepark/pieces.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>

namespace skatepark::testing {

constexpr float over_everything = 50, beside_the_joints = 0.37f;

inline bool inside(const kinetra::Aabb &box, kinetra::Vec2 at) {
    return at.x > box.min.x + touching && at.x < box.max.x - touching && at.y > box.min.y + touching &&
           at.y < box.max.y - touching;
}

inline kinetra::Aabb box_of(const kinetra::ConvexShape &shape) {
    kinetra::Aabb box{shape.core().front(), shape.core().front()};
    for (const auto corner : shape.core())
        box = box.merged({corner, corner});
    return box;
}

inline float least_height(const Park &park, kinetra::Vec2 at) {
    float least = 0;
    for (const auto &part : park) {
        if (part.kind != PartKind::platform && part.kind != PartKind::pad && part.kind != PartKind::ledge &&
            part.kind != PartKind::bowl)
            continue;
        const float height =
            part.kind == PartKind::bowl ? part.sizes[Size::height] - part.sizes[Size::radius] : 0;
        for (const auto &place : places(part))
            if (part.turn % 2 == 0 && inside(box_of(place.footprint), at))
                least = std::max(least, part.kind == PartKind::bowl ? part.base + height : place.top);
    }
    return least;
}

struct Lines {
    long sent{}, through{}, low{};
};

inline void look_down(const kinetra::SolidScene &scene, const Park &park, kinetra::Vec2 at, Lines &lines) {
    ++lines.sent;
    const auto hit = scene.cast({kinetra::at_height(at, over_everything), {0, 0, -1}}, 2 * over_everything);
    if (!hit) {
        if (++lines.through == 1)
            MESSAGE("no surface at " << at.x << ", " << at.y);
        return;
    }
    if (hit->point().z < least_height(park, at) - 1e-3f && ++lines.low == 1)
        MESSAGE("only " << hit->point().z << " at " << at.x << ", " << at.y);
}

inline Lines look_down_everywhere(const Park &park, float between, int part = 0, int parts = 1) {
    const auto scene = park_scene(park);
    const auto extent = park_extent(park);
    Lines lines;
    for (int column = part;; column += parts) {
        const float x = extent.min.x + between * (static_cast<float>(column) + beside_the_joints);
        if (x >= extent.max.x)
            break;
        for (int row = 0;; ++row) {
            const float y = extent.min.y + between * (static_cast<float>(row) + beside_the_joints);
            if (y >= extent.max.y)
                break;
            look_down(scene.scene, park, {x, y}, lines);
        }
    }
    return lines;
}

}
