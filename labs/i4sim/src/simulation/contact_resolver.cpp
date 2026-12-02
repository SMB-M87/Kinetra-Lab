#include "i4sim/simulation/detail/contact_resolver.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace i4sim::detail {
using namespace kinetra;
namespace {
/// Whether two unrotated boxes lie apart or only touch, so that collide() finds no
/// penetration. For such boxes collide() computes each axis's overlap as below, and its
/// penetration is the smaller one, so it can be positive only when both are; this skips it,
/// with its validation of both bodies, for the near borders and the neighbors that do not
/// overlap, as kinetra::priority_steer() does. Any other pair is left to collide().
bool apart(const Body &a, const Body &b) {
    if (a.shape != Shape::box || b.shape != Shape::box || a.angle != 0 || b.angle != 0)
        return false;
    const float overlap_x = a.half_extents.x + b.half_extents.x - std::abs(b.position.x - a.position.x);
    const float overlap_y = a.half_extents.y + b.half_extents.y - std::abs(b.position.y - a.position.y);
    return overlap_x <= 0 || overlap_y <= 0;
}
} // namespace

void ContactResolver::list_borders(const FloorPlan &floor, std::size_t mover, NearBorders &near) {
    near.borders.clear();
    const auto borders = floor.borders();
    // The index returns the borders in ascending order, as a loop over every border would.
    borders_in(floor, borders_[mover], near.area(), ids_);
    for (const std::size_t j : ids_)
        if (distance_to_segment(near.position, borders[j].start, borders[j].end) <= near.reach)
            near.borders.push_back(j);
    near.listed = true;
}

const std::vector<std::pair<std::size_t, std::size_t>> &
ContactResolver::overlapping_pairs(const std::vector<Aabb> &boxes, bool finite_boxes) {
    auto &pairs = pairs_;
    pairs.clear();
    const std::size_t count = boxes.size();
    // A nonfinite box breaks the order the sweep relies on; every pair is tested then.
    if (!finite_boxes) {
        for (std::size_t i = 0; i < count; ++i)
            for (std::size_t j = i + 1; j < count; ++j)
                if (boxes[i].overlaps(boxes[j]))
                    pairs.emplace_back(i, j);
        return pairs;
    }
    // Movers sorted by the left edge of their box. Last tick's order is nearly right, as
    // movers move little in one tick, so an insertion sort costs about one comparison each.
    auto &order = sweep_order_;
    if (order.size() != count) {
        order.resize(count);
        std::iota(order.begin(), order.end(), std::size_t{0});
    }
    for (std::size_t a = 1; a < count; ++a) {
        const std::size_t id = order[a];
        const float left = boxes[id].min.x;
        std::size_t b = a;
        for (; b > 0 && boxes[order[b - 1]].min.x > left; --b)
            order[b] = order[b - 1];
        order[b] = id;
    }
    // A box overlaps on x exactly the boxes that start after its left edge and no later than
    // its right edge, since every box ends at or after it starts; overlaps() decides the rest.
    for (std::size_t a = 0; a < count; ++a) {
        const auto &box = boxes[order[a]];
        for (std::size_t b = a + 1; b < count && boxes[order[b]].min.x <= box.max.x; ++b)
            if (box.overlaps(boxes[order[b]]))
                pairs.push_back(std::minmax(order[a], order[b]));
    }
    std::sort(pairs.begin(), pairs.end());
    return pairs;
}

