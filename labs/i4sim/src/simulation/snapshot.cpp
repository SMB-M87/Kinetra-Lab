#include "i4sim/simulation/snapshot.h"
#include "i4sim/simulation/detail/parking.h"
#include "i4sim/simulation/simulation.h"
#include "state.h"

#include <kinetra/simulation/fingerprint.h>
#include <kinetra/simulation/snapshot.h>
#include <kinetra/simulation/state_text.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <limits>
#include <ostream>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace i4sim {
using namespace detail;

namespace {

constexpr std::string_view state_heading = "i4sim-state 11", changed_state_heading = "i4sim-state 12",
                           planning_state_heading = "i4sim-state 13",
                           reservations_state_heading = "i4sim-state 14",
                           parking_state_heading = "i4sim-state 15",
                           left_goals_state_heading = "i4sim-state 16";

enum class LeftGoals { reservations, reservations_with_parking, graph, graph_with_parking };

LeftGoals left_goals_of(const MotionSettings &motion) {
    const bool parks = motion.planning.demand_parking;
    if (plans_drive(motion))
        return parks ? LeftGoals::reservations_with_parking : LeftGoals::reservations;
    return parks ? LeftGoals::graph_with_parking : LeftGoals::graph;
}

bool plans(const MotionSettings &motion) {
    return motion.planning.wait_for_graph || motion.planning.detour_clearance ||
           motion.planning.assignment != WorkAssignment::nearest || motion.planning.demand_parking;
}

std::string gone_combination(const MotionSettings &motion) {
    const auto in_force = settings_in_force(motion);
    const struct {
        std::string_view name;
        bool chosen, works;
    } switches[]{
        {"reservations", motion.planning.reservations, in_force.planning.reservations},
        {"the wait-for graph", motion.planning.wait_for_graph, in_force.planning.wait_for_graph},
        {"detour clearance", motion.planning.detour_clearance, in_force.planning.detour_clearance},
        {"parking by demand", motion.planning.demand_parking, in_force.planning.demand_parking},
        {"route ties by travel", motion.numerics.route_ties_by_travel,
         in_force.numerics.route_ties_by_travel},
    };
    const auto gone =
        std::ranges::find_if(switches, [](const auto &one) { return one.chosen && !one.works; });
    if (gone == std::ranges::end(switches))
        return "";
    return std::string(gone->name) +
           (motion.profile == SteeringProfile::original ? " under ORIGINAL" : " with PATH PLANNING off");
}

constexpr std::size_t most_units = 10000, most_waiting_tracks = std::size_t{1} << 20;

std::string name_of_gone(kinetra::StateReader &in) {
    auto name = in.text("gone");
    if (name.empty())
        throw std::runtime_error("i4sim state: a disruption of a piece without a name");
    return name;
}
bool piece_is_gone(const Disruption &disruption) {
    return disruption.kind != DisruptionKind::rush_order && disruption.target == no_target;
}

void write_blueprint(kinetra::StateWriter &out, const Blueprint &blueprint) {
    out.text("name", blueprint.name);
    out.line("time_cap") << blueprint.time_cap;
    out.line("floor") << blueprint.dimension << blueprint.cell_size << blueprint.origin
                      << blueprint.mover_max_extent << blueprint.length_scale << blueprint.producer_max_queue;
    out.count("movers", blueprint.movers.size());
    for (const auto &mover : blueprint.movers) {
        out.line("mover") << mover.model << mover.position;
        out.text("id", mover.id);
    }
    out.count("producers", blueprint.producers.size());
    for (const auto &producer : blueprint.producers) {
        out.line("producer") << producer.model << producer.position << producer.processing_position
                             << producer.rectangular;
        out.text("id", producer.id);
    }
    out.count("zones", blueprint.zones.size());
    for (const auto &zone : blueprint.zones) {
        out.line("zone") << zone.position << zone.dimension;
        out.text("id", zone.id);
    }
}

Blueprint read_blueprint(kinetra::StateReader &in) {
    Blueprint blueprint;
    blueprint.name = in.text("name");
    in.line("time_cap") >> blueprint.time_cap;
    in.line("floor") >> blueprint.dimension >> blueprint.cell_size >> blueprint.origin >>
        blueprint.mover_max_extent >> blueprint.length_scale >> blueprint.producer_max_queue;
    blueprint.movers.resize(in.count("movers", most_units));
    for (auto &mover : blueprint.movers) {
        mover.model = in.line("mover").choice(Model::manuel);
        in >> mover.position;
        mover.id = in.text("id");
    }
    blueprint.producers.resize(in.count("producers", most_units));
    for (auto &producer : blueprint.producers) {
        producer.model = in.line("producer").choice(Model::manuel);
        in >> producer.position >> producer.processing_position >> producer.rectangular;
        producer.id = in.text("id");
    }
    blueprint.zones.resize(in.count("zones", most_units));
    for (auto &zone : blueprint.zones) {
        in.line("zone") >> zone.position >> zone.dimension;
        zone.id = in.text("id");
    }
    return blueprint;
}

void write_motion(kinetra::StateWriter &out, const MotionSettings &motion) {
    out.line("motion") << motion.profile << motion.path_planning << bool(motion.heatmap)
                       << motion.route_recovery << bool(motion.parking_traffic) << motion.junction_traffic
                       << motion.corridor_traffic << motion.predictive_passing << motion.speed
                       << motion.acceleration_limit << motion.horizon << motion.steps_per_second
                       << bool(motion.make_way) << bool(motion.departure_check) << motion.right_of_way
                       << motion.geometry.exact_predicates << motion.geometry.guaranteed_avoidance
                       << motion.geometry.guarantee_mutation << motion.numerics.route_ties_by_travel;
}

template <typename Value> void take(ProfileChoice<Value> &choice, Value stored) {
    if (stored != Value(choice))
        choice = stored;
}

MotionSettings read_motion(kinetra::StateReader &in) {
    MotionSettings motion;
    bool heatmap{}, parking_traffic{}, make_way{}, departure_check{};
    in.line("motion") >> motion.profile >> motion.path_planning >> heatmap >> motion.route_recovery >>
        parking_traffic >> motion.junction_traffic >> motion.corridor_traffic >> motion.predictive_passing >>
        motion.speed >> motion.acceleration_limit >> motion.horizon >> motion.steps_per_second >> make_way >>
        departure_check >> motion.right_of_way >> motion.geometry.exact_predicates >>
        motion.geometry.guaranteed_avoidance;
    motion.geometry.guarantee_mutation = in.choice(kinetra::GuaranteeMutation::minimax_relaxation);
    in >> motion.numerics.route_ties_by_travel;
    in.end_line();
    motion = with_profile_defaults(motion);
    take(motion.heatmap, heatmap);
    take(motion.parking_traffic, parking_traffic);
    take(motion.make_way, make_way);
    take(motion.departure_check, departure_check);
    motion.planning.wait_for_graph = motion.planning.detour_clearance = motion.planning.reservations =
        motion.planning.demand_parking = false;
    return motion;
}

void restore_parking(Fleet &fleet, const Fleet &built) {
    std::vector<Vec2> places;
    for (const auto &mover : fleet.movers)
        places.push_back(mover.parking);
    for (std::size_t i = 0; i < places.size(); ++i)
        fleet.movers[i].parking = built.movers[i].parking;
    if (!hand_over_parking(fleet, places))
        throw std::runtime_error("i4sim state: the movers do not share out the floor's parking places");
}

}

