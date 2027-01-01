#include "state.h"
#include "i4sim/simulation/detail/contact_resolver.h"
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/motion_step.h"
#include "i4sim/simulation/detail/mover_steering.h"
#include "i4sim/simulation/detail/planning.h"
#include "i4sim/simulation/detail/predictive_passing.h"
#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/right_of_way_adapter.h"
#include "i4sim/simulation/detail/safety_stop.h"
#include "i4sim/simulation/detail/shuttle.h"
#include "i4sim/simulation/detail/stall_detector.h"
#include "i4sim/simulation/detail/traffic.h"

#include <kinetra/simulation/random.h>
#include <kinetra/simulation/state_text.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace i4sim::detail {
using kinetra::StateReader;
using kinetra::StateWriter;

namespace {

void check_count(std::size_t count, std::size_t expected, const char *what) {
    if (count != expected)
        throw std::runtime_error(std::string("i4sim state: ") + what + " count " + std::to_string(count) +
                                 " does not fit the blueprint's " + std::to_string(expected));
}
constexpr std::size_t most_queue = 100000;

std::size_t checked(std::size_t index, std::size_t count, const char *what) {
    if (index >= count)
        throw std::runtime_error(std::string("i4sim state: ") + what + " " + std::to_string(index) +
                                 " out of range");
    return index;
}
std::optional<std::size_t> checked(std::optional<std::size_t> index, std::size_t count, const char *what) {
    if (index)
        checked(*index, count, what);
    return index;
}

template <class T> void check_ascending(const std::vector<T> &values, const char *what) {
    if (std::ranges::adjacent_find(values, std::ranges::greater_equal{}) != values.end())
        throw std::runtime_error(std::string("i4sim state: ") + what + " not in ascending order");
}

StateWriter &operator<<(StateWriter &out, kinetra::Aabb box) {
    return out << box.min << box.max;
}
kinetra::Aabb aabb_of(StateReader &in) {
    const auto min = in.value<Vec2>();
    return {min, in.value<Vec2>()};
}

void store_coordination(StateWriter &out, const Coordination &c) {
    out.line("coordination") << c.junction_waiting << c.exit_waiting << c.corridor_waiting
                             << c.corridor_retreating << c.passing << c.right_of_way;
}
void restore_coordination(StateReader &in, Coordination &c) {
    in.line("coordination") >> c.junction_waiting >> c.exit_waiting >> c.corridor_waiting >>
        c.corridor_retreating >> c.passing >> c.right_of_way;
}

void check_contact_seconds(double seconds) {
    if (!std::isfinite(seconds) || seconds < 0)
        throw std::runtime_error("i4sim state: invalid contact seconds");
}

enum class Way { planned, detour, back, back_by_detour };
Way way_of(const Mover &m) {
    if (m.stepped_aside)
        return m.detour ? Way::back_by_detour : Way::back;
    return m.detour ? Way::detour : Way::planned;
}
void store_mover(StateWriter &out, const Mover &m) {
    out.line("mover") << m.previous_position << m.parking << m.destination << m.lifecycle << m.goal_source
                      << m.operator_held << m.product << m.idle_ticks << m.transport_ticks << m.interactions
                      << m.collision_ticks << m.contact_seconds << m.distance << way_of(m) << m.contacting;
    kinetra::store_state(out, m.body);
    m.route.store_state(out);
    out.line("forces") << m.forces.acceleration;
    store_coordination(out, m.coordination);
}
void restore_mover(StateReader &in, Mover &m) {
    in.line("mover") >> m.previous_position >> m.parking >> m.destination;
    m.lifecycle = in.choice(MoverLifecycle::unreachable);
    m.goal_source = in.choice(GoalKind::making_way);
    in >> m.operator_held >> m.product >> m.idle_ticks >> m.transport_ticks >> m.interactions >>
        m.collision_ticks >> m.contact_seconds >> m.distance;
    const auto way = in.choice(Way::back_by_detour);
    m.detour = way == Way::detour || way == Way::back_by_detour;
    m.stepped_aside = way == Way::back || way == Way::back_by_detour;
    in >> m.contacting;
    check_contact_seconds(m.contact_seconds);
    const auto built = m.body;
    kinetra::restore_state(in, m.body);
    if (m.body.shape != built.shape || m.body.motion != built.motion ||
        m.body.half_extents.x != built.half_extents.x || m.body.half_extents.y != built.half_extents.y)
        throw std::runtime_error("i4sim state: a mover's body does not fit the blueprint");
    m.route.restore_state(in);
    m.forces = {};
    in.line("forces") >> m.forces.acceleration;
    restore_coordination(in, m.coordination);
}

void store_product(StateWriter &out, const Product &p) {
    out.line("product") << p.id << p.kind << p.state << p.step << p.mover << p.producer << p.created
                        << p.finished << p.transport_ticks << p.processing_ticks << p.distance;
}
Product product_of(StateReader &in, std::size_t movers, std::size_t producers) {
    Product p;
    in.line("product") >> p.id;
    p.kind = in.choice(ProductKind::personalized);
    p.state = in.choice(ProductState::completed);
    in >> p.step >> p.mover >> p.producer >> p.created >> p.finished >> p.transport_ticks >>
        p.processing_ticks >> p.distance;
    checked(p.mover, movers, "product's mover");
    checked(p.producer, producers, "product's producer");
    return p;
}

double plan_time(StateReader &in, double from, double until = kinetra::max_planning_time) {
    const auto time = in.value<double>();
    if (!(time >= from && time <= until))
        throw std::runtime_error("i4sim state: a plan at an impossible time");
    return time;
}
Vec2 plan_place(StateReader &in, const kinetra::WeightedGrid &grid) {
    const auto place = in.value<Vec2>();
    if (!kinetra::finite(place) || grid.cell(place) < 0)
        throw std::runtime_error("i4sim state: a plan leaves the floor");
    return place;
}
void restore_plan(StateReader &in, MoverPlan &plan, const kinetra::WeightedGrid &grid, double now) {
    constexpr double forever = std::numeric_limits<double>::infinity();
    in.line("plan") >> plan.moving >> plan.planned >> plan.blocked >> plan.freed >> plan.start_tight >>
        plan.goal_tight;
    plan.destination = plan_place(in, grid);
    plan.given = plan_time(in, 0, now);
    plan.tried = plan_time(in, 0, now);
    plan.asked = plan_time(in, 0, now);
    plan.free_at = plan_time(in, 0, forever);
    if (in.value<bool>())
        plan.promised = plan_time(in, 0);
    if (in.value<bool>())
        plan.awaited = plan_place(in, grid);

    in.line("way");
    plan.position = plan_place(in, grid);
    kinetra::TrajectorySegment part{plan.position, plan.position, 0, plan_time(in, 0, now)};
    const auto parts = in.value<std::size_t>();
    if (parts == 0 || (!plan.planned && parts > 1))
        throw std::runtime_error("i4sim state: a plan of " + std::to_string(parts) + " parts");
    plan.segments.clear();
    for (std::size_t i = 0; i < parts; ++i) {
        const bool last = i + 1 == parts;
        const auto to = plan_place(in, grid);
        part = {part.to, to, part.end,
                plan_time(in, last ? forever : part.end, last ? forever : kinetra::max_planning_time)};
        plan.segments.push_back(part);
    }
    if (part.from != part.to || (plan.planned && part.to != plan.destination))
        throw std::runtime_error("i4sim state: a plan does not end standing at its goal");

    in.line("claim");
    const auto whole = std::ptrdiff_t(checked(in.value<std::size_t>(), parts, "claimed part"));
    const auto &waits = plan.segments[std::size_t(whole)];
    const auto until =
        plan_time(in, std::max(now, waits.start), plan.planned ? kinetra::max_planning_time : forever);
    in.end_line();
    plan.claimed.assign(plan.segments.begin(), plan.segments.begin() + whole);
    plan.claimed.push_back({waits.from, waits.from, waits.start, until});
}

}

