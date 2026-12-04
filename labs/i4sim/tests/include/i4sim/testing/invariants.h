#pragma once
// i4sim's invariants, checked after every tick of every run kinetra_bench makes (#243): rules
// that hold for any correct implementation, so that a violation is a failure whatever the
// objective says, and names its run and its tick.
#include "i4sim/simulation/simulation.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace i4sim::test {
/// The invariants InvariantChecker counts.
enum class Invariant {
    /// No two movers touch and no mover touches a border, while SAFETY STOP is on: a contact
    /// the simulation's contact search found (`MotionStep::contact_ticks()`), one per pair and
    /// tick. With SAFETY STOP off, contacts are a metric, not a violation.
    overlap,
    /// Every mover's position, velocity and acceleration are finite and its center lies on the
    /// floor; a mover that touched nothing in the tick moves at most at the top speed and
    /// accelerates at most at the limit. A contact's resolution sets velocities by an impulse,
    /// not by steering, so a mover in contact may exceed them for that tick: contacts are the
    /// overlap invariant's, and with SAFETY STOP off a metric.
    motion,
    /// Every product opened is open or completed, once: open products have distinct ids,
    /// the open and completed ones together are as many as the highest id opened so far,
    /// a mover and the product it carries name each other, and a producer's queue and the
    /// product it processes name open products assigned to that producer, each in one queue.
    conservation,
};
/// Every Invariant, in its order.
inline constexpr std::array<Invariant, 3> invariants{Invariant::overlap, Invariant::motion,
                                                     Invariant::conservation};
/// The invariant's name in runs.csv and in a report: `overlap`, `motion`, `conservation`.
std::string_view invariant_name(Invariant invariant);

/// Relative tolerance on the top speed and the acceleration limit: a float vector scaled to a
/// limit can come out a few units in the last place above it, about 1e-7 of it.
inline constexpr double limit_tolerance = 1e-5;

/// Checks i4sim's invariants on one simulation after every tick, against the motion settings
/// the run was asked for, not those the simulation reports, so that a simulation that leaves
/// SAFETY STOP out while its settings say it is on is caught. Counts the violations per
/// invariant and keeps the first: its tick and what it was. Only reads the simulation.
/// Thread-safe for distinct instances.
class InvariantChecker {
  public:
    /// `expected` are the run's motion settings: SAFETY STOP's switch as `safety_stop_on()` reads
    /// it, off under guaranteed avoidance, the top speed and the
    /// acceleration limit. `floor` is the floor's size in millimeters, positive. The top speed
    /// allows for SAFETY STOP's cut move, which takes along the leftover of earlier moves
    /// (`RouteProgress::carry`): under half the spacing of floats at the position on each
    /// axis, so shorter than that spacing at the floor's far corner (0.98 micrometers on a
    /// floor of 8640 mm). Throws std::invalid_argument for a floor that is not positive.
    InvariantChecker(const MotionSettings &expected, kinetra::Vec2 floor);

    /// Checks the simulation after a tick; always the same simulation, which has as many
    /// movers at every observation.
    void observe(const Simulation &simulation);

    /// Violations of `invariant` so far: contact pair-ticks for `overlap`, mover-ticks for
    /// `motion`, ticks for `conservation`.
    std::uint64_t violations(Invariant invariant) const { return counts_[std::size_t(invariant)]; }
    /// Violations of every invariant together.
    std::uint64_t violations() const;
    /// The tick of the first violation; none while there was none.
    std::optional<std::uint64_t> first_tick() const { return first_tick_; }
    /// The first violation for a reader, as `overlap at tick 812: 1 pair touching with SAFETY
    /// STOP on`; empty while there was none.
    const std::string &first_violation() const { return first_; }

  private:
    void violate(Invariant invariant, std::uint64_t tick, std::uint64_t count, const std::string &what);
    void check_overlap(const Simulation &simulation);
    void check_motion(const Simulation &simulation);
    void check_conservation(const Simulation &simulation);

    bool safety_stop_;
    float speed_, acceleration_;
    /// The top speed and acceleration with their tolerances, in millimeters per step and per
    /// step squared.
    double top_speed_, top_acceleration_;
    kinetra::Vec2 floor_;
    std::array<std::uint64_t, invariants.size()> counts_{};
    std::optional<std::uint64_t> first_tick_;
    std::string first_;
    /// Contact pair-ticks the simulation had counted at the last observation.
    std::uint64_t contact_ticks_{};
    /// The highest product id opened so far.
    std::uint64_t opened_{};
    /// Per tick: the open products' ids with their index, sorted, and per open product
    /// whether a queue named it. Kept for their storage.
    std::vector<std::pair<std::uint64_t, std::size_t>> open_;
    std::vector<bool> queued_;
};
} // namespace i4sim::test