std::uint64_t Simulation::fingerprint() const {
    kinetra::Fingerprint hash;
    hash.add(int(state_));
    hash.add(ticks_);
    hash.add(workload_);
    hash.add(seed_);
    hash.add(time());
    for (const auto &mover : fleet_.movers) {
        hash.add(mover.body.position);
        hash.add(mover.body.velocity);
        hash.add(mover.destination);
        hash.add(int(mover.lifecycle));
        hash.add(int(mover.goal_source));
        hash.add(mover.operator_held);
        hash.add(mover.product.value_or(std::numeric_limits<std::uint64_t>::max()));
        hash.add(mover.distance);
    }
    for (const auto &product : production_.products()) {
        hash.add(product.id);
        hash.add(int(product.state));
        hash.add(product.step);
    }
    hash.add(production_.completed());
    if (!disruptions_.empty() || !scheduled_.empty()) {
        for (const auto &applied : disruptions_) {
            hash.add(int(applied.disruption.kind));
            hash.add(applied.disruption.target);
            hash.add(applied.disruption.active);
            hash.add(applied.tick);
        }
        for (const auto &producer : production_.producers())
            hash.add(producer.blocked);
        hash.add(next_scheduled_);
    }
    for (const auto &change : floor_changes_) {
        hash.add(change.tick);
        hash.add(change.added);
        hash.add(change.moved);
        hash.add(change.removed);
    }
    if (step_.settings.planning.demand_parking)
        for (const auto &mover : fleet_.movers)
            hash.add(mover.parking);
    for (std::size_t i = 0; i < fleet_.movers.size(); ++i)
        if (const auto left = fleet_.left_goal(i))
            hash.add(*left);
    if (plans_drive(step_.settings))
        for (const auto &plan : planning_.plans()) {
            hash.add(plan.moving);
            hash.add(plan.planned);
            hash.add(plan.blocked);
            hash.add(plan.destination);
            hash.add(plan.tried);
            for (const auto &segment : plan.claimed) {
                hash.add(segment.to);
                hash.add(segment.end);
            }
        }
    return hash.value();
}

