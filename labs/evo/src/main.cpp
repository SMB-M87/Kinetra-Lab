#include "evo/archive.h"
#include "evo/lessons.h"
#include "evo/school/demo_teacher.h"
#include "evo/world.h"
#include "kinetra_lab/arguments.h"
#ifdef EVO_RUNTIME
#include "evo/presentation/recording.h"
#include "evo/presentation/session.h"
#include <kinetra/runtime/session.h>
#endif

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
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
    "Usage: kinetra_evo [--seed N] [--unschooled] [--frames N | --seconds N [--report N] | --record FILE.gif "
    "[--seconds N] [--speed N] [--brain]] [--load FILE] [--save DIR [--save-every N]]";

/// The columns of the census, each as wide as its heading needs.
constexpr std::array<std::string_view, 11> columns{"seconds", "creatures", "food",   "mean gen",
                                                   "max gen", "energy",    "births", "starved",
                                                   "aged",    "eaten",     "rescued"};
constexpr int column_width = 10;
/// Simulated seconds between two lines of the census unless --report says otherwise.
constexpr std::uint64_t default_report = 30;
/// Simulated seconds between two stored generations unless --save-every says otherwise.
constexpr std::uint64_t default_keep = 60;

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

/// What a run starts from: its founders, and the settings of its meadow.
struct Start {
    std::vector<evo::Founder> founders;
    evo::WorldSettings settings;
};

/// A stored generation as the start of a run: its brains as founders, and settings that put
/// each of them in the meadow once, exactly as stored.
Start loaded(const std::string &path) {
    std::ifstream file(path);
    if (!file)
        throw std::runtime_error("Cannot read " + path);
    const auto snapshot = evo::read(file);
    if (snapshot.creatures.empty())
        throw std::runtime_error("The generation in " + path + " holds no creature");
    Start start{evo::founders(snapshot), {}};
    start.settings.founders = static_cast<int>(snapshot.creatures.size());
    start.settings.population_limit = std::max(start.settings.population_limit, start.settings.founders);
    start.settings.mutate_founders = false;
    std::cout << "Loaded " << snapshot.creatures.size() << " creatures of seed " << snapshot.seed
              << " at tick " << snapshot.tick << " from " << path << '\n';
    return start;
}

/// Writes the creatures of `world` into `directory` as evo-seed<seed>-<seconds>s.evo.
void save(const evo::World &world, std::uint32_t seed, const std::filesystem::path &directory,
          std::uint64_t seconds) {
    std::filesystem::create_directories(directory);
    const auto path =
        directory / ("evo-seed" + std::to_string(seed) + "-" + std::to_string(seconds) + "s.evo");
    std::ofstream file(path);
    evo::write(file, evo::snapshot(world, seed));
    file.flush();
    if (!file)
        throw std::runtime_error("Cannot write " + path.string());
}

/// Runs a meadow without a window for `seconds` simulated seconds and prints its census
/// every `report` of them; with a directory in `keep`, stores the generation there every
/// `keep_every` simulated seconds and at the end.
void print_run(std::uint32_t seed, const Start &start, std::uint64_t seconds, std::uint64_t report,
               const std::optional<std::string> &keep, std::uint64_t keep_every) {
    evo::World world(start.settings, seed, start.founders);
    print_heading();
    print_census(world);
    // A census, and a stored generation, each time the simulated seconds pass the next
    // multiple of its interval.
    const auto end = static_cast<double>(seconds);
    auto next_report = report, next_keep = keep_every;
    std::uint64_t kept = 0;
    while (world.seconds() < end) {
        world.tick();
        const bool last = world.seconds() >= end;
        if (world.seconds() >= static_cast<double>(next_report) || last) {
            print_census(world);
            next_report += report;
        }
        if (keep && (world.seconds() >= static_cast<double>(next_keep) || last)) {
            save(world, seed, *keep, last ? seconds : next_keep);
            next_keep += keep_every;
            ++kept;
        }
    }
    if (keep)
        std::cout << "Stored " << kept << " generations in " << *keep << '\n';
}
} // namespace

int main(int argc, char **argv) {
    try {
        std::uint32_t seed = 1;
        std::optional<std::uint64_t> seconds;
        std::optional<std::uint64_t> report;
        int frames = 0;
        bool schooled = true, brain = false;
        std::optional<std::string> record;
        std::optional<int> speed;
        std::optional<std::string> load, keep;
        std::optional<std::uint64_t> keep_every;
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
            else if (option == "--record" && i + 1 < argc)
                record = argv[++i];
            else if (option == "--speed" && i + 1 < argc)
                speed = kinetra_lab::number_argument<int>(argv[++i], "Invalid speed", 1, 1000);
            else if (option == "--load" && i + 1 < argc)
                load = argv[++i];
            else if (option == "--save" && i + 1 < argc)
                keep = argv[++i];
            else if (option == "--save-every" && i + 1 < argc)
                keep_every = kinetra_lab::number_argument<std::uint64_t>(argv[++i], "Invalid save interval",
                                                                         1, 10'000'000);
            else if (option == "--brain")
                brain = true;
            else if (option == "--unschooled")
                schooled = false;
            else
                throw std::invalid_argument(usage);
        }
        if (seconds && frames)
            throw std::invalid_argument("--frames is for the window and --seconds for a run without one");
        if (!record && (speed || brain))
            throw std::invalid_argument("--speed and --brain are for --record FILE.gif");
        if (record && (frames || report))
            throw std::invalid_argument("--record takes --seconds, --speed and --brain only");
        if (keep_every && !keep)
            throw std::invalid_argument("--save-every is for --save DIR");
        if (keep && (!seconds || record))
            throw std::invalid_argument("--save DIR is for a run without a window: pass --seconds N");
        if (load && !schooled)
            throw std::invalid_argument(
                "--load starts from a stored generation, so --unschooled has no meaning");
#ifndef EVO_RUNTIME
        if (!seconds || record)
            throw std::invalid_argument("This build has no window: pass --seconds N for a run without one");
#endif
        const auto start = load ? loaded(*load) : Start{founders_for(seed, schooled), {}};
        if (seconds && !record) {
            print_run(seed, start, *seconds, report.value_or(default_report), keep,
                      keep_every.value_or(default_keep));
            return 0;
        }
#ifdef EVO_RUNTIME
        kinetra::Runtime runtime("Evo");
        auto session = evo::create_session(seed, start.founders, start.settings);
        if (record) {
            std::ofstream file(*record, std::ios::binary);
            if (!file)
                throw std::runtime_error("Cannot write " + *record);
            evo::Recording recording;
            if (seconds)
                recording.seconds = static_cast<double>(*seconds);
            recording.speed = speed.value_or(recording.speed);
            recording.brain = brain;
            const auto filmed = evo::record(runtime, *session, recording, file);
            file.flush();
            if (!file)
                throw std::runtime_error("Cannot write " + *record);
            std::cout << "Filmed " << filmed << " frames into " << *record << '\n';
            return 0;
        }
        kinetra::run_session(runtime, *session, frames);
#endif
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
