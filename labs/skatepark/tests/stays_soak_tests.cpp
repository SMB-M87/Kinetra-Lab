#include "built_parks.h"
#include "riders_helpers.h"

#include <kinetra/experiment/runner.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <string>
#include <vector>

using namespace skatepark;
using namespace skatepark::testing;

namespace {

#if defined(NDEBUG) && !defined(_WIN32)
constexpr bool counts_here = true;
#else
constexpr bool counts_here = false;
#endif

constexpr float never_longer = 7;

struct Crowd {
    std::size_t riders;
    int seconds;
    std::uint32_t first_seed, last_seed;
    std::ptrdiff_t most_long_stays;
};

struct Seen {
    std::size_t riders{}, without_a_part{};
    std::uint64_t falls{};
    float nearest{}, longest{};
};

void count_long_stays(const std::vector<KeptPark> &parks, const Crowd &crowd) {
    if (!counts_here) {
        MESSAGE("counted in a release build on Linux only");
        return;
    }
    kinetra::Experiment experiment;
    experiment.variants = {"as it is"};
    for (const auto &kept : parks)
        experiment.scenarios.push_back(kept.name);
    experiment.seeds.resize(crowd.last_seed - crowd.first_seed + 1);
    std::iota(experiment.seeds.begin(), experiment.seeds.end(), crowd.first_seed);
    const auto runs = kinetra::experiment_runs(experiment);
    const auto seen =
        kinetra::run_experiment(runs, kinetra::default_jobs(), [&](const kinetra::ExperimentRun &run) {
            Watch watch(parks[run.scenario].park, crowd.riders, run.seed);
            watch.go(crowd.seconds);
            return Seen{.riders = watch.riders.count(),
                        .without_a_part = riders_without_a_part(watch),
                        .falls = watch.falls(),
                        .nearest = watch.nearest,
                        .longest = watch.longest};
        });
    std::ptrdiff_t long_stays = 0;
    float longest = 0;
    for (std::size_t i = 0; i < runs.size(); ++i) {
        const auto &name = parks[runs[i].scenario].name;
        const auto seed = runs[i].seed;
        CAPTURE(name);
        CAPTURE(seed);
        CHECK(seen[i].riders == crowd.riders);
        CHECK(seen[i].falls == 0);
        CHECK(seen[i].nearest >= 2 * Riders::room);
        CHECK(seen[i].without_a_part == 0);
        CHECK(seen[i].longest <= never_longer);
        longest = std::max(longest, seen[i].longest);
        if (seen[i].longest > longest_stay) {
            ++long_stays;
            MESSAGE(name << ", seed " << seed << ": a stay of " << seen[i].longest << " s");
        }
    }
    MESSAGE(long_stays << " of " << runs.size() << " runs with a stay over " << longest_stay << " s, at most "
                       << crowd.most_long_stays << "; the longest " << longest << " s");
    CHECK(long_stays <= crowd.most_long_stays);
}

}

TEST_CASE(
    "Eight riders in the ten built parks hardly ever stay in one place for over 5 s, and never over 7 s") {
    const auto parks = built_parks();
    REQUIRE(parks.size() == 10);
    count_long_stays(parks,
                     {.riders = 8, .seconds = 120, .first_seed = 31, .last_seed = 60, .most_long_stays = 3});
}

TEST_CASE(
    "Three riders who share the only part hardly ever stay in one place for over 5 s, and never over 7 s") {
    count_long_stays(
        {{"One bump", bump_aslant(12), {}}},
        {.riders = 3, .seconds = 60, .first_seed = 601, .last_seed = 1200, .most_long_stays = 6});
}