void ContactResolver::run(MotionTick &tick) {
    auto &goals = tick.goals;
    auto &movers = goals.fleet.movers;
    const auto walls = goals.floor.border_walls();
    const auto borders = goals.floor.borders();
    const auto border_boxes = goals.floor.border_boxes();
    // Count contacts before correction and resolve each unordered pair once.
    // Pairs are found in ascending order, every mover pair (i, j > i) before i's borders
    // (i, movers + j), so the tracker takes them sorted, without sorting.
    auto &touching = touching_;
    touching.clear();
    // Pairs are found on the bodies as integrated, so resolving one pair never changes which
    // pairs follow. Until a contact is resolved every mover's body is exactly that, and most
    // ticks resolve none, so the bodies are copied only before the first contact moves one.
    const std::size_t count = movers.size();
    auto &integrated = integrated_;
    auto &boxes = boxes_;
    integrated.clear();
    boxes.clear();
    auto body = [&](std::size_t k) -> const Body & {
        return integrated.empty() ? movers[k].body : integrated[k];
    };
    auto keep_integrated = [&] {
        if (integrated.empty())
            for (const auto &m : movers)
                integrated.push_back(m.body);
    };
    bool finite_boxes = true;
    for (std::size_t i = 0; i < count; ++i) {
        boxes.push_back(boxes_of_.of(i, movers[i].body));
        finite_boxes = finite_boxes && finite(boxes.back().min) && finite(boxes.back().max);
    }
    const auto &pairs = overlapping_pairs(boxes, finite_boxes);
    for (auto &m : movers)
        m.contacting = false;
    auto contact = [&](std::size_t a, std::size_t b) {
        movers[a].contacting = true;
        if (b < movers.size())
            movers[b].contacting = true;
        touching.push_back({a, b});
        ++contact_ticks_;
        ++movers[a].collision_ticks;
    };
    auto border_contact = [&](std::size_t i, std::size_t j) {
        if (auto c = collide(body(i), walls[j]); c && c->penetration > 0.0011f) {
            // The thin collision proxy extends 0.001 mm into free space;
            // touching that artificial skin is not a physical wall contact.
            c->penetration -= 0.001f;
            keep_integrated();
            contact(i, movers.size() + j);
            if (!movers[i].held) {
                // resolve_contact() takes both bodies to change; the floor's wall stays as it is.
                Body wall = walls[j];
                resolve_contact(movers[i].body, wall, *c);
                // The contact set the position: what its moves left over belongs to the old one.
                goals.fleet.progress[i].carry = {};
            }
        }
    };
    if (near_.size() < count)
        near_.resize(count);
    if (borders_.size() < count)
        borders_.resize(count);
    std::size_t next = 0;
    for (std::size_t i = 0; i < count; ++i) {
        for (; next < pairs.size() && pairs[next].first == i; ++next) {
            const std::size_t j = pairs[next].second;
            if (!apart(body(i), body(j)))
                if (auto c = collide(body(i), body(j)); c && c->penetration > 0) {
                    keep_integrated();
                    contact(i, j);
                    ++movers[j].collision_ticks;
                    auto &a = movers[i].body;
                    auto &b = movers[j].body;
                    // Held and parked movers are immovable: only the moving one is pushed out.
                    if (movers[i].held || !movers[i].moving())
                        a.motion = Motion::fixed;
                    if (movers[j].held || !movers[j].moving())
                        b.motion = Motion::fixed;
                    resolve_contact(a, b, *c);
                    goals.fleet.progress[i].carry = goals.fleet.progress[j].carry = {};
                    a.motion = b.motion = Motion::controlled;
                }
        }
        // A border reaches collide() when it is not apart() from the mover, its box overlaps
        // the mover's area and its segment lies within reach. The borders are the floor's and
        // never change, so a mover that stands still, as parked and processing ones do, has
        // those that pass the last two tests listed in its second tick at a place and skips
        // the search from then on. For a mover that moved, listing them costs more than the
        // contact tests: apart() first rejects nearly every candidate of its wider square,
        // and the other two tests then decide as the list would, so the same borders follow,
        // in the same ascending order.
        // By value: body(i) is movers[i].body until a contact of this tick moves it.
        const Vec2 position = body(i).position, half_extents = body(i).half_extents;
        auto &near = near_[i];
        const bool same_extents = near.valid && near.half_extents == half_extents;
        if (same_extents && near.position == position) {
            if (!near.listed)
                list_borders(goals.floor, i, near);
            for (const std::size_t j : near.borders)
                if (!apart(body(i), walls[j]))
                    border_contact(i, j);
            continue;
        }
        if (!same_extents) {
            // The margin covers the rounding of the distance to a segment.
            near.half_extents = half_extents;
            near.reach = length(half_extents) + .01f;
            near.limit = near.reach + border_search_margin_mm;
        }
        near.valid = true;
        near.listed = false;
        near.position = position;
        const Aabb area = near.area();
        // covers() is asked here first, inline: for a mover that moved it nearly always holds,
        // and the call of candidates() costs more than the walk over the few borders it finds.
        auto &known = borders_[i];
        const auto &near_candidates =
            known.covers(area) ? known.ids : candidates(goals.floor, known, area, ids_);
        for (const std::size_t j : near_candidates)
            if (!apart(body(i), walls[j]) && border_boxes[j].overlaps(area) &&
                distance_to_segment(position, borders[j].start, borders[j].end) <= near.reach)
                border_contact(i, j);
    }
    // A pair that did not touch in the last tick starts a contact. The tracker reports those
    // in ascending order, which is the order they were found in, so their events follow each
    // other in the log as the pairs do. Resolving a contact moves bodies only: what an event
    // says is the same after the last pair as when its own was found.
    tracker_.update(touching);
    collisions_ += tracker_.started().size();
    for (const ContactPair &pair : tracker_.started())
        goals.log.add_from([&] {
            SimulationEvent event{.tick = goals.tick, .kind = EventKind::contact};
            event.border = pair.second >= movers.size();
            event.movers = {pair.first, event.border ? pair.second - movers.size() : pair.second};
            event.passing = movers[pair.first].coordination.passing ||
                            (!event.border && movers[pair.second].coordination.passing);
            return event;
        });
}
} // namespace i4sim::detail
