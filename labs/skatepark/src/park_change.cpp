#include "skatepark/park_change.h"

#include "skatepark/surroundings.h"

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
constexpr float room_seen = 1, head_height = 1.5f, foot_room = 0.1f;
constexpr float searched_around = 12;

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

bool surroundings_differ(const Park &before, const Park &after) {
    const auto old = surroundings(before), now = surroundings(after);
    return !std::ranges::equal(old.trees, now.trees, {}, &Tree::foot, &Tree::foot);
}

std::optional<kinetra::SceneHit> below(const ParkScene &place, Vec2 at) {
    return place.scene.cast({kinetra::at_height(at, above_everything), {0, 0, -1}}, 2 * above_everything);
}

bool meets(const std::vector<Place> &taken, const kinetra::ConvexShape &body, float from, float to) {
    return std::ranges::any_of(taken, [&](const Place &each) {
        return each.top > from && each.bottom < to && kinetra::penetration(body, each.footprint);
    });
}

kinetra::ConvexShape standing_room(Vec2 at) {
    return kinetra::convex_hull(std::array{at}, beside_the_start);
}

class StartSearch {
  public:
    StartSearch(const Park &park, const ParkScene &place) : park_(park), place_(place) {
        taken_.reserve(park.size());
        for (const auto &part : park)
            taken_.push_back(places(part));
        outside_ = place.land;
        outside_.insert(outside_.end(), place.around.begin(), place.around.end());
        for (std::size_t part = 0; part < park.size(); ++part)
            if (park[part].kind == PartKind::terrain)
                outside_.insert(outside_.end(), place.parts[part].begin(), place.parts[part].end());
    }

    bool fits(Vec2 at) const {
        const auto floor = below(place_, at);
        if (!floor || std::ranges::find(outside_, floor->solid) != outside_.end() ||
            floor->surface.normal.z <= straight_up)
            return false;
        const float height = floor->point().z;
        for (int turn = 0; turn < turns; ++turn) {
            const auto near = below(place_, at + heading(turn) * beside_the_start);
            if (!near || near->surface.normal.z <= straight_up ||
                std::abs(near->point().z - height) > touching)
                return false;
        }
        const auto part = part_of(place_, floor->solid);
        const auto body = standing_room(at);
        for (std::size_t other = 0; other < park_.size(); ++other)
            if (other != part && park_[other].kind != PartKind::terrain &&
                meets(taken_[other], body, height + touching, height + head_height))
                return false;
        return true;
    }

  private:
    const Park &park_;
    const ParkScene &place_;
    std::vector<std::vector<Place>> taken_;
    std::vector<kinetra::SolidHandle> outside_;
};

Vec2 closest_inside(const Part &part, Vec2 at) {
    const auto box = extent(part);
    const auto own = in_part(part, at);
    const auto inside = [](float value, float low, float high) {
        const float middle = (low + high) / 2;
        return std::clamp(value, std::min(low + off_the_edge, middle), std::max(high - off_the_edge, middle));
    };
    return in_park(part, {inside(own.x, box.min.x, box.max.x), inside(own.y, box.min.y, box.max.y)});
}

const std::vector<Vec2> &steps_around() {
    static const std::vector<Vec2> steps = [] {
        constexpr int far = static_cast<int>(searched_around / beside_the_start);
        std::vector<Vec2> found;
        for (int x = -far; x <= far; ++x)
            for (int y = -far; y <= far; ++y)
                found.push_back(Vec2{static_cast<float>(x), static_cast<float>(y)} * beside_the_start);
        std::ranges::stable_sort(found, {}, [](Vec2 aside) { return kinetra::length(aside); });
        return found;
    }();
    return steps;
}

float room_at(const kinetra::SolidScene &scene, Vec3 at) {
    const auto near = scene.nearest(at, room_seen);
    return near ? near->surface.distance : room_seen;
}

void hold_again(kinetra::RollingState &board, const kinetra::SolidScene &scene, const Room &before,
                const Room &now) {
    const auto again = [&](auto &contact) {
        if (!contact || scene.contains(contact->solid))
            return;
        for (std::size_t part = 0; part < before.solids.size(); ++part) {
            const auto &old = before.solids[part];
            const auto at = std::ranges::find(old, contact->solid);
            if (at == old.end())
                continue;
            contact->solid = now.solids[part][static_cast<std::size_t>(at - old.begin())];
            return;
        }
        contact.reset();
    };
    std::ranges::for_each(board.slides, again);
    std::ranges::for_each(board.wheels, again);
    again(board.weight_contact);
    again(board.board_contact);
}

}

ParkChange park_change(const Park &before, const Park &after) {
    ParkChange change{.kept = std::vector<std::optional<std::size_t>>(after.size()),
                      .land = land_differs(before, after),
                      .around = surroundings_differ(before, after)};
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
    const auto renew = [&](std::vector<kinetra::SolidHandle> &old, std::vector<kinetra::Solid> now) {
        for (const auto solid : std::exchange(old, {}))
            place.scene.remove(solid);
        for (auto &each : now)
            old.push_back(place.scene.insert(std::move(each)));
    };
    if (change.land)
        renew(place.land, land_around(after));
    if (change.around)
        renew(place.around, solids(surroundings(after)));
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
    const StartSearch search(park, place);
    if (search.fits(wanted.place))
        return wanted;
    std::optional<Vec2> best;
    for (const auto &part : park)
        for (const Vec2 at : {closest_inside(part, wanted.place), part.place})
            if ((!best || kinetra::distance(at, wanted.place) < kinetra::distance(*best, wanted.place)) &&
                search.fits(at))
                best = at;
    const float reach =
        best ? std::min(kinetra::distance(*best, wanted.place), searched_around) : searched_around;
    for (const Vec2 aside : steps_around())
        if (kinetra::length(aside) >= reach)
            break;
        else if (search.fits(wanted.place + aside))
            return {wanted.place + aside, wanted.turn};
    return {best.value_or(wanted.place), wanted.turn};
}

Room room_around(const Park &park, const ParkScene &place, const RiderState &ride) {
    const Vec3 board = ride.board.pose().position;
    Room room{room_at(place.scene, board), room_at(place.scene, board + Vec3{0, 0, head_height}), {}, {}};
    const auto body = standing_room({board.x, board.y});
    for (std::size_t part = 0; part < park.size(); ++part)
        if (park[part].kind != PartKind::terrain &&
            meets(places(park[part]), body, board.z - foot_room, board.z + head_height)) {
            room.parts.push_back(park[part]);
            room.solids.push_back(place.parts[part]);
        }
    return room;
}

Rider ride_on(const Park &park, const ParkScene &place, const Rider &rider, const Spot &start,
              const Room &before) {
    Rider next(place.scene, start);
    auto ride = rider.state();
    const auto now = room_around(park, place, ride);
    const auto same = [](float one, float other) { return std::abs(one - other) <= touching; };
    if (ride.stance == Stance::fallen || before.parts != now.parts || !same(before.at_board, now.at_board) ||
        !same(before.at_head, now.at_head)) {
        auto anew = next.state();
        anew.ticks = ride.ticks;
        anew.falls = ride.falls;
        anew.pops = ride.pops;
        anew.tricks.landed = ride.tricks.landed;
        next.state(anew);
        return next;
    }
    hold_again(ride.board, place.scene, before, now);
    ride.safe = next.state().safe;
    ride.next_safe = next.state().next_safe;
    ride.safe_age = 0;
    ride.proven = false;
    next.state(ride);
    return next;
}

}