void Simulation::store(std::ostream &out) const {
    const auto motion = settings_in_force(motion_);
    const bool parks = motion.planning.demand_parking;
    const bool leaves = fleet_.any_left_goal();
    out << (leaves                   ? left_goals_state_heading
            : parks                  ? parking_state_heading
            : plans_drive(motion)    ? reservations_state_heading
            : plans(motion)          ? planning_state_heading
            : floor_changes_.empty() ? state_heading
                                     : changed_state_heading)
        << '\n';
    kinetra::StateWriter state(out);
    state.line("seed") << seed_;
    write_blueprint(state, blueprint_);
    write_motion(state, motion);
    if (plans(motion))
        state.line("planning") << motion.planning.wait_for_graph << motion.planning.detour_clearance
                               << WorkAssignment(motion.planning.assignment);
    if (leaves)
        state << left_goals_of(motion);
    else if (parks)
        state << motion.planning.reservations;
    if (plans_drive(motion))
        state << motion.planning.reservation_mutation;
    state.line("run") << state_ << workload_ << ups_ << ticks_ << step_changes_.size();
    for (const auto &change : step_changes_)
        state.line("step_change") << change.ticks << change.time << change.steps_before;
    run_.store_state(state);
    floor_.store_state(state);
    store_fleet(state, fleet_);
    traffic_.store_state(state);
    passing_.store_state(state);
    production_.store_state(state);
    motion_step_.store_state(state);
    shuttle_.store_state(state);
    stalls_.store_state(state);
    waiting_.store_state(state);
    make_way_.store_state(state);
    if (motion.planning.wait_for_graph)
        make_way_.store_waits(state, fleet_);
    if (leaves)
        store_left_goals(state, fleet_);
    if (motion.planning.assignment != WorkAssignment::nearest)
        production_.store_matching(state);
    if (plans(motion) || !floor_changes_.empty())
        store_floor_changes(state);
    state.line("disruptions") << disruptions_.size() << scheduled_.size() << next_scheduled_;
    for (const auto &applied : disruptions_) {
        state.line("applied") << applied.disruption.kind << applied.disruption.target
                              << applied.disruption.active << applied.tick << applied.delayed;
        if (!applied.gone.empty())
            state.text("gone", applied.gone);
    }
    for (const auto &entry : scheduled_)
        state.line("scheduled") << entry.disruption.kind << entry.disruption.target << entry.disruption.active
                                << entry.seconds;
    if (plans_drive(motion))
        planning_.store_state(state);
    state.line("end");
}

