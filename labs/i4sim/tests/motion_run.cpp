#include "i4sim/testing/motion_run.h"
#include "i4sim/simulation/event_log_entry.h"
#include "i4sim/simulation/flow_metrics.h"
#include "i4sim/simulation/planning_metrics.h"
#include "i4sim/testing/event_counts.h"
#include "i4sim/testing/invariants.h"
#include "kinetra_lab/testing/path_measure.h"

#include <kinetra/simulation/math.h>

#include <chrono>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace i4sim::test {
void PlanOnlyRun::add(const detail::PlanCheck &check, std::span<const detail::MoverPlan> plans, double now) {
    conflicts += check.conflicts;
    for (std::size_t index = 0; index < plans.size(); ++index)
        ends_taken += plans[index].planned && plans[index].tried == now && !check.can_wait[index];
}

namespace {
constexpr float millimeters_per_meter = 1000;

class PathObserver {
  public:
    explicit PathObserver(const Simulation &simulation)
        : slowest_(0.1f * speed_per_step(simulation.motion_settings())),
          tracks_(simulation.fleet().movers.size()) {}

    void observe(const Simulation &simulation) {
        const auto &fleet = simulation.fleet();
        for (std::size_t i = 0; i < tracks_.size(); ++i) {
            const auto &mover = fleet.movers[i];
            auto &track = tracks_[i];
            const auto position = mover.body.position;
            const auto moved = (position - mover.previous_position) / millimeters_per_meter;
            if (track.on_route && !fleet.controls[i])
                measure_.tick(track.velocity, mover.body.velocity, moved, slowest_);
            track.travelled += double(kinetra::length(moved));
            if (track.leg && (!mover.moving() || mover.destination != track.goal)) {
                if (position == track.goal)
                    measure_.leg(track.travelled, double(kinetra::distance(track.start, position)) /
                                                      double(millimeters_per_meter));
                track.leg = false;
            }
            if (mover.moving() && !track.leg) {
                track.start = position;
                track.goal = mover.destination;
                track.travelled = 0;
                track.leg = true;
            }
            track.velocity = mover.body.velocity;
            track.on_route = mover.moving() && !mover.operator_held && mover.route.following();
        }
    }

    void finish(MotionRun &result) const {
        result.turning_per_meter = measure_.turning_per_length();
        result.peak_curvature = measure_.peak_curvature();
        result.path_length_ratio = measure_.path_length_ratio();
        result.measured_legs = measure_.legs();
    }

  private:
    struct Track {
        kinetra::Vec2 velocity, start, goal;
        double travelled{};
        bool on_route{}, leg{};
    };
    float slowest_;
    std::vector<Track> tracks_;
    kinetra_lab::testing::PathMeasure measure_;
};

PlanningRun planning_run(const PlanningMetrics &metrics, const Simulation &simulation,
                         const detail::RemedyTimers &before, std::size_t first_event,
                         std::uint64_t completed) {
    PlanningRun run{.longest_standstill = metrics.longest_standstill(),
                    .cycles = metrics.cycles(),
                    .seals = metrics.seals()};
    for (std::size_t cause = 0; cause < wait_cause_count; ++cause)
        run.waiting_seconds[cause] = metrics.waiting_seconds(WaitCause(cause));
    const auto &timers = simulation.fleet().timers;
    run.replans = timers.replans - before.replans;
    run.route_recoveries = timers.route_recoveries - before.route_recoveries;
    run.corridor_recoveries = timers.corridor_recoveries - before.corridor_recoveries;
    run.stranded = timers.stranded - before.stranded;
    run.departures = timers.departures - before.departures;
    for (const auto &event : simulation.event_log().events().subspan(first_event)) {
        if (event.kind == EventKind::right_of_way_granted)
            ++run.right_of_ways;
        if (event.kind == EventKind::make_way_started)
            ++run.make_ways;
        if (event.end == PassingEnd::no_progress)
            ++run.passing_timeouts;
    }
    run.products = completed;
    run.empty_travel = metrics.empty_travel() / 1000;
    return run;
}
}

