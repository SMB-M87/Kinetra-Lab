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
constexpr int repeats = 3;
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
    Reference reference;
    double idle = 0, fixed = 0;
    std::array<double, limits.size()> played{};
    for (std::uint32_t seed = 1; seed <= seeds; ++seed) {
        constexpr double never = std::numeric_limits<double>::infinity();
        double best_idle = never, best_fixed = never;
        std::array<double, limits.size()> best;
        best.fill(never);
        for (int repeat = 0; repeat < repeats; ++repeat) {
            best_fixed = std::min(best_fixed, reference.seconds());
            best_idle = std::min(best_idle, play(seed, 0));
            for (std::size_t i = 0; i < limits.size(); ++i)
                best[i] = std::min(best[i], play(seed, limits[i].level));
        }
        idle += best_idle;
        fixed += best_fixed;
        for (std::size_t i = 0; i < limits.size(); ++i)
            played[i] += best[i];
    }
    bool kept = std::isfinite(reference.result());
    for (std::size_t i = 0; i < limits.size(); ++i) {
        const double share = (played[i] - idle) / fixed;
        std::printf("kinetra_dotio_strength_speed: level %d adds %.1f %% of the reference work on Hard "
                    "(%.3f s over level 0's %.3f s, the reference takes %.3f s; the limit is %.0f %%, and "
                    "below %.0f %% nothing was searched)\n",
                    limits[i].level, 100 * share, played[i] - idle, idle, fixed, 100 * limits[i].share,
                    100 * least_share);
        kept = kept && share >= least_share && share <= limits[i].share;
    }
    return kept ? 0 : 1;
}
#endif