void store_fleet(StateWriter &out, const Fleet &fleet) {
    out.line("fleet") << fleet.movers.size();
    for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
        store_mover(out, fleet.movers[i]);
        const auto &p = fleet.progress[i];
        out.line("progress") << p.replan << p.no_progress << p.best_remaining << p.route_recovery_attempts
                             << p.make_way_braking << p.carry;
    }
    out.line("controls") << fleet.controls.size();
    for (const auto &control : fleet.controls) {
        out.line("control") << control.has_value();
        if (control)
            out << control->zone << control->target << control->arrival;
    }
    out.line("stops") << fleet.stops.size();
    for (const auto &stops : fleet.stops) {
        out.line("stop") << stops.size();
        for (const auto &stop : stops)
            out << stop.start << stop.end;
    }
}
void restore_fleet(StateReader &in, Fleet &fleet, std::size_t zones, bool planned) {
    const auto movers = fleet.movers.size();
    check_count(in.count("fleet"), movers, "mover");
    for (std::size_t i = 0; i < movers; ++i) {
        restore_mover(in, fleet.movers[i]);
        auto &p = fleet.progress[i];
        in.line("progress") >> p.replan >> p.no_progress >> p.best_remaining >> p.route_recovery_attempts >>
            p.make_way_braking >> p.carry;
    }
    const auto controls = in.count("controls", movers);
    fleet.controls.assign(controls, std::nullopt);
    for (auto &control : fleet.controls)
        if (in.line("control").value<bool>()) {
            TrafficControl c{};
            in >> c.zone >> c.target >> c.arrival;
            if (c.zone != passing_control && c.zone != yield_control && !(planned && c.zone == plan_control))
                checked(c.zone, zones, "control's zone");
            control = c;
        }
    const auto stop_lists = in.count("stops", movers);
    fleet.stops.assign(stop_lists, {});
    for (auto &stops : fleet.stops) {
        stops.resize(in.count("stop"));
        for (auto &stop : stops)
            in >> stop.start >> stop.end;
    }
    in.end_line();
}

