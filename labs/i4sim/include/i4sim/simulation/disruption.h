#pragma once

#include <cstddef>
#include <cstdint>

namespace i4sim {
enum class DisruptionKind : std::uint8_t { mover_failure, producer_stop };

struct Disruption {
    DisruptionKind kind{DisruptionKind::mover_failure};
    std::size_t target{};
    bool active{true};
    friend bool operator==(const Disruption &, const Disruption &) = default;
};

struct AppliedDisruption {
    Disruption disruption;
    std::uint64_t tick{};
    friend bool operator==(const AppliedDisruption &, const AppliedDisruption &) = default;
};
}
