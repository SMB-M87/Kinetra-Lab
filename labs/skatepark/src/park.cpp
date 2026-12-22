#include "skatepark/park.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <utility>

namespace skatepark {
namespace {

constexpr float smallest_gap = 0.05f;

bool level(float a, float b) {
    return std::abs(a - b) <= touching;
}

bool floor_part(const Part &part) {
    return part.kind == PartKind::ground || part.kind == PartKind::terrain;
}

bool slopes(const Part &part) {
    return part.kind == PartKind::bank || part.kind == PartKind::stairs;
}

bool floor_above_ground(const Part &part) {
    return part.kind == PartKind::platform || part.kind == PartKind::pad;
}

float ramp_start(const Part &slope) {
    return extent(slope).min.x + slope.sizes[Size::deck];
}

bool starts_on(const Part &upper, const Part &slope) {
    return upper.sizes[Size::drop] > 0 && slopes(slope) && level(top(slope), upper.base);
}

bool runs_down(const Part &upper, const Part &slope) {
    if (!starts_on(upper, slope) || upper.turn != slope.turn ||
        !level(slope.base, upper.base - upper.sizes[Size::drop]) ||
        !level(upper.sizes[Size::run], ramp_run(slope)))
        return false;
    const float bend = extent(upper).max.x - upper.sizes[Size::run];
    return level(in_part(slope, in_park(upper, {bend, 0})).x, ramp_start(slope));
}

bool overlap(const kinetra::ConvexShape &a, const kinetra::ConvexShape &b) {
    const auto depth = kinetra::penetration(a, b);
    return depth && depth->depth > touching;
}

bool meet(const Place &a, const Place &b) {
    return a.bottom < b.top - touching && b.bottom < a.top - touching && overlap(a.footprint, b.footprint);
}

using Places = std::vector<Place>;

template <class Rule> bool any_pair(const Places &a, const Places &b, Rule rule) {
    return std::ranges::any_of(a, [&](const Place &mine) {
        return std::ranges::any_of(b, [&](const Place &other) { return rule(mine, other); });
    });
}

bool may_share_a_place(const Part &a, const Places &places_a, const Part &b, const Places &places_b) {
    if (floor_part(a) || floor_part(b))
        return a.kind != b.kind || !any_pair(places_a, places_b, [](const Place &mine, const Place &other) {
                   return overlap(mine.footprint, other.footprint);
               });
    return runs_down(a, b) || runs_down(b, a) || !any_pair(places_a, places_b, meet);
}

struct Floor {
    const Part *part;
    kinetra::Aabb box;
};

bool lies_on(const Floor &floor, kinetra::Vec2 place) {
    const auto at = in_part(*floor.part, place);
    const auto box = floor.box.expanded({touching, touching});
    return at.x >= box.min.x && at.x <= box.max.x && at.y >= box.min.y && at.y <= box.max.y;
}

bool covered(const Part &part, const kinetra::Aabb &foot, std::span<const Floor> floors) {
    const std::array corners{in_park(part, foot.min), in_park(part, {foot.max.x, foot.min.y}),
                             in_park(part, foot.max), in_park(part, {foot.min.x, foot.max.y})};
    const auto holds = [](const Floor &floor) {
        return [&floor](kinetra::Vec2 corner) { return lies_on(floor, corner); };
    };
    if (std::ranges::any_of(floors,
                            [&](const Floor &floor) { return std::ranges::all_of(corners, holds(floor)); }))
        return true;
    if (!std::ranges::all_of(corners, [&](kinetra::Vec2 corner) {
            return std::ranges::any_of(floors, [&](const Floor &floor) { return lies_on(floor, corner); });
        }))
        return false;
    const auto middle = foot.center(), half = foot.half_extents();
    const bool longer = half.x >= half.y;
    if (std::max(half.x, half.y) * 2 <= smallest_gap)
        return true;
    auto first = foot, second = foot;
    if (longer)
        first.max.x = second.min.x = middle.x;
    else
        first.max.y = second.min.y = middle.y;
    return covered(part, first, floors) && covered(part, second, floors);
}

template <class Counts>
std::optional<ParkProblem> footing_problem(const Park &park, std::size_t at, Counts counts) {
    const Part &part = park[at];
    if (part.base <= touching)
        return std::nullopt;
    std::optional<std::size_t> below;
    bool hangs = false, in_the_air = false;
    for (const auto &piece : pieces(part)) {
        const bool run = piece.bottom < 0;
        const float bottom = part.base + piece.bottom;
        const auto foot = outline(part, piece.box);
        std::vector<Floor> floors, ramps;
        for (std::size_t other = 0; other < park.size(); ++other) {
            const Part &lower = park[other];
            if (other == at || !counts(other))
                continue;
            const bool along = runs_down(part, lower);
            if (!along && !(floor_above_ground(lower) && level(top(lower), bottom)))
                continue;
            auto box = extent(lower);
            if (!overlap(foot, outline(lower, box)))
                continue;
            if (along && run)
                box.min.x = ramp_start(lower);
            else if (along)
                box.max.x = ramp_start(lower);
            (along && run ? ramps : floors).push_back({&lower, box});
            if ((along || !run) && !below)
                below = other;
        }
        const bool on_ground = ramps.empty() && bottom <= touching;
        if (on_ground || covered(part, piece.box, ramps.empty() ? floors : ramps))
            continue;
        (run && ramps.empty() ? in_the_air : hangs) = true;
    }
    const std::string kind(name(part.kind));
    if (!below)
        return ParkProblem{at, std::nullopt, kind + " stands on nothing"};
    if (hangs)
        return ParkProblem{at, below,
                           kind + " hangs over the edge of the " + std::string(name(park[*below].kind))};
    if (in_the_air)
        return ParkProblem{at, std::nullopt, kind + " ends in the air"};
    return std::nullopt;
}

std::string shared_place(const Part &a, const Part &b) {
    const auto off_the_slope = [](const Part &upper, const Part &slope) {
        return std::string(name(upper.kind)) + " does not follow the " + std::string(name(slope.kind));
    };
    if (starts_on(a, b))
        return off_the_slope(a, b);
    if (starts_on(b, a))
        return off_the_slope(b, a);
    return std::string(name(a.kind)) + " and " + std::string(name(b.kind)) + " take the same place";
}

}

bool may_carry(const Part &lower, const Part &upper) {
    return floor_above_ground(lower) || (upper.sizes[Size::drop] > 0 && slopes(lower));
}

bool carries(const Part &lower, const Part &upper) {
    return runs_down(upper, lower) || (floor_above_ground(lower) && level(top(lower), upper.base));
}

std::vector<ParkProblem> park_problems(const Park &park) {
    std::vector<std::size_t> all(park.size());
    std::iota(all.begin(), all.end(), std::size_t{0});
    return park_problems(park, all);
}

std::vector<ParkProblem> park_problems(const Park &park, std::span<const std::size_t> changed) {
    std::vector<ParkProblem> problems;
    if (park.size() > most_parts)
        return {{most_parts, std::nullopt,
                 "the park is full: it holds at most " + std::to_string(most_parts) + " parts"}};
    std::vector<bool> asked(park.size());
    for (const auto at : changed) {
        asked.at(at) = true;
        if (auto problem = size_problem(park[at]))
            problems.push_back({at, std::nullopt, std::move(*problem)});
    }
    if (!problems.empty())
        return problems;
    std::vector<Places> taken;
    taken.reserve(park.size());
    for (const auto &part : park)
        taken.push_back(places(part));
    for (std::size_t a = 0; a < park.size(); ++a)
        for (std::size_t b = a + 1; b < park.size(); ++b)
            if ((asked[a] || asked[b]) && !may_share_a_place(park[a], taken[a], park[b], taken[b]))
                problems.push_back({a, b, shared_place(park[a], park[b])});
    const auto over_a_changed_slope = [&](const Part &part) {
        return part.sizes[Size::drop] > 0 &&
               std::ranges::any_of(changed, [&](std::size_t at) { return runs_down(part, park[at]); });
    };
    for (std::size_t at = 0; at < park.size(); ++at)
        if (asked[at] || over_a_changed_slope(park[at]))
            if (auto problem = footing_problem(park, at, [](std::size_t) { return true; }))
                problems.push_back(std::move(*problem));
    return problems;
}

std::vector<std::size_t> standing_with(const Park &park, std::size_t part) {
    std::vector<bool> gone(park.size());
    gone.at(part) = true;
    const auto stays = [&gone](std::size_t at) { return !gone[at]; };
    std::vector<std::size_t> together{part};
    for (std::size_t next = 0; next < together.size(); ++next) {
        const Part &lower = park[together[next]];
        const auto below = footprint(lower);
        for (std::size_t at = 0; at < park.size(); ++at)
            if (!gone[at] && park[at].base > touching && may_carry(lower, park[at]) &&
                overlap(below, footprint(park[at])) && footing_problem(park, at, stays)) {
                gone[at] = true;
                together.push_back(at);
            }
    }
    std::ranges::sort(together);
    return together;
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
