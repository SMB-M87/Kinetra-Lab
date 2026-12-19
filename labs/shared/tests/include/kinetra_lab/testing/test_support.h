#pragma once

#include <kinetra/simulation/fingerprint.h>
#include <kinetra/simulation/passing_coordinator.h>

#include <cstddef>
#include <cstdint>

namespace kinetra_lab::testing {

inline constexpr int long_run_ticks = 100'000;

struct PassingTally {
    std::size_t formed{}, crossings{}, completed{}, obstructed{}, other_ends{};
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

}
