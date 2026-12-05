// The speed floor of the pursuit search (#248): at strength 2, Dotio keeps at least half of
// level 0's updates per second on Hard. A regression in the search's cost fails here. It times
// the simulation updates alone (BehaviorRun::seconds, without the scripted player), on the
// same seeds, the two strengths in turn so that a busy machine slows both alike. Only an
// optimized build measures anything: a build with assertions prints that it skipped.
#include "dotio/testing/bench_adapter.h"

#include <cstdint>
#include <cstdio>

namespace {
/// The share of level 0's updates per second that level 2 must keep.
constexpr double floor_share = 0.5;
/// Seeds and simulated seconds per seed: a few seconds of wall time in Release.
constexpr std::uint32_t seeds = 4;
constexpr std::uint64_t ticks = std::uint64_t{60} * 60;
} // namespace

int main() {
#ifndef NDEBUG
    std::puts("kinetra_dotio_strength_speed: skipped, a build with assertions times nothing");
    return 0;
#else
    using namespace dotio::testing;
    double level_0 = 0, level_2 = 0;
    for (std::uint32_t seed = 1; seed <= seeds; ++seed) {
        level_0 += play_behavior(seed, dotio::Difficulty::hard, ticks, dotio::WanderMode::steering, {},
                                 nullptr, PlayerStrategy::walker, {}, 0)
                       .seconds;
        level_2 += play_behavior(seed, dotio::Difficulty::hard, ticks, dotio::WanderMode::steering, {},
                                 nullptr, PlayerStrategy::walker, {}, 2)
                       .seconds;
    }
    // Updates per second are ticks over seconds, and both strengths ran as many ticks.
    const double share = level_0 / level_2;
    std::printf("kinetra_dotio_strength_speed: level 2 keeps %.1f %% of level 0's updates per second on Hard "
                "(%.3f s against %.3f s; the floor is %.0f %%)\n",
                100 * share, level_2, level_0, 100 * floor_share);
    return share >= floor_share ? 0 : 1;
#endif
}
