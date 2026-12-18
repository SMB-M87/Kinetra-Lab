#pragma once
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/shuttle.h"
#include "i4sim/simulation/detail/stall_detector.h"

#include <kinetra/simulation/make_way.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
/// Advances temporary parking trips based on episodes from StallDetector.
class MakeWay {
  public:
    /// Advances existing trips, then considers new requests if enabled.
    void update(Goals &goals, std::span<const Product> products, const Shuttle &shuttle,
                const StallDetector &stalls);

    /// True if the route avoids currently enabled zones and their reserved exits,
    /// or withdraws outward from an area the mover already overlaps.
    static bool traffic_clear(const Goals &goals, const Mover &mover, std::span<const Vec2> route);
    /// True if dropping a waypoint keeps the new first leg clear of live footprints
    /// and the remaining route clear of traffic reservations. The caller checks static
    /// floor clearance of the new leg. `remaining` must contain at least one point.
    static bool shortcut_clear(const Goals &goals, const Mover &mover, std::span<const Vec2> remaining);

    /// What changes while it runs, as lines of state text (kinetra/simulation/state_text.h), and
    /// back into one built from the same blueprint and settings (Simulation::store()).
    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t movers);

  private:
    kinetra::MakeWay lifecycle_;
    /// Per mover whose trip ended while it still yields, the tick since which it stands still on
    /// its own: neither driving nor held.
    std::vector<std::optional<std::uint64_t>> ended_;
    /// Gives a yielding mover back to the factory when it is stranded after its trip ended: it
    /// has stood still on its own for `PerTickSettings::stranded` steps, or driven as many without
    /// route progress (`RouteProgress::no_progress`). Its way stays blocked, often by the mover it
    /// made way for, which in turn waits for it, or by one bound for the place behind it, which
    /// it meets nose to nose. Without a product it heads for its parking place; with one,
    /// production resumes it. A mover the operator holds is not stranded.
    void release_stranded(Goals &goals);
};
} // namespace i4sim::detail
