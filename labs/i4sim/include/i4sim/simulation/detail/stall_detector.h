#pragma once
#include "i4sim/simulation/detail/carried_pieces.h"
#include "i4sim/simulation/detail/event_log.h"
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/per_tick_settings.h"

#include <kinetra/simulation/stall_detector.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace i4sim::detail {
kinetra::StallObservation stall_observation(const PerTickSettings &motion);

struct StallRecord {
    std::size_t mover{};
    std::uint64_t started{};
    std::optional<std::uint64_t> ended{};
    kinetra::StallReason reason{kinetra::StallReason::unknown};
    std::optional<std::size_t> blocker{};
    kinetra::Vec2 position{};
    std::uint64_t length(std::uint64_t now) const { return ended.value_or(now) - started; }
};

inline constexpr std::size_t kept_stall_records = 64;

class StallDetector {
  public:
    explicit StallDetector(std::size_t movers) : movers_(movers) {}
    void observe(const Fleet &fleet, const PerTickSettings &motion, std::uint64_t tick, EventLog &log);
    std::optional<StallDetails> details(std::size_t mover) const;
    const std::vector<StallRecord> &records() const { return records_; }
    std::uint64_t stall_count() const { return stall_count_; }
    void log_ends(std::uint64_t tick, EventLog &log) const;
    void carry_over(const StallDetector &before, const CarriedUnits &movers, std::uint64_t tick);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t movers);

  private:
    std::size_t movers_;
    kinetra::StallDetector detector_;
    std::vector<kinetra::StallProgress> progress_;
    std::vector<kinetra::StallMover> observed_;
    std::vector<StallRecord> records_;
    std::uint64_t stall_count_{};
    void keep(const kinetra::StallEvent &event, Vec2 position, std::uint64_t tick);
};
}
