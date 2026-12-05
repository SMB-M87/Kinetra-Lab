#include "i4sim/simulation/detail/contact_resolver.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <cmath>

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
    borders_[mover].query(floor.border_index(), near.area(), border_slack_mm * floor.length_scale(), ids_);
    for (const std::size_t j : ids_)
        if (distance_to_segment(near.position, borders[j].start, borders[j].end) <= near.reach)
            near.borders.push_back(j);
    near.listed = true;
}

void ContactResolver::run(MotionTick &tick) {
    auto &goals = tick.goals;
    auto &movers = goals.fleet.movers;
    const auto &motion = goals.motion;
    const auto settings = motion.contact();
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
    for (std::size_t i = 0; i < count; ++i)
        boxes.push_back(boxes_of_.of(i, movers[i].body));
    const auto pairs = sweep_.pairs(boxes);
    for (auto &m : movers)
        m.contacting = false;
    auto contact = [&](std::size_t a, std::size_t b) {
        movers[a].contacting = true;
        if (b < movers.size())
            movers[b].contacting = true;
        touching.push_back({a, b});
        ++contact_ticks_;
        if (b >= movers.size())
            ++border_contact_ticks_;
        ++movers[a].collision_ticks;
    };
    auto border_contact = [&](std::size_t i, std::size_t j) {
        if (auto c = collide(body(i), walls[j], settings); c && c->penetration > motion.scaled(0.0011f)) {
            // The thin collision proxy extends 0.001 mm into free space;
            // touching that artificial skin is not a physical wall contact. The skin, and the
            // 0.0001 mm beyond it that counts, are model thresholds of the wall, sized with
            // SAFETY STOP's border gap: they stay in millimeters, though the rounding guards are
            // relative, as the gap does (safety_stop.cpp).
            c->penetration -= motion.scaled(0.001f);
            keep_integrated();
            contact(i, movers.size() + j);
            if (!movers[i].operator_held) {
                // resolve_contact() takes both bodies to change; the floor's wall stays as it is.
                Body wall = walls[j];
                resolve_contact(movers[i].body, wall, *c, settings);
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
                if (auto c = collide(body(i), body(j), settings); c && c->penetration > 0) {
                    keep_integrated();
                    contact(i, j);
                    ++movers[j].collision_ticks;
                    auto &a = movers[i].body;
                    auto &b = movers[j].body;
                    // Held and parked movers are immovable: only the moving one is pushed out.
                    if (movers[i].operator_held || !movers[i].moving())
                        a.motion = Motion::fixed;
                    if (movers[j].operator_held || !movers[j].moving())
                        b.motion = Motion::fixed;
                    resolve_contact(a, b, *c, settings);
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
            near.reach = length(half_extents) + motion.scaled(.01f);
            near.limit = near.reach + motion.scaled(border_search_margin_mm);
        }
        near.valid = true;
        near.listed = false;
        near.position = position;
        const Aabb area = near.area();
        // covers() is asked here first, inline: for a mover that moved it nearly always holds,
        // and the call of candidates() costs more than the walk over the few borders it finds.
        auto &known = borders_[i];
        const auto &near_candidates =
            known.covers(area)
                ? known.ids()
                : known.candidates(goals.floor.border_index(), area, motion.scaled(border_slack_mm), ids_);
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