Simulation Simulation::restored(std::istream &in) {
    std::string heading;
    if (!std::getline(in, heading) ||
        (heading != state_heading && heading != changed_state_heading && heading != planning_state_heading &&
         heading != reservations_state_heading && heading != parking_state_heading &&
         heading != left_goals_state_heading))
        throw std::runtime_error("Not an i4sim state of version 11 to 16: '" + heading + "'");
    kinetra::StateReader state(in);
    const auto seed = state.line("seed").value<std::uint32_t>();
    auto blueprint = read_blueprint(state);
    check_blueprint(blueprint);
    Simulation simulation(std::move(blueprint), seed);
    auto &s = simulation;
    auto motion = read_motion(state);
    const bool leaves = heading == left_goals_state_heading;
    motion.planning.reservations = heading == reservations_state_heading || leaves;
    motion.planning.demand_parking = heading == parking_state_heading;
    if (heading == planning_state_heading || motion.planning.reservations || motion.planning.demand_parking) {
        state.line("planning") >> motion.planning.wait_for_graph >> motion.planning.detour_clearance;
        take(motion.planning.assignment, state.choice(WorkAssignment::together));
        if (leaves) {
            const auto left = state.choice(LeftGoals::graph_with_parking);
            motion.planning.reservations =
                left == LeftGoals::reservations || left == LeftGoals::reservations_with_parking;
            motion.planning.demand_parking =
                left == LeftGoals::reservations_with_parking || left == LeftGoals::graph_with_parking;
            if (!motion.planning.wait_for_graph)
                throw std::runtime_error("i4sim state: a mover left its goal without the wait-for graph");
        } else if (motion.planning.demand_parking)
            state >> motion.planning.reservations;
        if (motion.planning.reservations)
            motion.planning.reservation_mutation = state.choice(ReservationMutation::ignore_others);
        state.end_line();
        if (!plans(motion))
            throw std::runtime_error("i4sim state: a planning state without a planning switch");
        if (const auto gone = gone_combination(motion); !gone.empty())
            throw std::runtime_error("i4sim state: a run with " + gone + " no longer exists");
    } else
        take(motion.planning.assignment, WorkAssignment::nearest);
    try {
        s.configure_motion(motion);
    } catch (const std::invalid_argument &) {
        throw std::runtime_error("i4sim state: invalid motion settings");
    }
    state.line("run");
    s.state_ = state.choice(RunState::finished);
    state >> s.workload_ >> s.ups_ >> s.ticks_;
    if (s.ups_ < 1 || s.ups_ > most_updates_per_second)
        throw std::runtime_error("i4sim state: invalid UPS");
    const auto step_changes = state.value<std::size_t>();
    if (step_changes > s.ticks_)
        throw std::runtime_error("i4sim state: too many step changes");
    std::uint64_t last_tick = 0;
    double last_time = 0;
    for (std::size_t i = 0; i < step_changes; ++i) {
        auto &change = s.step_changes_.emplace_back();
        state.line("step_change") >> change.ticks >> change.time >> change.steps_before;
        if (change.ticks <= last_tick || change.ticks > s.ticks_ || !std::isfinite(change.time) ||
            change.time < last_time || change.steps_before < fewest_steps_per_second ||
            change.steps_before > most_steps_per_second)
            throw std::runtime_error("i4sim state: invalid step change");
        last_tick = change.ticks;
        last_time = change.time;
    }
    s.run_.rate(s.ups_);
    s.run_.restore_state(state);
    s.floor_.restore_state(state);
    const Fleet built = s.fleet_;
    restore_fleet(state, s.fleet_, s.floor_.zones().size(), plans_drive(motion));
    if (motion.planning.demand_parking)
        restore_parking(s.fleet_, built);
    s.traffic_.restore_state(state, s.fleet_.movers.size());
    s.passing_.restore_state(state);
    s.production_.restore_state(state, s.fleet_.movers.size());
    s.motion_step_.restore_state(state, s.fleet_.movers.size());
    s.shuttle_.restore_state(state, s.fleet_.movers.size());
    s.stalls_.restore_state(state, s.fleet_.movers.size());
    s.waiting_.restore_state(state);
    s.make_way_.restore_state(state, s.fleet_.movers.size());
    if (motion.planning.wait_for_graph)
        s.make_way_.restore_waits(state, s.fleet_);
    if (leaves)
        restore_left_goals(state, s.fleet_, s.floor_, plans_drive(motion));
    if (motion.planning.assignment != WorkAssignment::nearest)
        s.production_.restore_matching(state, s.fleet_.movers.size());
    if (heading != state_heading)
        s.restore_floor_changes(state);
    if (heading == changed_state_heading && s.floor_changes_.empty())
        throw std::runtime_error("i4sim state: a changed floor without a change");
    s.restore_disruptions(state);
    if (plans_drive(motion)) {
        s.planning_.restore_state(state, s.floor_, s.fleet_, s.step_,
                                  s.time_at(std::max<std::uint64_t>(s.ticks_, 1) - 1));
    }
    state.line("end");
    state.end_line();
    return simulation;
}