void store_left_goals(StateWriter &out, const Fleet &fleet) {
    out.line("left_goals") << fleet.movers.size();
    for (std::size_t i = 0; i < fleet.movers.size(); ++i)
        out << fleet.left_goal(i);
}
void restore_left_goals(StateReader &in, Fleet &fleet, const FloorPlan &floor, bool reservations) {
    fleet.left_goals.assign(in.count("left_goals"), std::nullopt);
    check_count(fleet.left_goals.size(), fleet.movers.size(), "left goal");
    for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
        in >> fleet.left_goals[i];
        if (const auto &left = fleet.left_goals[i];
            left && ((!reservations && !fleet.movers[i].product) ||
                     fleet.movers[i].goal_source != GoalKind::making_way || !kinetra::finite(*left) ||
                     floor.grid().cell(*left) < 0))
            throw std::runtime_error("i4sim state: a left goal that no mover can return to");
    }
    in.end_line();
    if (!fleet.any_left_goal())
        throw std::runtime_error("i4sim state: left goals without one");
}

void FloorPlan::store_state(StateWriter &out) const {
    grid_.store_state(out);
    out.list("presence", presence_);
}
void FloorPlan::restore_state(StateReader &in) {
    grid_.restore_state(in);
    areas_ = kinetra::GridAreas(grid_);
    regions_ = {};
    auto presence = in.list<std::uint64_t>("presence", presence_.size());
    if (presence.size() != presence_.size())
        throw std::runtime_error("i4sim state: presence does not match the floor");
    presence_ = std::move(presence);
}

void Traffic::store_state(StateWriter &out) const {
    out.line("traffic") << zones_.size();
    for (const auto &zone : zones_) {
        zone.gate.store_state(out);
        out.line("zone") << zone.retry_at << zone.exit.has_value();
        if (zone.exit)
            out << zone.exit->agent << zone.exit->area;
        out << zone.recovery.has_value();
        if (const auto &r = zone.recovery) {
            out << r->yielding << r->passing << r->refuge << r->hold << r->yielded;
            r->route.store_state(out);
        }
    }
}
void Traffic::restore_state(StateReader &in, std::size_t movers) {
    check_count(in.count("traffic"), zones_.size(), "zone");
    for (auto &zone : zones_) {
        zone.gate.restore_state(in);
        in.line("zone") >> zone.retry_at;
        zone.exit.reset();
        if (in.value<bool>()) {
            const auto agent = in.value<std::uint64_t>();
            zone.exit = ExitReservation{agent, aabb_of(in)};
        }
        zone.recovery.reset();
        if (in.value<bool>()) {
            const auto yielding = checked(in.value<std::size_t>(), movers, "recovery's yielding mover");
            const auto passing = checked(in.value<std::size_t>(), movers, "recovery's passing mover");
            const auto refuge = in.value<Vec2>(), hold = in.value<Vec2>();
            const auto yielded = in.value<bool>();
            zone.recovery = CorridorRecovery{yielding, passing, refuge, hold};
            zone.recovery->yielded = yielded;
            zone.recovery->route.restore_state(in);
        }
    }
}

void PredictivePassing::store_state(StateWriter &out) const {
    coordinator_.store_state(out);
}
void PredictivePassing::restore_state(StateReader &in) {
    coordinator_.restore_state(in);
}

