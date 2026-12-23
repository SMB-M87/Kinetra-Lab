#include "i4sim/simulation/detail/planning.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <tuple>
#include <utility>

namespace i4sim::detail {
using namespace kinetra;
namespace {
constexpr double forever = std::numeric_limits<double>::infinity();

auto rank(const Fleet &fleet, std::size_t index) {
    const auto &product = fleet.movers[index].product;
    return std::tuple{!product, product.value_or(0), index};
}

Vec2 planned_position(const MoverPlan &plan, double now) {
    Vec2 position = plan.position;
    for (const auto &segment : plan.segments)
        if (segment.start <= now)
            position = position_at(segment, now);
    return position;
}

std::vector<TrajectorySegment> ahead(const MoverPlan &plan, double now) {
    std::vector<TrajectorySegment> result;
    std::ranges::copy_if(plan.segments, std::back_inserter(result),
                         [now](const TrajectorySegment &segment) { return segment.end >= now; });
    return result;
}

bool free_at(const ReservationTable &table, const PlanningShape &shape, Vec2 position, double time) {
    return std::ranges::any_of(table.safe_intervals(shape, position), [time](const TimeInterval &safe) {
        return safe.begin <= time && time <= safe.end;
    });
}

bool free_at_last(const ReservationTable &table, const PlanningShape &shape, Vec2 position) {
    const auto safe = table.safe_intervals(shape, position);
    return !safe.empty() && safe.back().end == forever;
}
}

void Planning::build(const FloorPlan &floor, const Fleet &fleet) {
    grid_ = floor.grid();
    closed_ = floor.closed_aisles();
    const int cells = grid_->width() * grid_->height();
    for (int cell = 0; cell < cells; ++cell)
        if (floor.closed_cell(cell))
            grid_->block(cell);
    roadmaps_.clear();
    for (const auto &mover : fleet.movers) {
        const Vec2 half_extents = mover.body.half_extents;
        if (std::ranges::find(roadmaps_, half_extents, &FloorRoadmap::half_extents) != roadmaps_.end())
            continue;
        std::vector<Vec2> places = floor.processing_goals();
        for (const auto &other : fleet.movers)
            if (other.body.half_extents == half_extents)
                places.push_back(other.parking);
        FloorRoadmap built{half_extents, grid_roadmap(*grid_, half_extents, places), {}};
        built.cells.resize(std::size_t(cells));
        for (std::size_t node = 0; node < built.roadmap.node_count(); ++node)
            if (const int cell = grid_->cell(built.roadmap.position(node)); cell >= 0)
                built.cells[std::size_t(cell)].push_back(node);
        roadmaps_.push_back(std::move(built));
    }
}

Planning::Trip Planning::trip(Vec2 half_extents, Vec2 from, Vec2 to) {
    const auto &base = *std::ranges::find(roadmaps_, half_extents, &FloorRoadmap::half_extents);
    const int width = grid_->width(), height = grid_->height();
    const auto near = [&](Vec2 position) {
        std::vector<std::size_t> nodes;
        const int cell = grid_->cell(position);
        if (cell < 0)
            return nodes;
        for (int y = std::max(0, cell / width - 1); y <= std::min(height - 1, cell / width + 1); ++y)
            for (int x = std::max(0, cell % width - 1); x <= std::min(width - 1, cell % width + 1); ++x)
                for (const std::size_t node :
                     base.cells[std::size_t(y) * std::size_t(width) + std::size_t(x)])
                    nodes.push_back(node);
        return nodes;
    };
    Trip result{&base.roadmap, 0, 0};
    const auto place = [&](Vec2 position) {
        const auto nodes = near(position);
        for (const std::size_t node : nodes)
            if (base.roadmap.position(node) == position)
                return node;
        if (result.roadmap != &extended_)
            extended_ = base.roadmap;
        result.roadmap = &extended_;
        const std::size_t added = extended_.add_node(position);
        for (const std::size_t node : nodes)
            if (grid_->clear(position, extended_.position(node), half_extents))
                extended_.add_edge(added, node);
        return added;
    };
    result.start = place(from);
    result.goal = from == to ? result.start : place(to);
    return result;
}

bool Planning::reachable(const Mover &mover, Vec2 from, Vec2 to) {
    const auto [roadmap, start, goal] = trip(mover.body.half_extents, from, to);
    return plan_route(*roadmap, ReservationTable{},
                      {.start = start, .goal = goal, .shape = {convex_shape(mover.body), 0}})
        .has_value();
}

void Planning::stand(const Fleet &fleet, std::size_t index, double now) {
    Body body = fleet.movers[index].body;
    auto &plan = plans_[index];
    plan.planned = false;
    plan.position = body.position;
    body.position = {};
    plan.shape = {convex_shape(body), 0};
    plan.segments = {{plan.position, plan.position, now, forever}};
}

ReservationTable Planning::obstacles(const Fleet &fleet, std::size_t index, double now) const {
    struct Group {
        std::size_t first;
        std::vector<TrajectorySegment> segments;
    };
    std::vector<Group> groups;
    for (std::size_t other = 0; other < plans_.size(); ++other) {
        const auto &plan = plans_[other];
        if (other == index || (pending_[other] && !plan.blocked) ||
            (plan.planned && rank(fleet, other) > rank(fleet, index)))
            continue;
        auto group = std::ranges::find_if(groups, [&](const Group &candidate) {
            return plans_[candidate.first].shape.margin == plan.shape.margin &&
                   fleet.movers[candidate.first].body.half_extents == fleet.movers[other].body.half_extents;
        });
        if (group == groups.end())
            group = groups.insert(groups.end(), Group{other, {}});
        std::ranges::copy(ahead(plan, now), std::back_inserter(group->segments));
    }
    ReservationTable table(reservation_);
    for (const auto &group : groups)
        table.reserve(group.first, plans_[group.first].shape, group.segments);
    return table;
}

bool Planning::plan(const Fleet &fleet, const PerTickSettings &motion, std::size_t index, double now) {
    ++counts_.plans;
    auto &plan = plans_[index];
    if (!plan.blocked)
        stand(fleet, index, now);
    plan.tried = now;
    const auto table = obstacles(fleet, index, now);
    PlanningShape shape = plan.shape;
    const auto start_free = [&] { return free_at(table, shape, plan.position, now); };
    const auto goal_free = [&] { return free_at_last(table, shape, plan.destination); };
    shape.margin = braking_distance(motion.speed, motion.acceleration_limit);
    if (!start_free() || !goal_free()) {
        shape.margin = 0;
        if (!start_free()) {
            ++counts_.start_taken;
            return false;
        }
        if (!goal_free()) {
            ++counts_.goal_taken;
            return false;
        }
    }
    const auto [roadmap, start, goal] =
        trip(fleet.movers[index].body.half_extents, plan.position, plan.destination);
    auto route = plan_route(*roadmap, table,
                            {.start = start,
                             .goal = goal,
                             .start_time = now,
                             .speed = float(motion.settings.speed),
                             .shape = shape,
                             .max_expansions = planning_expansions});
    if (!route || route->arrival == forever) {
        ++counts_.no_route;
        return false;
    }
    plan.planned = true;
    plan.shape = shape;
    plan.segments = std::move(route->segments);
    plan.segments.push_back({plan.destination, plan.destination, route->arrival, forever});
    return true;
}

void Planning::invalidate(const Fleet &fleet, std::size_t index, double now) {
    const auto &claim = plans_[index];
    ReservationTable table(reservation_);
    table.reserve(index, claim.shape, ahead(claim, now));
    for (std::size_t other = 0; other < plans_.size(); ++other) {
        const auto &plan = plans_[other];
        if (other == index || pending_[other] || !plan.planned ||
            (claim.planned && rank(fleet, other) < rank(fleet, index)))
            continue;
        if (std::ranges::any_of(ahead(plan, now), [&](const TrajectorySegment &segment) {
                return table.conflicts(plan.shape, segment);
            }))
            pending_[other] = true;
    }
}

void Planning::watch(const Fleet &fleet, const PerTickSettings &motion, double now) {
    const double behind = motion.settings.speed * plan_interval_seconds;
    for (std::size_t index = 0; index < plans_.size(); ++index) {
        const auto &mover = fleet.movers[index];
        auto &plan = plans_[index];
        const bool moving = mover.moving() && !mover.operator_held;
        if (!moving) {
            if (plan.moving && plan.promised && mover.body.position == plan.destination) {
                ++counts_.arrivals;
                counts_.planned_seconds += *plan.promised - plan.given;
                counts_.driven_seconds += now - plan.given;
                counts_.error_seconds += std::abs(now - *plan.promised);
            }
            if (plan.moving || plan.segments.empty() || mover.body.position != plan.position) {
                plan.moving = plan.blocked = false;
                stand(fleet, index, now);
                invalidate(fleet, index, now);
            }
            continue;
        }
        if (!plan.moving || mover.destination != plan.destination) {
            ++counts_.goals;
            plan.moving = true;
            plan.destination = mover.destination;
            plan.given = now;
            plan.promised.reset();
            plan.blocked = false;
            pending_[index] = true;
        } else if (plan.planned ? distance(mover.body.position, planned_position(plan, now)) > behind
                                : now - plan.tried >= plan_interval_seconds) {
            pending_[index] = true;
        }
    }
}

void Planning::update(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion, double now) {
    if (roadmaps_.empty() || closed_ != floor.closed_aisles()) {
        build(floor, fleet);
        plans_.assign(fleet.movers.size(), {});
        reservation_.clearance = motion.scaled(clearance_mm);
    }
    pending_.assign(plans_.size(), false);
    watch(fleet, motion, now);
    while (true) {
        std::optional<std::size_t> next;
        for (std::size_t index = 0; index < plans_.size(); ++index)
            if (pending_[index] && (!next || rank(fleet, index) < rank(fleet, *next)))
                next = index;
        if (!next)
            break;
        auto &mover = plans_[*next];
        if (mover.blocked &&
            distance(fleet.movers[*next].body.position, mover.position) > reservation_.clearance / 2)
            mover.blocked = false;
        const bool still_blocked = mover.blocked;
        const bool found = plan(fleet, motion, *next, now);
        pending_[*next] = false;
        if (mover.given == now)
            mover.promised = found ? std::optional(mover.segments.back().start) : std::nullopt;
        mover.blocked = !found;
        if (found || !still_blocked)
            invalidate(fleet, *next, now);
    }
    counts_.goals_without_plan += std::uint64_t(std::ranges::count_if(
        plans_, [now](const MoverPlan &plan) { return plan.moving && plan.given == now && !plan.promised; }));
}

std::size_t Planning::conflicts() const {
    ReservationTable table(reservation_);
    for (std::size_t index = 0; index < plans_.size(); ++index)
        table.reserve(index, plans_[index].shape, plans_[index].segments);
    const auto found = table.conflicts();
    return std::size_t(std::ranges::count_if(found, [&](const ReservationConflict &conflict) {
        const auto claims = table.reservations();
        return plans_[claims[conflict.first].owner].planned || plans_[claims[conflict.second].owner].planned;
    }));
}
}
