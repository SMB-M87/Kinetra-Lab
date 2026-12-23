#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/simulation.h"

#include <kinetra/simulation/box_route.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/pipeline.h>
#include <kinetra/simulation/weighted_grid.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace i4sim {
using namespace detail;
using kinetra::Aabb;
using kinetra::Segment;
using kinetra::WeightedGrid;

namespace {
[[noreturn]] void refuse(const std::string &why) {
    throw std::invalid_argument("The floor of a run cannot change: " + why);
}

int cell_count(const WeightedGrid &grid) {
    return grid.width() * grid.height();
}
int same_cell(const WeightedGrid &from, int cell, const WeightedGrid &to) {
    return to.cell(from.center(cell));
}
bool same_border(const Segment &a, const Segment &b) {
    if (a.start.x == a.end.x)
        return b.start.x == b.end.x && a.start.x == b.start.x && a.start.y < b.end.y && b.start.y < a.end.y;
    return b.start.y == b.end.y && a.start.y == b.start.y && a.start.x < b.end.x && b.start.x < a.end.x;
}
Aabb cell_box(const WeightedGrid &grid, int cell) {
    const Vec2 center = grid.center(cell);
    return {center - grid.cell_size() / 2, center + grid.cell_size() / 2};
}
Aabb box_at(const Mover &mover, Vec2 position) {
    return {position - mover.body.half_extents, position + mover.body.half_extents};
}

template <class Unit> std::size_t put_after(const std::vector<Unit> &running, std::vector<Unit> &wanted) {
    std::map<std::string, Unit> named;
    for (const auto &unit : wanted)
        named.emplace(unit.id, unit);
    std::vector<Unit> units;
    for (const auto &unit : running) {
        const auto at = named.find(unit.id);
        if (at == named.end())
            refuse(unit.id + " is gone, and deleting a piece is not supported yet");
        if (at->second != unit)
            refuse(unit.id + " is not as it was, and moving or turning a piece is not supported yet");
        units.push_back(unit);
        named.erase(at);
    }
    std::vector<Unit> added;
    for (auto &[id, unit] : named)
        added.push_back(std::move(unit));
    std::ranges::stable_sort(
        added, {}, [](const Unit &unit) { return std::tuple(unit.position.y, unit.position.x, unit.model); });
    units.insert(units.end(), added.begin(), added.end());
    wanted = std::move(units);
    return added.size();
}

void check_settings(const Blueprint &running, const Blueprint &wanted) {
    if (wanted.cell_size != running.cell_size || wanted.origin != running.origin ||
        wanted.length_scale != running.length_scale || wanted.mover_max_extent != running.mover_max_extent ||
        wanted.producer_max_queue != running.producer_max_queue || wanted.time_cap != running.time_cap)
        refuse("its cells, scale, queues and time cap stay as they are");
    if (wanted.dimension.x < running.dimension.x || wanted.dimension.y < running.dimension.y)
        refuse("a smaller floor is not supported yet");
}

FloorPlan walls_alone(Blueprint floor) {
    floor.movers.clear();
    floor.producers.clear();
    return FloorPlan(floor);
}
FloorChange count_walls(const Blueprint &running, const Blueprint &wanted) {
    const auto before = walls_alone(running), after = walls_alone(wanted);
    FloorChange change;
    for (int cell = 0; cell < cell_count(after.grid()); ++cell) {
        const int old = same_cell(after.grid(), cell, before.grid());
        const bool was = old >= 0 && before.grid().blocked(old), is = after.grid().blocked(cell);
        change.added += is && !was;
        change.removed += was && !is;
    }
    return change;
}

void check_covered(const Simulation &run, const FloorPlan &plan) {
    const auto &was = run.floor_plan().grid(), &is = plan.grid();
    const float gap = border_gap_mm * run.floor_plan().length_scale();
    for (int cell = 0; cell < cell_count(is); ++cell) {
        const int old = same_cell(is, cell, was);
        if (!is.blocked(cell) || (old >= 0 && was.blocked(old)))
            continue;
        const auto covered = cell_box(is, cell).expanded({gap, gap});
        for (const auto &mover : run.fleet().movers) {
            if (covered.overlaps(box_at(mover, mover.body.position)))
                refuse(mover.definition.id + " is there now");
            if (covered.overlaps(box_at(mover, mover.parking)))
                refuse(mover.definition.id + " parks there");
        }
        const float slack = run.floor_plan().same_point();
        if (!run.floor_plan().processing_clear(cell_box(is, cell).expanded({-slack, -slack})))
            refuse("a station's stop is there");
    }
}
void check_new_movers(const Simulation &run, const Blueprint &wanted) {
    const auto &movers = run.fleet().movers;
    for (std::size_t i = movers.size(); i < wanted.movers.size(); ++i) {
        const auto &added = wanted.movers[i];
        const Aabb box{added.position,
                       added.position + mover_spec(added.model).dimension * wanted.length_scale};
        for (const auto &mover : movers) {
            if (box.overlaps(box_at(mover, mover.body.position)))
                refuse(mover.definition.id + " is there now");
            if (box.overlaps(box_at(mover, mover.parking)))
                refuse(mover.definition.id + " parks there");
        }
    }
}
bool same_aisle(const FloorPlan &before, const FloorPlan &after, int origin) {
    auto cells = before.aisle_cells(origin);
    for (int &cell : cells)
        cell = same_cell(before.grid(), cell, after.grid());
    const int moved = same_cell(before.grid(), origin, after.grid());
    return after.aisle_origin(moved) && after.aisle_cells(moved) == cells;
}
void check_aisles(const Simulation &run, const FloorPlan &plan, std::size_t next_scheduled) {
    for (const int origin : run.floor_plan().closed_aisles())
        if (!same_aisle(run.floor_plan(), plan, origin))
            refuse("it would change an aisle that is closed; open it first");
    for (std::size_t i = next_scheduled; i < run.scheduled().size(); ++i) {
        const auto &disruption = run.scheduled()[i].disruption;
        if (disruption.kind == DisruptionKind::aisle_block &&
            !same_aisle(run.floor_plan(), plan, int(disruption.target)))
            refuse("an aisle there is still to be closed or opened");
    }
}

Disruption carried(Disruption disruption, const WeightedGrid &from, const WeightedGrid &to) {
    if (disruption.kind == DisruptionKind::aisle_block)
        disruption.target = std::size_t(same_cell(from, int(disruption.target), to));
    return disruption;
}

Vec2 destination_after(const Goals &goals, const Mover &mover, const Production &production) {
    const auto place = fitting_point(goals.floor.grid(), mover.destination, mover.body.half_extents);
    if (place == mover.destination)
        return mover.destination;
    if (!mover.product)
        return place.value_or(mover.parking);
    const auto order = std::ranges::find(production.products(), *mover.product, &Product::id);
    if (order == production.products().end() || !order->producer)
        return goals.holding_position(mover, mover.destination);
    const auto &station = production.producers()[*order->producer].definition;
    return goals.holding_position(mover, goals.floor.processing_goal(station.processing_position));
}
void go_on(Goals &goals, Mover &mover, const Production &production) {
    const bool on_graph = goals.motion.settings.planning.wait_for_graph;
    const bool staging = mover.goal_source == GoalKind::parking_staging;
    const bool leaves_refuge = on_graph && (staging || mover.goal_source == GoalKind::making_way);
    if (staging || leaves_refuge)
        mover.goal_source = GoalKind::automatic;
    const bool goes_home = leaves_refuge || (staging && !mover.product);
    if (mover.lifecycle == MoverLifecycle::idle && !goes_home)
        return;
    const Vec2 wanted = mover.destination;
    const Vec2 target = goes_home ? mover.parking : destination_after(goals, mover, production);
    const auto &grid = goals.floor.grid();
    const auto kind = grid.cell(target) == grid.cell(wanted) ? mover.goal_source : GoalKind::automatic;
    goals.resume(mover, target);
    mover.goal_source = kind;
}
void carry_mover(Mover &mover, const Mover &before) {
    mover.body.position = mover.previous_position = before.body.position;
    mover.destination = before.destination;
    mover.lifecycle = before.lifecycle;
    mover.goal_source = before.goal_source;
    mover.operator_held = before.operator_held;
    mover.product = before.product;
    mover.idle_ticks = before.idle_ticks;
    mover.transport_ticks = before.transport_ticks;
    mover.interactions = before.interactions;
    mover.collision_ticks = before.collision_ticks;
    mover.distance = before.distance;
    mover.contact_seconds = before.contact_seconds;
    mover.contacting = before.contacting;
}

template <class Pipeline> void carry_switches(Pipeline &pipeline, const Pipeline &before) {
    for (std::size_t i = 0; i < Pipeline::size; ++i)
        if (!before.enabled(i))
            pipeline.disable(i);
}
}

