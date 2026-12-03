#pragma once
// The pressure scenarios, shared by the pressure suite, which pins them at every step, and the
// metamorphic suite, which runs them turned, moved and relabeled: one fixture of
// labs/i4sim/tests with one manual goal per mover, run for a fixed simulated time.
#include "i4sim/simulation/events.h"
#include "i4sim/simulation/model.h"
#include "i4sim/testing/event_counts.h"

#include <kinetra/simulation/math.h>

#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim::test {
/// A fixture with one manual goal per mover, run for a fixed simulated time.
struct PressureScenario {
    /// The fixture's name in labs/i4sim/tests, without `.json`.
    std::string_view fixture;
    /// The goal of each mover, a mover center in millimeters, in the fixture's mover order.
    std::vector<Vec2> goals;
    /// Simulated seconds of the run, at every step.
    unsigned seconds;
};

/// Mover 0 meets movers 1 and 2, which drive in a column on its line toward it.
inline PressureScenario three_oncoming_scenario() {
    return {"pressure-three-oncoming", {{3300, 800}, {300, 800}, {700, 800}}, 30};
}

/// Movers 0 and 1 pass head-on while mover 2 crosses their path at right angles.
inline PressureScenario lane_intrusion_scenario() {
    return {"pressure-lane-intrusion", {{1900, 800}, {500, 800}, {1300, 1500}}, 25};
}

/// Movers 0 and 1 pass head-on while mover 2 drives to a goal on mover 0's exit target and
/// stops there.
inline PressureScenario lane_stop_scenario() {
    return {"pressure-lane-intrusion", {{1900, 800}, {500, 800}, {1330, 636}}, 25};
}

/// Two head-on pairs on parallel lines 400 mm apart.
inline PressureScenario simultaneous_scenario() {
    return {"pressure-simultaneous", {{1900, 600}, {500, 600}, {1900, 1000}, {500, 1000}}, 25};
}

/// A short and a long mover meet in a vertical aisle two cells (400 mm) wide, between y = 600
/// and y = 1600.
inline PressureScenario narrow_aisle_scenario() {
    return {"pressure-narrow-aisle", {{800, 1900}, {800, 300}}, 30};
}

/// True when `mover` rests on its goal.
inline bool at_goal(const Mover &mover) {
    return !mover.moving() && kinetra::distance(mover.body.position, mover.destination) < 0.1f;
}

/// The passing plans of a run as the pressure suite's recorded line writes them: formed,
/// crossed and ended per reason.
inline std::string plan_summary(std::span<const SimulationEvent> events) {
    std::ostringstream text;
    text << "plans=" << count(events, EventKind::passing_formed)
         << " crossings=" << count(events, EventKind::passing_crossing) << " ends=";
    bool any = false;
    for (auto end : {PassingEnd::completed, PassingEnd::disabled, PassingEnd::participant_stopped,
                     PassingEnd::participant_held, PassingEnd::traffic_control, PassingEnd::obstructed,
                     PassingEnd::no_progress, PassingEnd::goal_changed})
        if (const auto ended = count(events, EventKind::passing_ended, end)) {
            text << (any ? "," : "") << name(end) << ':' << ended;
            any = true;
        }
    if (!any)
        text << "none";
    return text.str();
}
} // namespace i4sim::test
