#include "i4sim/testing/floor_changes.h"
#include "i4sim/testing/floors.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>

using namespace i4sim;

TEST_CASE("hundreds of seeds of random edits at random ticks keep every rule") {
    std::size_t runs = 0, changes = 0;
    std::uint64_t steps = 0;
    for (const auto &floor : test::shipped_floors()) {
        const auto name = floor.stem().string();
        CAPTURE(name);
        const bool largest = name == "8640x4800", large = name == "3840x2400" || name == "4320x2400";
        const std::uint32_t seeds = largest ? 4 : 30;
        const std::uint64_t ticks = largest ? 1000 : large ? 3000 : 9000;
        for (std::uint32_t seed = 101; seed < 101 + seeds; ++seed) {
            CAPTURE(seed);
            const auto outcome =
                test::run_random_edits({.floor = floor,
                                        .seed = seed,
                                        .motion = seed % 2 ? MotionSettings{} : test::every_switch(),
                                        .ticks = ticks,
                                        .longest_pause = 600,
                                        .disturb = true});
            ++runs;
            changes += outcome.changes;
            steps += outcome.steps;
            CHECK_MESSAGE(outcome.faults.empty(), (outcome.faults.empty() ? "" : outcome.faults.front()));
        }
    }
    CHECK(runs >= 300);
    CHECK(changes >= 2000);
    CHECK(steps >= 500);
}