void Simulation::store_floor_changes(kinetra::StateWriter &state) const {
    state.line("floor_changes") << floor_changes_.size();
    for (const auto &change : floor_changes_)
        state.line("floor_change") << change.tick << change.added << change.moved << change.removed;
    if (floor_changes_.empty())
        return;
    production_.store_reach(state);
    state.line("departed") << departed_distance_ << fleet_seconds_offset_;
    state.line("waiting_tracks") << waiting_track_count_;
    for (const auto track : waiting_tracks_)
        state << track;
}

void Simulation::restore_floor_changes(kinetra::StateReader &state) {
    const auto changes = state.count("floor_changes", std::size_t{1} << 20);
    std::uint64_t previous = 0;
    for (std::size_t i = 0; i < changes; ++i) {
        auto &change = floor_changes_.emplace_back();
        state.line("floor_change") >> change.tick >> change.added >> change.moved >> change.removed;
        if (change.tick > ticks_ || change.tick < previous)
            throw std::runtime_error("i4sim state: invalid floor change tick");
        previous = change.tick;
    }
    if (changes == 0)
        return;
    production_.join_queues_with_a_mover();
    production_.restore_reach(state);
    state.line("departed") >> departed_distance_ >> fleet_seconds_offset_;
    if (!std::isfinite(departed_distance_) || !std::isfinite(fleet_seconds_offset_))
        throw std::runtime_error("i4sim state: invalid totals of departed movers");
    state.line("waiting_tracks") >> waiting_track_count_;
    std::set<std::size_t> used;
    for (auto &track : waiting_tracks_) {
        state >> track;
        if (track >= waiting_track_count_ || !used.insert(track).second)
            throw std::runtime_error("i4sim state: invalid waiting track");
    }
    if (waiting_track_count_ > most_waiting_tracks || waiting_track_count_ < waiting_.agents())
        throw std::runtime_error("i4sim state: invalid waiting track count");
}

