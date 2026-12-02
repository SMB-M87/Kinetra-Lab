#include "i4sim/testing/motion_run.h"
#include "i4sim/simulation/flow_metrics.h"
#include "i4sim/testing/event_counts.h"

#include <kinetra/simulation/math.h>

#include <chrono>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace i4sim::test {
MotionRun run_motion(Blueprint blueprint, std::uint32_t seed, const MotionSettings &settings,
                     std::uint64_t ticks, bool keep_events) {
    Simulation simulation(std::move(blueprint), seed);
    simulation.configure_motion(settings);
    simulation.record_events(true);
    simulation.run();
    FlowMetrics flow;
    MotionRun result;
    const auto started = std::chrono::steady_clock::now();
    std::vector<kinetra::Vec2> previous(simulation.fleet().movers.size());
    // Counted, because a simulation that stops running ends the loop early.
    for (; result.ticks < ticks && simulation.running(); ++result.ticks) {
        simulation.tick();
        flow.observe(simulation);
        for (std::size_t i = 0; i < previous.size(); ++i) {
            const auto acceleration = simulation.fleet().movers[i].body.acceleration;
            result.acceleration_change += kinetra::distance(previous[i], acceleration);
            previous[i] = acceleration;
        }
    }
    const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - started;
    result.seconds = seconds.count();
    const auto events = simulation.event_log().events();
    result.completed = simulation.production().completed();
    result.contacts = simulation.motion().collisions();
    result.contact_ticks = simulation.motion().contact_ticks();
    result.waiting_ticks = flow.waiting_ticks();
    result.stuck_movers = flow.stuck_movers();
    result.stuck_at_end = flow.stuck_now();
    result.passing_plans = count(events, EventKind::passing_formed);
    result.passing_cancelled = cancelled_plans(events);
    result.passing_contacts = passing_contacts(events);
    result.contact_episodes = contact_episodes(events);
    result.safety_stops = simulation.motion().safety_stops();
    result.safety_stop_ticks = simulation.motion().safety_stop_ticks();
    if (keep_events)
        result.events.assign(events.begin(), events.end());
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
} // namespace i4sim::test
