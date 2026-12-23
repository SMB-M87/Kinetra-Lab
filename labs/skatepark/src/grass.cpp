#include "skatepark/grass.h"

#include "skatepark/pieces.h"

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace skatepark {
namespace {

using kinetra::Vec2;
using kinetra::Vec3;
using Triangle = std::array<Vec3, 3>;

struct Foot {
    kinetra::ConvexShape shape;
    kinetra::Aabb box;
    float height;
};

kinetra::Aabb around(std::span<const Vec2> points) {
    kinetra::Aabb box{points.front(), points.front()};
    for (const Vec2 point : points)
        box = box.merged({point, point});
    return box;
}

std::optional<kinetra::ConvexShape> above(const Triangle &triangle, float height) {
    std::vector<Vec2> points;
    for (std::size_t each = 0; each < triangle.size(); ++each) {
        const Vec3 a = triangle.at(each), b = triangle.at((each + 1) % triangle.size());
        if (a.z > height)
            points.push_back({a.x, a.y});
        if ((a.z > height) != (b.z > height)) {
            const Vec3 level = kinetra::lerp(a, b, (height - a.z) / (b.z - a.z));
            points.push_back({level.x, level.y});
        }
    }
    if (points.empty())
        return std::nullopt;
    return kinetra::convex_hull(points);
}

bool covers(const Triangle &triangle, const Foot &foot) {
    const std::array seen{Vec2{triangle[0].x, triangle[0].y}, Vec2{triangle[1].x, triangle[1].y},
                          Vec2{triangle[2].x, triangle[2].y}};
    if (!around(seen).overlaps(foot.box))
        return false;
    const auto high = above(triangle, foot.height + touching);
    const auto depth = high ? kinetra::penetration(*high, foot.shape) : std::nullopt;
    return depth && depth->depth > touching;
}

bool covers(const kinetra::Solid &land, const Foot &foot) {
    const auto &field = std::get<kinetra::Field>(land.shape());
    const auto corner = [&](std::size_t column, std::size_t row) {
        return kinetra::to_world(land.pose(), field.corner(column, row));
    };
    for (std::size_t row = 0; row + 1 < field.grid().y.size(); ++row)
        for (std::size_t column = 0; column + 1 < field.grid().x.size(); ++column) {
            const Vec3 low = corner(column, row), high = corner(column + 1, row + 1);
            if (covers({low, corner(column + 1, row), high}, foot) ||
                covers({low, high, corner(column, row + 1)}, foot))
                return true;
        }
    return false;
}

}

bool under_the_grass(const Park &park, const Part &part) {
    const auto terrain = std::ranges::find(park, PartKind::terrain, &Part::kind);
    if (terrain == park.end() || part.kind == PartKind::terrain)
        return false;
    auto land = land_around(park);
    for (auto &each : solids(*terrain))
        land.push_back(std::move(each.solid));
    return std::ranges::any_of(places(part), [&](const Place &place) {
        const Foot foot{place.footprint, around(place.footprint.core()), place.bottom};
        return std::ranges::any_of(land, [&](const auto &each) { return covers(each, foot); });
    });
}

}
