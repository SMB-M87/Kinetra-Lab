#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace i4sim {
enum class DisruptionKind { mover_failure, producer_stop };

constexpr std::string_view name(DisruptionKind kind) {
    return kind == DisruptionKind::mover_failure ? "mover_failure" : "producer_stop";
}

struct Disruption {
    DisruptionKind kind{DisruptionKind::mover_failure};
    std::size_t target{};
    bool active{true};
    friend bool operator==(const Disruption &, const Disruption &) = default;
};

struct AppliedDisruption {
    Disruption disruption;
    std::uint64_t tick{};
    std::size_t delayed{};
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
    double window_seconds{};
    std::optional<double> before_per_minute;
    std::optional<double> now_per_minute;
    std::optional<double> back_after;
};
}
