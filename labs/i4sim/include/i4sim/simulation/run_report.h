#pragma once

#include "i4sim/simulation/disruption.h"
#include "i4sim/simulation/events.h"
#include "i4sim/simulation/model.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace i4sim {

class Simulation;

inline constexpr std::size_t most_throughput_bins = 48;
inline constexpr std::size_t report_stall_count = 4;
inline constexpr std::size_t report_mover_count = 4;

inline constexpr double recovery_window_seconds = 60;
inline constexpr double shortest_recovery_window = 5;
inline constexpr double recovered_share = 0.9;

struct Throughput {
    unsigned bin_seconds{};
    std::vector<std::uint32_t> finished;
};

struct Presence {
    int width{}, height{};
    Vec2 cell_size{};
    std::vector<std::uint64_t> ticks;
};

struct ReportMover {
    std::string id;
    double waiting_seconds{};
    std::uint64_t contact_ticks{};
    double distance{};
};

struct ReportStall {
    std::size_t mover{};
    std::uint64_t started{};
    std::uint64_t ticks{};
    double started_seconds{};
    double seconds{};
    bool ongoing{};
    StallReason reason{StallReason::unknown};
    std::optional<std::size_t> blocker{};
    Vec2 position{};
    std::string near{};
};

struct RunReport {
    std::string blueprint;
    bool finished{};
    std::uint64_t ticks{};
    double seconds{};
    double time_cap{};
    unsigned steps_per_second{};
    std::uint64_t completed{};
    std::uint64_t contact_ticks{}, collisions{}, safety_stops{}, safety_stop_ticks{};
    std::uint64_t stall_count{};
    double distance{};
    double waiting_share{};
    Throughput throughput;
    Presence presence;
    std::vector<ReportMover> movers;
    std::vector<ReportStall> stalls;
    std::vector<Recovery> disruptions;
    std::vector<double> floor_changed_at;
};

unsigned throughput_bin_seconds(double seconds);
RunReport run_report(const Simulation &simulation);
std::vector<Recovery> recoveries(const Simulation &simulation);
std::string target_id(const Simulation &simulation, const Disruption &disruption);
std::vector<std::size_t> most_waiting(const RunReport &report, std::size_t count = report_mover_count);

}
