#pragma once
#include "i4sim/simulation/floor_change.h"
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/stall_detector.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace i4sim {
enum class EventKind {
    passing_formed,
    passing_crossing,
    passing_ended,
    contact,
    stall_started,
    stall_ended,
    make_way_started,
    make_way_unavailable,
    make_way_ended,
    right_of_way_granted,
    right_of_way_ended,
    safety_stop,
    floor_changed,
};

using StallReason = kinetra::StallReason;

using StallDetails = kinetra::StallDiagnosis;

enum class PassingEnd {
    completed,
    disabled,
    participant_stopped,
    participant_held,
    traffic_control,
    no_progress,
    goal_changed,
    obstructed,
};

enum class MakeWayEnd {
    cleared,
    cancelled,
    timed_out,
    obstructed,
};

struct SimulationEvent {
    std::uint64_t tick{};
    EventKind kind{};
    std::uint64_t plan{};
    std::array<std::size_t, 2> movers{};
    std::array<kinetra::Vec2, 2> entry{}, exit{};
    std::optional<PassingEnd> end{};
    bool border{};
    bool passing{};
    std::optional<StallDetails> stall{};
    std::optional<MakeWayEnd> make_way_end{};
    std::optional<FloorChange> floor_change{};
};

constexpr std::string_view name(EventKind kind) {
    switch (kind) {
    case EventKind::passing_formed:
        return "passing_formed";
    case EventKind::passing_crossing:
        return "passing_crossing";
    case EventKind::passing_ended:
        return "passing_ended";
    case EventKind::contact:
        return "contact";
    case EventKind::stall_started:
        return "stall_started";
    case EventKind::stall_ended:
        return "stall_ended";
    case EventKind::make_way_started:
        return "make_way_started";
    case EventKind::make_way_unavailable:
        return "make_way_unavailable";
    case EventKind::make_way_ended:
        return "make_way_ended";
    case EventKind::right_of_way_granted:
        return "right_of_way_granted";
    case EventKind::right_of_way_ended:
        return "right_of_way_ended";
    case EventKind::safety_stop:
        return "safety_stop";
    case EventKind::floor_changed:
        return "floor_changed";
    }
    return "unknown";
}

constexpr std::string_view name(MakeWayEnd outcome) {
    switch (outcome) {
    case MakeWayEnd::cleared:
        return "cleared";
    case MakeWayEnd::cancelled:
        return "cancelled";
    case MakeWayEnd::timed_out:
        return "timed_out";
    case MakeWayEnd::obstructed:
        return "obstructed";
    }
    return "unknown";
}

constexpr std::string_view name(StallReason reason) {
    switch (reason) {
    case StallReason::stationary_blocker:
        return "stationary_blocker";
    case StallReason::opposing_mover:
        return "opposing_mover";
    case StallReason::pushed_back:
        return "pushed_back";
    case StallReason::oscillating:
        return "oscillating";
    case StallReason::unknown:
        return "unknown";
    }
    return "unknown";
}

constexpr std::string_view name(PassingEnd end) {
    switch (end) {
    case PassingEnd::completed:
        return "completed";
    case PassingEnd::disabled:
        return "disabled";
    case PassingEnd::participant_stopped:
        return "participant_stopped";
    case PassingEnd::participant_held:
        return "participant_held";
    case PassingEnd::traffic_control:
        return "traffic_control";
    case PassingEnd::no_progress:
        return "no_progress";
    case PassingEnd::goal_changed:
        return "goal_changed";
    case PassingEnd::obstructed:
        return "obstructed";
    }
    return "unknown";
}
}