namespace detail {
void FloorPlan::carry_over(const FloorPlan &before) {
    for (int cell = 0; cell < cell_count(before.grid_); ++cell)
        presence_[std::size_t(same_cell(before.grid_, cell, grid_))] = before.presence_[std::size_t(cell)];
    auto origins = before.closed_aisles();
    for (int &origin : origins)
        origin = same_cell(before.grid_, origin, grid_);
    restore_closed(origins);
}

void PredictivePassing::carry_over(const PredictivePassing &before) {
    coordinator_ = before.coordinator_;
    static_cast<void>(coordinator_.clear());
}

void Production::carry_over(const Production &before) {
    std::ranges::copy(before.producers_, producers_.begin());
    products_ = before.products_;
    completed_products_ = before.completed_products_;
    random_ = before.random_;
    completed_ = before.completed_;
    next_product_ = before.next_product_;
    departure_waits_ = before.departure_waits_;
    availability_ = before.availability_;
}

void MakeWay::carry_over(const Fleet &fleet, std::uint64_t tick) {
    ended_.assign(fleet.movers.size(), std::nullopt);
    for (std::size_t i = 0; i < fleet.movers.size(); ++i)
        if (fleet.movers[i].goal_source == GoalKind::making_way)
            ended_[i] = tick;
}

void StallDetector::log_ends(std::uint64_t tick, EventLog &log) const {
    for (std::size_t i = 0; i < movers_; ++i)
        if (const auto episode = detector_.episode(i))
            log.add({.tick = tick, .kind = EventKind::stall_ended, .movers = {i, 0}, .stall = episode});
}

void StallDetector::carry_over(const StallDetector &before, std::uint64_t tick) {
    records_ = before.records_;
    stall_count_ = before.stall_count_;
    for (auto &record : records_)
        if (!record.ended)
            record.ended = tick;
}

void ContactResolver::carry_over(const ContactResolver &before, NumberedBorders from, NumberedBorders to) {
    std::vector<kinetra::ContactPair> touching;
    for (const auto &[mover, other] : before.tracker_.touching()) {
        if (other < from.movers) {
            touching.push_back({mover, other});
            continue;
        }
        const auto &border = from.borders[other - from.movers];
        for (std::size_t j = 0; j < to.borders.size(); ++j)
            if (same_border(border, to.borders[j]))
                touching.push_back({mover, to.movers + j});
    }
    tracker_.update(touching);
    contact_ticks_ = before.contact_ticks_;
    border_contact_ticks_ = before.border_contact_ticks_;
    collisions_ = before.collisions_;
    contact_seconds_ = before.contact_seconds_;
}

void SafetyStop::carry_over(const SafetyStop &before) {
    stopped_until_ = before.stopped_until_;
    stops_ = before.stops_;
    stop_ticks_ = before.stop_ticks_;
    cuts_ = before.cuts_;
    negligible_cuts_ = before.negligible_cuts_;
    border_stop_ticks_ = before.border_stop_ticks_;
    infeasible_stop_ticks_ = before.infeasible_stop_ticks_;
}

void MoverSteering::carry_over(const MoverSteering &before) {
    avoidance_limited_ = before.avoidance_limited_;
    infeasible_solves_ = before.infeasible_solves_;
    unguarded_solves_ = before.unguarded_solves_;
}

void MoveMovers::carry_over(const MoveMovers &before) {
    carry_switches(steps_, before.steps_);
    steps_.system<mover_step::steering>().carry_over(before.steps_.system<mover_step::steering>());
    steps_.system<mover_step::safety_stop>().carry_over(before.steps_.system<mover_step::safety_stop>());
}

void MotionStep::carry_over(const MotionStep &before, NumberedBorders from, NumberedBorders to) {
    carry_switches(pipeline_, before.pipeline_);
    movers().carry_over(before.movers());
    pipeline_.system<motion_system::contacts>().carry_over(before.contacts(), from, to);
}
}

