#pragma once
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
struct PressureScenario {
    std::string_view fixture;
    std::vector<Vec2> goals;
    unsigned seconds;
};

inline PressureScenario three_oncoming_scenario() {
    return {"pressure-three-oncoming", {{3300, 800}, {300, 800}, {700, 800}}, 30};
}

inline PressureScenario lane_intrusion_scenario() {
    return {"pressure-lane-intrusion", {{1900, 800}, {500, 800}, {1300, 1500}}, 25};
}

inline PressureScenario lane_stop_scenario() {
    return {"pressure-lane-intrusion", {{1900, 800}, {500, 800}, {1330, 636}}, 25};
}

inline PressureScenario simultaneous_scenario() {
    return {"pressure-simultaneous", {{1900, 600}, {500, 600}, {1900, 1000}, {500, 1000}}, 25};
}

inline PressureScenario narrow_aisle_scenario() {
    return {"pressure-narrow-aisle", {{800, 1900}, {800, 300}}, 30};
}

inline bool at_goal(const Mover &mover) {
    return !mover.moving() && kinetra::distance(mover.body.position, mover.destination) < 0.1f;
}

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
}
