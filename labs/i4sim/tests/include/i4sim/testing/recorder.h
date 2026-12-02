#pragma once
// Records a seeded i4sim run as one comparable line, for the golden and pressure suites.
//
// The fingerprint depends on exact floating-point results. Builds without fast-math and
// without FMA contraction (the x86-64 default) reproduce it. A mismatch in the
// fingerprint alone, with equal totals, usually means a changed operation order.
#include "i4sim/simulation/events.h"
#include "i4sim/simulation/simulation.h"
#include "kinetra_lab/testing/test_support.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <span>
#include <sstream>
#include <string>
#include <string_view>

namespace i4sim::test {
/// Advances a simulation and fingerprints every mover's motion after each tick, so a
/// changed route shows even when the movers end at the same parking places.
class Recorder {
  public:
    /// Runs one tick and adds the position and velocity of every mover.
    void step(Simulation &simulation) {
        simulation.tick();
        for (const auto &mover : simulation.fleet().movers) {
            trajectory_.add(mover.body.position);
            trajectory_.add(mover.body.velocity);
        }
    }

    /// Runs `ticks` steps.
    void run(Simulation &simulation, std::uint64_t ticks) {
        for (std::uint64_t tick = 0; tick < ticks; ++tick)
            step(simulation);
    }

    /// The fingerprint of the trajectory recorded so far.
    kinetra_lab::testing::Fingerprint trajectory() const { return trajectory_; }

    /// Reduces the totals, the recorded trajectory and the open work to one line.
    std::string summary(const Simulation &simulation) const {
        auto state = trajectory_;
        double distance_mm = 0;
        for (const auto &mover : simulation.fleet().movers) {
            distance_mm += mover.distance;
            state.add(std::uint64_t{mover.moving()});
            state.add(mover.product.value_or(0));
        }
        std::uint64_t interactions = 0;
        for (const auto &producer : simulation.production().producers())
            interactions += producer.interactions;
        for (const auto &product : simulation.production().products()) {
            state.add(product.id);
            state.add(std::uint64_t(product.state));
            state.add(std::uint64_t{product.step});
        }
        std::ostringstream line;
        line << "ticks=" << simulation.ticks() << " completed=" << simulation.production().completed()
             << " collisions=" << simulation.motion().collisions()
             << " contact_ticks=" << simulation.motion().contact_ticks() << " interactions=" << interactions
             << " distance_mm=" << std::fixed << std::setprecision(3) << distance_mm
             << " trajectory=" << std::hex << std::setw(16) << std::setfill('0') << state.value();
        return line.str();
    }

  private:
    kinetra_lab::testing::Fingerprint trajectory_;
};

/// A fingerprint of a whole event log: every field of every event, in the log's order, so a
/// changed, added, dropped or reordered event shows. An absent value counts as all ones.
inline kinetra_lab::testing::Fingerprint event_log_fingerprint(std::span<const SimulationEvent> events) {
    constexpr std::uint64_t none = ~std::uint64_t{};
    kinetra_lab::testing::Fingerprint log;
    for (const auto &event : events) {
        log.add(event.tick);
        log.add(std::uint64_t(event.kind));
        log.add(event.plan);
        for (std::size_t side = 0; side < 2; ++side) {
            log.add(std::uint64_t{event.movers[side]});
            log.add(event.entry[side]);
            log.add(event.exit[side]);
        }
        log.add(event.end ? std::uint64_t(*event.end) : none);
        log.add(std::uint64_t{event.border});
        log.add(std::uint64_t{event.passing});
        log.add(event.stall ? event.stall->detected_at : none);
        log.add(event.stall ? std::uint64_t(event.stall->reason) : none);
        log.add(event.stall && event.stall->blocker ? std::uint64_t{*event.stall->blocker} : none);
        log.add(event.make_way_end ? std::uint64_t(*event.make_way_end) : none);
    }
    return log;
}

/// True when KINETRA_PRINT_GOLDEN=1 asks for the current lines.
inline bool print_lines() {
    const char *print = std::getenv("KINETRA_PRINT_GOLDEN");
    return print && std::string_view(print) == "1";
}

/// Compares the line of a finished scenario with `expected`; a mismatch shows both
/// lines. With KINETRA_PRINT_GOLDEN=1 it also prints the line, still comparing.
inline void check_line(std::string_view name, const std::string &actual, const std::string &expected) {
    if (print_lines())
        MESSAGE(name << "\n    \"" << actual << "\"");
    CHECK(actual == expected);
}
} // namespace i4sim::test
