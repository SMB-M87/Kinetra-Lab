#include "i4sim/simulation/detail/planning.h"
#include "i4sim/simulation/detail/parking.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <ranges>
#include <string_view>
#include <tuple>
#include <utility>

namespace i4sim::detail {
using namespace kinetra;
double claimed_until(const MoverPlan &plan) {
    return plan.claimed.back().end;
}

PlanningTimes planning_times(Vec2 cell, double speed) {
    const double longest_road = 2 * length(cell);
    const double stretch = std::max(1., longest_road / speed / planning_horizon_seconds);
    return {stretch * planning_horizon_seconds, stretch * plan_wait_seconds, stretch * plan_interval_seconds};
}

Vec2 planned_position(const MoverPlan &plan, double time) {
    const auto next = std::ranges::find_if(
        plan.claimed, [time](const TrajectorySegment &segment) { return segment.start > time; });
    return next == plan.claimed.begin() ? plan.position : position_at(*std::prev(next), time);
}

namespace {
constexpr double forever = std::numeric_limits<double>::infinity();

auto rank(const Fleet &fleet, std::size_t index) {
    const Mover &mover = fleet.movers[index];
    return std::tuple{!mover.product, mover.product.value_or(0), std::string_view(mover.definition.id)};
}

struct Claim {
    PlanningShape shape;
    std::vector<TrajectorySegment> segments;
};

bool in_tight_place(const MoverPlan &plan, const TrajectorySegment &segment) {
    const auto touches = [&](Vec2 place) { return segment.from == place || segment.to == place; };
    return (plan.start_tight && touches(plan.position)) || (plan.goal_tight && touches(plan.destination));
}

PlanningShape shape_at(const MoverPlan &plan, const TrajectorySegment &segment) {
    return {plan.shape.shape, in_tight_place(plan, segment) ? 0 : plan.shape.margin};
}

std::array<Claim, 2> claims(const MoverPlan &plan, double now) {
    std::array<Claim, 2> result{Claim{plan.shape, {}}, Claim{{plan.shape.shape, 0}, {}}};
    for (const TrajectorySegment &segment : plan.claimed)
        if (segment.end >= now)
            result[in_tight_place(plan, segment) ? 1 : 0].segments.push_back(segment);
    return result;
}

bool moves(const TrajectorySegment &segment) {
    return segment.from != segment.to;
}

std::span<const TrajectorySegment> after_the_claim(const MoverPlan &plan) {
    auto next = plan.segments.begin();
    for (auto driven = std::ranges::count_if(plan.claimed, moves); driven > 0; ++next)
        driven -= moves(*next);
    return {next, plan.segments.end()};
}

bool waits(const MoverPlan &plan, double now) {
    const auto current = std::ranges::find_if(
        plan.claimed, [now](const TrajectorySegment &segment) { return segment.end > now; });
    return current != plan.claimed.end() && !moves(*current) && current->to != plan.destination;
}

bool waits_at(const MoverPlan &plan, Vec2 place) {
    return std::ranges::any_of(plan.segments, [place](const TrajectorySegment &segment) {
        return !moves(segment) && segment.from == place;
    });
}

bool keeps_standing(const Mover &mover, bool waits_on) {
    return mover.operator_held ||
           (!mover.moving() && (!mover.product || (waits_on && mover.destination == mover.parking)));
}

Vec2 planned_goal(const Fleet &fleet, const PerTickSettings &motion, std::size_t index) {
    return plans_drive(motion.settings) && fleet.yields_to_cycle(index)
               ? fleet.yields[index]->route.route().back()
               : fleet.movers[index].destination;
}

std::vector<Vec2> places_ahead(const MoverPlan &plan) {
    std::vector<Vec2> places;
    for (const auto &segment : plan.segments)
        if (segment.from != segment.to)
            places.push_back(segment.to);
    if (places.empty())
        places.push_back(plan.destination);
    return places;
}

const RouteFollower &driven_route(const Fleet &fleet, std::size_t index) {
    return fleet.yields_to_cycle(index) ? fleet.yields[index]->route : fleet.movers[index].route;
}

bool made_at(const MoverPlan &plan, double now) {
    return plan.planned && plan.segments.front().start == now;
}

struct SharedWay {
    std::size_t places{};
    const TrajectorySegment *leg{};
};

SharedWay shared_way(std::span<const Vec2> route, const MoverPlan &plan) {
    SharedWay shared;
    for (const TrajectorySegment &segment : plan.segments | std::views::reverse) {
        if (!moves(segment))
            continue;
        if (shared.places == route.size() || segment.to != route[route.size() - 1 - shared.places])
            break;
        ++shared.places;
        shared.leg = &segment;
    }
    return shared;
}

bool leads_along(std::span<const Vec2> route, const MoverPlan &plan, Vec2 position, double behind) {
    const auto shared = shared_way(route, plan);
    if (!shared.leg)
        return std::ranges::none_of(plan.segments, moves) && !route.empty() &&
               std::ranges::all_of(route, [&](Vec2 place) { return place == plan.destination; });
    const auto off = [&](Vec2 place) { return distance_to_segment(place, shared.leg->from, shared.leg->to); };
    return off(position) <= behind &&
           std::ranges::all_of(route.first(route.size() - shared.places),
                               [&](Vec2 place) { return off(place) <= plan.shape.margin; });
}

Claim wait_at_end(const MoverPlan &plan) {
    const TrajectorySegment &last = plan.claimed.back();
    return {shape_at(plan, last), {{last.to, last.to, last.end, forever}}};
}

ReservationTable table_of(const ReservationSettings &settings, std::size_t owner, const MoverPlan &plan,
                          double now) {
    ReservationTable table(settings);
    for (const auto &claim : claims(plan, now))
        if (!claim.segments.empty())
            table.reserve(owner, claim.shape, claim.segments);
    return table;
}

double free_from(const ReservationTable &table, const PlanningShape &shape, Vec2 position, double time,
                 const ReservationFilter &filter = {}) {
    for (const TimeInterval &safe : table.safe_intervals(shape, position, filter))
        if (time <= safe.end)
            return std::max(time, safe.begin);
    return forever;
}

bool free_at_last(const ReservationTable &table, const PlanningShape &shape, Vec2 position,
                  const ReservationFilter &filter = {}) {
    const auto safe = table.safe_intervals(shape, position, filter);
    return !safe.empty() && safe.back().end == forever;
}
}

double Planning::waits_until(double now) const {
    return now + times_.horizon + times_.wait;
}

bool Planning::outlasted_its_claim(const MoverPlan &plan, double now) const {
    return waits_parked_ && now >= waits_until(plan.given);
}

bool Planning::due(const MoverPlan &plan, double now) const {
    return waits_until(now) >= claimed_until(plan) + times_.horizon / 2;
}

std::vector<std::size_t> Planning::nodes_near(const FloorRoadmap &floor, Vec2 position) const {
    std::vector<std::size_t> nodes;
    const int cell = grid_->cell(position), width = grid_->width(), height = grid_->height();
    if (cell < 0)
        return nodes;
    for (int y = std::max(0, cell / width - 1); y <= std::min(height - 1, cell / width + 1); ++y)
        for (int x = std::max(0, cell % width - 1); x <= std::min(width - 1, cell % width + 1); ++x)
            for (const std::size_t node : floor.cells[std::size_t(y) * std::size_t(width) + std::size_t(x)])
                nodes.push_back(node);
    return nodes;
}

void Planning::add_ring(FloorRoadmap &floor, Vec2 center, Vec2 reach) const {
    const std::array corners{center - reach, center + Vec2{reach.x, -reach.y}, center + reach,
                             center + Vec2{-reach.x, reach.y}};
    std::array<std::optional<std::size_t>, 4> ring;
    const auto link = [&](std::size_t a, std::size_t b) {
        if (grid_->clear(floor.roadmap.position(a), floor.roadmap.position(b), floor.half_extents))
            floor.roadmap.add_edge(a, b);
    };
    for (std::size_t corner = 0; corner < corners.size(); ++corner)
        if (grid_->clear(corners[corner], corners[corner], floor.half_extents)) {
            ring[corner] = floor.roadmap.add_node(corners[corner]);
            for (const std::size_t node : nodes_near(floor, corners[corner]))
                link(*ring[corner], node);
        }
    for (std::size_t corner = 0; corner < corners.size(); ++corner) {
        if (const auto next = ring[(corner + 1) % ring.size()]; ring[corner] && next)
            link(*ring[corner], *next);
        if (ring[corner])
            floor.cells[std::size_t(grid_->cell(corners[corner]))].push_back(*ring[corner]);
    }
}

void Planning::add_ways_out(FloorRoadmap &floor, Vec2 place) const {
    const auto near = nodes_near(floor, place);
    const auto at =
        std::ranges::find(near, place, [&](std::size_t node) { return floor.roadmap.position(node); });
    if (at == near.end())
        return;
    std::vector<Vec2> corners;
    for (const std::size_t node : near) {
        const Vec2 other = floor.roadmap.position(node);
        for (const Vec2 corner : {Vec2{place.x, other.y}, Vec2{other.x, place.y}})
            if (corner != place && std::ranges::find(corners, corner) == corners.end())
                corners.push_back(corner);
    }
    const std::size_t from = *at;
    for (const Vec2 corner : corners) {
        if (!grid_->clear(place, corner, floor.half_extents))
            continue;
        const auto around = nodes_near(floor, corner);
        if (std::ranges::any_of(around,
                                [&](std::size_t node) { return floor.roadmap.position(node) == corner; }))
            continue;
        const std::size_t added = floor.roadmap.add_node(corner);
        floor.roadmap.add_edge(from, added);
        for (const std::size_t node : around)
            if (const Vec2 other = floor.roadmap.position(node);
                node != from && (other.x == corner.x || other.y == corner.y) &&
                grid_->clear(corner, other, floor.half_extents))
                floor.roadmap.add_edge(added, node);
        floor.cells[std::size_t(grid_->cell(corner))].push_back(added);
    }
}

void Planning::build(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion) {
    grid_ = floor.grid();
    const int cells = grid_->width() * grid_->height();
    const float room = reservation_.clearance + braking_ + motion.scaled(same_point_mm);
    std::vector<const Mover *> movers;
    for (const Mover &mover : fleet.movers)
        movers.push_back(&mover);
    std::ranges::sort(movers, {}, [](const Mover *mover) { return std::string_view(mover->definition.id); });
    std::vector<Vec2> bodies;
    for (const Mover *mover : movers)
        if (std::ranges::find(bodies, mover->body.half_extents) == bodies.end())
            bodies.push_back(mover->body.half_extents);
    for (const Vec2 half_extents : bodies) {
        std::vector<Vec2> places = floor.processing_goals();
        for (const Mover *other : movers)
            if (other->body.half_extents == half_extents)
                places.push_back(start_place(*other));
        FloorRoadmap built{half_extents, {}, grid_roadmap(*grid_, half_extents, places), {}, {}};
        built.cells.resize(std::size_t(cells));
        for (std::size_t node = 0; node < built.roadmap.node_count(); ++node)
            if (const int cell = grid_->cell(built.roadmap.position(node)); cell >= 0)
                built.cells[std::size_t(cell)].push_back(node);
        for (const Vec2 place : places)
            add_ways_out(built, place);
        for (const Vec2 station : floor.processing_goals())
            for (const Vec2 standing : bodies)
                add_ring(built, station, half_extents + standing + Vec2{room, room});
        roadmaps_.push_back(std::move(built));
    }
}

void Planning::close(const FloorPlan &floor) {
    closed_ = floor.closed_aisles();
    detours_.clear();
    aisles_.assign(std::size_t(grid_->width()) * std::size_t(grid_->height()), {});
    for (std::size_t cell = 0; cell < aisles_.size(); ++cell)
        aisles_[cell] = floor.closed_aisles_at(grid_->center(int(cell)));
}

Planning::FloorRoadmap &Planning::roadmap_from(Vec2 half_extents, Vec2 from) {
    auto &base = *std::ranges::find(roadmaps_, half_extents, &FloorRoadmap::half_extents);
    if (closed_.empty())
        return base;
    const int at = grid_->cell(from);
    const std::vector<int> inside = at < 0 ? std::vector<int>{} : aisles_[std::size_t(at)];
    const auto known = std::ranges::find_if(detours_, [&](const FloorRoadmap &detour) {
        return detour.half_extents == half_extents && detour.inside == inside;
    });
    if (known != detours_.end())
        return *known;
    WeightedGrid closed = *grid_;
    for (std::size_t cell = 0; cell < aisles_.size(); ++cell)
        closed.block(int(cell), std::ranges::any_of(aisles_[cell], [&](int aisle) {
                         return std::ranges::find(inside, aisle) == inside.end();
                     }));
    Roadmap roadmap;
    for (std::size_t node = 0; node < base.roadmap.node_count(); ++node)
        roadmap.add_node(base.roadmap.position(node));
    for (std::size_t node = 0; node < base.roadmap.node_count(); ++node)
        for (const std::size_t next : base.roadmap.neighbors(node))
            if (node < next && closed.clear(roadmap.position(node), roadmap.position(next)))
                roadmap.add_edge(node, next);
    detours_.push_back({half_extents, inside, std::move(roadmap), base.cells, std::move(closed)});
    return detours_.back();
}

void Planning::reroute(const Fleet &fleet, double now) {
    for (std::size_t index = 0; index < plans_.size(); ++index) {
        auto &plan = plans_[index];
        if (!plan.moving || pending_[index] != PlanCause::none)
            continue;
        if (!plan.planned) {
            plan.freed = true;
            continue;
        }
        Vec2 from = fleet.movers[index].body.position;
        const auto &closed = roadmap_from(plan.half_extents, from).closed;
        if (closed && !closed->clear(from, planned_position(plan, now)))
            pending_[index] = PlanCause::displaced;
        const auto look = [&](const TrajectorySegment &segment) {
            if (closed && !closed->clear(from, segment.to))
                pending_[index] = PlanCause::displaced;
            from = segment.to;
        };
        for (const auto &segment : plan.claimed)
            if (segment.end >= now)
                look(segment);
        std::ranges::for_each(after_the_claim(plan), look);
    }
}

Planning::Trip Planning::trip(Vec2 half_extents, Vec2 from, Vec2 to) {
    auto &base = roadmap_from(half_extents, from);
    auto &roadmap = base.roadmap;
    const int width = grid_->width();
    const std::size_t known = roadmap.node_count();
    const auto place = [&](Vec2 position) {
        const auto nodes = nodes_near(base, position);
        for (const std::size_t node : nodes)
            if (roadmap.position(node) == position)
                return node;
        const std::size_t added = roadmap.add_node(position);
        for (const std::size_t node : nodes)
            if (grid_->clear(position, roadmap.position(node), half_extents) &&
                (!base.closed || base.closed->clear(position, roadmap.position(node))))
                roadmap.add_edge(added, node);
        return added;
    };
    const std::size_t start = place(from), goal = from == to ? start : place(to);
    const int first = grid_->cell(from), last = grid_->cell(to);
    const bool side_by_side = first >= 0 && last >= 0 && std::abs(first % width - last % width) <= 1 &&
                              std::abs(first / width - last / width) <= 1;
    if (side_by_side && start != goal && start >= known && goal >= known &&
        grid_->clear(from, to, half_extents) && (!base.closed || base.closed->clear(from, to)))
        roadmap.add_edge(start, goal);
    return {&roadmap, start, goal, known};
}

std::optional<PlannedRoute> Planning::route(const Trip &trip, const ReservationTable &table,
                                            const RouteRequest &request) const {
    auto found = plan_route(*trip.roadmap, table, request);
    while (trip.roadmap->node_count() > trip.known)
        trip.roadmap->remove_last_node();
    return found;
}

bool Planning::reachable(const Mover &mover, Vec2 from, Vec2 to) {
    const auto way = trip(mover.body.half_extents, from, to);
    return route(way, ReservationTable{},
                 {.start = way.start, .goal = way.goal, .shape = {convex_shape(mover.body), 0}})
        .has_value();
}

void Planning::stand(const Fleet &fleet, std::size_t index, double now) {
    Body body = fleet.movers[index].body;
    auto &plan = plans_[index];
    plan.planned = plan.start_tight = plan.goal_tight = false;
    plan.position = body.position;
    plan.half_extents = body.half_extents;
    body.position = {};
    plan.shape = {convex_shape(body), 0};
    plan.segments = {{plan.position, plan.position, now, forever}};
    plan.claimed = plan.segments;
    if (!keeps_standing(fleet.movers[index], outlasted_its_claim(plan, now)))
        plan.claimed.back().end = waits_until(now);
}

bool Planning::end_where_it_can_wait(MoverPlan &plan, std::span<const TrajectorySegment> way, double now,
                                     const ReservationFilter &others) const {
    const auto first =
        std::ranges::find_if(way, [now](const TrajectorySegment &segment) { return segment.end >= now; });
    auto end = std::find_if(first, way.end(), [&](const TrajectorySegment &segment) {
        return moves(segment) && segment.end > now + times_.horizon;
    });
    for (;; --end) {
        const bool here = end == first;
        if (here && moves(*first) && first->start < now)
            return false;
        if (!here && !moves(*std::prev(end)))
            continue;
        const Vec2 place = here ? first->from : std::prev(end)->to;
        const TrajectorySegment wait{place, place, here ? first->start : std::prev(end)->end,
                                     waits_until(now)};
        if (!table_.conflicts(shape_at(plan, wait), wait, others)) {
            std::vector<TrajectorySegment> claimed(way.begin(), end);
            claimed.push_back(wait);
            plan.claimed = std::move(claimed);
            return true;
        }
        if (here)
            return false;
    }
}

std::size_t Planning::free_segments(const MoverPlan &plan, Vec2 position, double now,
                                    const ReservationFilter &others) {
    const auto &closed = roadmap_from(plan.half_extents, position).closed;
    const auto taken = std::ranges::find_if(plan.claimed, [&](const TrajectorySegment &segment) {
        if (segment.end < now)
            return false;
        const TrajectorySegment left =
            segment.start < now ? TrajectorySegment{position_at(segment, now), segment.to, now, segment.end}
                                : segment;
        return (closed && !closed->clear(left.from, left.to)) ||
               table_.conflicts(shape_at(plan, segment), left, others);
    });
    return std::size_t(taken - plan.claimed.begin());
}

bool Planning::keep(const Fleet &fleet, std::size_t index, PlanCause cause, double now) {
    auto &plan = plans_[index];
    if (!plan.planned || (cause != PlanCause::extend && cause != PlanCause::displaced))
        return false;
    const auto others = obstacles(fleet, index, now);
    std::vector<TrajectorySegment> way = plan.claimed;
    way.resize(free_segments(plan, fleet.movers[index].body.position, now, others));
    return !way.empty() && way.back().end >= now && end_where_it_can_wait(plan, way, now, others);
}

void Planning::give_back(const Fleet &fleet, std::size_t index, double now) {
    const auto &lost = displaced_[index];
    auto &plan = plans_[index];
    if (!lost || plan.planned || claimed_until(*lost) <= now)
        return;
    std::ranges::fill(ignored_, std::uint8_t{0});
    ignored_[index] = 1;
    if (free_segments(*lost, fleet.movers[index].body.position, now, {ignored_, now}) != lost->claimed.size())
        return;
    plan = *lost;
    plan.tried = plan.asked = now;
    plan.blocked = plan.freed = false;
    claim(index);
}

void Planning::claim(std::size_t index) {
    table_.release(index);
    for (const auto &claim : claims(plans_[index], -forever))
        table_.reserve(index, claim.shape, claim.segments);
}

bool Planning::gives_way(const Fleet &fleet, std::size_t other, std::size_t index) const {
    return other == index || (plans_[other].planned && rank(fleet, other) > rank(fleet, index));
}

ReservationFilter Planning::obstacles(const Fleet &fleet, std::size_t index, double now) {
    if (mutation_ == ReservationMutation::ignore_others) {
        std::ranges::fill(ignored_, std::uint8_t{1});
        return {ignored_, now};
    }
    for (std::size_t other = 0; other < plans_.size(); ++other) {
        const auto &plan = plans_[other];
        ignored_[other] =
            (pending_[other] != PlanCause::none && !plan.blocked) || gives_way(fleet, other, index);
    }
    return {ignored_, now};
}

void Planning::release(std::size_t index, const MoverPlan &old, double now) {
    if (std::ranges::none_of(plans_, [](const MoverPlan &plan) { return plan.blocked && !plan.freed; }))
        return;
    const auto before = table_of(reservation_, index, old, now);
    const auto after = table_of(reservation_, index, plans_[index], now);
    for (std::size_t other = 0; other < plans_.size(); ++other) {
        auto &plan = plans_[other];
        if (other == index || !plan.blocked || plan.freed)
            continue;
        if (!plan.awaited) {
            plan.freed = true;
            continue;
        }
        const PlanningShape shape{plan.shape.shape, 0};
        const Vec2 place = *plan.awaited;
        if (place == plan.destination)
            plan.freed = !free_at_last(before, shape, place) && free_at_last(after, shape, place);
        else if (before.conflicts(shape, {place, place, now, forever}))
            plan.free_at = std::min(plan.free_at, free_from(after, shape, place, now));
    }
}

ReservationTable Planning::around_resting(const Fleet &fleet, std::size_t index, ReservationTable table,
                                          double now) const {
    for (std::size_t other = 0; other < plans_.size(); ++other) {
        if (other == index)
            continue;
        Body body = fleet.movers[other].body;
        const Vec2 place = plans_[other].moving ? plans_[other].destination : body.position;
        body.position = {};
        table.reserve(plans_.size() + other, {convex_shape(body), 0},
                      std::array{TrajectorySegment{place, place, now, forever}});
    }
    return table;
}

bool Planning::leads_on(const Fleet &fleet, std::size_t index, Vec2 place, double now) {
    const auto &plan = plans_[index];
    const auto resting = around_resting(fleet, index, ReservationTable(reservation_), now);
    const PlanningShape tight{plan.shape.shape, 0};
    if (resting.conflicts(tight, {plan.destination, plan.destination, now, forever}))
        return false;
    if (place == plan.claimed.back().to &&
        std::ranges::none_of(after_the_claim(plan), [&](const TrajectorySegment &segment) {
            return resting.conflicts(tight, segment);
        }))
        return true;
    const auto way = trip(plan.half_extents, place, plan.destination);
    return route(way, resting,
                 {.start = way.start,
                  .goal = way.goal,
                  .start_time = now,
                  .shape = tight,
                  .max_expansions = planning_expansions})
        .has_value();
}

bool Planning::finds_a_way(const Fleet &fleet, const PerTickSettings &motion, std::size_t index,
                           const ReservationTable &table, const ReservationFilter &others, double now) {
    Body body = fleet.movers[index].body;
    const auto way = trip(body.half_extents, body.position, plans_[index].destination);
    body.position = {};
    node_margins_.assign(way.roadmap->node_count(), braking_);
    node_margins_[way.start] = node_margins_[way.goal] = 0;
    return route(way, table,
                 {.start = way.start,
                  .goal = way.goal,
                  .start_time = now,
                  .speed = float(motion.settings.speed),
                  .shape = {convex_shape(body), braking_},
                  .max_expansions = planning_expansions,
                  .node_margins = node_margins_,
                  .filter = others})
        .has_value();
}

bool Planning::others_can_pass(const Fleet &fleet, const PerTickSettings &motion, std::size_t index,
                               double now) {
    ReservationTable here(table_);
    for (std::size_t other = 0; other < plans_.size(); ++other) {
        const auto &plan = plans_[other];
        if (!plan.moving)
            continue;
        if (other != index && plan.planned) {
            const auto ahead = after_the_claim(plan);
            const bool goes_on = fleet.movers[other].product.has_value();
            here.reserve(other, {plan.shape.shape, 0}, ahead.first(ahead.size() - goes_on));
            continue;
        }
        Body body = fleet.movers[other].body;
        const Vec2 place = body.position;
        body.position = {};
        here.release(other);
        here.reserve(other, {convex_shape(body), 0},
                     std::array{TrajectorySegment{place, place, now, forever}});
    }
    std::vector<std::uint8_t> ignored(plans_.size());
    for (std::size_t other = 0; other < plans_.size(); ++other) {
        const auto &plan = plans_[other];
        if (!plan.moving || gives_way(fleet, other, index))
            continue;
        std::ranges::fill(ignored, std::uint8_t{1});
        ignored[index] = 0;
        if (plan.planned && std::ranges::none_of(plan.segments, [&](const TrajectorySegment &segment) {
                return here.conflicts({plan.shape.shape, 0}, segment, {ignored, now});
            }))
            continue;
        std::ranges::fill(ignored, std::uint8_t{0});
        ignored[other] = 1;
        if (finds_a_way(fleet, motion, other, here, {ignored, now}, now))
            continue;
        ignored[index] = 1;
        if (plan.planned || finds_a_way(fleet, motion, other, here, {ignored, now}, now))
            return false;
    }
    return true;
}

bool Planning::end_where_it_leads_on(const Fleet &fleet, std::size_t index, double now,
                                     const ReservationFilter &others) {
    auto &plan = plans_[index];
    const auto shut_in = plan.claimed;
    for (auto way = shut_in;; way = plan.claimed) {
        while (!moves(way.back()))
            way.pop_back();
        way.pop_back();
        if (std::ranges::none_of(way, moves) || !end_where_it_can_wait(plan, way, now, others))
            break;
        if (leads_on(fleet, index, plan.claimed.back().to, now))
            return true;
        if (std::ranges::none_of(plan.claimed, moves))
            break;
    }
    plan.claimed = shut_in;
    return false;
}

bool Planning::plan(const Fleet &fleet, const PerTickSettings &motion, std::size_t index, double now) {
    ++counts_.plans;
    auto &plan = plans_[index];
    stand(fleet, index, now);
    plan.tried = now;
    const auto others = obstacles(fleet, index, now);
    const PlanningShape wide{plan.shape.shape, braking_}, tight{plan.shape.shape, 0};
    plan.awaited.reset();
    plan.free_at = forever;
    const auto tight_at_start = [&](const ReservationTable &table) {
        return free_from(table, wide, plan.position, now, others) > now;
    };
    const bool start_tight = tight_at_start(table_);
    if (start_tight)
        if (const double free = free_from(table_, tight, plan.position, now, others); free > now) {
            ++counts_.start_taken;
            plan.awaited = plan.position;
            plan.free_at = free;
            return false;
        }
    const TrajectorySegment stay{plan.destination, plan.destination, now, forever};
    const bool wide_at_last = free_at_last(table_, wide, plan.destination, others);
    const bool goal_tight =
        !wide_at_last || (table_.conflicts(wide, stay, others) && !table_.conflicts(tight, stay, others));
    if (!wide_at_last && !free_at_last(table_, tight, plan.destination, others)) {
        ++counts_.goal_taken;
        plan.awaited = plan.destination;
        return false;
    }
    const auto drive = [&](const ReservationTable &table, bool tight_start, bool tight_goal) {
        const auto way = trip(plan.half_extents, plan.position, plan.destination);
        node_margins_.assign(way.roadmap->node_count(), braking_);
        if (tight_start)
            node_margins_[way.start] = 0;
        if (tight_goal)
            node_margins_[way.goal] = 0;
        auto found = route(way, table,
                           {.start = way.start,
                            .goal = way.goal,
                            .start_time = now,
                            .speed = float(motion.settings.speed),
                            .shape = wide,
                            .max_expansions = planning_expansions,
                            .node_margins = node_margins_,
                            .filter = others,
                            .ties = route_ties(motion.settings)});
        if (!found)
            return false;
        plan.planned = true;
        plan.shape = wide;
        plan.start_tight = tight_start;
        plan.goal_tight = tight_goal;
        plan.segments = std::move(found->segments);
        plan.segments.push_back({plan.destination, plan.destination, found->arrival, forever});
        return true;
    };
    const MoverPlan standing = plan;
    if (!drive(table_, start_tight, goal_tight)) {
        ++counts_.no_route;
        return false;
    }
    const auto no_place_to_wait = [&] {
        ++counts_.no_place_to_wait;
        plan = standing;
        return false;
    };
    if (!end_where_it_can_wait(plan, plan.segments, now, others))
        return no_place_to_wait();
    if (const Vec2 place = plan.claimed.back().to;
        place != plan.destination && !leads_on(fleet, index, place, now) &&
        leads_on(fleet, index, plan.position, now) &&
        (waits_at(plan, place) || !end_where_it_leads_on(fleet, index, now, others))) {
        const auto resting = around_resting(fleet, index, table_, now);
        const MoverPlan shut_in = plan;
        if (!drive(resting, tight_at_start(resting), goal_tight || resting.conflicts(wide, stay, others)) ||
            !end_where_it_can_wait(plan, plan.segments, now, others)) {
            if (others_can_pass(fleet, motion, index, now))
                return no_place_to_wait();
            plan = shut_in;
        }
    }
    counts_.start_tight += plan.start_tight;
    counts_.goal_tight += plan.goal_tight;
    return true;
}

void Planning::invalidate(const Fleet &fleet, std::size_t index, double now) {
    if (mutation_ == ReservationMutation::ignore_others)
        return;
    for (std::size_t other = 0; other < plans_.size(); ++other)
        ignored_[other] = other == index || pending_[other] != PlanCause::none || !plans_[other].planned ||
                          (plans_[index].planned && rank(fleet, other) < rank(fleet, index));
    for (const std::size_t other : table_.conflicting_owners(index, {ignored_, now}))
        pending_[other] = PlanCause::displaced;
}

void Planning::watch(const Fleet &fleet, const PerTickSettings &motion, double now) {
    const double behind = motion.settings.speed * times_.interval;
    for (std::size_t index = 0; index < plans_.size(); ++index) {
        const auto &mover = fleet.movers[index];
        auto &plan = plans_[index];
        const bool moving = mover.moving() && !mover.operator_held;
        if (!moving) {
            pending_[index] = PlanCause::none;
            if (plan.moving && plan.promised && mover.away_from(plan.destination) == 0) {
                ++counts_.arrivals;
                counts_.planned_seconds += *plan.promised - plan.given;
                counts_.driven_seconds += now - plan.given;
                counts_.error_seconds += std::abs(now - *plan.promised);
            }
            const bool stands_anew =
                plan.moving || plan.segments.empty() || mover.body.position != plan.position;
            const bool for_ever = !plan.segments.empty() && claimed_until(plan) == forever;
            if (stands_anew && waits_parked_)
                plan.given = now;
            if (stands_anew || for_ever != keeps_standing(mover, outlasted_its_claim(plan, now)) ||
                due(plan, now)) {
                plan.moving = plan.blocked = false;
                const MoverPlan old = plan;
                stand(fleet, index, now);
                claim(index);
                if (stands_anew || for_ever)
                    release(index, old, now);
                invalidate(fleet, index, now);
            }
            continue;
        }
        if (plan.moving && !plan.planned && due(plan, now)) {
            plan.claimed.back().end = waits_until(now);
            claim(index);
        }
        const Vec2 goal = planned_goal(fleet, motion, index);
        const double off = distance(mover.body.position, planned_position(plan, now));
        const bool stopped_elsewhere = !plan.planned && off > braking_ &&
                                       length(mover.body.velocity) < motion.stop_speed &&
                                       now - plan.tried >= times_.interval;
        if (!plan.moving || goal != plan.destination) {
            ++counts_.goals;
            plan.moving = true;
            plan.destination = goal;
            plan.given = now;
            plan.promised.reset();
            plan.blocked = false;
            pending_[index] = PlanCause::goal;
        } else if (plan.planned && plans_drive(motion.settings) &&
                   !leads_along(driven_route(fleet, index).route(), plan, mover.body.position, behind)) {
            plan.blocked = false;
            pending_[index] = PlanCause::rerouted;
        } else if (off > behind || stopped_elsewhere) {
            plan.blocked = false;
            pending_[index] = PlanCause::left;
        } else if (plan.planned &&
                   (due(plan, now) || (waits(plan, now) && now - plan.asked >= times_.interval))) {
            pending_[index] = PlanCause::extend;
        } else if (!plan.planned && (plan.freed || now >= plan.free_at) &&
                   now - plan.tried >= times_.interval) {
            pending_[index] = PlanCause::retry;
        }
    }
}

void Planning::start(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion) {
    mutation_ = motion.settings.planning.reservation_mutation;
    waits_parked_ = motion.settings.planning.demand_parking;
    reservation_.clearance = motion.scaled(clearance_mm);
    reservation_.geometry.touching_distance = motion.scaled(kinetra::GeometrySettings{}.touching_distance);
    braking_ = std::min(braking_distance(motion.speed, motion.acceleration_limit), length(floor.dimension()));
    build(floor, fleet, motion);
    times_ = planning_times(floor.cell_size(), motion.settings.speed);
    plans_.assign(fleet.movers.size(), {});
    table_ = ReservationTable(reservation_);
    ignored_.assign(plans_.size(), 0);
}

void Planning::update(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion, double now) {
    now_ = now;
    const bool built = !roadmaps_.empty();
    if (!built)
        start(floor, fleet, motion);
    pending_.assign(plans_.size(), PlanCause::none);
    displaced_.assign(plans_.size(), std::nullopt);
    const bool changed = !built || closed_ != floor.closed_aisles();
    if (changed)
        close(floor);
    watch(fleet, motion, now);
    if (changed)
        reroute(fleet, now);
    while (true) {
        std::optional<std::size_t> next;
        for (std::size_t index = 0; index < plans_.size(); ++index)
            if (pending_[index] != PlanCause::none && (!next || rank(fleet, index) < rank(fleet, *next)))
                next = index;
        if (!next)
            break;
        auto &mover = plans_[*next];
        const PlanCause cause = pending_[*next];
        ++counts_.by_cause[std::size_t(cause)];
        const bool still_blocked = mover.blocked;
        const MoverPlan old = mover;
        if (cause == PlanCause::displaced && old.planned && !made_at(old, now) && !displaced_[*next])
            displaced_[*next] = old;
        const bool found = plan(fleet, motion, *next, now);
        bool kept = false;
        if (!found) {
            const MoverPlan standing = std::exchange(mover, old);
            kept = keep(fleet, *next, cause, now);
            if (!kept && !still_blocked) {
                mover = standing;
            } else if (!kept) {
                mover.tried = now;
                mover.awaited = standing.awaited;
                mover.free_at = standing.free_at;
            }
        }
        mover.asked = now;
        const bool claims_anew = found || kept || !still_blocked;
        if (claims_anew)
            claim(*next);
        pending_[*next] = PlanCause::none;
        if (mover.given == now)
            mover.promised = mover.planned ? std::optional(mover.segments.back().start) : std::nullopt;
        counts_.extend_failed += cause == PlanCause::extend && !found;
        mover.blocked = !found && !kept;
        mover.freed = false;
        if (claims_anew) {
            invalidate(fleet, *next, now);
            release(*next, old, now);
        }
    }
    for (std::size_t index = 0; index < plans_.size(); ++index)
        give_back(fleet, index, now);
    counts_.goals_without_plan += std::uint64_t(std::ranges::count_if(
        plans_, [now](const MoverPlan &plan) { return plan.moving && plan.given == now && !plan.promised; }));
}

void Planning::steer(Goals &goals) {
    for (std::size_t index = 0; index < plans_.size(); ++index) {
        if (!made_at(plans_[index], now_))
            continue;
        auto &mover = goals.fleet.movers[index];
        if (goals.fleet.yields_to_cycle(index)) {
            goals.fleet.yields[index]->route.follow(places_ahead(plans_[index]));
            continue;
        }
        mover.route.follow(places_ahead(plans_[index]));
        goals.fleet.progress[index].best_remaining =
            polyline_length(mover.body.position, mover.route.route());
    }
}

void Planning::hold(Fleet &fleet) const {
    for (std::size_t index = 0; index < plans_.size(); ++index) {
        const auto &plan = plans_[index];
        const auto &mover = fleet.movers[index];
        if (!plan.planned || !mover.moving() || mover.operator_held)
            continue;
        if (waits_until_departure(index))
            fleet.progress[index].no_progress = 0;
        const auto stop = std::ranges::find_if(plan.claimed, [&](const TrajectorySegment &segment) {
            return !moves(segment) && segment.end > now_;
        });
        const auto moves_after = std::count_if(stop, plan.claimed.end(), moves) +
                                 std::ranges::count_if(after_the_claim(plan), moves);
        const auto left = shared_way(driven_route(fleet, index).route(), plan).places;
        if (moves_after > 0 && std::ptrdiff_t(left) <= moves_after + 1)
            fleet.controls[index] = TrafficControl{plan_control, stop->to, false};
    }
}

bool Planning::waits_until_departure(std::size_t index) const {
    const auto &plan = plans_[index];
    if (!plan.planned)
        return false;
    const auto current = std::ranges::find_if(
        plan.claimed, [this](const TrajectorySegment &segment) { return segment.end > now_; });
    return current != plan.claimed.end() && !moves(*current) && std::next(current) != plan.claimed.end();
}

std::vector<std::size_t> Planning::waits_for(const Fleet &fleet, std::size_t index) const {
    const auto &plan = plans_[index];
    std::vector<std::size_t> result;
    const auto add_owners = [&](const TrajectorySegment &segment) {
        std::vector<std::uint8_t> ignored(plans_.size());
        for (std::size_t other = 0; other < plans_.size(); ++other)
            ignored[other] = gives_way(fleet, other, index);
        if (!table_.conflicts(shape_at(plan, segment), segment, {ignored, now_}))
            return;
        const auto giving_way = std::exchange(ignored, std::vector<std::uint8_t>(plans_.size(), 1));
        for (std::size_t other = 0; other < plans_.size(); ++other) {
            if (giving_way[other])
                continue;
            ignored[other] = 0;
            if (table_.conflicts(shape_at(plan, segment), segment, {ignored, now_}))
                result.push_back(other);
            ignored[other] = 1;
        }
    };
    if (!plan.planned) {
        if (plan.awaited)
            add_owners({*plan.awaited, *plan.awaited, now_, forever});
        return result;
    }
    double from = now_;
    for (const auto &segment : after_the_claim(plan)) {
        if (!moves(segment))
            continue;
        const double until = from + segment.end - segment.start;
        add_owners({segment.from, segment.to, from, until});
        if (!result.empty() || until > now_ + times_.horizon)
            break;
        from = until;
    }
    return result;
}

PlanCheck Planning::check(const Fleet &fleet) const {
    ReservationTable table(reservation_);
    std::vector<bool> waiting;
    const auto reserve = [&](std::size_t index, const Claim &claim, bool waits) {
        if (!claim.segments.empty())
            table.reserve(index, claim.shape, claim.segments);
        waiting.resize(table.reservations().size(), waits);
    };
    for (std::size_t index = 0; index < plans_.size(); ++index) {
        for (const auto &claim : claims(plans_[index], 0))
            reserve(index, claim, false);
        if (plans_[index].planned)
            reserve(index, wait_at_end(plans_[index]), true);
    }
    PlanCheck result{0, std::vector<bool>(plans_.size(), true)};
    const auto claims = table.reservations();
    for (const auto &[first, second] : table.conflicts()) {
        const std::size_t one = claims[first].owner, other = claims[second].owner;
        if (!waiting[first] && !waiting[second])
            result.conflicts += plans_[one].planned || plans_[other].planned;
        else if (waiting[first] && (!waiting[second] || rank(fleet, one) > rank(fleet, other)))
            result.can_wait[one] = false;
        else
            result.can_wait[other] = false;
    }
    return result;
}
}
