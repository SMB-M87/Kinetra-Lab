#include "skatepark/park.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace skatepark {
namespace {

constexpr float touching = 0.01f;

bool level(float a, float b) {
    return std::abs(a - b) <= touching;
}

bool floor_part(const Part &part) {
    return part.kind == PartKind::ground || part.kind == PartKind::terrain;
}

bool runs_down(const Part &upper, const Part &slope) {
    const float drop = upper.sizes[Size::drop];
    return drop > 0 && upper.turn == slope.turn &&
           (slope.kind == PartKind::bank || slope.kind == PartKind::stairs) &&
           level(top(slope), upper.base) && level(slope.base, upper.base - drop);
}

bool overlap(const kinetra::ConvexShape &a, const kinetra::ConvexShape &b) {
    const auto depth = kinetra::penetration(a, b);
    return depth && depth->depth > touching;
}

bool meet(const Place &a, const Place &b) {
    return a.bottom < b.top - touching && b.bottom < a.top - touching && overlap(a.footprint, b.footprint);
}

bool may_share_a_place(const Part &a, const Part &b) {
    if (floor_part(a) || floor_part(b))
        return a.kind != b.kind;
    if (runs_down(a, b) || runs_down(b, a))
        return true;
    const auto others = places(b);
    return std::ranges::none_of(places(a), [&](const Place &mine) {
        return std::ranges::any_of(others, [&](const Place &other) { return meet(mine, other); });
    });
}

}

bool carries(const Part &lower, const Part &upper) {
    if (runs_down(upper, lower))
        return true;
    return (lower.kind == PartKind::platform || lower.kind == PartKind::pad) && level(top(lower), upper.base);
}

std::vector<ParkProblem> park_problems(const Park &park) {
    std::vector<ParkProblem> problems;
    for (std::size_t at = 0; at < park.size(); ++at)
        if (auto problem = size_problem(park[at]))
            problems.push_back({at, std::nullopt, std::move(*problem)});
    if (!problems.empty())
        return problems;
    std::vector<kinetra::ConvexShape> footprints;
    footprints.reserve(park.size());
    for (const auto &part : park)
        footprints.push_back(footprint(part));
    std::vector<bool> carried(park.size());
    for (std::size_t a = 0; a < park.size(); ++a)
        for (std::size_t b = a + 1; b < park.size(); ++b) {
            if (!overlap(footprints[a], footprints[b]))
                continue;
            if (!may_share_a_place(park[a], park[b]))
                problems.push_back({a, b,
                                    std::string(name(park[a].kind)) + " and " +
                                        std::string(name(park[b].kind)) + " take the same place"});
            carried[a] = carried[a] || carries(park[b], park[a]);
            carried[b] = carried[b] || carries(park[a], park[b]);
        }
    for (std::size_t at = 0; at < park.size(); ++at)
        if (park[at].base > touching && !carried[at])
            problems.push_back({at, std::nullopt, std::string(name(park[at].kind)) + " stands on nothing"});
    return problems;
}

kinetra::Aabb park_extent(const Park &park) {
    std::optional<kinetra::Aabb> whole;
    for (const auto &part : park) {
        const auto shape = footprint(part);
        for (const auto corner : shape.core()) {
            const kinetra::Aabb point{corner, corner};
            whole = whole ? whole->merged(point) : point;
        }
    }
    return whole.value_or(kinetra::Aabb{{-1, -1}, {1, 1}});
}

}