EventLog Simulation::log_with_ends() const {
    if (!log_.recording())
        return log_;
    auto ending = *this;
    auto goals = ending.goals();
    ending.stalls_.log_ends(ticks_, ending.log_);
    for (std::size_t i = 0; i < ending.fleet_.movers.size(); ++i)
        ending.passing_.cancel(ending.floor_, ending.fleet_, ending.step_, i, ticks_, ending.log_);
    ending.make_way_.cancel(goals, ending.production_.products(), ending.shuttle_, ending.stalls_);
    ending.motion_step_.end_right_of_way(ending.fleet_, ticks_, ending.log_);
    return std::move(ending.log_);
}

Simulation changed_floor(const Simulation &before, Blueprint floor) {
    const auto &running = before.blueprint_;
    check_settings(running, floor);
    check_blueprint(floor);
    auto change = count_walls(running, floor);
    change.added += put_after(running.movers, floor.movers) + put_after(running.producers, floor.producers);
    if (change == FloorChange{} && floor.dimension == running.dimension) {
        auto same = before;
        same.blueprint_ = std::move(floor);
        return same;
    }
    change.tick = before.ticks_;
    {
        const FloorPlan plan(floor);
        check_covered(before, plan);
        check_new_movers(before, floor);
        check_aisles(before, plan, before.next_scheduled_);
    }

    Simulation after(std::move(floor), before.seed_);
    after.configure_motion(before.motion_);
    after.state_ = before.state_;
    after.workload_ = before.workload_;
    after.run_ = before.run_;
    after.ups_ = before.ups_;
    after.ticks_ = before.ticks_;
    after.step_changes_ = before.step_changes_;
    after.log_ = before.log_with_ends();
    after.floor_.carry_over(before.floor_);
    after.passing_.carry_over(before.passing_);
    after.production_.carry_over(before.production_);
    after.motion_step_.carry_over(before.motion_step_, {before.fleet_.movers.size(), before.floor_.borders()},
                                  {after.fleet_.movers.size(), after.floor_.borders()});
    after.shuttle_ = before.shuttle_;
    after.stalls_.carry_over(before.stalls_, before.ticks_);
    after.waiting_ = before.waiting_;
    const auto &from = before.floor_.grid(), &to = after.floor_.grid();
    for (auto entry : before.disruptions_) {
        entry.disruption = carried(entry.disruption, from, to);
        after.disruptions_.push_back(entry);
    }
    for (auto entry : before.scheduled_) {
        entry.disruption = carried(entry.disruption, from, to);
        after.scheduled_.push_back(entry);
    }
    after.next_scheduled_ = before.next_scheduled_;

    for (std::size_t i = 0; i < before.fleet_.movers.size(); ++i)
        carry_mover(after.fleet_.movers[i], before.fleet_.movers[i]);
    after.floor_.update_heatmap(after.fleet_.movers, after.motion_.heatmap, route_ties(after.motion_));
    auto goals = after.goals();
    for (std::size_t i = 0; i < before.fleet_.movers.size(); ++i)
        go_on(goals, after.fleet_.movers[i], after.production_);

    after.make_way_.carry_over(after.fleet_, before.ticks_);

    after.floor_changes_ = before.floor_changes_;
    after.floor_changes_.push_back(change);
    after.log_.add({.tick = change.tick, .kind = EventKind::floor_changed, .floor_change = change});
    return after;
}
}
