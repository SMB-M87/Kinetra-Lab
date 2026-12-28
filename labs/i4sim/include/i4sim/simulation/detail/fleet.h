#pragma once
#include "i4sim/simulation/model.h"

#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

namespace i4sim::detail {
struct TrafficControl {
    std::size_t zone;
    Vec2 target;
    bool arrival;
};
inline constexpr std::size_t passing_control = std::numeric_limits<std::size_t>::max();
inline constexpr std::size_t yield_control = passing_control - 1;
inline constexpr std::size_t plan_control = passing_control - 2;

struct Yield {
    kinetra::RouteFollower route{route_settings};
    Vec2 origin;
    std::uint64_t since{};
    std::size_t beneficiary{};
    bool arrived{};
    bool cleared{};
    bool second{};
};

struct RouteProgress {
    unsigned replan{};
    unsigned no_progress{};
    float best_remaining{};
    unsigned route_recovery_attempts{};
    bool make_way_braking{};
    Vec2 carry{};
};

struct RemedyTimers {
    std::uint64_t replans{}, route_recoveries{}, corridor_recoveries{}, departures{}, stranded{};
};

struct Fleet {
    std::vector<Mover> movers;
    std::vector<RouteProgress> progress;
    std::vector<std::optional<TrafficControl>> controls;
    std::vector<std::vector<kinetra::Segment>> stops;
    std::vector<bool> enclosed;
    std::vector<std::optional<Yield>> yields;
    Vec2 max_half{};
    RemedyTimers timers{};

    bool parks_enclosed(std::size_t index) const { return index < enclosed.size() && enclosed[index]; }
    bool yields_to_cycle(std::size_t index) const { return index < yields.size() && yields[index]; }
    std::size_t index(const Mover &mover) const { return std::size_t(&mover - movers.data()); }

    std::size_t parking_waiting() const {
        return count([](const Mover &m) { return m.goal_source == GoalKind::parking_staging; });
    }
    std::size_t junction_waiting() const {
        return count([](const Mover &m) { return m.coordination.junction_waiting; });
    }
    std::size_t exit_waiting() const {
        return count([](const Mover &m) { return m.coordination.exit_waiting; });
    }
    std::size_t corridor_waiting() const {
        return count([](const Mover &m) { return m.coordination.corridor_waiting; });
    }

  private:
    template <class Predicate> std::size_t count(Predicate holds) const {
        return std::size_t(std::count_if(movers.begin(), movers.end(), holds));
    }
};
}
