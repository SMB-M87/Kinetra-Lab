#include "skatepark/park_change.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace skatepark {
namespace {

using kinetra::Vec2;
using kinetra::Vec3;

constexpr float above_everything = 100, straight_up = 0.99f;
constexpr float beside_the_start = 0.5f, off_the_edge = 1;
constexpr float room_seen = 1, head_height = 1.5f;

const Part *first_terrain(const Park &park) {
    const auto found = std::ranges::find(park, PartKind::terrain, &Part::kind);
    return found == park.end() ? nullptr : &*found;
}

bool land_differs(const Park &before, const Park &after) {
    const auto *old = first_terrain(before), *now = first_terrain(after);
    if (old && now)
        return *old != *now;
    if (old || now)
        return true;
    const auto was = park_extent(before), is = park_extent(after);
    return !(was.min.x == is.min.x && was.min.y == is.min.y && was.max.x == is.max.x &&
             was.max.y == is.max.y);
}

std::optional<kinetra::SceneHit> below(const ParkScene &place, Vec2 at) {
    return place.scene.cast({kinetra::at_height(at, above_everything), {0, 0, -1}}, 2 * above_everything);
}

bool can_start(const Park &park, const ParkScene &place, Vec2 at) {
    const auto floor = below(place, at);
    const auto part = floor ? part_of(place, floor->solid) : std::nullopt;
    if (!part || park[*part].kind == PartKind::terrain)
        return false;
    constexpr std::array around{Vec2{0, 0}, Vec2{beside_the_start, 0}, Vec2{-beside_the_start, 0},
                                Vec2{0, beside_the_start}, Vec2{0, -beside_the_start}};
    return std::ranges::all_of(around, [&](Vec2 aside) {
        const auto near = below(place, at + aside);
        return near && near->surface.normal.z > straight_up &&
               std::abs(near->point().z - floor->point().z) <= touching;
    });
}

Vec2 closest_inside(const Part &part, Vec2 at) {
    const auto box = extent(part);
    const auto own = in_part(part, at);
    const auto inside = [](float value, float low, float high) {
        const float middle = (low + high) / 2;
        return std::clamp(value, std::min(low + off_the_edge, middle), std::max(high - off_the_edge, middle));
    };
    return in_park(part, {inside(own.x, box.min.x, box.max.x), inside(own.y, box.min.y, box.max.y)});
}

float room_at(const kinetra::SolidScene &scene, Vec3 at) {
    const auto near = scene.nearest(at, room_seen);
    return near ? near->surface.distance : room_seen;
}

bool holds_only(const kinetra::SolidScene &scene, const kinetra::RollingState &board) {
    const auto there = [&](const auto &contact) { return !contact || scene.contains(contact->solid); };
    return std::ranges::all_of(board.slides, there) && std::ranges::all_of(board.wheels, there) &&
           there(board.weight_contact);
}

}

ParkChange park_change(const Park &before, const Park &after) {
    ParkChange change{.kept = std::vector<std::optional<std::size_t>>(after.size()),
                      .land = land_differs(before, after)};
    std::size_t old = 0;
    for (std::size_t now = 0; now < after.size() && old < before.size();) {
        const auto left = before.size() - old, coming = after.size() - now;
        if (before[old] == after[now])
            change.kept[now++] = old++;
        else if (left > coming)
            ++old;
        else if (left < coming)
            ++now;
        else {
            ++old;
            ++now;
        }
    }
    return change;
}

void change_scene(ParkScene &place, const Park &after, const ParkChange &change) {
    std::vector<std::vector<kinetra::SolidHandle>> parts(after.size());
    for (std::size_t now = 0; now < after.size(); ++now)
        if (const auto old = change.kept[now])
            parts[now] = std::exchange(place.parts[*old], {});
    for (const auto &gone : place.parts)
        for (const auto solid : gone)
            place.scene.remove(solid);
    for (std::size_t now = 0; now < after.size(); ++now)
        if (!change.kept[now])
            for (auto &each : solids(after[now]))
                parts[now].push_back(place.scene.insert(std::move(each.solid)));
    place.parts = std::move(parts);
    if (!change.land)
        return;
    for (const auto solid : std::exchange(place.land, {}))
        place.scene.remove(solid);
    for (auto &each : land_around(after))
        place.land.push_back(place.scene.insert(std::move(each)));
}

std::optional<std::size_t> part_of(const ParkScene &place, kinetra::SolidHandle solid) {
    for (std::size_t part = 0; part < place.parts.size(); ++part)
        if (std::ranges::find(place.parts[part], solid) != place.parts[part].end())
            return part;
    return std::nullopt;
}

std::optional<std::size_t> part_under(const ParkScene &place, Vec2 at) {
    const auto hit = below(place, at);
    return hit ? part_of(place, hit->solid) : std::nullopt;
}

Spot nearest_start(const Park &park, const ParkScene &place, const Spot &wanted) {
    if (can_start(park, place, wanted.place))
        return wanted;
    std::optional<Vec2> best;
    for (const auto &part : park)
        for (const Vec2 at : {closest_inside(part, wanted.place), part.place})
            if ((!best || kinetra::distance(at, wanted.place) < kinetra::distance(*best, wanted.place)) &&
                can_start(park, place, at))
                best = at;
    return {best.value_or(wanted.place), wanted.turn};
}

Room room_around(const kinetra::SolidScene &scene, const RiderState &ride) {
    const Vec3 board = ride.board.pose().position;
    return {room_at(scene, board), room_at(scene, board + Vec3{0, 0, head_height})};
}

Rider ride_on(const ParkScene &place, const Rider &rider, const Spot &start, const Room &before) {
    Rider next(place.scene, start);
    auto ride = rider.state();
    const auto now = room_around(place.scene, ride);
    const auto same = [](float one, float other) { return std::abs(one - other) <= touching; };
    if (!same(before.at_board, now.at_board) || !same(before.at_head, now.at_head) ||
        !holds_only(place.scene, ride.board)) {
        auto anew = next.state();
        anew.ticks = ride.ticks;
        anew.falls = ride.falls;
        anew.pops = ride.pops;
        anew.tricks.landed = ride.tricks.landed;
        next.state(anew);
        return next;
    }
    ride.safe = next.state().safe;
    ride.next_safe = next.state().next_safe;
    ride.safe_age = 0;
    ride.proven = false;
    next.state(ride);
    return next;
}

}