void Simulation::restore_disruptions(kinetra::StateReader &state) {
    state.line("disruptions");
    const auto applied = state.value<std::size_t>(), scheduled = state.value<std::size_t>();
    next_scheduled_ = state.value<std::size_t>();
    if (applied > std::size_t{1} << 20 || scheduled > std::size_t{1} << 20 || next_scheduled_ > scheduled)
        throw std::runtime_error("i4sim state: invalid disruption counts");
    const auto target = [this](kinetra::StateReader &line) {
        Disruption disruption;
        disruption.kind = line.choice(DisruptionKind::rush_order);
        line >> disruption.target >> disruption.active;
        if (piece_is_gone(disruption) && !floor_changes_.empty())
            return disruption;
        const auto count = disruption.kind == DisruptionKind::mover_failure   ? fleet_.movers.size()
                           : disruption.kind == DisruptionKind::producer_stop ? production_.producers().size()
                           : disruption.kind == DisruptionKind::aisle_block
                               ? std::size_t(floor_.grid().width()) * std::size_t(floor_.grid().height())
                               : std::numeric_limits<std::size_t>::max();
        if (disruption.target >= count)
            throw std::runtime_error("i4sim state: invalid disruption target");
        if (disruption.kind == DisruptionKind::aisle_block && floor_changes_.empty() &&
            !floor_.aisle_origin(int(disruption.target)))
            throw std::runtime_error("i4sim state: invalid aisle");
        return disruption;
    };
    disruptions_.resize(applied);
    std::uint64_t previous = 0;
    for (auto &entry : disruptions_) {
        state.line("applied");
        entry.disruption = target(state);
        state >> entry.tick >> entry.delayed;
        if (entry.tick > ticks_ + 1 || entry.tick < previous)
            throw std::runtime_error("i4sim state: invalid disruption tick");
        previous = entry.tick;
        if (piece_is_gone(entry.disruption))
            entry.gone = name_of_gone(state);
    }
    scheduled_.resize(scheduled);
    for (auto &entry : scheduled_) {
        state.line("scheduled");
        entry.disruption = target(state);
        state >> entry.seconds;
        if (!std::isfinite(entry.seconds) || entry.seconds < 0 || piece_is_gone(entry.disruption))
            throw std::runtime_error("i4sim state: invalid scheduled disruption");
    }
    std::vector<int> closed;
    for (const auto &entry : disruptions_) {
        const int origin = int(entry.disruption.target);
        if (entry.disruption.kind == DisruptionKind::aisle_block && entry.disruption.active) {
            closed.push_back(origin);
        } else if (entry.disruption.kind == DisruptionKind::aisle_block) {
            std::erase(closed, origin);
        } else if (entry.disruption.kind == DisruptionKind::rush_order) {
            production_.restore_rush(entry.disruption.target);
        }
    }
    const auto exists = [this](int origin) { return floor_.aisle_origin(origin); };
    const auto can_come = [&](const ScheduledDisruption &entry) {
        return entry.disruption.kind != DisruptionKind::aisle_block || exists(int(entry.disruption.target));
    };
    if (!std::ranges::all_of(closed, exists) ||
        !std::all_of(scheduled_.begin() + std::ptrdiff_t(next_scheduled_), scheduled_.end(), can_come))
        throw std::runtime_error("i4sim state: invalid aisle");
    floor_.restore_closed(closed);
}

namespace {
std::uint32_t version_of(const Simulation &simulation) {
    return simulation.floor_changes().empty() ? snapshot_version : changed_snapshot_version;
}
}

void store_snapshot(std::ostream &out, const Simulation &simulation) {
    kinetra::write_snapshot_header(out, {std::string(snapshot_kind), version_of(simulation),
                                         simulation.ticks(), simulation.fingerprint()});
    simulation.store(out);
}

Simulation restored_snapshot(std::istream &in) {
    const auto header = kinetra::read_snapshot_header(in, snapshot_kind);
    if (header.version != snapshot_version && header.version != changed_snapshot_version)
        throw std::runtime_error("i4sim snapshot version " + std::to_string(header.version) +
                                 " is not supported, only " + std::to_string(snapshot_version) + " and " +
                                 std::to_string(changed_snapshot_version));
    auto simulation = Simulation::restored(in);
    if (header.version != version_of(simulation))
        throw std::runtime_error("i4sim snapshot version " + std::to_string(header.version) +
                                 " does not match its state");
    kinetra::check_restored(header, simulation);
    return simulation;
}

static_assert(kinetra::Snapshot<Simulation>);

}
