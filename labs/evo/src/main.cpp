#include "evo/archive.h"
#include "evo/lessons.h"
#include "evo/school/demo_teacher.h"
#include "evo/school/dotio_teacher.h"
#include "evo/school/i4sim_teacher.h"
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
    "Usage: kinetra_evo [--seed N] [--school demo|dotio|i4sim|all | --unschooled] "
    "[--hunters demo|dotio|i4sim|random [--hunter-count N]] [--habitat meadow|maze] "
    "[--frames N | --seconds N "
    "[--report N] | --record FILE.gif "
    "[--seconds N] [--speed N] [--brain]] [--load FILE] [--save DIR [--save-every N]]";

/// The columns of the census, each as wide as its heading needs.
constexpr std::array<std::string_view, 17> columns{
    "seconds", "creatures", "demo", "dotio", "i4sim",   "food",    "mean gen", "max gen", "energy",
    "births",  "starved",   "aged", "eaten", "rescued", "hunters", "caught",   "calling"};
constexpr int column_width = 10;
/// Simulated seconds between two lines of the census unless --report says otherwise.
constexpr std::uint64_t default_report = 30;
/// Simulated seconds of Dotio a pupil watches.
constexpr double dotio_seconds = 120;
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
    // The living per school; a meadow without school counts as Demo's column.
    for (const std::size_t tribe :
         {evo::school::demo_tribe, evo::school::dotio_tribe, evo::school::i4sim_tribe})
        cell(tribe < count.tribes.size() ? count.tribes[tribe] : 0);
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
    cell(count.hunters);
    cell(tally.caught);
    cell(count.calling);
    std::cout << '\n';
}
/// Which schools the founders of a run go to.
enum class Schools { none, demo, dotio, i4sim, all };
/// Hunters at the start of a run with hunters, unless --hunter-count says otherwise.
constexpr int default_hunters = 8;

/// The school a run's hunter founder goes to, or a random brain without school.
enum class HunterSchool { random, demo, dotio, i4sim };

HunterSchool hunter_school_of(const std::string &name) {
    if (name == "random")
        return HunterSchool::random;
    if (name == "demo")
        return HunterSchool::demo;
    if (name == "dotio")
        return HunterSchool::dotio;
    if (name == "i4sim")
        return HunterSchool::i4sim;
    throw std::invalid_argument("Unknown hunter school " + name + ": demo, dotio, i4sim or random");
}

Schools schools_of(const std::string &name) {
    if (name == "demo")
        return Schools::demo;
    if (name == "dotio")
        return Schools::dotio;
    if (name == "i4sim")
        return Schools::i4sim;
    if (name == "all")
        return Schools::all;
    throw std::invalid_argument("Unknown school " + name + ": demo, dotio, i4sim or all");
}

evo::Habitat habitat_of(std::string_view name) {
    if (name == "meadow")
        return evo::Habitat::meadow;
    if (name == "maze")
        return evo::Habitat::maze;
    throw std::invalid_argument("Unknown habitat " + std::string(name) + ": meadow or maze");
}

/// A random brain from `random`, taught `lessons`; prints what the school did.
evo::Brain pupil(std::mt19937 &random, const evo::Lessons &lessons, std::string_view school) {
    const evo::Schooling schooling;
    auto brain = evo::Brain::random(random, schooling.initial_scale);
    const auto taught = evo::teach(brain, lessons, schooling, random);
    std::cout << "School: " << lessons.size() << " lessons from " << school << ", error " << std::fixed
              << std::setprecision(4) << taught.before << " before and " << taught.after << " after\n";
    return brain;
}

