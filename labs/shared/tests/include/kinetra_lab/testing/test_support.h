#pragma once

#include <kinetra/simulation/fingerprint.h>
#include <kinetra/simulation/passing_coordinator.h>

#include <cstddef>
#include <cstdint>

/// Helpers shared by Lab tests and benchmarks through the `kinetra_lab_testing` target: a
/// tally of passing events. The fingerprint of a seeded run is Kinetra's
/// (`kinetra/simulation/fingerprint.h`), included here for the tests that use it.
/// Applications can use this header independently of one another.
namespace kinetra_lab::testing {

/// Default number of fixed simulation updates in a sustained headless workload.
inline constexpr int long_run_ticks = 100'000;

/// What a kinetra::PassingCoordinator did over a run, counted from its events.
struct PassingTally {
    /// Plans that formed, crossings that began, and ended plans by outcome: completed,
    /// obstructed, and every other end.
    std::size_t formed{}, crossings{}, completed{}, obstructed{}, other_ends{};
    /// Counts one event of a tick.
    void count(const kinetra::PassingEvent &event) {
        if (event.kind == kinetra::PassingEventKind::formed)
            ++formed;
        else if (event.kind == kinetra::PassingEventKind::crossing)
            ++crossings;
        else if (event.outcome == kinetra::PassingOutcome::completed)
            ++completed;
        else if (event.outcome == kinetra::PassingOutcome::obstructed)
            ++obstructed;
        else
            ++other_ends;
    }
};

} // namespace kinetra_lab::testing
