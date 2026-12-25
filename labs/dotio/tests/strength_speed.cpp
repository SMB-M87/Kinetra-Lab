#include "dotio/testing/bench_adapter.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <vector>

#ifndef NDEBUG
int main() {
    std::puts("kinetra_dotio_strength_speed: skipped, a build with assertions times nothing");
    return 0;
}
#else
namespace {
constexpr std::uint32_t seeds = 4;
constexpr std::uint64_t ticks = std::uint64_t{60} * 60;
constexpr int repeats = 12;
constexpr std::uint64_t reference_rounds = 4'400'000;

constexpr double least_share = 0.05;

struct Limit {
    int level;
    double share;
};
constexpr std::array<Limit, 3> limits{{{2, 0.35}, {3, 0.70}, {4, 0.95}}};

class Reference {
  public:
    Reference() : table_(std::size_t{1} << 18) {
        for (auto &entry : table_)
            entry = step();
    }

    double seconds() {
        const auto started = std::chrono::steady_clock::now();
        for (std::uint64_t round = 0; round < reference_rounds; ++round) {
            for (int i = 0; i < 12; ++i)
                step();
            auto &entry = table_[state_ % table_.size()];
            state_ += entry;
            entry = state_;
            for (int i = 0; i < 3; ++i)
                chain_ = 1.0 / (chain_ + double(state_ % 16 + 1));
        }
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    }
    double result() const { return chain_ + double(state_ % 16); }

  private:
    std::uint64_t step() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 7;
        state_ ^= state_ << 17;
        return state_;
    }

    std::uint64_t state_ = 0x9e3779b97f4a7c15ULL;
    double chain_ = 1;
    std::vector<std::uint64_t> table_;
};

double play(std::uint32_t seed, int level) {
    using namespace dotio::testing;
    return play_behavior(seed, dotio::Difficulty::hard, ticks, dotio::WanderMode::steering, {}, nullptr,
                         PlayerStrategy::walker, {}, level)
        .seconds;
}
}

int main() {
    constexpr double never = std::numeric_limits<double>::infinity();
    struct Best {
        double fixed = never, idle = never;
        std::array<double, limits.size()> played{never, never, never};
    };
    Reference reference;
    std::array<Best, seeds> best;
    std::array<double, limits.size()> lowest{never, never, never}, highest{-never, -never, -never};
    for (int repeat = 0; repeat < repeats; ++repeat) {
        double fixed = 0, idle = 0;
        std::array<double, limits.size()> played{};
        for (std::uint32_t seed = 1; seed <= seeds; ++seed) {
            auto &least = best[seed - 1];
            const auto keep = [](double &lowest_time, double &sum, double seconds) {
                lowest_time = std::min(lowest_time, seconds);
                sum += seconds;
            };
            keep(least.fixed, fixed, reference.seconds());
            keep(least.idle, idle, play(seed, 0));
            for (std::size_t i = 0; i < limits.size(); ++i)
                keep(least.played[i], played[i], play(seed, limits[i].level));
        }
        for (std::size_t i = 0; i < limits.size(); ++i) {
            const double share = (played[i] - idle) / fixed;
            lowest[i] = std::min(lowest[i], share);
            highest[i] = std::max(highest[i], share);
        }
    }
    double fixed = 0, idle = 0;
    std::array<double, limits.size()> played{};
    for (const auto &least : best) {
        fixed += least.fixed;
        idle += least.idle;
        for (std::size_t i = 0; i < limits.size(); ++i)
            played[i] += least.played[i];
    }
    bool kept = std::isfinite(reference.result());
    for (std::size_t i = 0; i < limits.size(); ++i) {
        const double share = (played[i] - idle) / fixed;
        std::printf("kinetra_dotio_strength_speed: level %d adds %.1f %% of the reference work on Hard "
                    "(%.3f s over level 0's %.3f s, the reference takes %.3f s; the limit is %.0f %%, and "
                    "below %.0f %% the level did not play as one that searches; one repeat alone gave %.1f "
                    "to %.1f %%)\n",
                    limits[i].level, 100 * share, played[i] - idle, idle, fixed, 100 * limits[i].share,
                    100 * least_share, 100 * lowest[i], 100 * highest[i]);
        kept = kept && share >= least_share && share <= limits[i].share;
    }
    return kept ? 0 : 1;
}
#endif