void Production::store_state(StateWriter &out) const {
    out.line("production") << completed_ << next_product_ << availability_;
    kinetra::store_state(out, "random", random_);
    out.line("producers") << producers_.size();
    for (const auto &p : producers_) {
        out.line("producer") << p.blocked << p.product << p.remaining << p.interactions << p.processing_ticks
                             << p.idle_ticks << p.queue.size();
        for (const auto id : p.queue)
            out << id;
    }
    out.line("products") << products_.size();
    for (const auto &p : products_)
        store_product(out, p);
    out.line("completed_products") << completed_products_.size();
    for (const auto &p : completed_products_)
        store_product(out, p);
    out.line("departure_waits") << departure_waits_.size();
    for (const auto &[product, since] : departure_waits_)
        out << product << since;
    for (const auto &kind : unavailable_at_) {
        out.line("unavailable") << kind.size();
        for (const auto at : kind)
            out << at;
    }
}
void Production::restore_state(StateReader &in, std::size_t movers) {
    in.line("production") >> completed_ >> next_product_ >> availability_;
    kinetra::restore_state(in, "random", random_);
    check_count(in.count("producers"), producers_.size(), "producer");
    for (auto &p : producers_) {
        in.line("producer") >> p.blocked >> p.product >> p.remaining >> p.interactions >>
            p.processing_ticks >> p.idle_ticks;
        p.queue.resize(checked(in.value<std::size_t>(), most_queue + 1, "producer queue length"));
        for (auto &id : p.queue)
            in >> id;
    }
    products_.resize(in.count("products"));
    for (auto &p : products_)
        p = product_of(in, movers, producers_.size());
    completed_products_.resize(in.count("completed_products"));
    for (auto &p : completed_products_)
        p = product_of(in, movers, producers_.size());
    departure_waits_.clear();
    const auto waits = in.count("departure_waits");
    for (std::size_t i = 0; i < waits; ++i) {
        const auto product = in.value<std::uint64_t>();
        departure_waits_[product] = in.value<std::uint64_t>();
    }
    for (auto &kind : unavailable_at_) {
        check_count(in.count("unavailable"), kind.size(), "recipe step");
        for (auto &at : kind)
            in >> at;
    }
    in.end_line();
}

void Production::store_matching(StateWriter &out) const {
    out.line("matched_products") << matching_.solved << matching_.products.size();
    for (const auto id : matching_.products)
        out << id;
    out.line("matched_movers") << matching_.movers.size();
    for (const auto mover : matching_.movers)
        out << mover;
}
void Production::restore_matching(StateReader &in, std::size_t movers) {
    in.line("matched_products") >> matching_.solved;
    matching_.products.resize(checked(in.value<std::size_t>(), products_.size() + 1, "matched products"));
    for (auto &id : matching_.products)
        in >> id;
    matching_.movers.resize(in.count("matched_movers", movers));
    for (auto &mover : matching_.movers)
        mover = checked(in.value<std::size_t>(), movers, "matched mover");
    in.end_line();
    check_ascending(matching_.products, "matched products");
    check_ascending(matching_.movers, "matched movers");
}
void Production::store_reach(StateWriter &out) const {
    out.line("out_of_reach") << reach_changed_;
    for (const auto &since : out_of_reach_since_)
        out << since;
}
void Production::restore_reach(StateReader &in) {
    if (std::ranges::any_of(products_, [](const Product &p) { return p.producer && !p.mover; }))
        throw std::runtime_error("i4sim state: an order at a station without a mover");
    in.line("out_of_reach") >> reach_changed_;
    for (auto &since : out_of_reach_since_)
        in >> since;
    in.end_line();
}

void Shuttle::store_state(StateWriter &out) const {
    out.line("shuttle") << arrived_ << members_.size();
    for (const auto &m : members_)
        out << m.mover << m.ends[0] << m.ends[1] << m.heading;
}
void Shuttle::restore_state(StateReader &in, std::size_t movers) {
    in.line("shuttle") >> arrived_;
    members_.resize(checked(in.value<std::size_t>(), movers + 1, "shuttle member count"));
    for (auto &m : members_) {
        in >> m.mover >> m.ends[0] >> m.ends[1] >> m.heading;
        checked(m.mover, movers, "shuttle mover");
        checked(m.heading, 2, "shuttle heading");
    }
    in.end_line();
}