/// The founders of a run for `seed`: a pupil per school of `schools`, each of its own tribe,
/// or one random brain without school; with `hunters`, then a hunter founder, a pupil of that
/// school in the school's tribe.
std::vector<evo::Founder> founders_for(std::uint32_t seed, Schools schools,
                                       std::optional<HunterSchool> hunters) {
    std::mt19937 random(seed);
    std::vector<evo::Founder> founders;
    if (schools == Schools::demo || schools == Schools::all)
        founders.push_back(
            {pupil(random, evo::school::watch_demo_showcases(seed), "Demo"), evo::school::demo_tribe});
    if (schools == Schools::dotio || schools == Schools::all)
        founders.push_back({pupil(random, evo::school::watch_dotio({seed, dotio_seconds}), "Dotio"),
                            evo::school::dotio_tribe});
    if (schools == Schools::i4sim || schools == Schools::all)
        founders.push_back(
            {pupil(random, evo::school::watch_i4sim_showcases(seed), "i4sim"), evo::school::i4sim_tribe});
    if (founders.empty()) {
        std::cout << "School: none, the founders start with random brains\n";
        founders.push_back({evo::Brain::random(random, evo::Schooling{}.initial_scale), 0});
    }
    if (!hunters)
        return founders;
    // A stream of its own, so adding hunters changes no grazer founder.
    std::mt19937 hunter_random(seed + 1);
    const auto hunter = [&]() -> evo::Founder {
        switch (*hunters) {
        case HunterSchool::demo:
            return {pupil(hunter_random, evo::school::watch_demo_showcases(seed), "Demo for the hunters"),
                    evo::school::demo_tribe, evo::Role::hunter};
        case HunterSchool::dotio:
            return {pupil(hunter_random, evo::school::watch_dotio({seed, dotio_seconds}),
                          "Dotio for the hunters"),
                    evo::school::dotio_tribe, evo::Role::hunter};
        case HunterSchool::i4sim:
            return {pupil(hunter_random, evo::school::watch_i4sim_showcases(seed), "i4sim for the hunters"),
                    evo::school::i4sim_tribe, evo::Role::hunter};
        case HunterSchool::random:
            break;
        }
        std::cout << "Hunters: no school, the hunter founder starts with a random brain\n";
        return {evo::Brain::random(hunter_random, evo::Schooling{}.initial_scale), 0, evo::Role::hunter};
    }();
    founders.push_back(hunter);
    return founders;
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
    // Each creature once: the meadow makes the grazers first, then the hunters.
    start.settings.hunters = static_cast<int>(
        std::count_if(start.founders.begin(), start.founders.end(),
                      [](const evo::Founder &founder) { return founder.role == evo::Role::hunter; }));
    start.settings.founders = static_cast<int>(snapshot.creatures.size()) - start.settings.hunters;
    start.settings.rescue_below = start.settings.founders > 0 ? start.settings.rescue_below : 0;
    start.settings.population_limit =
        std::max(start.settings.population_limit, start.settings.founders + start.settings.hunters);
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
        bool brain = false;
        std::optional<Schools> schools;
        std::optional<HunterSchool> hunters;
        std::optional<int> hunter_count;
        auto habitat = evo::Habitat::meadow;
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
            else if (option == "--unschooled" && !schools)
                schools = Schools::none;
            else if (option == "--school" && i + 1 < argc && !schools)
                schools = schools_of(argv[++i]);
            else if (option == "--hunters" && i + 1 < argc)
                hunters = hunter_school_of(argv[++i]);
            else if (option == "--hunter-count" && i + 1 < argc)
                hunter_count = kinetra_lab::number_argument<int>(argv[++i], "Invalid hunter count", 1, 1000);
            else if (option == "--habitat" && i + 1 < argc)
                habitat = habitat_of(argv[++i]);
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
        if (load && (schools || hunters))
            throw std::invalid_argument("--load starts from a stored generation, so --school, --unschooled "
                                        "and --hunters have no meaning");
        if (hunter_count && !hunters)
            throw std::invalid_argument("--hunter-count is for --hunters SCHOOL");
#ifndef EVO_RUNTIME
        if (!seconds || record)
            throw std::invalid_argument("This build has no window: pass --seconds N for a run without one");
#endif
        auto start =
            load ? loaded(*load) : Start{founders_for(seed, schools.value_or(Schools::all), hunters), {}};
        if (hunters)
            start.settings.hunters = hunter_count.value_or(default_hunters);
        start.settings.habitat = habitat;
        if (habitat == evo::Habitat::maze)
            std::cout << "Habitat: maze\n";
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
