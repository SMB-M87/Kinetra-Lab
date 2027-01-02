#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/detail/mover_steering.h"
#include "i4sim/simulation/detail/parking.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/detail/wait_graph.h"
#include "i4sim/simulation/flow_metrics.h"
#include "i4sim/simulation/run_report.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <utility>

namespace i4sim {
using namespace kinetra;
using namespace detail;
bool Simulation::stalled(std::size_t index) const {
    const auto &m = fleet_.movers.at(index);
    return fleet_.progress[index].no_progress >= step_.stall && !m.coordination.corridor_retreating &&
           !m.coordination.corridor_waiting && !m.coordination.passing;
}
Simulation::Simulation(Blueprint b, std::uint32_t seed) : Simulation(std::move(b), seed, Purpose::run) {
}
Simulation::Simulation(Blueprint b, std::uint32_t seed, Purpose purpose)
    : blueprint_(std::move(b)), floor_(blueprint_), traffic_(floor_), production_(blueprint_, seed),
      stalls_(blueprint_.movers.size()),
      waiting_(kinetra::ProgressWindowSettings{FlowLimits{}.waiting_window,
                                               FlowLimits{}.waiting_distance * blueprint_.length_scale}),
      seed_(seed) {
    log_.stop();
    step_ = per_tick_settings(motion_, blueprint_.length_scale);
    for (const auto &definition : blueprint_.movers) {
        Mover m;
        m.definition = definition;
        m.body.shape = Shape::box;
        m.body.motion = Motion::controlled;
        m.body.half_extents = mover_spec(definition.model).dimension * blueprint_.length_scale / 2;
        fleet_.max_half.x = std::max(fleet_.max_half.x, m.body.half_extents.x);
        fleet_.max_half.y = std::max(fleet_.max_half.y, m.body.half_extents.y);
        m.body.position = definition.position + m.body.half_extents;
        m.parking = m.destination = m.previous_position = m.body.position;
        if (floor_.grid().blocked(floor_.grid().cell(m.parking)))
            throw std::runtime_error("Mover starts in a forbidden cell: " + definition.id);
        fleet_.movers.push_back(m);
    }
    fleet_.progress.resize(fleet_.movers.size());
    waiting_track_count_ = fleet_.movers.size();
    waiting_tracks_.resize(waiting_track_count_);
    std::iota(waiting_tracks_.begin(), waiting_tracks_.end(), std::size_t{0});
    traffic_.configure(floor_, step_);
    std::map<int, std::vector<Vec2>> goals;
    for (const auto &p : blueprint_.producers) {
        const Vec2 goal = floor_.processing_goal(p.processing_position);
        goals[floor_.area(goal)].push_back(goal);
    }
    for (std::size_t i = 0; i < fleet_.movers.size(); ++i) {
        const auto near = goals.find(floor_.area(fleet_.movers[i].body.position));
        fleet_.enclosed.push_back(purpose == Purpose::run && !goals.empty() &&
                                  (near == goals.end() || enclosed(floor_, fleet_, i, near->second)));
    }
    floor_.update_heatmap(fleet_.movers, motion_.heatmap, route_ties(step_.settings));
}
Simulation::MoverWait Simulation::waiting(std::size_t index) const {
    if (index >= waiting_tracks_.size() || waiting_tracks_[index] >= waiting_.agents())
        return {};
    const auto track = waiting_tracks_[index];
    const double window = waiting_.settings().window;
    return {double(waiting_.current_waiting_windows(track)) * window,
            double(waiting_.waiting_windows(track)) * window};
}
Simulation::FleetTotals Simulation::fleet_totals() const {
    FleetTotals totals{.distance = departed_distance_,
                       .seconds = double(fleet_.movers.size()) * time() + fleet_seconds_offset_};
    auto departed_windows = waiting_.total_waiting_windows();
    for (std::size_t i = 0; i < fleet_.movers.size(); ++i) {
        totals.distance += fleet_.movers[i].distance;
        totals.waiting += waiting(i).total;
        if (waiting_tracks_[i] < waiting_.agents())
            departed_windows -= waiting_.waiting_windows(waiting_tracks_[i]);
    }
    totals.waiting += double(departed_windows) * waiting_.settings().window;
    return totals;
}
kinetra::WaitForGraph Simulation::wait_graph() const {
    return detail::wait_graph(fleet_, traffic_, passing_, motion_step_, step_,
                              planning_.plans().empty() ? nullptr : &planning_);
}
double Simulation::time() const {
    return time_at(ticks_);
}
double Simulation::time_at(std::uint64_t tick) const {
    std::uint64_t from = 0;
    double time = 0;
    for (const auto &change : step_changes_) {
        if (tick <= change.ticks)
            return time + double(tick - from) / change.steps_before;
        from = change.ticks;
        time = change.time;
    }
    return time + double(tick - from) / motion_.steps_per_second;
}
double Simulation::shown_time() const {
    const std::uint64_t from = step_changes_.empty() ? 0 : step_changes_.back().ticks;
    if (from > 0 && ticks_ == from)
        return time();
    const double since = step_changes_.empty() ? 0 : step_changes_.back().time;
    return since + (double(ticks_ - from) - 1 + interpolation()) / motion_.steps_per_second;
}
std::uint64_t Simulation::finishing_tick() const {
    if (!std::isfinite(blueprint_.time_cap))
        return std::numeric_limits<std::uint64_t>::max();
    const std::uint64_t from = step_changes_.empty() ? 0 : step_changes_.back().ticks;
    const double since = step_changes_.empty() ? 0 : step_changes_.back().time;
    const double remaining = (blueprint_.time_cap - since) * motion_.steps_per_second;
    if (remaining <= 0)
        return from;
    const double steps = std::ceil(remaining - 1e-9 * std::max(1.0, remaining));
    if (steps >= double(std::numeric_limits<std::uint64_t>::max() - from))
        return std::numeric_limits<std::uint64_t>::max();
    return from + std::uint64_t(steps);
}
void Simulation::configure_motion(MotionSettings settings) {
    settings = with_profile_defaults(settings);
    if (int(settings.profile) < int(SteeringProfile::original) ||
        int(settings.profile) > int(SteeringProfile::reciprocal) || !std::isfinite(settings.speed) ||
        settings.speed <= 0 || !std::isfinite(settings.acceleration_limit) ||
        settings.acceleration_limit <= 0 || !std::isfinite(settings.horizon) || settings.horizon <= 0 ||
        settings.steps_per_second < fewest_steps_per_second ||
        settings.steps_per_second > most_steps_per_second ||
        horizon_steps(settings) > float(longest_horizon_steps))
        throw std::invalid_argument("Invalid motion settings");
    const auto step = per_tick_settings(settings, blueprint_.length_scale);
    if (!(step.speed > 0) || !(step.acceleration_limit > 0) || !std::isfinite(step.speed) ||
        !std::isfinite(step.acceleration_limit))
        throw std::invalid_argument("Invalid motion settings");
    if (plans_drive(settings) && !can_drive_by_plans(settings))
        throw std::invalid_argument("Reservations need the wait-for graph and guaranteed avoidance");
    if (!settings.planning.reservations &&
        settings.planning.reservation_mutation != ReservationMutation::none)
        throw std::invalid_argument("A fault in the reservations needs reservations");
    const MotionSettings &in_force = step.settings;
    const MotionSettings was_in_force = step_.settings;
    const bool heatmap_changes =
        settings.heatmap != motion_.heatmap || route_ties(in_force) != route_ties(was_in_force);
    const bool routes_change = heatmap_changes || settings.path_planning != motion_.path_planning;
    const bool passing_ends =
        PredictivePassing::enabled(was_in_force) && !PredictivePassing::enabled(in_force);
    const auto right_of_way_runs = [](const MotionSettings &motion) {
        return motion.right_of_way && supports_right_of_way(motion.profile);
    };
    const bool right_of_way_ends = right_of_way_runs(was_in_force) && !right_of_way_runs(in_force);
    const bool parking_ends = was_in_force.planning.demand_parking && !in_force.planning.demand_parking;
    traffic_.configure(floor_, step);
    for (auto &m : fleet_.movers) {
        auto &coordination = m.coordination;
        if (!in_force.junction_traffic)
            coordination.junction_waiting = false;
        if (!in_force.corridor_traffic)
            coordination.corridor_waiting = coordination.corridor_retreating = false;
        if (!coordination.junction_waiting && !coordination.corridor_waiting)
            coordination.exit_waiting = false;
    }
    fleet_.stops.clear();
    if (in_force.planning.reservations != was_in_force.planning.reservations ||
        in_force.planning.reservation_mutation != was_in_force.planning.reservation_mutation ||
        in_force.planning.demand_parking != was_in_force.planning.demand_parking ||
        settings.speed != motion_.speed || settings.acceleration_limit != motion_.acceleration_limit ||
        settings.steps_per_second != motion_.steps_per_second) {
        planning_ = {};
        for (auto &control : fleet_.controls)
            if (control && control->zone == plan_control)
                control.reset();
    }
    if (settings.steps_per_second != motion_.steps_per_second) {
        if (ticks_ > (step_changes_.empty() ? 0 : step_changes_.back().ticks))
            step_changes_.push_back({ticks_, time(), motion_.steps_per_second});
        const float ratio = float(double(motion_.steps_per_second) / settings.steps_per_second);
        for (auto &m : fleet_.movers) {
            m.body.velocity = m.body.velocity * ratio;
            m.body.acceleration = m.body.acceleration * (ratio * ratio);
        }
        settle_previous_positions();
    }
    motion_ = settings;
    step_ = step;
    if (heatmap_changes)
        floor_.update_heatmap(fleet_.movers, motion_.heatmap, route_ties(step_.settings));
    if (passing_ends)
        passing_.disable(floor_, fleet_, step_, ticks_, log_);
    if (!step_.settings.planning.wait_for_graph) {
        auto goals_now = goals();
        make_way_.forget_waits(goals_now);
    }
    for (std::size_t i = 0; i < fleet_.movers.size(); ++i)
        if (const auto left = fleet_.left_goal(i)) {
            auto &m = fleet_.movers[i];
            if (m.product ? step_.settings.planning.wait_for_graph : plans_drive(step_.settings))
                continue;
            goals().resume(m, *left);
            m.goal_source = m.product ? GoalKind::automatic : GoalKind::manual;
        }
    if (motion_.planning.assignment == WorkAssignment::nearest)
        production_.forget_matching();
    if (parking_ends) {
        auto goals_now = goals();
        return_to_start_places(goals_now);
    }
    if (right_of_way_ends)
        motion_step_.end_right_of_way(fleet_, ticks_, log_);
    for (auto &m : fleet_.movers) {
        m.body.velocity = limited(m.body.velocity, step_.speed);
        if (!settings.parking_traffic && m.goal_source == GoalKind::parking_staging)
            goals().set(m, m.parking);
        else if (m.moving() && m.goal_source != GoalKind::making_way &&
                 (routes_change || (m.detour && !in_force.route_recovery))) {
            const auto goal = m.goal_source;
            goals().resume(m, m.destination);
            m.goal_source = goal;
        }
    }
}
void Simulation::single_step() {
    if (state_ != RunState::paused)
        return;
    state_ = RunState::running;
    tick();
    if (state_ == RunState::running)
        state_ = RunState::paused;
}
void Simulation::run() {
    if (state_ == RunState::paused)
        state_ = RunState::running;
}
void Simulation::pause() {
    if (state_ == RunState::running)
        state_ = RunState::paused;
}
void Simulation::updates_per_second(unsigned rate) {
    if (rate < 1 || rate > most_updates_per_second)
        throw std::invalid_argument("UPS must be in 1.." + std::to_string(most_updates_per_second));
    ups_ = rate;
    run_.rate(rate);
    settle_previous_positions();
}
void Simulation::settle_previous_positions() {
    for (auto &m : fleet_.movers)
        m.previous_position = m.body.position;
}
void Simulation::advance(double elapsed, std::uint64_t tick_limit) {
    advance(elapsed, running() ? kinetra::RunMode::running : kinetra::RunMode::paused, 1, tick_limit);
}
void Simulation::advance(double elapsed, kinetra::RunMode mode, double speed, std::uint64_t tick_limit) {
    if (!std::isfinite(elapsed) || elapsed < 0)
        throw std::invalid_argument("Invalid elapsed time");
    if (!(speed > 0 && speed <= 1))
        throw std::invalid_argument("Speed must be in (0, 1]");
    const bool allowed = mode == kinetra::RunMode::single_tick ? state_ == RunState::paused
                         : mode == kinetra::RunMode::running   ? running()
                                                               : true;
    if (!allowed)
        mode = kinetra::RunMode::paused;
    const double rate = double(ups_) * speed;
    if (run_.rate() != rate) {
        run_.rate(rate);
        settle_previous_positions();
    }
    const auto count = run_.advance(elapsed, tick_limit, mode);
    if (run_.resumed())
        settle_previous_positions();
    if (mode == kinetra::RunMode::single_tick)
        single_step();
    else
        for (std::uint64_t i = 0; i < count && running(); ++i)
            tick();
    motion_step_.refill_steering(fleet_.movers);
}
std::uint64_t Simulation::add_product(ProductKind kind) {
    return production_.add_product(kind, fleet_.movers.size(), ticks_);
}
GoalResult Simulation::move_to(std::size_t index, Vec2 target) {
    const auto result = send_manual(index, target);
    if (result)
        shuttle_.leave(index);
    return result;
}
GoalResult Simulation::shuttle(std::size_t index, Vec2 target) {
    const auto start = fleet_.movers.at(index).body.position;
    const auto result = send_manual(index, target);
    if (result)
        shuttle_.join(index, start, fleet_.movers[index].destination);
    return result;
}
void Simulation::turn_shuttle() {
    for (const auto &leg : shuttle_.update(goals(), steps_in(shuttle_pause_seconds, motion_)))
        if (!send_manual(leg.mover, leg.destination))
            shuttle_.leave(leg.mover);
}
GoalResult Simulation::send_manual(std::size_t index, Vec2 target) {
    auto &m = fleet_.movers.at(index);
    const auto &grid = floor_.grid();
    if (m.operator_held)
        return {GoalRejection::held};
    if (m.product)
        return {GoalRejection::carrying};
    const int cell = grid.cell(target);
    if (grid.blocked(cell))
        return {GoalRejection::blocked};
    if (floor_.closed_cell(cell))
        return {GoalRejection::aisle_closed};
    const auto goal = resting_place(floor_, step_, m.body, target);
    if (!goal)
        return {GoalRejection::no_room};
    if (grid.path(m.body.position, *goal, m.body.half_extents, route_ties(step_.settings)).empty())
        return {GoalRejection::unreachable};
    if (floor_.closed_cell(grid.cell(*goal)))
        return {GoalRejection::aisle_closed};
    const Vec2 home = trip_end(floor_, step_, m.body, m.parking);
    const bool parks = home != m.parking && distance(*goal, home) <= step_.same_point(*goal, home);
    goals().set(m, parks ? m.parking : *goal);
    m.goal_source = GoalKind::manual;
    return {};
}
void Simulation::tick() {
    if (!running())
        return;
    if (ticks_ >= finishing_tick()) {
        state_ = RunState::finished;
        return;
    }
    apply_scheduled();
    ++ticks_;
    for (auto &m : fleet_.movers)
        m.previous_position = m.body.position;
    if (workload_ && (ticks_ - 1) % step_.generation == 0)
        production_.generate(fleet_.movers.size(), ticks_);
    if ((ticks_ - 1) % step_.heatmap_period == 0)
        floor_.update_heatmap(fleet_.movers, motion_.heatmap, route_ties(step_.settings));
    auto goals_now = goals();
    if (step_.settings.planning.demand_parking)
        leave_shut_parking(goals_now, production_, shuttle_);
    goals_now.coordinate_parking();
    if (plans_drive(step_.settings)) {
        planning_.update(floor_, fleet_, step_, time_at(ticks_ - 1));
        planning_.steer(goals_now);
    }
    motion_step_.run(goals_now, production_, plans_drive(step_.settings) ? &planning_ : nullptr);
    production_.update(goals_now);
    turn_shuttle();
    stalls_.observe(fleet_, step_, ticks_, log_);
    floor_.count_presence(fleet_.movers);
    if (step_.settings.planning.wait_for_graph)
        make_way_.observe(goals_now, wait_graph(), production_.products());
    make_way_.update(goals_now, production_.products(), shuttle_, stalls_);
    const float final_approach = FlowLimits{}.arrival_distance * blueprint_.length_scale;
    waiting_samples_.resize(waiting_track_count_);
    for (std::size_t i = 0; i < fleet_.movers.size(); ++i) {
        const auto &mover = fleet_.movers[i];
        waiting_samples_[waiting_tracks_[i]] = {mover.body.position, mover.destination,
                                                mover.moving() && !mover.operator_held &&
                                                    distance(mover.body.position, mover.destination) >
                                                        final_approach};
    }
    waiting_.observe(waiting_samples_, time());
    if (ticks_ >= finishing_tick())
        state_ = RunState::finished;
}
std::string Simulation::summary() const {
    using Json = nlohmann::json;
    const auto report = run_report(*this);
    Json data{{"blueprint", report.blueprint},
              {"ticks", report.ticks},
              {"seconds", report.seconds},
              {"stepsPerSecond", report.steps_per_second},
              {"finished", report.finished},
              {"completed", report.completed},
              {"contactTicks", report.contact_ticks},
              {"collisions", report.collisions},
              {"safetyStops", report.safety_stops},
              {"safetyStopTicks", report.safety_stop_ticks},
              {"waitingShare", report.waiting_share},
              {"throughput",
               {{"binSeconds", report.throughput.bin_seconds}, {"finished", report.throughput.finished}}},
              {"presence",
               {{"width", report.presence.width},
                {"height", report.presence.height},
                {"cellSize", {report.presence.cell_size.x, report.presence.cell_size.y}},
                {"ticks", report.presence.ticks}}},
              {"stallCount", report.stall_count},
              {"stalls", Json::array()},
              {"movers", Json::array()},
              {"producers", Json::array()},
              {"products", Json::array()}};
    for (const auto &stall : report.stalls) {
        Json entry{{"mover", report.movers[stall.mover].id},
                   {"started", stall.started},
                   {"ticks", stall.ticks},
                   {"startedSeconds", stall.started_seconds},
                   {"seconds", stall.seconds},
                   {"ongoing", stall.ongoing},
                   {"reason", name(stall.reason)},
                   {"position", {stall.position.x, stall.position.y}},
                   {"near", stall.near}};
        entry["blocker"] = stall.blocker && *stall.blocker < report.movers.size()
                               ? Json(report.movers[*stall.blocker].id)
                               : Json(nullptr);
        data["stalls"].push_back(std::move(entry));
    }
    if (!report.disruptions.empty())
        data["disruptions"] = Json::array();
    const auto optional_number = [](const std::optional<double> &value) {
        return value ? Json(*value) : Json(nullptr);
    };
    for (const auto &recovery : report.disruptions)
        data["disruptions"].push_back({{"kind", name(recovery.start.disruption.kind)},
                                       {"target", recovery.target},
                                       {"tick", recovery.start.tick},
                                       {"seconds", recovery.start_seconds},
                                       {"endedSeconds", optional_number(recovery.ended_seconds)},
                                       {"delayed", recovery.start.delayed},
                                       {"windowSeconds", recovery.window_seconds},
                                       {"beforePerMinute", optional_number(recovery.before_per_minute)},
                                       {"nowPerMinute", optional_number(recovery.now_per_minute)},
                                       {"backAfterSeconds", optional_number(recovery.back_after)},
                                       {"leadSeconds", optional_number(recovery.lead_seconds)},
                                       {"usualLeadSeconds", optional_number(recovery.usual_lead_seconds)}});
    for (std::size_t i = 0; i < fleet_.movers.size(); ++i) {
        const auto &m = fleet_.movers[i];
        data["movers"].push_back({{"id", m.definition.id},
                                  {"distance", m.distance},
                                  {"idleTicks", m.idle_ticks},
                                  {"transportTicks", m.transport_ticks},
                                  {"interactions", m.interactions},
                                  {"blocked", m.operator_held},
                                  {"waitingSeconds", report.movers[i].waiting_seconds},
                                  {"contactTicks", report.movers[i].contact_ticks}});
    }
    for (const auto &p : production_.producers())
        data["producers"].push_back({{"id", p.definition.id},
                                     {"interactions", p.interactions},
                                     {"processingTicks", p.processing_ticks},
                                     {"idleTicks", p.idle_ticks},
                                     {"queue", p.queue},
                                     {"blocked", p.blocked}});
    auto record = [&](const Product &p) {
        data["products"].push_back(
            {{"id", p.id},
             {"kind", p.kind == ProductKind::trimmer ? "Trimmer" : "TrimmerPersonalized"},
             {"step", p.step},
             {"state", int(p.state)},
             {"created", p.created},
             {"finished", p.finished},
             {"transportTicks", p.transport_ticks},
             {"processingTicks", p.processing_ticks},
             {"distance", p.distance}});
    };
    for (const auto &p : production_.completed_products())
        record(p);
    for (const auto &p : production_.products())
        record(p);
    return data.dump(2) + '\n';
}
Simulation::Simulation(const Simulation &other) = default;
Simulation &Simulation::operator=(const Simulation &other) = default;
Simulation::Simulation(Simulation &&other) noexcept = default;
Simulation &Simulation::operator=(Simulation &&other) noexcept = default;
Simulation::~Simulation() = default;
const Blueprint &Simulation::blueprint() const {
    return blueprint_;
}
std::uint64_t Simulation::ticks() const {
    return ticks_;
}
const MotionSettings &Simulation::motion_settings() const {
    return motion_;
}
std::uint32_t Simulation::seed() const {
    return seed_;
}
bool Simulation::system_on(std::size_t index) const {
    return motion_step_.system_on(index);
}
void Simulation::switch_system(std::size_t index, bool on) {
    if (on == motion_step_.system_on(index))
        return;
    motion_step_.switch_system(index, on);
    if (on)
        return;
    if (index == motion_system::right_of_way)
        motion_step_.end_right_of_way(fleet_, ticks_, log_);
    if (index == motion_system::contacts)
        for (auto &m : fleet_.movers)
            m.contacting = false;
}
std::vector<std::string_view> Simulation::systems_off() const {
    return motion_step_.systems_off();
}
void Simulation::record_events(bool enabled) {
    if (enabled)
        log_.start();
    else
        log_.stop();
}
void Simulation::keep_steering(bool keep) {
    motion_step_.keep_steering(keep);
}
void Simulation::diagnose_forces(bool enabled) {
    motion_step_.diagnose_forces(enabled);
}
void Simulation::record_aids(kinetra::AidedBodies movers, std::optional<std::size_t> selected) {
    motion_step_.record_aids(movers, selected);
}
double Simulation::interpolation() const {
    return running() ? run_.interpolation() : 1.0;
}
RunState Simulation::state() const {
    return state_;
}
bool Simulation::running() const {
    return state_ == RunState::running;
}
bool Simulation::workload() const {
    return workload_;
}
void Simulation::set_workload(bool enabled) {
    workload_ = enabled;
}
unsigned Simulation::updates_per_second() const {
    return ups_;
}
}
