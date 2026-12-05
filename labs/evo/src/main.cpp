#include "evo/lessons.h"
#include "evo/school/demo_teacher.h"
#include "evo/world.h"
#include "kinetra_lab/arguments.h"
#ifdef EVO_RUNTIME
#include "evo/presentation/session.h"
#include <kinetra/runtime/session.h>
#endif

#include <array>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
constexpr const char *usage =
    "Usage: kinetra_evo [--seed N] [--unschooled] [--frames N | --seconds N [--report N]]";

/// The columns of the census, each as wide as its heading needs.
constexpr std::array<std::string_view, 11> columns{"seconds", "creatures", "food",   "mean gen",
                                                   "max gen", "energy",    "births", "starved",
                                                   "aged",    "eaten",     "rescued"};
constexpr int column_width = 10;

void print_heading() {
    for (const auto column : columns)
        std::cout << std::setw(column_width) << column;
    std::cout << '\n';
}

void print_census(const evo::World &world) {
    const auto count = evo::census(world);
    const auto &tally = world.tally();
    const auto cell = [](auto value) { std::cout << std::setw(column_width) << value; };
    std::cout << std::fixed << std::setprecision(0);
    cell(world.seconds());
    cell(count.population);
    cell(count.food);
    std::cout << std::setprecision(2);
    cell(count.mean_generation);
    cell(count.max_generation);
    cell(count.mean_energy);
    cell(tally.births);
    cell(tally.starved);
    cell(tally.aged);
    cell(tally.eaten);
    cell(tally.rescued);
    std::cout << '\n';
}
/// The founder of a run: a random brain from `seed`, taught at Demo unless `schooled` is off.
/// Prints what the school did.
std::vector<evo::Founder> founders_for(std::uint32_t seed, bool schooled) {
    std::mt19937 random(seed);
    const evo::Schooling schooling;
    auto brain = evo::Brain::random(random, schooling.initial_scale);
    if (schooled) {
        const auto lessons = evo::school::watch_demo_showcases(seed);
        const auto taught = evo::teach(brain, lessons, schooling, random);
        std::cout << "School: " << lessons.size() << " lessons from Demo, error " << std::fixed
                  << std::setprecision(4) << taught.before << " before and " << taught.after << " after\n";
    } else {
        std::cout << "School: none, the founders start with random brains\n";
    }
    return {{brain, 0}};
}

/// Runs a meadow without a window for `seconds` simulated seconds and prints its census
/// every `report` of them.
void print_run(std::uint32_t seed, const std::vector<evo::Founder> &founders, std::uint64_t seconds,
               std::uint64_t report) {
    evo::World world(evo::WorldSettings{}, seed, founders);
    print_heading();
    print_census(world);
    // A census each time the simulated seconds pass the next multiple of the interval.
    const auto end = static_cast<double>(seconds);
    auto next_report = static_cast<double>(report);
    while (world.seconds() < end) {
        world.tick();
        if (world.seconds() >= next_report || world.seconds() >= end) {
            print_census(world);
            next_report += static_cast<double>(report);
        }
    }
}
} // namespace

int main(int argc, char **argv) {
    try {
        std::uint32_t seed = 1;
        std::optional<std::uint64_t> seconds;
        std::uint64_t report = 30;
        int frames = 0;
        bool schooled = true;
        for (int i = 1; i < argc; ++i) {
            const std::string option = argv[i];
            if (option == "--seed" && i + 1 < argc)
                seed = kinetra_lab::number_argument<std::uint32_t>(argv[++i], "Invalid seed");
            else if (option == "--seconds" && i + 1 < argc)
                seconds =
                    kinetra_lab::number_argument<std::uint64_t>(argv[++i], "Invalid seconds", 1, 10'000'000);
            else if (option == "--report" && i + 1 < argc)
                report = kinetra_lab::number_argument<std::uint64_t>(argv[++i], "Invalid report interval", 1,
                                                                     10'000'000);
            else if (option == "--frames" && i + 1 < argc)
                frames = kinetra_lab::number_argument<int>(argv[++i], "Invalid frame count", 1);
            else if (option == "--unschooled")
                schooled = false;
            else
                throw std::invalid_argument(usage);
        }
        if (seconds && frames)
            throw std::invalid_argument("--frames is for the window and --seconds for a run without one");
#ifndef EVO_RUNTIME
        if (!seconds)
            throw std::invalid_argument("This build has no window: pass --seconds N for a run without one");
#endif
        const auto founders = founders_for(seed, schooled);
        if (seconds) {
            print_run(seed, founders, *seconds, report);
            return 0;
        }
#ifdef EVO_RUNTIME
        kinetra::Runtime runtime("Evo");
        auto session = evo::create_session(seed, founders);
        kinetra::run_session(runtime, *session, frames);
#endif
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
