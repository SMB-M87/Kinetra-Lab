#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace i4sim {
enum class DisruptionKind { mover_failure, producer_stop, aisle_block, rush_order };

constexpr std::string_view name(DisruptionKind kind) {
    switch (kind) {
    case DisruptionKind::mover_failure:
        return "mover_failure";
    case DisruptionKind::producer_stop:
        return "producer_stop";
    case DisruptionKind::aisle_block:
        return "aisle_block";
    case DisruptionKind::rush_order:
        return "rush_order";
    }
    return "unknown";
}

struct Disruption {
    DisruptionKind kind{DisruptionKind::mover_failure};
    std::size_t target{};
    bool active{true};
    friend bool operator==(const Disruption &, const Disruption &) = default;
};

inline constexpr std::size_t no_target = std::numeric_limits<std::size_t>::max();

struct AppliedDisruption {
    Disruption disruption;
    std::uint64_t tick{};
    std::size_t delayed{};
    std::string gone{};
    friend bool operator==(const AppliedDisruption &, const AppliedDisruption &) = default;
};

struct ScheduledDisruption {
    Disruption disruption;
    double seconds{};
    friend bool operator==(const ScheduledDisruption &, const ScheduledDisruption &) = default;
};

struct Recovery {
    AppliedDisruption start;
    std::string target;
    std::optional<std::uint64_t> ended;
    double start_seconds{};
    std::optional<double> ended_seconds;
    bool deleted{};
    double window_seconds{};
    std::optional<double> before_per_minute;
    std::optional<double> now_per_minute;
    std::optional<double> back_after;
    std::optional<double> lead_seconds;
    std::optional<double> usual_lead_seconds;
};
}
