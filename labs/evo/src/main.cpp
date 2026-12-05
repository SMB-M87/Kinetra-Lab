#include "evo/archive.h"
#include "evo/code.h"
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
#include <iterator>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
constexpr const char *usage =
    "Usage: kinetra_evo [--seed N] [--school demo|dotio|i4sim|all | --unschooled] "
    "[--hunters demo|dotio|i4sim|random [--hunter-count N]] [--duel CODE CODE] [--imitation] [--experience] "
    "[--habitat "
    "meadow|maze|rift] [--tools] "
    "[--frames N | --seconds N "
    "[--report N] | --record FILE.gif "
    "[--seconds N] [--speed N] [--brain]] [--load FILE] [--save DIR [--save-every N]] [--code]\n"
    "       kinetra_evo --tournament CODE CODE CODE [CODE ...] --seconds N "
    "[--seed N] [--habitat meadow|maze|rift] [--imitation] [--experience] [--tools]";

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
    if (name == "rift")
        return evo::Habitat::rift;
    throw std::invalid_argument("Unknown habitat " + std::string(name) + ": meadow, maze or rift");
}

std::string_view habitat_name(evo::Habitat habitat) {
    switch (habitat) {
    case evo::Habitat::meadow:
        return "meadow";
    case evo::Habitat::maze:
        return "maze";
    case evo::Habitat::rift:
        return "rift";
    }
    throw std::invalid_argument("Unknown habitat");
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

/// Step of gradient descent toward a better fed neighbor with --imitation: of 0.01 to 0.3,
/// 0.03 let random brains eat the most (README).
constexpr float imitation_rate = 0.03f;
/// A recent exploratory decision gets one small lesson after a meal.
constexpr float experience_rate = 0.1f;

/// Creatures per grazer and per hunter code at the start of a duel.
constexpr int duel_grazers = 24, duel_hunters = 8;

/// The text of a creature code given as itself, or as the path of a file that holds it.
std::string code_text(const std::string &given) {
    if (given.starts_with("EVO"))
        return given;
    std::ifstream file(given);
    if (!file)
        throw std::runtime_error("Cannot read " + given + ": give a creature code or a file that holds one");
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

/// A duel: the first creature founds tribe 0, the second's tribe 1, as exact copies,
/// without school and without rescue, so a line that dies out has lost.
Start duel_start(const std::array<evo::Decoded, 2> &duelists) {
    Start start;
    start.settings.founders = start.settings.hunters = 0;
    for (std::size_t side = 0; side < duelists.size(); ++side) {
        const auto &decoded = duelists[side];
        start.founders.push_back({decoded.brain, static_cast<std::uint8_t>(side), decoded.role});
        (decoded.role == evo::Role::hunter ? start.settings.hunters : start.settings.founders) +=
            decoded.role == evo::Role::hunter ? duel_hunters : duel_grazers;
    }
    if (start.settings.founders == 0)
        throw std::invalid_argument("Two hunters cannot duel: a duel needs a grazer");
    start.settings.mutate_founders = false;
    start.settings.rescue_below = start.settings.hunter_rescue_below = 0;
    return start;
}

Start read_duel(const std::array<std::string, 2> &given) {
    std::array<evo::Decoded, 2> duelists;
    for (std::size_t side = 0; side < given.size(); ++side) {
        try {
            duelists[side] = evo::decode(code_text(given[side]));
        } catch (const std::invalid_argument &error) {
            throw std::invalid_argument(std::string(side == 0 ? "The first" : "The second") +
                                        " duelist: " + error.what());
        }
    }
    auto start = duel_start(duelists);
    std::cout << "Duel: tribe 0 (red) against tribe 1 (blue)\n";
    return start;
}

enum class DuelOutcome { first, draw, second };

struct DuelResult {
    std::array<std::size_t, 2> living{}, started{};

    /// The side with more living for each it started with wins.
    DuelOutcome outcome() const {
        // Cross-multiplied, so equal shares are a draw without a division.
        const auto first = living[0] * started[1], second = living[1] * started[0];
        return first > second ? DuelOutcome::first : first < second ? DuelOutcome::second : DuelOutcome::draw;
    }
};

/// Count the living of each side of a duel, against how many it started with.
DuelResult duel_result(const evo::World &world, const Start &start) {
    DuelResult result;
    for (const auto &founder : start.founders)
        result.started[founder.tribe] =
            static_cast<std::size_t>(founder.role == evo::Role::hunter ? duel_hunters : duel_grazers);
    for (const auto &creature : world.creatures())
        if (creature.tribe < result.living.size())
            ++result.living[creature.tribe];
    return result;
}

void print_verdict(const evo::World &world, const Start &start) {
    const auto result = duel_result(world, start);
    const auto outcome = result.outcome();
    std::cout << "Duel after " << std::fixed << std::setprecision(0) << world.seconds() << " s: tribe 0 "
              << result.living[0] << " of " << result.started[0] << ", tribe 1 " << result.living[1] << " of "
              << result.started[1] << ": "
              << (outcome == DuelOutcome::first    ? "tribe 0 wins"
                  : outcome == DuelOutcome::second ? "tribe 1 wins"
                                                   : "a draw")
              << '\n';
}

struct TournamentRules {
    std::uint32_t seed;
    std::uint64_t seconds;
    evo::Habitat habitat;
    float imitation_rate;
    float experience_rate;
    bool tools;
};

struct Standing {
    std::size_t entry;
    std::size_t wins{}, draws{}, losses{};

    std::size_t points() const {
        constexpr std::size_t win_points = 3;
        return win_points * wins + draws;
    }
};

void score_leg(DuelOutcome outcome, Standing &first, Standing &second) {
    switch (outcome) {
    case DuelOutcome::first:
        ++first.wins;
        ++second.losses;
        break;
    case DuelOutcome::draw:
        ++first.draws;
        ++second.draws;
        break;
    case DuelOutcome::second:
        ++first.losses;
        ++second.wins;
        break;
    }
}

DuelResult tournament_leg(const evo::Decoded &first, const evo::Decoded &second,
                          const TournamentRules &rules) {
    auto start = duel_start({first, second});
    start.settings.habitat = rules.habitat;
    start.settings.imitation_rate = rules.imitation_rate;
    start.settings.experience_rate = rules.experience_rate;
    start.settings.tools = rules.tools;
    evo::World world(start.settings, rules.seed, start.founders);
    while (world.seconds() < static_cast<double>(rules.seconds))
        world.tick();
    return duel_result(world, start);
}

std::vector<evo::Decoded> tournament_entries(const std::vector<std::string> &given) {
    std::vector<evo::Decoded> entries;
    entries.reserve(given.size());
    for (const auto &input : given) {
        const auto label = "Tournament entry " + std::to_string(entries.size() + 1) + ": ";
        try {
            const auto entry = evo::decode(code_text(input));
            if (entry.role != evo::Role::grazer)
                throw std::invalid_argument("only grazers can enter");
            entries.push_back(entry);
        } catch (const std::invalid_argument &error) {
            throw std::invalid_argument(label + error.what());
        } catch (const std::runtime_error &error) {
            throw std::runtime_error(label + error.what());
        }
    }
    return entries;
}

void print_standings(std::vector<Standing> &standings) {
    // Keep input order within a tie and give tied entries the same place.
    std::stable_sort(standings.begin(), standings.end(), [](const Standing &left, const Standing &right) {
        return left.points() > right.points();
    });
    const auto cell = [](const auto &value) { std::cout << std::setw(9) << value; };
    for (const auto heading : {"Rank", "Entry", "Wins", "Draws", "Losses", "Points"})
        cell(heading);
    std::cout << '\n';
    std::size_t rank = 0;
    for (std::size_t row = 0; row < standings.size(); ++row) {
        const auto &standing = standings[row];
        if (row == 0 || standing.points() != standings[row - 1].points())
            rank = row + 1;
        cell(rank);
        cell(standing.entry);
        cell(standing.wins);
        cell(standing.draws);
        cell(standing.losses);
        cell(standing.points());
        std::cout << '\n';
    }
}

void print_tournament(const std::vector<std::string> &given, const TournamentRules &rules) {
    const auto entries = tournament_entries(given);
    std::vector<Standing> standings;
    standings.reserve(entries.size());
    for (std::size_t index = 0; index < entries.size(); ++index)
        standings.push_back({index + 1});
    std::cout << "Tournament: " << entries.size() << " grazers, " << rules.seconds << " s per leg, seed "
              << rules.seed << " (" << habitat_name(rules.habitat) << ")\n";
    for (std::size_t left = 0; left < entries.size(); ++left) {
        for (std::size_t right = left + 1; right < entries.size(); ++right) {
            const auto first = tournament_leg(entries[left], entries[right], rules);
            // Replay on the same terrain with tribes swapped so both entries take each start.
            const auto second = tournament_leg(entries[right], entries[left], rules);
            score_leg(first.outcome(), standings[left], standings[right]);
            score_leg(second.outcome(), standings[right], standings[left]);
            std::cout << "Entries " << standings[left].entry << " vs " << standings[right].entry << ": "
                      << first.living[0] << '-' << first.living[1] << ", " << second.living[1] << '-'
                      << second.living[0] << '\n';
        }
    }
    print_standings(standings);
}

/// Prints the code of the living creature with the most children, the oldest of equals.
void print_code(const evo::World &world) {
    const evo::Creature *best = nullptr;
    for (const auto &creature : world.creatures())
        if (!best || creature.children > best->children)
            best = &creature;
    if (!best) {
        std::cout << "No creature lives to give a code\n";
        return;
    }
    std::cout << "Code of creature " << best->id << " (tribe " << static_cast<unsigned>(best->tribe) << ", "
              << (best->role == evo::Role::hunter ? "hunter" : "grazer") << ", generation "
              << best->generation << ", " << best->children << " children):\n"
              << evo::encode(best->brain, best->role) << '\n';
}

/// Runs a meadow without a window for `seconds` simulated seconds and prints its census
/// every `report` of them; with a directory in `keep`, stores the generation there every
/// `keep_every` simulated seconds and at the end. Returns the meadow as it ends.
evo::World print_run(std::uint32_t seed, const Start &start, std::uint64_t seconds, std::uint64_t report,
                     const std::optional<std::string> &keep, std::uint64_t keep_every) {
    evo::World world(start.settings, seed, start.founders);
    print_heading();
    print_census(world);
    // A census, and a stored generation, each time the simulated seconds pass the next
    // multiple of its interval.
    const auto end = static_cast<double>(seconds);
    auto next_report = report, next_keep = keep_every;
    std::uint64_t kept = 0;
    bool rift_reported = false;
    while (world.seconds() < end) {
        world.tick();
        if (!rift_reported && world.beyond_rift()) {
            std::cout << "Rift opened at tick " << world.ticks() << " after " << world.rift_hits() << " hits";
            if (start.settings.tools)
                std::cout << " and " << world.tally().useful_wedges << " useful wedges";
            std::cout << '\n';
            rift_reported = true;
        }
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
    if (start.settings.tools) {
        const auto &tally = world.tally();
        std::cout << "Tools: " << tally.stones_collected << " stones collected, " << tally.wedges_crafted
                  << " wedges crafted, " << tally.wedges_used << " placements, " << tally.useful_wedges
                  << " useful\n";
    }
    return world;
}
} // namespace

int main(int argc, char **argv) {
    try {
        std::uint32_t seed = 1;
        std::optional<std::uint64_t> seconds;
        std::optional<std::uint64_t> report;
        int frames = 0;
        bool brain = false, code = false, imitation = false, experience = false, tools = false;
        std::optional<std::array<std::string, 2>> duel;
        std::optional<std::vector<std::string>> tournament;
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
            else if (option == "--duel" && i + 2 < argc) {
                duel = {argv[i + 1], argv[i + 2]};
                i += 2;
            } else if (option == "--tournament" && !tournament) {
                tournament.emplace();
                while (i + 1 < argc && !std::string_view(argv[i + 1]).starts_with("--"))
                    tournament->emplace_back(argv[++i]);
            } else if (option == "--code")
                code = true;
            else if (option == "--imitation")
                imitation = true;
            else if (option == "--experience")
                experience = true;
            else if (option == "--tools")
                tools = true;
            else
                throw std::invalid_argument(usage);
        }
        if (tools && habitat != evo::Habitat::rift)
            throw std::invalid_argument("--tools requires --habitat rift");
        if (tournament) {
            if (duel || load || schools || hunters || hunter_count || frames || record || report || speed ||
                brain || keep || keep_every || code)
                throw std::invalid_argument("--tournament only takes --seconds, --seed, --habitat, "
                                            "--imitation, --experience and --tools");
            if (!seconds)
                throw std::invalid_argument("--tournament requires --seconds N");
            if (tournament->size() < 3)
                throw std::invalid_argument("--tournament needs at least three grazer codes or code files");
            print_tournament(*tournament, {seed, *seconds, habitat, imitation ? imitation_rate : 0.f,
                                           experience ? experience_rate : 0.f, tools});
            return 0;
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
        if (duel && (load || schools || hunters))
            throw std::invalid_argument("--duel founds a meadow of its two creatures, so --load, --school, "
                                        "--unschooled and --hunters "
                                        "have no meaning");
        if (code && (!seconds || record))
            throw std::invalid_argument("--code is for a run without a window: pass --seconds N");
#ifndef EVO_RUNTIME
        if (!seconds || record)
            throw std::invalid_argument("This build has no window: pass --seconds N for a run without one");
#endif
        auto start = duel   ? read_duel(*duel)
                     : load ? loaded(*load)
                            : Start{founders_for(seed, schools.value_or(Schools::all), hunters), {}};
        if (hunters)
            start.settings.hunters = hunter_count.value_or(default_hunters);
        start.settings.habitat = habitat;
        if (imitation)
            start.settings.imitation_rate = imitation_rate;
        if (experience)
            start.settings.experience_rate = experience_rate;
        start.settings.tools = tools;
        if (habitat != evo::Habitat::meadow)
            std::cout << "Habitat: " << habitat_name(habitat) << '\n';
        if (seconds && !record) {
            const auto world = print_run(seed, start, *seconds, report.value_or(default_report), keep,
                                         keep_every.value_or(default_keep));
            if (duel)
                print_verdict(world, start);
            if (code)
                print_code(world);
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