MotionRun run_motion(Blueprint blueprint, std::uint32_t seed, const MotionSettings &settings,
                     const MotionRunOptions &options) {
    const auto floor = blueprint.dimension;
    Simulation simulation(std::move(blueprint), seed);
    simulation.configure_motion(settings);
    std::vector<ScheduledDisruption> schedule;
    for (const auto &entry : options.disruptions)
        schedule.push_back(
            {resolve_disruption(simulation, entry.kind, entry.target, entry.repair), entry.seconds});
    if (!schedule.empty())
        simulation.schedule(std::move(schedule));
    simulation.record_events(true);
    simulation.run();
    FlowMetrics flow;
    PlanningMetrics planning;
    detail::RemedyTimers warm_timers;
    std::size_t warm_events = 0;
    std::chrono::steady_clock::duration planning_time{};
    PathObserver paths(simulation);
    std::optional<InvariantChecker> checker;
    if (options.check_invariants)
        checker.emplace(settings, floor);
    MotionRun result;
    detail::Planning planner;
    const auto plan_settings = detail::per_tick_settings(settings, simulation.blueprint().length_scale);
    std::chrono::steady_clock::duration check_time{};
    std::uint64_t warm_completed = 0, warm_active = 0;
    double warm_waiting = 0;
    const auto started = std::chrono::steady_clock::now();
    std::vector<kinetra::Vec2> previous(simulation.fleet().movers.size());
    std::size_t events_logged = 0;
    std::uint64_t plans_before = 0;
    for (; result.ticks < options.ticks && simulation.running(); ++result.ticks) {
        if (result.ticks == options.warmup_ticks) {
            warm_completed = simulation.production().completed();
            warm_active = flow.active_goal_ticks();
            warm_waiting = flow.waiting_by_displacement();
            planning.start(simulation, flow.windows());
            warm_timers = simulation.fleet().timers;
            warm_events = simulation.event_log().events().size();
        }
        simulation.tick();
        if (options.plan_only)
            planner.update(simulation.floor_plan(), simulation.fleet(), plan_settings, simulation.time());
        if (options.plan_only || plans_drive(settings)) {
            const auto planned = std::chrono::steady_clock::now();
            const auto &made = options.plan_only ? planner : simulation.planning();
            const double at =
                options.plan_only ? simulation.time() : simulation.time_at(simulation.ticks() - 1);
            if (made.counts().plans != plans_before)
                result.plan_only.add(made.check(simulation.fleet()), made.plans(), at);
            plans_before = made.counts().plans;
            check_time += std::chrono::steady_clock::now() - planned;
        }
        if (options.log) {
            options.log->set_time({simulation.ticks(), 0});
            const auto events = simulation.event_log().events();
            kinetra::write_events(*options.log, kinetra::LogLevel::info, events_category,
                                  events.subspan(events_logged), log_entry);
            events_logged = events.size();
        }
        flow.observe(simulation);
        if (result.ticks >= options.warmup_ticks) {
            const auto observing = std::chrono::steady_clock::now();
            planning.observe(simulation, flow.windows());
            planning_time += std::chrono::steady_clock::now() - observing;
        }
        paths.observe(simulation);
        if (checker)
            checker->observe(simulation);
        for (std::size_t i = 0; i < previous.size(); ++i) {
            const auto acceleration = simulation.fleet().movers[i].body.acceleration;
            result.acceleration_change += kinetra::distance(previous[i], acceleration);
            previous[i] = acceleration;
        }
    }
    const std::chrono::duration<double> seconds =
        std::chrono::steady_clock::now() - started - planning_time - check_time;
    result.seconds = seconds.count();
    const double rate = settings.steps_per_second;
    if (result.ticks > options.warmup_ticks) {
        result.measured_ticks = result.ticks - options.warmup_ticks;
        const double hours = double(result.measured_ticks) / rate / 3600;
        result.products_per_hour = double(simulation.production().completed() - warm_completed) / hours;
        result.waiting_seconds = flow.waiting_by_displacement() - warm_waiting;
        result.active_goal_seconds = double(flow.active_goal_ticks() - warm_active) / rate;
        result.planning = planning_run(planning, simulation, warm_timers, warm_events,
                                       simulation.production().completed() - warm_completed);
    }
    if (checker) {
        for (std::size_t i = 0; i < invariants.size(); ++i)
            result.violations[i] = checker->violations(invariants[i]);
        result.first_violation_tick = checker->first_tick();
        result.first_violation = checker->first_violation();
    }
    const auto events = simulation.event_log().events();
    result.completed = simulation.production().completed();
    result.contacts = simulation.motion().collisions();
    result.contact_ticks = simulation.motion().contact_ticks();
    result.stuck_movers = flow.stuck_movers();
    result.stuck_at_end = flow.stuck_now();
    result.passing_plans = count(events, EventKind::passing_formed);
    result.passing_cancelled = cancelled_plans(events);
    result.passing_contacts = passing_contacts(events);
    result.contact_episodes = contact_episodes(events);
    result.safety_stops = simulation.motion().safety_stops();
    result.safety_stop_ticks = simulation.motion().safety_stop_ticks();
    result.safety_cuts = simulation.motion().safety_cuts();
    result.negligible_cuts = simulation.motion().negligible_safety_cuts();
    result.border_stop_ticks = simulation.motion().border_safety_stop_ticks();
    result.infeasible_stop_ticks = simulation.motion().infeasible_safety_stop_ticks();
    result.border_contact_ticks = simulation.motion().border_contact_ticks();
    result.infeasible_solves = simulation.motion().infeasible_solves();
    result.unguarded_solves = simulation.motion().unguarded_solves();
    if (options.keep_events)
        result.events.assign(events.begin(), events.end());
    result.plan_only.counts = plans_drive(settings) ? simulation.planning().counts() : planner.counts();
    result.disruptions = simulation.disruptions().size();
    paths.finish(result);
    return result;
}

long long ticks_per_second(const MotionRun &run) {
    return run.seconds > 0 ? std::llround(double(run.ticks) / run.seconds) : 0;
}

void write_csv_field(std::ostream &out, std::string_view field) {
    if (field.find_first_of(",\"\r\n") == std::string_view::npos) {
        out << field;
        return;
    }
    out << '"';
    for (char character : field) {
        if (character == '"')
            out << '"';
        out << character;
    }
    out << '"';
}

void write_events(const std::filesystem::path &file, std::span<const SimulationEvent> events) {
    std::ofstream out(file);
    out << "tick,kind,plan,first,second,end,border,passing,stall_reason,stall_blocker,stall_detected_at,make_"
           "way_end\n";
    for (const auto &event : events) {
        out << event.tick << ',' << name(event.kind) << ',' << event.plan << ',' << event.movers[0] << ','
            << event.movers[1] << ',' << (event.end ? name(*event.end) : "") << ',' << event.border << ','
            << event.passing << ',';
        if (event.stall) {
            out << name(event.stall->reason) << ',';
            if (event.stall->blocker)
                out << *event.stall->blocker;
            out << ',' << event.stall->detected_at;
        } else {
            out << ",,";
        }
        out << ',';
        if (event.make_way_end)
            out << name(*event.make_way_end);
        out << '\n';
    }
    if (!out)
        throw std::runtime_error("Cannot write event log: " + file.string());
}
}
