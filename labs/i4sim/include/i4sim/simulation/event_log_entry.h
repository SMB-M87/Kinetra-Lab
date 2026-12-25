#pragma once
#include "i4sim/simulation/events.h"

#include <kinetra/simulation/log.h>

#include <string>

namespace i4sim {

inline constexpr std::string_view events_category = "i4sim.events";

inline kinetra::LogEntry log_entry(const SimulationEvent &event) {
    kinetra::LogEntry entry{std::string(name(event.kind)), {}};
    auto &fields = entry.fields;
    if (event.floor_change) {
        fields.emplace_back("added", static_cast<std::uint64_t>(event.floor_change->added));
        fields.emplace_back("moved", static_cast<std::uint64_t>(event.floor_change->moved));
        fields.emplace_back("removed", static_cast<std::uint64_t>(event.floor_change->removed));
        return entry;
    }
    fields.emplace_back("mover", static_cast<std::uint64_t>(event.movers[0]));
    switch (event.kind) {
    case EventKind::stall_started:
    case EventKind::stall_ended:
        break;
    case EventKind::contact:
    case EventKind::safety_stop:
        fields.emplace_back(event.border ? "border" : "other", static_cast<std::uint64_t>(event.movers[1]));
        break;
    default:
        fields.emplace_back("other", static_cast<std::uint64_t>(event.movers[1]));
        break;
    }
    if (event.plan != 0)
        fields.emplace_back("plan", event.plan);
    if (event.kind == EventKind::contact)
        fields.emplace_back("passing", event.passing);
    if (event.end)
        fields.emplace_back("end", std::string(name(*event.end)));
    if (event.make_way_end)
        fields.emplace_back("end", std::string(name(*event.make_way_end)));
    if (event.stall) {
        fields.emplace_back("reason", std::string(name(event.stall->reason)));
        if (event.stall->blocker)
            fields.emplace_back("blocker", static_cast<std::uint64_t>(*event.stall->blocker));
    }
    return entry;
}

}
