#pragma once
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/model.h"

#include <kinetra/simulation/graph.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/route_follower.h>
#include <kinetra/simulation/spatial_grid.h>
#include <kinetra/simulation/state_text.h>
#include <kinetra/simulation/traffic.h>
#include <kinetra/simulation/weighted_grid.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
class Traffic {
  public:
    explicit Traffic(const FloorPlan &floor);

    void configure(const FloorPlan &floor, const PerTickSettings &motion);

    static void begin_tick(Fleet &fleet);

    void recover_corridors(const FloorPlan &floor, Fleet &fleet, std::uint64_t tick,
                           const kinetra::SpatialGrid &index);

    void admit(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion,
               const kinetra::SpatialGrid &index, std::span<const kinetra::Aabb> bodies);

    void cancel_corridor_recovery(Fleet &fleet, std::size_t mover, std::uint64_t tick);

    std::optional<kinetra::Aabb> exit_reservation(std::size_t zone) const;
    std::optional<kinetra::Aabb> junction_exit_reservation(std::size_t index) const;
    std::optional<kinetra::Aabb> corridor_exit_reservation(std::size_t index) const;
    std::size_t corridor_recoveries() const;
    std::optional<std::size_t> recovery_partner(std::size_t mover) const;
    std::span<const kinetra::DirectedEdge> waits() const { return waits_; }
    std::optional<Vec2> retreat_target(std::size_t mover) const;

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t movers);

  private:
    struct ExitReservation {
        std::uint64_t agent;
        kinetra::Aabb area;
    };
    struct CorridorRecovery {
        std::size_t yielding, passing;
        Vec2 refuge, hold;
        kinetra::RouteFollower route{route_settings};
        bool yielded{};
    };
    struct ZoneState {
        kinetra::TrafficGate gate;
        std::optional<ExitReservation> exit;
        std::optional<CorridorRecovery> recovery;
        std::uint64_t retry_at{};
    };
    struct Requests {
        std::vector<std::vector<std::uint64_t>> requests, occupants;
        std::vector<bool> occupied;
    };
    std::vector<ZoneState> zones_;
    std::vector<kinetra::DirectedEdge> waits_;
    std::size_t junction_count_{};
    std::uint64_t stall_steps_{}, retry_steps_{};
    float stop_speed_{};
    float length_scale_{1};
    kinetra::RouteTies route_ties_{};

    void release_corridor_recovery(std::size_t zone, Fleet &fleet, std::uint64_t tick,
                                   const kinetra::Body &corridor);
    void start_corridor_recovery(const FloorPlan &floor, std::size_t zone, const Fleet &fleet,
                                 std::uint64_t tick, const kinetra::SpatialGrid &index,
                                 const kinetra::Body &corridor);
    bool refuge_clear(std::size_t zone, std::size_t mover, std::size_t partner,
                      const std::vector<Vec2> &route, const Fleet &fleet,
                      const kinetra::SpatialGrid &index) const;
    void steer_corridor_recovery(const FloorPlan &floor, std::size_t zone, Fleet &fleet);
    Requests find_requests(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion,
                           float reach) const;
    void admit_zone(const FloorPlan &floor, std::size_t zone, const Requests &requests, Fleet &fleet,
                    const PerTickSettings &motion, const kinetra::SpatialGrid &index,
                    std::span<const kinetra::Aabb> bodies);
    bool exit_free(std::size_t zone, std::size_t mover, kinetra::Aabb exit, const Fleet &fleet,
                   const PerTickSettings &motion, const kinetra::SpatialGrid &index,
                   std::span<const kinetra::Aabb> bodies);
    void protect_exits(const Requests &requests, Fleet &fleet, const PerTickSettings &motion,
                       const kinetra::SpatialGrid &index, std::span<const kinetra::Aabb> bodies, float reach,
                       const FloorPlan &floor);
    std::optional<kinetra::Aabb> exit_space(const FloorPlan &floor, const Mover &mover,
                                            const ZoneGeometry &zone, const PerTickSettings &motion) const;
};
}
