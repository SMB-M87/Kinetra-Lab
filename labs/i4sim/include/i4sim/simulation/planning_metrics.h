#pragma once
#include "i4sim/simulation/simulation.h"

#include <kinetra/simulation/graph.h>
#include <kinetra/simulation/progress_windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace i4sim {
enum class WaitCause {
    unnamed,
    congestion,
    processing,
    turn,
    seal,
    cycle,
};
inline constexpr std::size_t wait_cause_count = std::size_t(WaitCause::cycle) + 1;

std::vector<WaitCause> wait_causes(const Simulation &simulation, const kinetra::WaitForGraph &graph,
                                   std::span<const std::vector<std::size_t>> cycles);

struct PlanningLimits {
    float progress_distance{10};
    double resolved_seconds{1};
};

struct StandstillCount {
    std::uint64_t found{}, late{};
    double longest_seconds{};
};

class PlanningMetrics {
  public:
    explicit PlanningMetrics(PlanningLimits limits = {});
    void start(const Simulation &simulation, const kinetra::ProgressWindows &waiting);
    void observe(const Simulation &simulation, const kinetra::ProgressWindows &waiting);

    double longest_standstill() const { return longest_standstill_; }
    StandstillCount cycles() const { return cycles_.count(now_, limits_); }
    StandstillCount seals() const { return seals_.count(now_, limits_); }
    double waiting_seconds(WaitCause cause) const { return waiting_[std::size_t(cause)]; }
    double empty_travel() const { return empty_travel_; }

  private:
    struct Member {
        std::size_t mover;
        kinetra::Vec2 position, destination;
    };
    struct Episode {
        std::size_t end;
        std::vector<Member> members;
        double since;
    };
    struct Episodes {
        std::vector<Episode> open;
        StandstillCount closed;
        void close(const Simulation &simulation, double now, const PlanningLimits &limits);
        void add(const Simulation &simulation, std::size_t end, std::span<const std::size_t> movers,
                 double now);
        StandstillCount count(double now, const PlanningLimits &limits) const;
    };
    struct Track {
        std::uint64_t waiting_windows{}, standing_windows{};
        double distance{};
        std::array<std::uint32_t, wait_cause_count> ticks{};
    };
    void observe_waiting(const kinetra::ProgressWindows &waiting, std::span<const WaitCause> causes);
    void observe_travel(const Simulation &simulation);

    PlanningLimits limits_;
    Episodes cycles_, seals_;
    std::vector<Track> tracks_;
    std::vector<bool> loaded_;
    std::array<double, wait_cause_count> waiting_{};
    std::optional<kinetra::ProgressWindows> clock_;
    double longest_standstill_{}, empty_travel_{}, now_{};
};
}
