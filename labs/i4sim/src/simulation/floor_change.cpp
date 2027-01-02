#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/detail/carried_pieces.h"
#include "i4sim/simulation/detail/parking.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/run_report.h"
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
std::string reason(const ChangeRefusal &refusal) {
    switch (refusal.conflict) {
    case FloorConflict::mover_there:
    case FloorConflict::mover_outside:
        return refusal.mover + " is there now";
    case FloorConflict::mover_parks:
        return refusal.mover + " parks there";
    case FloorConflict::mover_without_room:
        return refusal.mover + " has no room there";
    case FloorConflict::station_stop:
        return "a station's stop is there";
    case FloorConflict::aisle_closed:
        return "it would change an aisle that is closed; open it first";
    case FloorConflict::aisle_scheduled:
        return "an aisle there is still to be closed or opened";
    case FloorConflict::settings:
        return "its cells, scale, queues and time cap stay as they are";
    }
    throw std::invalid_argument("Unknown conflict of a floor with a run");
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

template <class Unit> CarriedUnits put_after(const std::vector<Unit> &running, std::vector<Unit> &wanted) {
    std::map<std::string, Unit> named;
    for (const auto &unit : wanted)
        named.emplace(unit.id, unit);
    CarriedUnits carried;
    std::vector<Unit> units;
    for (const auto &unit : running) {
        const auto at = named.find(unit.id);
        const bool stays = at != named.end() && at->second.model == unit.model;
        carried.numbers.push_back(stays ? std::optional(units.size()) : std::nullopt);
        carried.moved.push_back(stays && at->second != unit);
        if (!stays)
            continue;
        units.push_back(at->second);
        named.erase(at);
    }
    std::vector<Unit> added;
    for (auto &[id, unit] : named)
        added.push_back(std::move(unit));
    std::ranges::stable_sort(
        added, {}, [](const Unit &unit) { return std::tuple(unit.position.y, unit.position.x, unit.model); });
    units.insert(units.end(), added.begin(), added.end());
    wanted = std::move(units);
    carried.added = added.size();
    return carried;
}
void count_units(FloorChange &change, const CarriedUnits &units) {
    change.added += units.added;
    change.moved += std::size_t(std::ranges::count(units.moved, true));
    for (const auto &number : units.numbers)
        change.removed += !number;
}

using Refusal = std::optional<ChangeRefusal>;

Refusal settings_refusal(const Blueprint &running, const Blueprint &wanted) {
    if (wanted.cell_size != running.cell_size || wanted.origin != running.origin ||
        wanted.length_scale != running.length_scale || wanted.mover_max_extent != running.mover_max_extent ||
        wanted.producer_max_queue != running.producer_max_queue || wanted.time_cap != running.time_cap)
        return ChangeRefusal{FloorConflict::settings, {}};
    return std::nullopt;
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
    for (int cell = 0; cell < cell_count(before.grid()); ++cell)
        change.removed += before.grid().blocked(cell) && same_cell(before.grid(), cell, after.grid()) < 0;
    return change;
}

bool stays_put(const CarriedUnits &movers, std::size_t mover) {
    return movers.numbers[mover] && !movers.moved[mover];
}
Refusal mover_in(const Simulation &run, const CarriedUnits &movers, Aabb taken) {
    for (const auto conflict : {FloorConflict::mover_there, FloorConflict::mover_parks})
        for (std::size_t i = 0; i < run.fleet().movers.size(); ++i) {
            const auto &mover = run.fleet().movers[i];
            const bool there = conflict == FloorConflict::mover_there;
            const Vec2 place = there ? mover.body.position : start_place(mover);
            if (stays_put(movers, i) && taken.overlaps(box_at(mover, place)))
                return ChangeRefusal{conflict, mover.definition.id};
        }
    return std::nullopt;
}
Refusal covered_refusal(const Simulation &run, const FloorPlan &plan, const CarriedUnits &movers) {
    const auto &was = run.floor_plan().grid(), &is = plan.grid();
    const float gap = border_gap_mm * plan.length_scale();
    for (int cell = 0; cell < cell_count(was); ++cell)
        if (same_cell(was, cell, is) < 0)
            if (auto refusal = mover_in(run, movers, cell_box(was, cell).expanded({gap, gap}))) {
                if (refusal->conflict == FloorConflict::mover_there)
                    refusal->conflict = FloorConflict::mover_outside;
                return refusal;
            }
    for (int cell = 0; cell < cell_count(is); ++cell) {
        const int old = same_cell(is, cell, was);
        if (!is.blocked(cell) || (old >= 0 && was.blocked(old)))
            continue;
        if (auto refusal = mover_in(run, movers, cell_box(is, cell).expanded({gap, gap})))
            return refusal;
        const float slack = plan.same_point();
        if (!plan.processing_clear(cell_box(is, cell).expanded({-slack, -slack})))
            return ChangeRefusal{FloorConflict::station_stop, {}};
    }
    return std::nullopt;
}
Refusal new_places_refusal(const Simulation &run, const Blueprint &wanted, const FloorPlan &plan,
                           const CarriedUnits &movers) {
    std::vector<bool> placed(wanted.movers.size(), true);
    for (std::size_t i = 0; i < movers.numbers.size(); ++i)
        if (stays_put(movers, i))
            placed[*movers.numbers[i]] = false;
    const float slack = plan.same_point();
    for (std::size_t i = 0; i < wanted.movers.size(); ++i) {
        const auto &mover = wanted.movers[i];
        const Vec2 size = mover_spec(mover.model).dimension * wanted.length_scale;
        const Vec2 center = mover.position + size / 2;
        if (!placed[i])
            continue;
        if (!plan.grid().clear(center, center, size / 2 - Vec2{slack, slack}))
            return ChangeRefusal{FloorConflict::mover_without_room, mover.id};
        if (auto refusal = mover_in(run, movers, {mover.position, mover.position + size}))
            return refusal;
    }
    return std::nullopt;
}
bool same_aisle(const FloorPlan &before, const FloorPlan &after, int origin) {
    auto cells = before.aisle_cells(origin);
    for (int &cell : cells)
        cell = same_cell(before.grid(), cell, after.grid());
    const int moved = same_cell(before.grid(), origin, after.grid());
    return after.aisle_origin(moved) && after.aisle_cells(moved) == cells;
}
Refusal aisles_refusal(const Simulation &run, const FloorPlan &plan) {
    for (const int origin : run.floor_plan().closed_aisles())
        if (!same_aisle(run.floor_plan(), plan, origin))
            return ChangeRefusal{FloorConflict::aisle_closed, {}};
    for (const auto &[disruption, time] : run.still_scheduled())
        if (disruption.kind == DisruptionKind::aisle_block &&
            !same_aisle(run.floor_plan(), plan, int(disruption.target)))
            return ChangeRefusal{FloorConflict::aisle_scheduled, {}};
    return std::nullopt;
}
Refusal places_refusal(const Simulation &run, const Blueprint &wanted, const CarriedUnits &movers) {
    const FloorPlan plan(wanted);
    if (auto refusal = covered_refusal(run, plan, movers))
        return refusal;
    if (auto refusal = new_places_refusal(run, wanted, plan, movers))
        return refusal;
    return aisles_refusal(run, plan);
}
void throw_if(const Refusal &refusal) {
    if (refusal)
        throw FloorChangeRefused(*refusal);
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
void start_over(Goals &goals, Mover &mover, const Production &production, bool moved) {
    const auto order = std::ranges::find(production.products(), *mover.product, &Product::id);
    if (!order->producer && moved)
        return;
    if (!order->producer && Production::waits_at_home(*order, mover, goals.motion)) {
        if (mover.lifecycle != MoverLifecycle::idle)
            goals.resume(mover, mover.parking);
        return;
    }
    if (!order->producer) {
        goals.resume(mover, goals.holding_position(mover, mover.destination));
        return;
    }
    const auto &station = production.producers()[*order->producer];
    const Vec2 stop = goals.floor.processing_goal(station.definition.processing_position);
    const bool first = station.queue.front() == order->id;
    goals.resume(mover, first ? stop : goals.holding_position(mover, stop));
}
void go_back(Goals &goals, Mover &mover, const Production &production, Vec2 left) {
    mover.destination = left;
    const Vec2 target = destination_after(goals, mover, production);
    const auto &grid = goals.floor.grid();
    goals.resume(mover, target);
    mover.goal_source =
        !mover.product && grid.cell(target) == grid.cell(left) ? GoalKind::manual : GoalKind::automatic;
}
void go_on(Goals &goals, Mover &mover, const Production &production, bool parks_elsewhere) {
    const bool on_graph = goals.motion.settings.planning.wait_for_graph;
    const bool staging = mover.goal_source == GoalKind::parking_staging;
    const bool leaves_refuge = on_graph && (staging || mover.goal_source == GoalKind::making_way);
    if (staging || leaves_refuge)
        mover.goal_source = GoalKind::automatic;
    const bool goes_home = leaves_refuge || parks_elsewhere || (staging && !mover.product);
    if (mover.lifecycle == MoverLifecycle::idle && !goes_home)
        return;
    const Vec2 wanted = mover.destination;
    const Vec2 target = goes_home ? mover.parking : destination_after(goals, mover, production);
    const auto &grid = goals.floor.grid();
    const auto kind = grid.cell(target) == grid.cell(wanted) ? mover.goal_source : GoalKind::automatic;
    goals.resume(mover, target);
    mover.goal_source = kind;
}
void carry_mover(Mover &mover, const Mover &before, bool moved) {
    mover.operator_held = before.operator_held;
    mover.product = before.product;
    mover.idle_ticks = before.idle_ticks;
    mover.transport_ticks = before.transport_ticks;
    mover.interactions = before.interactions;
    mover.collision_ticks = before.collision_ticks;
    mover.distance = before.distance;
    mover.contact_seconds = before.contact_seconds;
    if (moved)
        return;
    mover.body.position = mover.previous_position = before.body.position;
    mover.destination = before.destination;
    mover.lifecycle = before.lifecycle;
    mover.goal_source = before.goal_source;
    mover.stepped_aside = before.stepped_aside;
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
        if (const int now = same_cell(before.grid_, cell, grid_); now >= 0)
            presence_[std::size_t(now)] = before.presence_[std::size_t(cell)];
    auto origins = before.closed_aisles();
    for (int &origin : origins)
        origin = same_cell(before.grid_, origin, grid_);
    restore_closed(origins);
}

void PredictivePassing::carry_over(const PredictivePassing &before) {
    coordinator_ = before.coordinator_;
    static_cast<void>(coordinator_.clear());
}

std::vector<std::uint64_t> Production::carry_over(const Production &before, const CarriedPieces &pieces) {
    for (std::size_t i = 0; i < before.producers_.size(); ++i)
        if (const auto now = pieces.stations.numbers[i]) {
            auto definition = std::move(producers_[*now].definition);
            producers_[*now] = before.producers_[i];
            producers_[*now].definition = std::move(definition);
        }
    products_ = before.products_;
    completed_products_ = before.completed_products_;
    for (auto *orders : {&products_, &completed_products_})
        for (auto &order : *orders) {
            order.mover = pieces.movers.number(order.mover);
            order.producer = pieces.stations.number(order.producer);
        }
    random_ = before.random_;
    completed_ = before.completed_;
    next_product_ = before.next_product_;
    departure_waits_ = before.departure_waits_;
    availability_ = before.availability_;

    join_queues_with_a_mover();
    look_at_reach_again();
    std::vector<std::uint64_t> start_over;
    for (std::size_t i = 0; i < products_.size(); ++i) {
        const auto &was = before.products_[i];
        auto &order = products_[i];
        if (order.state == ProductState::waiting)
            departure_waits_.erase(order.id);
        if (!order.mover) {
            leave_station(order);
            continue;
        }
        if (!pieces.movers.changed(was.mover) && !pieces.stations.changed(was.producer))
            continue;
        start_over.push_back(order.id);
        if (was.producer && !order.producer) {
            leave_station(order);
        } else if (order.producer && order.state != ProductState::waiting) {
            end_step(order);
            order.state = ProductState::transporting;
        }
    }
    return start_over;
}

void Shuttle::carry_over(const Shuttle &before, const CarriedUnits &movers) {
    arrived_ = before.arrived_;
    for (auto member : before.members_)
        if (!movers.changed(member.mover)) {
            member.mover = *movers.numbers[member.mover];
            members_.push_back(member);
        }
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

void StallDetector::carry_over(const StallDetector &before, const CarriedUnits &movers, std::uint64_t tick) {
    stall_count_ = before.stall_count_;
    for (auto record : before.records_) {
        const auto mover = movers.numbers[record.mover];
        if (!mover)
            continue;
        record.mover = *mover;
        record.blocker = movers.number(record.blocker);
        if (!record.ended)
            record.ended = tick;
        records_.push_back(record);
    }
}

void ContactResolver::carry_over(const ContactResolver &before, const CarriedUnits &movers,
                                 NumberedBorders from, NumberedBorders to) {
    std::vector<kinetra::ContactPair> touching;
    for (const auto &[mover, other] : before.tracker_.touching()) {
        if (movers.changed(mover) || (other < from.movers && movers.changed(other)))
            continue;
        const auto now = *movers.numbers[mover];
        if (other < from.movers) {
            touching.push_back({now, *movers.numbers[other]});
            continue;
        }
        const auto &border = from.borders[other - from.movers];
        for (std::size_t j = 0; j < to.borders.size(); ++j)
            if (same_border(border, to.borders[j]))
                touching.push_back({now, to.movers + j});
    }
    tracker_.update(touching);
    contact_ticks_ = before.contact_ticks_;
    border_contact_ticks_ = before.border_contact_ticks_;
    collisions_ = before.collisions_;
    contact_seconds_ = before.contact_seconds_;
}

void SafetyStop::carry_over(const SafetyStop &before, const CarriedUnits &movers) {
    for (std::size_t i = 0; i < std::min(before.stopped_until_.size(), movers.numbers.size()); ++i)
        if (const auto now = movers.numbers[i]) {
            stopped_until_.resize(*now + 1);
            stopped_until_[*now] = movers.moved[i] ? 0 : before.stopped_until_[i];
        }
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

void MoveMovers::carry_over(const MoveMovers &before, const CarriedUnits &movers) {
    carry_switches(steps_, before.steps_);
    steps_.system<mover_step::steering>().carry_over(before.steps_.system<mover_step::steering>());
    steps_.system<mover_step::safety_stop>().carry_over(before.steps_.system<mover_step::safety_stop>(),
                                                        movers);
}

void MotionStep::carry_over(const MotionStep &before, const CarriedUnits &carried, NumberedBorders from,
                            NumberedBorders to) {
    carry_switches(pipeline_, before.pipeline_);
    movers().carry_over(before.movers(), carried);
    pipeline_.system<motion_system::contacts>().carry_over(before.contacts(), carried, from, to);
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

void Simulation::carry_disruptions(const Simulation &before, const CarriedPieces &pieces) {
    const auto &from = before.floor_.grid(), &to = floor_.grid();
    const auto carried = [&](Disruption disruption) {
        std::optional<std::size_t> now = disruption.target;
        if (disruption.kind == DisruptionKind::mover_failure)
            now = pieces.movers.number(now);
        else if (disruption.kind == DisruptionKind::producer_stop)
            now = pieces.stations.number(now);
        else if (disruption.kind == DisruptionKind::aisle_block)
            now = std::size_t(same_cell(from, int(disruption.target), to));
        disruption.target = now.value_or(no_target);
        return disruption;
    };
    const auto keep = [&](AppliedDisruption entry) {
        if (!entry.gone.empty())
            return disruptions_.push_back(entry);
        auto name = target_id(before, entry.disruption);
        entry.disruption = carried(entry.disruption);
        if (entry.disruption.target == no_target)
            entry.gone = std::move(name);
        disruptions_.push_back(std::move(entry));
    };
    for (const auto &entry : before.disruptions_)
        keep(entry);
    const auto end_with_piece = [&](DisruptionKind kind, const CarriedUnits &units) {
        for (std::size_t i = 0; i < units.numbers.size(); ++i)
            if (!units.numbers[i] && before.disrupted(kind, i))
                keep({.disruption = {kind, i, false}, .tick = ticks_ + 1});
    };
    end_with_piece(DisruptionKind::mover_failure, pieces.movers);
    end_with_piece(DisruptionKind::producer_stop, pieces.stations);

    for (std::size_t i = 0; i < before.scheduled_.size(); ++i) {
        auto entry = before.scheduled_[i];
        entry.disruption = carried(entry.disruption);
        if (entry.disruption.target == no_target && entry.disruption.kind != DisruptionKind::rush_order)
            continue;
        scheduled_.push_back(entry);
        next_scheduled_ += i < before.next_scheduled_;
    }
}

void Simulation::carry_waiting(const Simulation &before, const CarriedPieces &pieces) {
    waiting_ = before.waiting_;
    waiting_track_count_ = before.waiting_track_count_;
    departed_distance_ = before.departed_distance_;
    fleet_seconds_offset_ = before.fleet_seconds_offset_;
    for (std::size_t i = 0; i < pieces.movers.numbers.size(); ++i)
        if (const auto now = pieces.movers.numbers[i]) {
            waiting_tracks_[*now] = before.waiting_tracks_[i];
        } else {
            departed_distance_ += before.fleet_.movers[i].distance;
            fleet_seconds_offset_ += time();
        }
    for (std::size_t i = fleet_.movers.size() - pieces.movers.added; i < fleet_.movers.size(); ++i) {
        waiting_tracks_[i] = waiting_track_count_++;
        fleet_seconds_offset_ -= time();
    }
}

FloorChangeRefused::FloorChangeRefused(ChangeRefusal why)
    : std::invalid_argument("The floor of a run cannot change: " + reason(why)), refusal(std::move(why)) {
}

std::optional<ChangeRefusal> change_refusal(const Simulation &run, Blueprint wanted) {
    if (auto refusal = settings_refusal(run.blueprint(), wanted))
        return refusal;
    const auto movers = put_after(run.blueprint().movers, wanted.movers);
    return places_refusal(run, wanted, movers);
}

std::optional<ChangeRefusal> step_refusal(const Simulation &run, const Blueprint &from,
                                          const Blueprint &wanted) {
    const WeightedGrid was(from.dimension, from.cell_size), is(wanted.dimension, wanted.cell_size);
    if (is.width() < was.width() || is.height() < was.height()) {
        auto old_movers = from.movers, new_movers = wanted.movers;
        const auto before = put_after(run.blueprint().movers, old_movers),
                   after = put_after(run.blueprint().movers, new_movers);
        for (std::size_t i = 0; i < before.numbers.size(); ++i) {
            if (!before.numbers[i] || after.numbers[i])
                continue;
            const auto &mover = run.fleet().movers[i];
            const auto body = box_at(mover, mover.body.position);
            const bool only_parks = stays_put(before, i) && on_floor(wanted, body.min, body.max - body.min);
            return ChangeRefusal{only_parks ? FloorConflict::mover_parks : FloorConflict::mover_outside,
                                 mover.definition.id};
        }
    }
    return change_refusal(run, wanted);
}

Blueprint standing_floor(const Simulation &run, Blueprint floor) {
    std::map<std::string, const Mover *> running;
    for (const auto &mover : run.fleet().movers)
        running.emplace(mover.definition.id, &mover);
    for (auto &mover : floor.movers)
        if (const auto at = running.find(mover.id); at != running.end() && at->second->definition == mover)
            mover.position = at->second->body.position - at->second->body.half_extents;
    return floor;
}

Simulation changed_floor(const Simulation &before, Blueprint floor) {
    return Simulation::changed(before, std::move(floor), Simulation::Purpose::run);
}

Simulation trial_of_change(const Simulation &before, Blueprint floor) {
    return Simulation::changed(before, std::move(floor), Simulation::Purpose::trial);
}

Simulation Simulation::changed(const Simulation &before, Blueprint floor, Purpose purpose) {
    const auto &running = before.blueprint_;
    throw_if(settings_refusal(running, floor));
    check_blueprint(floor);
    auto change = count_walls(running, floor);
    const CarriedPieces pieces{put_after(running.movers, floor.movers),
                               put_after(running.producers, floor.producers)};
    count_units(change, pieces.movers);
    count_units(change, pieces.stations);
    if (change == FloorChange{} && floor.dimension == running.dimension) {
        auto same = before;
        same.blueprint_ = std::move(floor);
        return same;
    }
    change.tick = before.ticks_;
    throw_if(places_refusal(before, floor, pieces.movers));

    Simulation after(std::move(floor), before.seed_, purpose);
    after.configure_motion(before.motion_);
    after.state_ = before.state_;
    after.workload_ = before.workload_;
    after.run_ = before.run_;
    after.ups_ = before.ups_;
    after.ticks_ = before.ticks_;
    after.step_changes_ = before.step_changes_;
    if (purpose == Purpose::run)
        after.log_ = before.log_with_ends();
    after.floor_.carry_over(before.floor_);
    after.passing_.carry_over(before.passing_);
    const auto start_again = after.production_.carry_over(before.production_, pieces);
    after.motion_step_.carry_over(before.motion_step_, pieces.movers,
                                  {before.fleet_.movers.size(), before.floor_.borders()},
                                  {after.fleet_.movers.size(), after.floor_.borders()});
    after.shuttle_.carry_over(before.shuttle_, pieces.movers);
    after.stalls_.carry_over(before.stalls_, pieces.movers, before.ticks_);
    after.carry_waiting(before, pieces);
    after.carry_disruptions(before, pieces);

    const auto each_carried = [&](const auto &act) {
        for (std::size_t i = 0; i < pieces.movers.numbers.size(); ++i)
            if (const auto now = pieces.movers.numbers[i])
                act(after.fleet_.movers[*now], i);
    };
    each_carried([&](Mover &mover, std::size_t i) {
        carry_mover(mover, before.fleet_.movers[i], pieces.movers.moved[i]);
    });
    std::vector<bool> parks_elsewhere(after.fleet_.movers.size());
    if (after.step_.settings.planning.demand_parking) {
        std::vector<std::optional<Vec2>> kept(after.fleet_.movers.size());
        each_carried([&](const Mover &mover, std::size_t i) {
            if (!pieces.movers.moved[i])
                kept[after.fleet_.index(mover)] = before.fleet_.movers[i].parking;
        });
        hand_over_parking(after.fleet_, parking_after_change(after.fleet_, kept));
        each_carried([&](const Mover &mover, std::size_t i) {
            const auto &was = before.fleet_.movers[i];
            parks_elsewhere[after.fleet_.index(mover)] = !pieces.movers.moved[i] &&
                                                         mover.parking != was.parking &&
                                                         heads_for_parking(was, before.step_);
        });
    }
    after.floor_.update_heatmap(after.fleet_.movers, after.motion_.heatmap, route_ties(after.step_.settings));
    auto goals = after.goals();
    each_carried([&](Mover &mover, std::size_t i) {
        if (mover.goal_source != GoalKind::making_way && mover.product &&
            std::ranges::count(start_again, *mover.product) > 0)
            start_over(goals, mover, after.production_, pieces.movers.moved[i]);
        else if (const auto left = before.fleet_.left_goal(i); left && !pieces.movers.moved[i])
            go_back(goals, mover, after.production_, *left);
        else
            go_on(goals, mover, after.production_, parks_elsewhere[after.fleet_.index(mover)]);
    });

    after.make_way_.carry_over(after.fleet_, before.ticks_);

    after.floor_changes_ = before.floor_changes_;
    after.floor_changes_.push_back(change);
    after.log_.add({.tick = change.tick, .kind = EventKind::floor_changed, .floor_change = change});
    return after;
}
}
