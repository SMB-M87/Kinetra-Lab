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

enum class Side { above, below };

std::optional<kinetra::ConvexShape> cut(const Triangle &triangle, float height, Side side) {
    std::vector<Vec2> points;
    for (std::size_t each = 0; each < triangle.size(); ++each) {
        const Vec3 a = triangle.at(each), b = triangle.at((each + 1) % triangle.size());
        if ((a.z > height) == (side == Side::above))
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

bool lies_over(const Triangle &triangle, const Foot &foot, Side side) {
    const std::array seen{Vec2{triangle[0].x, triangle[0].y}, Vec2{triangle[1].x, triangle[1].y},
                          Vec2{triangle[2].x, triangle[2].y}};
    if (!around(seen).overlaps(foot.box))
        return false;
    const auto piece = cut(triangle, foot.height + touching, side);
    const auto depth = piece ? kinetra::penetration(*piece, foot.shape) : std::nullopt;
    return depth && depth->depth > touching;
}

struct Cells {
    std::size_t first, end;
};

Cells cells_between(const std::vector<float> &lines, float low, float high) {
    const auto at = [&](auto line) { return static_cast<std::size_t>(line - lines.begin()); };
    const auto first = at(std::ranges::upper_bound(lines, low));
    return {first - std::min<std::size_t>(first, 1),
            std::min(at(std::ranges::lower_bound(lines, high)), lines.size() - 1)};
}

bool lies_over(const kinetra::Solid &land, const Foot &foot, Side side) {
    const auto &field = std::get<kinetra::Field>(land.shape());
    const auto corner = [&](std::size_t column, std::size_t row) {
        return kinetra::to_world(land.pose(), field.corner(column, row));
    };
    std::vector<Vec2> beneath;
    for (const Vec2 point : foot.shape.core()) {
        const Vec3 local = kinetra::to_local(land.pose(), kinetra::at_height(point, 0));
        beneath.push_back({local.x, local.y});
    }
    const auto box = around(beneath);
    const auto rows = cells_between(field.grid().y, box.min.y, box.max.y);
    const auto columns = cells_between(field.grid().x, box.min.x, box.max.x);
    for (auto row = rows.first; row < rows.end; ++row)
        for (auto column = columns.first; column < columns.end; ++column) {
            const Vec3 low = corner(column, row), high = corner(column + 1, row + 1);
            if (lies_over({low, corner(column + 1, row), high}, foot, side) ||
                lies_over({low, high, corner(column, row + 1)}, foot, side))
                return true;
        }
    return false;
}

bool lies_over(const std::vector<kinetra::Solid> &land, const Place &place, Side side) {
    const Foot foot{place.footprint, around(place.footprint.core()), place.bottom};
    return std::ranges::any_of(land, [&](const auto &each) { return lies_over(each, foot, side); });
}

std::vector<kinetra::Solid> all_land(const Park &park, const Part &terrain) {
    auto land = land_around(park);
    for (auto &each : solids(terrain))
        land.push_back(std::move(each.solid));
    return land;
}

}

bool under_the_grass(const Park &park, const Part &part) {
    const auto terrain = std::ranges::find(park, PartKind::terrain, &Part::kind);
    if (terrain == park.end() || part.kind == PartKind::terrain)
        return false;
    const auto land = all_land(park, *terrain);
    return std::ranges::any_of(places(part),
                               [&](const Place &place) { return lies_over(land, place, Side::above); });
}

std::vector<std::size_t> floors_hidden_by_the_grass(const Park &park, std::span<const std::size_t> changed) {
    const auto terrain = std::ranges::find(park, PartKind::terrain, &Part::kind);
    if (terrain == park.end())
        return {};
    std::vector<std::size_t> hidden;
    const bool new_grass =
        std::ranges::any_of(changed, [&](std::size_t at) { return park[at].kind == PartKind::terrain; });
    for (std::size_t at = 0; at < park.size(); ++at)
        if (park[at].kind == PartKind::ground &&
            (new_grass || std::ranges::find(changed, at) != changed.end()))
            hidden.push_back(at);
    if (hidden.empty())
        return hidden;
    const auto land = all_land(park, *terrain);
    std::erase_if(hidden, [&](std::size_t at) {
        const auto taken = places(park[at]);
        const auto lies_on = [&](Side side) {
            return std::ranges::any_of(taken,
                                       [&](const Place &place) { return lies_over(land, place, side); });
        };
        return lies_on(Side::below) || !lies_on(Side::above);
    });
    return hidden;
}

}
