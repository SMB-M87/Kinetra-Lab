#include "dotio/testing/bench_adapter.h"

#include <array>
#include <cstdint>
#include <cstdio>

namespace {
constexpr double floor_share = 0.5;
constexpr std::uint32_t seeds = 4;
constexpr std::uint64_t ticks = std::uint64_t{60} * 60;
constexpr std::array<int, 4> levels{0, 2, 3, 4};
}

int main() {
#ifndef NDEBUG
    std::puts("kinetra_dotio_strength_speed: skipped, a build with assertions times nothing");
    return 0;
#else
    using namespace dotio::testing;
    std::array<double, levels.size()> seconds{};
    for (std::uint32_t seed = 1; seed <= seeds; ++seed)
        for (std::size_t i = 0; i < levels.size(); ++i)
            seconds[i] += play_behavior(seed, dotio::Difficulty::hard, ticks, dotio::WanderMode::steering, {},
                                        nullptr, PlayerStrategy::walker, {}, levels[i])
                              .seconds;
    bool kept = true;
    for (std::size_t i = 1; i < levels.size(); ++i) {
        const double share = seconds[0] / seconds[i];
        std::printf("kinetra_dotio_strength_speed: level %d keeps %.1f %% of level 0's updates per second on "
                    "Hard (%.3f s against %.3f s; the floor is %.0f %%)\n",
                    levels[i], 100 * share, seconds[i], seconds[0], 100 * floor_share);
        kept = kept && share >= floor_share;
    }
    return kept ? 0 : 1;
#endif
}