void StallDetector::store_state(StateWriter &out) const {
    detector_.store_state(out);
    out.line("stall_records") << stall_count_ << records_.size();
    for (const auto &record : records_)
        out.line("stall_record") << record.mover << record.started << record.ended << record.reason
                                 << record.blocker << record.position;
}
void StallDetector::restore_state(StateReader &in, std::size_t movers) {
    detector_.restore_state(in, movers);
    in.line("stall_records") >> stall_count_;
    records_.resize(in.value<std::size_t>());
    if (records_.size() > kept_stall_records)
        throw std::runtime_error("i4sim state: too many stall records");
    for (auto &record : records_) {
        in.line("stall_record") >> record.mover >> record.started >> record.ended;
        record.reason = in.choice(StallReason::unknown);
        in >> record.blocker >> record.position;
        if (record.mover >= movers)
            throw std::runtime_error("i4sim state: stall record of an unknown mover");
    }
}

void MakeWay::store_state(StateWriter &out) const {
    lifecycle_.store_state(out);
    out.line("make_way_ended") << ended_.size();
    for (const auto &ended : ended_)
        out << ended;
}
void MakeWay::restore_state(StateReader &in, std::size_t movers) {
    lifecycle_.restore_state(in, movers);
    ended_.resize(in.count("make_way_ended"));
    for (auto &ended : ended_)
        in >> ended;
    in.end_line();
}

void MakeWay::store_waits(StateWriter &out, const Fleet &fleet) const {
    yields_.store_state(out);
    second_yields_.store_state(out);
    out.line("waits") << waits_.size();
    for (const auto &wait : waits_) {
        out.line("wait") << wait.has_value();
        if (wait)
            out << wait->since << wait->position << wait->destination << wait->round << wait->failed_round
                << wait->acted << wait->closest << wait->moved << wait->remedies << wait->rests_until
                << wait->searched.aside << wait->searched.any << wait->holder;
    }
    out.line("yields") << fleet.yields.size();
    for (const auto &yield : fleet.yields) {
        out.line("yield") << yield.has_value();
        if (yield) {
            out << yield->origin << yield->since << yield->second << yield->beneficiary << yield->arrived
                << yield->cleared;
            yield->route.store_state(out);
        }
    }
}
void MakeWay::restore_waits(StateReader &in, Fleet &fleet) {
    const auto movers = fleet.movers.size();
    yields_.restore_state(in, movers);
    second_yields_.restore_state(in, movers);
    settled_.reset();
    waits_.assign(in.count("waits", movers), std::nullopt);
    for (auto &wait : waits_)
        if (in.line("wait").value<bool>()) {
            wait.emplace();
            in >> wait->since >> wait->position >> wait->destination >> wait->round >> wait->failed_round >>
                wait->acted >> wait->closest >> wait->moved >> wait->remedies >> wait->rests_until >>
                wait->searched.aside >> wait->searched.any;
            wait->holder = checked(in.value<std::size_t>(), movers, "wait's holder");
        }
    fleet.yields.assign(in.count("yields", movers), std::nullopt);
    if (!fleet.yields.empty() && fleet.yields.size() != movers)
        throw std::runtime_error("i4sim state: " + std::to_string(fleet.yields.size()) + " yields for " +
                                 std::to_string(movers) + " movers");
    for (auto &yield : fleet.yields)
        if (in.line("yield").value<bool>()) {
            yield.emplace();
            in >> yield->origin >> yield->since >> yield->second;
            yield->beneficiary = checked(in.value<std::size_t>(), movers, "yield's beneficiary");
            in >> yield->arrived >> yield->cleared;
            yield->route.restore_state(in);
            if (yield->route.route().empty())
                throw std::runtime_error("i4sim state: a yielding mover has no route");
        }
    in.end_line();
}

