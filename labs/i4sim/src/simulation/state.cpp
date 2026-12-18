// What each part of the simulation changes while it runs, as state text, for the snapshot
// (Simulation::store(), SMB-M87/Kinetra#426). Each part stores only what its construction from
// the blueprint and the motion settings does not give back; what only shows or diagnoses (the
// event log, the kept steering inputs, the aids) and what each tick refills before it reads it
// (scratch lists, caches over the movers' bounds) is not stored.
#include "state.h"
#include "i4sim/simulation/detail/contact_resolver.h"
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/motion_step.h"
#include "i4sim/simulation/detail/mover_steering.h"
#include "i4sim/simulation/detail/predictive_passing.h"
#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/right_of_way_adapter.h"
#include "i4sim/simulation/detail/safety_stop.h"
#include "i4sim/simulation/detail/shuttle.h"
#include "i4sim/simulation/detail/stall_detector.h"
#include "i4sim/simulation/detail/traffic.h"

#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace i4sim::detail {
using kinetra::StateReader;
using kinetra::StateWriter;

namespace {

/// Throws unless `count`, read from a state, is `expected`: a state of another blueprint.
void check_count(std::size_t count, std::size_t expected, const char *what) {
    if (count != expected)
        throw std::runtime_error(std::string("i4sim state: ") + what + " count " + std::to_string(count) +
                                 " does not fit the blueprint's " + std::to_string(expected));
}
/// The largest queue a blueprint allows (load_blueprint's limit).
constexpr std::size_t most_queue = 100000;

/// `index`, checked to name one of `count` things.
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

void store_mover(StateWriter &out, const Mover &m) {
    out.line("mover") << m.previous_position << m.parking << m.destination << m.lifecycle << m.goal_source
                      << m.operator_held << m.product << m.idle_ticks << m.transport_ticks << m.interactions
                      << m.collision_ticks << m.distance << m.detour << m.contacting;
    kinetra::store_state(out, m.body);
    m.route.store_state(out);
    // Of the steering forces only the acceleration carries into a later tick (MoveMovers reads
    // it); the rest is a diagnosis each steering solve refills for the forces view and the aids.
    out.line("forces") << m.forces.acceleration;
    store_coordination(out, m.coordination);
}
void restore_mover(StateReader &in, Mover &m) {
    in.line("mover") >> m.previous_position >> m.parking >> m.destination;
    m.lifecycle = in.choice(MoverLifecycle::unreachable);
    m.goal_source = in.choice(GoalKind::making_way);
    in >> m.operator_held >> m.product >> m.idle_ticks >> m.transport_ticks >> m.interactions >>
        m.collision_ticks >> m.distance >> m.detour >> m.contacting;
    // The shape, the motion and the extents come from the blueprint, as built.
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

} // namespace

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
void restore_fleet(StateReader &in, Fleet &fleet, std::size_t zones) {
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
            if (c.zone != passing_control)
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

void FloorPlan::store_state(StateWriter &out) const {
    grid_.store_state(out);
}
void FloorPlan::restore_state(StateReader &in) {
    grid_.restore_state(in);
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
    {
        // The engine as the standard library writes it: its numbers, in order. How many differs
        // between libraries (libstdc++ adds the position to the 624 words, libc++ does not), so
        // the list keeps its count; a snapshot restores with the library that wrote it.
        std::ostringstream text;
        text << random_;
        std::istringstream numbers(text.str());
        std::vector<std::uint64_t> words;
        for (std::uint64_t number; numbers >> number;)
            words.push_back(number);
        out.list("random", words);
    }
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
    {
        std::ostringstream text;
        // std::mt19937's state as the standard library wrote it.
        for (const auto word : in.list<std::uint64_t>("random", 1000))
            text << word << ' ';
        std::istringstream numbers(text.str());
        numbers >> random_;
        if (!numbers)
            throw std::runtime_error("i4sim state: an invalid random engine");
    }
    check_count(in.count("producers"), producers_.size(), "producer");
    for (auto &p : producers_) {
        in.line("producer") >> p.blocked >> p.product >> p.remaining >> p.interactions >>
            p.processing_ticks >> p.idle_ticks;
        // At most the blueprint files' largest queue.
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
}
void StallDetector::restore_state(StateReader &in) {
    detector_.restore_state(in);
}

void MakeWay::store_state(StateWriter &out) const {
    lifecycle_.store_state(out);
    out.line("make_way_ended") << ended_.size();
    for (const auto &ended : ended_)
        out << ended;
}
void MakeWay::restore_state(StateReader &in) {
    lifecycle_.restore_state(in);
    ended_.resize(in.count("make_way_ended"));
    for (auto &ended : ended_)
        in >> ended;
    in.end_line();
}

void RightOfWayAdapter::store_state(StateWriter &out) const {
    right_of_way_.store_state(out);
    out.line("right_of_way_stepped") << stepped_;
}
void RightOfWayAdapter::restore_state(StateReader &in) {
    right_of_way_.restore_state(in);
    in.line("right_of_way_stepped") >> stepped_;
}

void ContactResolver::store_state(StateWriter &out) const {
    tracker_.store_state(out);
    out.line("contacts") << contact_ticks_ << border_contact_ticks_ << collisions_;
}
void ContactResolver::restore_state(StateReader &in) {
    tracker_.restore_state(in);
    in.line("contacts") >> contact_ticks_ >> border_contact_ticks_ >> collisions_;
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

namespace {
template <class Pipeline> void store_switches(StateWriter &out, const char *tag, const Pipeline &pipeline) {
    out.line(tag);
    for (std::size_t i = 0; i < Pipeline::size; ++i)
        out << pipeline.enabled(i);
}
template <class Pipeline> void restore_switches(StateReader &in, const char *tag, Pipeline &pipeline) {
    in.line(tag);
    for (std::size_t i = 0; i < Pipeline::size; ++i)
        if (in.value<bool>())
            pipeline.enable(i);
        else
            pipeline.disable(i);
    in.end_line();
}
} // namespace

void MoveMovers::store_state(StateWriter &out) const {
    store_switches(out, "mover_steps", steps_);
    steps_.system<mover_step::steering>().store_state(out);
    steps_.system<mover_step::safety_stop>().store_state(out);
}
void MoveMovers::restore_state(StateReader &in) {
    restore_switches(in, "mover_steps", steps_);
    steps_.system<mover_step::steering>().restore_state(in);
    steps_.system<mover_step::safety_stop>().restore_state(in);
}

void MotionStep::store_state(StateWriter &out) const {
    store_switches(out, "motion_systems", pipeline_);
    pipeline_.system<motion_system::right_of_way>().store_state(out);
    pipeline_.system<motion_system::movers>().store_state(out);
    pipeline_.system<motion_system::contacts>().store_state(out);
}
void MotionStep::restore_state(StateReader &in) {
    restore_switches(in, "motion_systems", pipeline_);
    pipeline_.system<motion_system::right_of_way>().restore_state(in);
    pipeline_.system<motion_system::movers>().restore_state(in);
    pipeline_.system<motion_system::contacts>().restore_state(in);
}

} // namespace i4sim::detail
