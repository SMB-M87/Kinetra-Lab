#pragma once
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/model.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/route_follower.h>
#include <kinetra/simulation/spatial_grid.h>
#include <kinetra/simulation/state_text.h>
#include <kinetra/simulation/traffic.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
/// Junction and corridor traffic: admission through each zone's gate, exit reservations
/// behind admitted movers, and corridor recovery when two movers block each other inside a
/// corridor. See docs/factory-simulation-architecture.md for the policy.
///
/// Holds one state per zone of the floor plan it was built for, in the same order. Its
/// output for a tick is written into the fleet: stop lines, traffic controls and each
/// mover's `Coordination`. It never moves a body.
class Traffic {
  public:
    explicit Traffic(const FloorPlan &floor);

    /// Clears the gates, exit reservations and recoveries of every zone whose feature
    /// `motion` turns off, and takes the step counts and the standing speed of its step.
    /// Call it once before the first tick.
    void configure(const FloorPlan &floor, const PerTickSettings &motion);

    /// Starts a tick's coordination: no stop lines, no controls and no coordination flags.
    static void begin_tick(Fleet &fleet);

    /// Advances corridor recoveries: ends those whose movers stopped or got through,
    /// starts one where two stalled movers face each other inside a corridor, and steers
    /// the yielding mover to its refuge while the other waits. `index` holds the movers'
    /// bounds. Call only with corridor traffic on.
    void recover_corridors(const FloorPlan &floor, Fleet &fleet, std::uint64_t tick,
                           const kinetra::SpatialGrid &index);

    /// Admits at most one mover per zone and adds stop lines for the others, and keeps
    /// approaching movers out of admitted exit pockets. `index` and `bodies` hold the movers'
    /// bounds. Does nothing when neither junction nor corridor traffic is on.
    void admit(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion,
               const kinetra::SpatialGrid &index, std::span<const kinetra::Aabb> bodies);

    /// Ends every corridor recovery that `mover` takes part in, releasing both movers, and
    /// delays the next attempt in that corridor.
    void cancel_corridor_recovery(Fleet &fleet, std::size_t mover, std::uint64_t tick);

    /// The exit space reserved behind the mover admitted to `zone`, if any.
    std::optional<kinetra::Aabb> exit_reservation(std::size_t zone) const;
    /// Exit space reserved behind the mover admitted to junction `index`, if any. Throws
    /// std::out_of_range for an unknown junction.
    std::optional<kinetra::Aabb> junction_exit_reservation(std::size_t index) const;
    /// Exit space reserved behind the mover admitted to corridor `index`, if any. Throws
    /// std::out_of_range for an unknown corridor.
    std::optional<kinetra::Aabb> corridor_exit_reservation(std::size_t index) const;
    /// Number of corridors with an active recovery.
    std::size_t corridor_recoveries() const;
    /// Where `mover` retreats in an active corridor recovery, if it is the yielding mover;
    /// nothing for any other index.
    std::optional<Vec2> retreat_target(std::size_t mover) const;

    /// What changes while it runs, as lines of state text (kinetra/simulation/state_text.h), and
    /// back into one built from the same blueprint and settings (Simulation::store()).
    void store_state(kinetra::StateWriter &out) const;
    /// `movers` is the fleet's size: a mover index the state names must be below it.
    void restore_state(kinetra::StateReader &in, std::size_t movers);

  private:
    /// Exit space reserved for the admitted mover `agent`.
    struct ExitReservation {
        std::uint64_t agent;
        kinetra::Aabb area;
    };
    /// One corridor standstill being resolved: `yielding` backs out to `refuge` along
    /// `route`, whose waypoints it passes by i4sim's rule (`PassWithinReach`), while `passing`
    /// waits at `hold`; once `yielded`, `passing` drives through.
    struct CorridorRecovery {
        std::size_t yielding, passing;
        Vec2 refuge, hold;
        kinetra::RouteFollower route{route_settings};
        bool yielded{};
    };
    /// Runtime state of one zone.
    struct ZoneState {
        kinetra::TrafficGate gate;
        std::optional<ExitReservation> exit;
        std::optional<CorridorRecovery> recovery;
        /// First tick at which a new recovery may start in this corridor.
        std::uint64_t retry_at{};
    };
    /// Mover requests and occupants per zone, built at the start of admission.
    struct Requests {
        std::vector<std::vector<std::uint64_t>> requests, occupants;
        /// Per mover: whether it occupies any zone.
        std::vector<bool> occupied;
    };
    std::vector<ZoneState> zones_;
    /// The floor plan's junction count: zones before it are junctions, from it corridors.
    std::size_t junction_count_{};
    /// The stall threshold, the corridor retry and the standing speed of the current step.
    std::uint64_t stall_steps_{}, retry_steps_{};
    float stop_speed_{};
    /// The blueprint's length scale, from the last configure(): world units per millimeter of
    /// the margins and tolerances below.
    float length_scale_{1};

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
                   std::span<const kinetra::Aabb> bodies) const;
    void protect_exits(const Requests &requests, Fleet &fleet, const PerTickSettings &motion,
                       const kinetra::SpatialGrid &index, std::span<const kinetra::Aabb> bodies, float reach,
                       const FloorPlan &floor) const;
    std::optional<kinetra::Aabb> exit_space(const FloorPlan &floor, const Mover &mover,
                                            const ZoneGeometry &zone, const PerTickSettings &motion) const;
};
} // namespace i4sim::detail