void Planning::store_state(StateWriter &out) const {
    out.line("plans") << plans_.size();
    if (plans_.empty())
        return;
    out.list("planned_around", closed_);
    for (const auto &plan : plans_) {
        out.line("plan") << plan.moving << plan.planned << plan.blocked << plan.freed << plan.start_tight
                         << plan.goal_tight << plan.destination << plan.given << plan.tried << plan.asked
                         << plan.free_at << plan.promised << plan.awaited;
        const auto &first = plan.segments.front();
        out.line("way") << first.from << first.start << plan.segments.size();
        for (const auto &segment : plan.segments)
            out << segment.to << segment.end;
        out.line("claim") << plan.claimed.size() - 1 << claimed_until(plan);
    }
    std::vector<std::size_t> in_turn;
    for (const auto &reservation : table_.reservations())
        if (in_turn.empty() || in_turn.back() != reservation.owner)
            in_turn.push_back(reservation.owner);
    out.list("claimed_in_turn", in_turn);
}
void Planning::restore_state(StateReader &in, const FloorPlan &floor, const Fleet &fleet,
                             const PerTickSettings &motion, double now) {
    const auto count = in.count("plans", fleet.movers.size());
    in.end_line();
    if (count == 0)
        return;
    check_count(count, fleet.movers.size(), "plan");
    start(floor, fleet, motion);
    now_ = now;
    closed_ = in.list<int>("planned_around");
    for (auto origin = closed_.begin(); origin != closed_.end(); ++origin)
        if (!floor.aisle_origin(*origin) || std::find(closed_.begin(), origin, *origin) != origin)
            throw std::runtime_error("i4sim state: plans around an aisle that cannot be closed");
    if (closed_ == floor.closed_aisles())
        close(floor);
    for (std::size_t index = 0; index < plans_.size(); ++index) {
        stand(fleet, index, now);
        restore_plan(in, plans_[index], *grid_, now);
        if (plans_[index].planned)
            plans_[index].shape.margin = braking_;
    }
    const auto in_turn = in.list<std::size_t>("claimed_in_turn", plans_.size());
    std::vector<bool> claimed(plans_.size());
    for (const auto owner : in_turn) {
        if (claimed[checked(owner, plans_.size(), "claim's mover")])
            throw std::runtime_error("i4sim state: a mover claims twice");
        claimed[owner] = true;
        claim(owner);
    }
    check_count(in_turn.size(), plans_.size(), "claim");
}

void RightOfWayAdapter::store_state(StateWriter &out) const {
    right_of_way_.store_state(out);
    out.line("right_of_way_stepped") << stepped_;
}
void RightOfWayAdapter::restore_state(StateReader &in, std::size_t movers) {
    right_of_way_.restore_state(in, movers);
    in.line("right_of_way_stepped") >> stepped_;
}

void ContactResolver::store_state(StateWriter &out) const {
    tracker_.store_state(out);
    out.line("contacts") << contact_ticks_ << contact_seconds_ << border_contact_ticks_ << collisions_;
}
void ContactResolver::restore_state(StateReader &in) {
    tracker_.restore_state(in);
    in.line("contacts") >> contact_ticks_ >> contact_seconds_ >> border_contact_ticks_ >> collisions_;
    check_contact_seconds(contact_seconds_);
}

void MoverSteering::store_state(StateWriter &out) const {
    out.line("steering") << avoidance_limited_ << infeasible_solves_ << unguarded_solves_;
}
void MoverSteering::restore_state(StateReader &in) {
    in.line("steering") >> avoidance_limited_ >> infeasible_solves_ >> unguarded_solves_;
}

void SafetyStop::store_state(StateWriter &out) const {
    out.line("safety_stop") << stops_ << stop_ticks_ << cuts_ << negligible_cuts_ << border_stop_ticks_
                            << infeasible_stop_ticks_;
    out.list("safety_stopped_until", stopped_until_);
}
void SafetyStop::restore_state(StateReader &in) {
    in.line("safety_stop") >> stops_ >> stop_ticks_ >> cuts_ >> negligible_cuts_ >> border_stop_ticks_ >>
        infeasible_stop_ticks_;
    stopped_until_ = in.list<std::uint64_t>("safety_stopped_until");
}

void MoveMovers::store_state(StateWriter &out) const {
    steps_.store_switches(out, "mover_steps");
    steps_.system<mover_step::steering>().store_state(out);
    steps_.system<mover_step::safety_stop>().store_state(out);
}
void MoveMovers::restore_state(StateReader &in) {
    steps_.restore_switches(in, "mover_steps");
    steps_.system<mover_step::steering>().restore_state(in);
    steps_.system<mover_step::safety_stop>().restore_state(in);
}

void MotionStep::store_state(StateWriter &out) const {
    pipeline_.store_switches(out, "motion_systems");
    pipeline_.system<motion_system::right_of_way>().store_state(out);
    pipeline_.system<motion_system::movers>().store_state(out);
    pipeline_.system<motion_system::contacts>().store_state(out);
}
void MotionStep::restore_state(StateReader &in, std::size_t movers) {
    pipeline_.restore_switches(in, "motion_systems");
    pipeline_.system<motion_system::right_of_way>().restore_state(in, movers);
    pipeline_.system<motion_system::movers>().restore_state(in);
    pipeline_.system<motion_system::contacts>().restore_state(in);
}

}
