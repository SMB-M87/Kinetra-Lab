#include "evo/archive.h"
#include "evo/code.h"
#include "evo/configuration.h"
#include "evo/control.h"
#include "evo/crowd.h"
#include "evo/ladder.h"
#include "evo/lessons.h"
#include "evo/newcomer.h"
#include "evo/open_world.h"
#include "evo/relations.h"
#include "evo/saves.h"
#include "evo/scene_run.h"
#include "evo/school/curricula.h"
#include "evo/school/dotio_teacher.h"
#include "evo/school/founders.h"
#include "evo/school/habitat_school.h"
#include "evo/school/i4sim_teacher.h"
#include "evo/snapshot.h"
#include "evo/trials.h"
#include "evo/world.h"
#include "film_file.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/control.h"
#include "kinetra_lab/record.h"
#include "kinetra_lab/run_log.h"
#include "kinetra_lab/storage.h"
#ifdef EVO_RUNTIME
#include "evo/presentation/recording.h"
#include "evo/presentation/session.h"
#include "launcher/alone.h"
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
constexpr const char *usage =
    "Usage: kinetra_evo [--seed N] [--school demo|dotio|i4sim|all | --unschooled | --graduates] "
    "[--school-cells N] [--school-debug-layers] [--school-boids] "
    "[--hunters demo|dotio|i4sim|random [--hunter-count N]] [--duel CODE CODE] [--imitation] [--experience] "
    "[--habitat "
    "meadow|maze|rift|open|river|regions [--start meadow|maze|rift|river]] [--no-across] [--tools] "
    "[--patches] [--no-bodies] [--body-drift X] "
    "[--temperament-drift X] "
    "[--evolve-mutation] [--brain-kind reflex|mind [--reward X]] [--movement glide|body] [--ecology "
    "pieces|flow] [--ground on|watch|off] [--seasons on|off] "
    "[--carcasses on|off] [--growth on|off] [--roads on|watch|off] [--stores on|off] "
    "[--bonds [--asexual] [--acts near,share,call|all]] "
    "[--one-founder] "
    "[--night on|unsheltered|off [--night-pack N]] "
    "[--settle [--crafts "
    "N] "
    "[--diligence X] "
    "[--drift X]] "
    "[--handicap "
    "deaf|mute] "
    "[--frames N | --seconds N "
    "[--report N] | --scenes --seconds N | --record FILE.gif "
    "[--seconds N] [--speed N] [--brain] | --record FILE.gif --scene K [--seconds N]] "
    "[--load FILE] [--save [DIR] [--save-every N]] [--observe DIR] "
    "[--code] [--data DIR|memory] [--log DIR|data] [--log-level [CATEGORY=]LEVEL]\n"
    "       kinetra_evo --tournament CODE CODE CODE [CODE ...] --seconds N "
    "[--seed N] [--habitat meadow|maze|rift|open] [--imitation] [--experience] [--tools] [--patches]\n"
    "       kinetra_evo --hold-school FILE [--habitat meadow|maze|rift|open] [--seed N] [--classes N] "
    "[--seconds N] [--exam-seconds N] [--school demo|dotio|i4sim|all | --unschooled] [--school-cells N] "
    "[--school-boids]\n"
    "       kinetra_evo --hold-hunter FILE [--seed N]\n"
    "       kinetra_evo --school-exam N [--seed N] [--school demo|dotio|i4sim|all] [--school-cells N] "
    "[--school-boids] [--school-debug-layers] [--brain-kind reflex|mind]\n"
    "       kinetra_evo --stored-schools\n"
    "       kinetra_evo --speed-table [--seed N] [--seconds N] [--brain-kind reflex|mind [--reward X]] "
    "[--movement glide|body] [--ecology pieces|flow]\n"
    "       kinetra_evo --load-world FILE | --open-world [--seconds N [--report N] [--save-world [FILE]] "
    "[--observe DIR] | "
    "--frames N [--observe DIR] | --scenes --seconds N | --record FILE.gif [--scene K]] "
    "[--imitation] [--experience] [--no-bodies] "
    "[--body-drift X] "
    "[--temperament-drift X] [--evolve-mutation] [--brain-kind reflex|mind] [--reward X] "
    "[--movement glide|body] [--ecology pieces|flow] [--ground on|watch|off] "
    "[--seasons on|off] [--carcasses on|off] [--growth on|off] [--roads on|watch|off] "
    "[--stores on|off] [--bonds [--asexual] [--acts near,share,call|all]]\n"
    "       kinetra_evo --open-world --seconds N --save-world [FILE] --admit-graduates\n"
    "       kinetra_evo --load-world FILE | --open-world --send FILE [the options above]\n"
    "       kinetra_evo --control-port N [--record FILE] [--observe DIR] [the options that found a world, "
    "--load-world FILE "
    "or --open-world]\n"
    "       kinetra_evo --replay FILE [--to TICK] [--record FILE] [--observe DIR]\n"
    "       and with --seconds N: [--save-world [FILE]]\n"
    "       --one-founder with --habitat regions has carcasses, as its four places in the launcher do; "
    "--carcasses off leaves them out\n"
    "       --scenes lists the scenes the documentary mode shows in a run without a window, and "
    "--record FILE.gif with --scene K films number K of that list from 4 seconds before its event: it looks "
    "for it in the first --seconds N, or 600\n"
    "       --save and --save-world without a directory or file keep it in the run's store (--data), "
    "under evo/, within 200 MB, the oldest removed first";

constexpr auto founding_options = std::to_array<std::string_view>({
    "--seed",
    "--school",
    "--unschooled",
    "--graduates",
    "--school-cells",
    "--school-debug-layers",
    "--school-boids",
    "--hunters",
    "--hunter-count",
    "--duel",
    "--imitation",
    "--experience",
    "--habitat",
    "--start",
    "--no-across",
    "--tools",
    "--patches",
    "--no-bodies",
    "--body-drift",
    "--temperament-drift",
    "--evolve-mutation",
    "--brain-kind",
    "--reward",
    "--movement",
    "--ecology",
    "--ground",
    "--seasons",
    "--carcasses",
    "--growth",
    "--roads",
    "--stores",
    "--bonds",
    "--asexual",
    "--acts",
    "--one-founder",
    "--night",
    "--night-pack",
    "--settle",
    "--crafts",
    "--diligence",
    "--drift",
    "--handicap",
    "--load",
    "--load-world",
    "--open-world",
});
constexpr auto stored_schools_options = std::to_array<std::string_view>({"--stored-schools"});
constexpr auto speed_table_options = std::to_array<std::string_view>(
    {"--speed-table", "--seed", "--seconds", "--brain-kind", "--reward", "--movement", "--ecology"});
constexpr auto hold_hunter_options = std::to_array<std::string_view>({"--hold-hunter", "--seed"});
constexpr auto tournament_options =
    std::to_array<std::string_view>({"--tournament", "--seconds", "--seed", "--habitat", "--imitation",
                                     "--experience", "--tools", "--patches"});
constexpr auto school_exam_options =
    std::to_array<std::string_view>({"--school-exam", "--seed", "--school", "--school-cells",
                                     "--school-boids", "--school-debug-layers", "--brain-kind"});
constexpr auto hold_school_options = std::to_array<std::string_view>(
    {"--hold-school", "--habitat", "--seed", "--classes", "--seconds", "--exam-seconds", "--school-cells",
     "--school-boids", "--school", "--unschooled"});
constexpr auto stored_world_options = std::to_array<std::string_view>({
    "--load-world",
    "--open-world",
    "--admit-graduates",
    "--seconds",
    "--report",
    "--save",
    "--save-every",
    "--save-world",
    "--observe",
    "--code",
    "--frames",
    "--record",
    "--scenes",
    "--scene",
    "--speed",
    "--brain",
    "--imitation",
    "--experience",
    "--no-bodies",
    "--body-drift",
    "--temperament-drift",
    "--evolve-mutation",
    "--brain-kind",
    "--reward",
    "--movement",
    "--ecology",
    "--ground",
    "--seasons",
    "--carcasses",
    "--growth",
    "--roads",
    "--stores",
    "--bonds",
    "--asexual",
    "--acts",
    "--data",
    "--log",
    "--log-level",
    "--control-port",
    "--send",
});

void refuse_others(std::span<const std::string_view> given, std::span<const std::string_view> allowed,
                   const char *message) {
    for (const auto option : given)
        if (std::ranges::find(allowed, option) == allowed.end())
            throw std::invalid_argument(message);
}

constexpr std::array<std::string_view, 2> first_columns{"seconds", "creatures"};
constexpr std::array<std::string_view, 14> last_columns{
    "food",  "mean gen", "max gen", "energy", "births",  "starved",  "aged",
    "eaten", "rescued",  "hunters", "caught", "calling", "mut rate", "mut step"};
using TribeNames = std::span<const std::string_view>;
constexpr std::array<std::string_view, 3> lab_schools{"demo", "dotio", "i4sim"};
constexpr std::array<std::string_view, evo::habitats.size()> habitat_schools{"meadow", "maze", "rift",
                                                                             "open"};
constexpr int column_width = 10;
constexpr std::uint64_t default_report = 30;
constexpr std::uint64_t default_keep = 60;
constexpr std::uint32_t exam_first_seed = 101;
constexpr std::uint32_t max_exam_seeds = 100;

void print_heading(TribeNames tribes) {
    const auto cells = [](TribeNames names) {
        for (const auto name : names)
            std::cout << std::setw(column_width) << name.substr(0, column_width - 1);
    };
    cells(first_columns);
    cells(tribes);
    cells(last_columns);
    std::cout << '\n';
}

void print_census(const evo::World &world, TribeNames tribes) {
    const auto count = evo::census(world);
    const auto &tally = world.tally();
    const auto cell = [](auto value) { std::cout << std::setw(column_width) << value; };
    std::cout << std::fixed << std::setprecision(0);
    cell(world.seconds());
    cell(count.population);
    for (std::size_t tribe = 0; tribe < tribes.size(); ++tribe)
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
    cell(count.mutation_chance);
    cell(count.mutation_strength);
    std::cout << '\n';
}

void print_ground(evo::GroundMode mode) {
    if (mode == evo::GroundMode::on)
        std::cout << "Ground: on, food falls where it is rich, and meals and feet wear it\n";
    else if (mode == evo::GroundMode::watch)
        std::cout << "Ground: watch, meals and feet wear it and food ignores it\n";
}

void print_roads(evo::RoadMode mode) {
    if (mode == evo::RoadMode::on)
        std::cout << "Roads: on, loads on their way home wear the ground, which is faster and is followed\n";
    else if (mode == evo::RoadMode::watch)
        std::cout << "Roads: watch, loads on their way home wear the ground and nobody minds it\n";
}

void print_stores(const evo::StoreSettings &stores) {
    if (stores.on)
        std::cout << "Stores: on, a camp with " << stores.huts << " huts raises one for " << stores.cost_wood
                  << " wood; it holds " << stores.wood << " wood and " << stores.stone
                  << " stones, and carts take from it to camps with little\n";
}

void print_seasons(const evo::ClimateSettings &climate) {
    if (climate.seasons)
        std::cout << "Seasons: on, a year of " << climate.year_seconds << " s, half a year apart over "
                  << climate.half_year_distance << " units from south to north\n";
}

void print_bonds(const evo::BondSettings &bonds) {
    if (bonds.on)
        std::cout << "Bonds: on, grazers that are no kin get to know up to " << evo::most_known
                  << " others within " << bonds.reach
                  << " units; two have a bond once each knows the other for " << bonds.bond
                  << " or more, of 1 at most\n";
    if (bonds.two_parents)
        std::cout << "Parents: two, who have a bond, are both fed and within " << bonds.reach
                  << " units; a grazer without one breeds alone when it is full\n";
    if (bonds.acts.any())
        std::cout << "Acts: " << evo::acts_name(bonds.acts) << '\n';
    if (bonds.acts.stays_near)
        std::cout
            << "  near: a fed grazer without work goes to its partner within hearing, until it is within "
            << bonds.reach << " units\n";
    if (bonds.acts.shares)
        std::cout << "  share: each second a grazer gives a hungry one of its kin or bonds within "
                  << bonds.reach << " units a meal at most, and keeps what a newborn gets\n";
    if (bonds.acts.calls)
        std::cout << "  call: a grazer calls to those it has a bond with while they are out of reach, and "
                     "hears its kin and bonds before strangers\n";
}

void print_bodies(const evo::WorldSettings &settings) {
    if (settings.carcasses.on)
        std::cout << "Carcasses: on, the dead lie for " << settings.carcasses.seconds
                  << " s, are eaten from and return to the ground\n";
    if (settings.growth.on)
        std::cout << "Growth: on, a child is born at " << settings.growth.smallest
                  << " of its size and is grown after " << settings.growth.youth << " of its life\n";
}

void print_ladder(const evo::Ladder &ladder, float tick_seconds) {
    std::cout << "Ladder:";
    for (const auto rung : ladder.rungs()) {
        std::cout << (rung == evo::Rung::child ? " " : ", ") << evo::rung_name(rung) << ' ';
        const auto &reached = ladder.reached(rung);
        if (!reached)
            std::cout << "-";
        else if (!reached->tick)
            std::cout << "before it was loaded";
        else
            std::cout << std::lround(static_cast<double>(*reached->tick) * static_cast<double>(tick_seconds))
                      << " s";
        if (reached && reached->generation)
            std::cout << " (gen " << *reached->generation << ')';
    }
    std::cout << '\n';
}

constexpr std::array<std::string_view, evo::craft_count> craft_names{
    "fire", "building", "farming", "the wheel", "smelting", "the engine", "mining"};

void print_settling(const evo::World &world, const evo::Ladder &ladder) {
    const auto count = evo::census(world);
    const auto &tally = world.tally();
    std::cout << "Settling: " << count.camps << " camps, " << count.fires << " fires burning, " << count.huts
              << " huts, " << count.fields << " fields, " << count.carts << " carts out, " << count.kilns
              << " kilns, " << count.engines << " engines, " << count.metal << " pieces of metal\n"
              << "Know-how: of " << count.population - count.hunters << " grazers";
    for (std::size_t rung = 0; rung < static_cast<std::size_t>(world.settings().crafts); ++rung)
        std::cout << (rung == 0 ? " " : ", ") << count.knowing[rung] << (rung == 0 ? " know " : " ")
                  << craft_names[rung];
    std::cout << "\nWork: " << tally.gathered << " pieces gathered, " << tally.delivered << " delivered, "
              << tally.tries << " tries, " << tally.found << " finds, " << tally.fires_lit << " fires lit, "
              << tally.huts << " huts raised, " << tally.fields << " fields laid out, " << tally.carts
              << " carts made, " << tally.sown << " sowings\n"
              << "Industry: " << tally.kilns << " kilns built, " << tally.smelted
              << " pieces of metal smelted, " << tally.engines << " engines made, " << tally.engine_sown
              << " sowings by engines, " << tally.smothered << " pieces of food lost to smoke\n"
              << std::setprecision(2) << "Diligence: " << count.diligence << " on average, from "
              << count.least_diligence << " to " << count.most_diligence << "; founders have "
              << world.settings().diligence << ", and a child's differs by a step of "
              << world.settings().diligence_drift << '\n';
    if (world.settings().crafts == static_cast<int>(evo::craft_count))
        std::cout << "Mining: " << count.mines << " mines standing, " << tally.mines << " opened, "
                  << tally.mined << " pieces of stone extracted\n";
    if (world.settings().stores.on)
        std::cout << "Stores: " << count.stores << " standing, " << tally.stores << " raised, " << tally.hauls
                  << " loads set out, " << tally.hauled << " pieces laid down by them\n";
    struct First {
        evo::EventKind kind;
        evo::Craft craft;
        std::uint8_t tribe;
        bool operator==(const First &) const = default;
    };
    std::vector<First> told;
    for (const auto &event : world.chronicle()) {
        const First first{event.kind, event.craft, event.tribe};
        std::string words;
        if (event.kind == evo::EventKind::camp_founded)
            words = "founded its first camp";
        else if (event.kind == evo::EventKind::fire_lit)
            words = "lit its first fire";
        else if (event.kind == evo::EventKind::built) {
            const auto built = evo::built_words(event.craft);
            words = std::string(built.verb) + " its first " + std::string(built.thing);
        } else if (event.kind == evo::EventKind::store_built)
            words = "raised its first store";
        else if (event.kind == evo::EventKind::craft_found)
            for (std::size_t rung = 0; rung < evo::craft_count; ++rung)
                if (evo::ladder[rung] == event.craft)
                    words = "found " + std::string(craft_names[rung]);
        if (words.empty() || std::find(told.begin(), told.end(), first) != told.end())
            continue;
        told.push_back(first);
        std::cout << "Tribe " << int{event.tribe} << ' ' << words << " at "
                  << static_cast<double>(event.tick) * world.settings().tick_seconds << " s\n";
    }
    if (const auto &cart = ladder.reached(evo::Rung::cart); cart && cart->tick) {
        const auto built = evo::built_words(evo::Craft::wheel);
        std::cout << "First " << built.thing << ' ' << built.verb << " at "
                  << static_cast<double>(*cart->tick) * world.settings().tick_seconds << " s\n";
    }
}
using evo::school::HunterSchool;
using evo::school::Schools;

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
    if (const auto habitat = evo::habitat_named(name))
        return *habitat;
    throw std::invalid_argument("Unknown habitat " + std::string(name) +
                                ": meadow, maze, rift, open, river or regions");
}

evo::Region region_of(std::string_view name) {
    if (const auto region = evo::region_named(name))
        return *region;
    throw std::invalid_argument("Unknown start " + std::string(name) + ": meadow, maze, rift or river");
}

evo::Handicap handicap_of(std::string_view name) {
    if (name == "deaf")
        return evo::Handicap::deaf;
    if (name == "mute")
        return evo::Handicap::mute;
    throw std::invalid_argument("Unknown handicap " + std::string(name) + ": deaf or mute");
}

std::string_view handicap_name(evo::Handicap handicap) {
    switch (handicap) {
    case evo::Handicap::none:
        return "none";
    case evo::Handicap::deaf:
        return "deaf";
    case evo::Handicap::mute:
        return "mute";
    }
    throw std::invalid_argument("Unknown handicap");
}

std::vector<evo::Founder> founders_for(std::uint32_t seed, Schools schools,
                                       std::optional<HunterSchool> hunters, evo::BrainKind kind,
                                       const evo::school::Watching &watching) {
    const auto print = [](const evo::school::Graduation &pupil) {
        std::cout << "School: " << pupil.lessons << " lessons from " << pupil.school
                  << (pupil.hunter ? " for the hunters" : "") << ", error " << std::fixed
                  << std::setprecision(4) << pupil.report.before << " before and " << pupil.report.after
                  << " after\n";
    };
    auto founders = evo::school::grazer_founders(seed, schools, print, kind, watching);
    if (schools == Schools::none)
        std::cout << "School: none, the founders start with random brains\n";
    if (!hunters)
        return founders;
    if (*hunters == HunterSchool::random)
        std::cout << "Hunters: no school, the hunter founder starts with a random brain\n";
    founders.push_back(evo::school::hunter_founder(seed, *hunters, print, kind, watching));
    return founders;
}

void print_school_exam(std::uint32_t seed, Schools schools, evo::BrainKind kind,
                       const evo::school::Watching &watching, std::uint32_t count) {
    const auto pupils = founders_for(seed, schools, std::nullopt, kind, watching);
    for (const auto &pupil : pupils) {
        const char *lab = pupil.tribe == evo::school::demo_tribe    ? "Demo"
                          : pupil.tribe == evo::school::dotio_tribe ? "Dotio"
                                                                    : "i4sim";
        double total = 0;
        std::cout << "Exam: the " << lab << " pupil of seed " << seed << " on seeds " << exam_first_seed
                  << " to " << exam_first_seed + count - 1 << ':';
        for (std::uint32_t exam = exam_first_seed; exam < exam_first_seed + count; ++exam) {
            const auto curriculum =
                pupil.tribe == evo::school::demo_tribe    ? evo::school::demo_curriculum(exam)
                : pupil.tribe == evo::school::dotio_tribe ? evo::school::dotio_curriculum(exam)
                                                          : evo::school::i4sim_curriculum(exam);
            const float error = evo::mean_error(pupil.brain, curriculum);
            total += error;
            std::cout << ' ' << std::fixed << std::setprecision(4) << error;
        }
        std::cout << ", mean " << std::fixed << std::setprecision(4) << total / count << '\n';
    }
}

std::vector<evo::Founder> graduates_for(std::uint32_t seed, std::optional<HunterSchool> hunters,
                                        evo::BrainKind kind, const evo::school::Watching &watching) {
    const auto &schools = evo::stored_schools();
    auto founders = evo::graduate_founders(schools);
    std::cout << "Graduates: " << founders.size() << " of the schools of";
    for (std::size_t place = 0; place < schools.size(); ++place)
        std::cout << (place == 0                    ? " the "
                      : place + 1 == schools.size() ? " and the "
                                                    : ", the ")
                  << evo::habitat_name(schools[place].course.habitat)
                  << (schools[place].course.habitat == evo::Habitat::open ? " world" : "") << " (tribe "
                  << place << ')';
    std::cout << '\n';
    if (hunters) {
        if (*hunters == HunterSchool::random)
            std::cout << "Hunters: no school, the hunter founder starts with a random brain\n";
        founders.push_back(evo::school::hunter_founder(
            seed, *hunters,
            [](const evo::school::Graduation &pupil) {
                std::cout << "School: " << pupil.lessons << " lessons from " << pupil.school
                          << " for the hunters, error " << std::fixed << std::setprecision(4)
                          << pupil.report.before << " before and " << pupil.report.after << " after\n";
            },
            kind, watching));
    }
    return founders;
}

enum class Origin { founded, release, stored };

std::optional<evo::Founder> hand_hunter(std::span<const evo::Founder> founders, Origin origin, bool schooled,
                                        std::uint32_t seed, evo::BrainKind kind,
                                        const evo::school::Watching &watching) {
    const auto own = std::ranges::find(founders, evo::Role::hunter, &evo::Founder::role);
    if (own != founders.end())
        return *own;
    if (origin == Origin::release) {
        std::cout << "Hand: HUNTERS releases the hunter stored with the release's world\n";
        return evo::stored_open_world_hunter();
    }
    if (origin == Origin::stored) {
        std::cout << "Hand: no HUNTERS, this world was stored without a hunter founder\n";
        return std::nullopt;
    }
    if (!schooled) {
        std::cout << "Hand: HUNTERS releases hunters of a random brain\n";
        return evo::school::hunter_founder(seed, HunterSchool::random, {}, kind, watching);
    }
    std::cout << "Hand: a hunter pupil of Demo goes to school for HUNTERS\n";
    return evo::school::hunter_founder(
        seed, HunterSchool::demo,
        [](const evo::school::Graduation &pupil) {
            std::cout << "School: " << pupil.lessons << " lessons from " << pupil.school
                      << " for the hand's hunters, error " << std::fixed << std::setprecision(4)
                      << pupil.report.before << " before and " << pupil.report.after << " after\n";
        },
        kind, watching);
}

constexpr std::string_view founding_key = "argument";

struct Replayed {
    std::optional<kinetra::RunRecord> record{};
    kinetra_lab::RecordOptions options{};
};

bool recording_option(std::string_view option) {
    return option == "--control-port" || option == "--record" || option == "--observe" || option == "--log" ||
           option == "--log-level";
}

std::vector<kinetra::RunSetting> founding_config(std::span<const std::string> arguments) {
    std::vector<kinetra::RunSetting> config;
    for (std::size_t i = 1; i < arguments.size(); ++i) {
        if (recording_option(arguments[i]))
            ++i;
        else
            config.push_back({std::string(founding_key), arguments[i]});
    }
    return config;
}

Replayed replayed_arguments(std::vector<std::string> &arguments) {
    Replayed replayed;
    if (std::ranges::find(arguments, "--replay") == arguments.end()) {
        if (std::ranges::find(arguments, "--to") != arguments.end())
            throw std::invalid_argument("--to TICK is for --replay FILE");
        return replayed;
    }
    std::vector<std::string> kept{arguments.front()}, beside;
    for (std::size_t i = 1; i < arguments.size(); i += 2) {
        const std::string &option = arguments[i];
        if (i + 1 == arguments.size())
            throw std::invalid_argument(usage);
        if (option == "--log" || option == "--log-level" || option == "--observe")
            beside.insert(beside.end(), {option, arguments[i + 1]});
        else if (!kinetra_lab::record_argument(option, arguments[i + 1], replayed.options))
            throw std::invalid_argument("--replay FILE takes its world from the record: it takes only --to, "
                                        "--record, --observe, --log and --log-level");
    }
    kinetra_lab::check_record_options(replayed.options, false);
    replayed.record = kinetra_lab::read_record(kinetra_lab::utf8_path(*replayed.options.replay),
                                               evo::record_kind, evo::record_version);
    for (const auto &setting : replayed.record->config)
        if (setting.key == founding_key)
            kept.push_back(setting.value);
    kept.insert(kept.end(), beside.begin(), beside.end());
    arguments = std::move(kept);
    return replayed;
}

std::optional<std::filesystem::path> record_path(const std::optional<std::string> &path) {
    return path ? std::optional(kinetra_lab::utf8_path(*path)) : std::nullopt;
}

struct Start {
    std::vector<evo::Founder> founders;
    evo::WorldSettings settings;
};

Start loaded(const std::string &path) {
    std::ifstream file(kinetra_lab::utf8_path(path));
    if (!file)
        throw std::runtime_error("Cannot read " + path);
    const auto snapshot = evo::read(file);
    if (snapshot.creatures.empty())
        throw std::runtime_error("The generation in " + path + " holds no creature");
    Start start{evo::founders(snapshot), {}};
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

bool has_value(const std::vector<std::string> &arguments, std::size_t i) {
    return i + 1 < arguments.size() && !arguments[i + 1].starts_with("--");
}

void save(const evo::World &world, std::uint32_t seed, const std::filesystem::path &directory,
          std::uint64_t seconds) {
    std::filesystem::create_directories(directory);
    const auto path =
        directory / ("evo-seed" + std::to_string(seed) + "-" + std::to_string(seconds) + "s.evo");
    std::ofstream file(path);
    evo::write(file, evo::snapshot(world, seed));
    file.flush();
    if (!file)
        throw std::runtime_error("Cannot write " + kinetra_lab::utf8_text(path.u8string()));
}

constexpr float imitation_rate = 0.03f;

std::string code_text(const std::string &given) {
    if (given.starts_with("EVO"))
        return given;
    std::ifstream file(kinetra_lab::utf8_path(given));
    if (!file)
        throw std::runtime_error("Cannot read " + given + ": give a creature code or a file that holds one");
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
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
    auto duel = evo::duel_between(duelists);
    std::cout << "Duel: tribe 0 (orange) against tribe 1 (sky blue)\n";
    return {std::move(duel.founders), duel.settings};
}

void print_verdict(const evo::World &world, const Start &start) {
    const auto result = evo::duel_result(world, start.founders);
    const auto outcome = result.outcome();
    std::cout << "Duel after " << std::fixed << std::setprecision(0) << world.seconds() << " s: tribe 0 "
              << result.living[0] << " of " << result.started[0] << ", tribe 1 " << result.living[1] << " of "
              << result.started[1] << ": "
              << (outcome == evo::DuelOutcome::first    ? "tribe 0 wins"
                  : outcome == evo::DuelOutcome::second ? "tribe 1 wins"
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
    bool patches;
};

struct Standing {
    std::size_t entry;
    std::size_t wins{}, draws{}, losses{};

    std::size_t points() const {
        constexpr std::size_t win_points = 3;
        return win_points * wins + draws;
    }
};

void score_leg(evo::DuelOutcome outcome, Standing &first, Standing &second) {
    switch (outcome) {
    case evo::DuelOutcome::first:
        ++first.wins;
        ++second.losses;
        break;
    case evo::DuelOutcome::draw:
        ++first.draws;
        ++second.draws;
        break;
    case evo::DuelOutcome::second:
        ++first.losses;
        ++second.wins;
        break;
    }
}

evo::DuelResult tournament_leg(const evo::Decoded &first, const evo::Decoded &second,
                               const TournamentRules &rules) {
    auto duel = evo::duel_between({first, second});
    if (rules.patches)
        duel.settings = evo::with_patches(duel.settings);
    duel.settings.habitat = rules.habitat;
    duel.settings.imitation_rate = rules.imitation_rate;
    duel.settings.experience_rate = rules.experience_rate;
    duel.settings.tools = rules.tools;
    return evo::fight(duel, rules.seed, static_cast<double>(rules.seconds));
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
              << rules.seed << " (" << evo::habitat_name(rules.habitat)
              << (rules.patches ? ", food in patches" : "") << ")\n";
    for (std::size_t left = 0; left < entries.size(); ++left) {
        for (std::size_t right = left + 1; right < entries.size(); ++right) {
            const auto first = tournament_leg(entries[left], entries[right], rules);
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

std::string_view line_name(std::uint8_t tribe, Schools schools) {
    if (schools == Schools::none)
        return "none";
    return tribe == evo::school::demo_tribe ? "demo" : tribe == evo::school::dotio_tribe ? "dotio" : "i4sim";
}

void hold_school(const evo::Course &course, std::uint32_t first_seed, int classes, Schools schools,
                 const evo::school::Watching &watching, const std::string &path) {
    if (!std::ofstream(kinetra_lab::utf8_path(path), std::ios::app))
        throw std::runtime_error("Cannot write " + path);
    std::cout << "School of the " << evo::habitat_name(course.habitat)
              << (course.habitat == evo::Habitat::open ? " world: " : ": ") << classes << " classes of "
              << course.class_seconds << " s from seed " << first_seed << "; each graduate takes "
              << evo::exam_duels << " duels of " << course.duel_seconds
              << " s against the pupil it began as, and " << evo::exam_seeds.size() << " foraging trials of "
              << course.forage_seconds << " s\n";
    constexpr std::array<std::string_view, 9> headings{"class", "line", "generation", "children", "won",
                                                       "level", "lost", "ate",        "pupil ate"};
    const auto cell = [](const auto &value) { std::cout << std::setw(11) << value; };
    for (const auto heading : headings)
        cell(heading);
    std::cout << '\n';
    const auto record = evo::school::hold_school(
        course, first_seed, classes, schools,
        [&](std::uint32_t seed, const std::optional<evo::Graduate> &graduate) {
            cell(seed);
            if (!graduate) {
                std::cout << "  no grazer lived to graduate\n";
                return;
            }
            cell(line_name(graduate->tribe, schools));
            cell(graduate->generation);
            cell(graduate->children);
            cell(graduate->won);
            cell(graduate->level);
            cell(graduate->lost);
            cell(graduate->eaten);
            cell(graduate->pupil_eaten);
            std::cout << '\n' << std::flush;
        },
        watching);
    const auto totals = evo::exam_totals(record);
    std::cout << "Exam: the graduates won " << totals.won << " of " << totals.duels()
              << " duels against the pupils they began as, with " << totals.level << " level and "
              << totals.lost << " lost, and ate " << totals.eaten << " pieces of food where those pupils ate "
              << totals.pupil_eaten << '\n';
    std::ofstream file(kinetra_lab::utf8_path(path));
    evo::write(file, record);
    file.flush();
    if (!file)
        throw std::runtime_error("Cannot write " + path);
    std::cout << "Wrote " << record.graduates.size() << " graduates to " << path << '\n';
}

void hold_hunter(std::uint32_t seed, const std::string &path) {
    if (!std::ofstream(kinetra_lab::utf8_path(path), std::ios::app))
        throw std::runtime_error("Cannot write " + path);
    const auto hunter =
        evo::school::hunter_founder(seed, HunterSchool::demo, [](const evo::school::Graduation &pupil) {
            std::cout << "School: " << pupil.lessons << " lessons from " << pupil.school
                      << " for the hand's hunters, error " << std::fixed << std::setprecision(4)
                      << pupil.report.before << " before and " << pupil.report.after << " after\n";
        });
    std::ofstream file(kinetra_lab::utf8_path(path));
    file << evo::encode(hunter.brain, hunter.role, hunter.body, hunter.temperament, hunter.mutation,
                        hunter.preferences)
         << '\n';
    file.flush();
    if (!file)
        throw std::runtime_error("Cannot write " + path);
    std::cout << "Wrote the hunter of seed " << seed << " to " << path << '\n';
}

void print_stored_schools() {
    std::cout << "Schools of this release: in each habitat a class per seed, founded by the pupils of the "
                 "labs' schools; each graduate took its exam against the pupil it began as\n";
    constexpr std::array<std::string_view, 9> headings{"habitat", "graduates", "class s", "duels",    "won",
                                                       "level",   "lost",      "ate",     "pupil ate"};
    const auto cell = [](const auto &value) { std::cout << std::setw(11) << value; };
    for (const auto heading : headings)
        cell(heading);
    std::cout << '\n';
    for (const auto &school : evo::stored_schools()) {
        const auto totals = evo::exam_totals(school);
        cell(evo::habitat_name(school.course.habitat));
        cell(school.graduates.size());
        cell(school.course.class_seconds);
        cell(totals.duels());
        cell(totals.won);
        cell(totals.level);
        cell(totals.lost);
        cell(totals.eaten);
        cell(totals.pupil_eaten);
        std::cout << '\n';
    }
}

constexpr double speed_warm_up = 2;
constexpr std::uint64_t default_speed_seconds = 20;

void print_speed_table(std::uint32_t seed, std::uint64_t seconds, evo::BrainKind brain_kind,
                       float reward_rate, evo::Movement movement, evo::Ecology ecology) {
    const auto founders = evo::graduate_founders(evo::stored_schools());
    evo::WorldSettings meadow, open;
    meadow.brain_kind = open.brain_kind = brain_kind;
    meadow.reward_rate = open.reward_rate = reward_rate;
    meadow.movement = open.movement = movement;
    meadow.ecology = open.ecology = ecology;
    open.habitat = evo::Habitat::open;
    open.settling = true;
    const std::vector<std::pair<std::string_view, evo::WorldSettings>> worlds{{"meadow", meadow},
                                                                              {"open", open}};
    std::cout << "Speed of a tick against the population, seed " << seed << ", " << seconds
              << " simulated seconds per row on one thread"
              << (brain_kind == evo::BrainKind::mind ? ", minds" : "")
              << (reward_rate > 0 ? ", reward " + std::to_string(reward_rate) : "")
              << (movement == evo::Movement::body ? ", bodies" : "")
              << (ecology == evo::Ecology::flow ? ", flow" : "") << '\n';
    constexpr std::array<std::string_view, 6> headings{"world",   "asked",   "creatures",
                                                       "ticks/s", "ms/tick", "x real time"};
    const auto cell = [](const auto &value) { std::cout << std::setw(12) << value; };
    for (const auto heading : headings)
        cell(heading);
    std::cout << '\n';
    for (const auto &[name, base] : worlds)
        for (const auto population : evo::crowd_populations) {
            evo::World world(evo::crowd_settings(base, population), seed, founders);
            while (world.seconds() < speed_warm_up)
                world.tick();
            const auto end = world.seconds() + static_cast<double>(seconds);
            std::uint64_t ticks = 0;
            double living = 0;
            const auto start = std::chrono::steady_clock::now();
            while (world.seconds() < end) {
                world.tick();
                living += static_cast<double>(world.creatures().size());
                ++ticks;
            }
            const std::chrono::duration<double> spent = std::chrono::steady_clock::now() - start;
            const double per_second = static_cast<double>(ticks) / spent.count();
            cell(name);
            cell(population);
            std::cout << std::fixed << std::setprecision(0);
            cell(living / static_cast<double>(ticks));
            cell(per_second);
            std::cout << std::setprecision(3);
            cell(1000 / per_second);
            std::cout << std::setprecision(1);
            cell(per_second * world.settings().tick_seconds);
            std::cout << std::defaultfloat << '\n' << std::flush;
        }
}

void print_code(const evo::World &world) {
    const auto *best = evo::most_children(world.creatures());
    if (!best) {
        std::cout << "No creature lives to give a code\n";
        return;
    }
    std::cout << "Code of creature " << best->id << " (tribe " << static_cast<unsigned>(best->tribe) << ", "
              << (best->role == evo::Role::hunter ? "hunter" : "grazer") << ", generation "
              << best->generation << ", " << best->children << " children):\n"
              << evo::encode(best->brain, best->role, best->body, best->temperament, best->mutation,
                             best->preferences)
              << '\n';
}

void send_newcomer(evo::World &world, const std::string &path) {
    std::ifstream file(kinetra_lab::utf8_path(path), std::ios::binary);
    std::string text(evo::newcomer_text_limit + 1, '\0');
    file.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<std::size_t>(file.gcount()));
    if (text.empty())
        throw std::runtime_error("Cannot read " + path);
    const auto newcomer = evo::read_newcomer(text);
    const auto tribe = world.admit_line(newcomer.founder, newcomer.name);
    std::cout << newcomer.name << " walks in at tick " << world.ticks() << ", " << evo::newcomer_count
              << " of tribe " << static_cast<unsigned>(tribe) << '\n';
}

std::vector<std::string> tribe_columns(TribeNames founders, const evo::World *world) {
    std::vector<std::string> columns(founders.begin(), founders.end());
    for (std::size_t slot = 0; world && slot < evo::newcomer_lines; ++slot)
        if (const auto &arrival = world->arrivals()[slot]) {
            for (auto tribe = columns.size(); tribe < evo::first_newcomer_tribe + slot; ++tribe)
                columns.push_back("tribe " + std::to_string(tribe));
            columns.push_back(arrival->name);
        }
    return columns;
}

class Saves {
  public:
    Saves(const std::optional<std::string> &data, bool needed)
        : store_(needed ? kinetra_lab::run_store(data) : nullptr),
          stamp_(kinetra_lab::time_stamp(std::chrono::system_clock::now())) {}

    void generation(const evo::World &world, std::uint64_t seconds) const {
        checked(evo::saves::save_generation(*store_, world, stamp_, seconds), "a generation");
    }
    void world(const evo::World &world) const {
        const auto name = checked(evo::saves::save_world(*store_, world, stamp_), "the world");
        std::cout << "Stored the world at tick " << world.ticks() << " as " << name << " in " << where()
                  << '\n';
    }
    [[nodiscard]] std::string where() const {
        if (const auto *folder = dynamic_cast<const kinetra_lab::FolderStore *>(store_.get()))
            return kinetra_lab::utf8_text(folder->root().u8string());
        return "memory, kept nothing past the run";
    }

  private:
    static std::string checked(std::string name, const char *what) {
        if (name.empty())
            throw std::runtime_error("No room for " + std::string(what) + " in the run's store");
        return name;
    }

    std::shared_ptr<kinetra_lab::Store> store_;
    std::string stamp_;
};

void print_observed(const evo::saves::ObservedRuns &observed) {
    for (const auto &run : observed.ended())
        std::cout << "Observed " << run.observations << " times in "
                  << kinetra_lab::utf8_text(run.folder.u8string()) << '\n';
}

evo::World print_run(evo::World world, std::uint64_t seconds, std::uint64_t report,
                     const std::optional<std::string> &keep, std::uint64_t keep_every,
                     evo::saves::ObservedRuns *observed, TribeNames tribes, const Saves &saves,
                     kinetra_lab::RunLog &run_log) {
    auto &log = run_log.log();
    if (observed)
        observed->begin(world);
    print_heading(tribes);
    print_census(world, tribes);
    const auto begin = world.seconds(), end = begin + static_cast<double>(seconds);
    auto next_report = report, next_keep = keep_every;
    std::uint64_t kept = 0;
    bool rift_reported = false;
    const bool one_line = evo::tells_one_line(world.settings());
    evo::Ladder ladder;
    ladder.observe(world);
    evo::NewcomerWatch newcomers;
    newcomers.observe(world);
    while (world.seconds() < end) {
        log.set_time({world.ticks(), 0});
        kinetra_lab::guarded_tick(
            &run_log, [&world](std::ostream &out) { evo::store_snapshot(out, world); },
            [&world] { world.tick(); });
        if (one_line || world.settings().settling)
            ladder.observe(world);
        newcomers.observe(world);
        if (observed)
            observed->tick(world);
        if (!rift_reported && world.beyond_rift()) {
            std::cout << "Rift opened at tick " << world.ticks() << " after " << world.rift_hits() << " hits";
            if (world.settings().tools)
                std::cout << " and " << world.tally().useful_wedges << " useful wedges";
            std::cout << '\n';
            log.info("evo.world", "rift opened",
                     {{"hits", static_cast<std::uint64_t>(world.rift_hits())},
                      {"useful_wedges", static_cast<std::uint64_t>(world.tally().useful_wedges)}});
            rift_reported = true;
        }
        const bool last = world.seconds() >= end;
        if (world.seconds() >= begin + static_cast<double>(next_report) || last) {
            print_census(world, tribes);
            next_report += report;
        }
        if (keep && (world.seconds() >= begin + static_cast<double>(next_keep) || last)) {
            if (keep->empty())
                saves.generation(world, last ? seconds : next_keep);
            else
                save(world, world.seed(), kinetra_lab::utf8_path(*keep), last ? seconds : next_keep);
            next_keep += keep_every;
            ++kept;
        }
    }
    if (keep)
        std::cout << "Stored " << kept << " generations in " << (keep->empty() ? saves.where() : *keep)
                  << '\n';
    if (observed) {
        observed->end(world);
        print_observed(*observed);
    }
    if (world.settings().tools) {
        const auto &tally = world.tally();
        std::cout << "Tools: " << tally.stones_collected << " stones collected, " << tally.wedges_crafted
                  << " wedges crafted, " << tally.wedges_used << " placements, " << tally.useful_wedges
                  << " useful\n";
    }
    if (world.settings().settling)
        print_settling(world, ladder);
    if (world.settings().bonds.on)
        std::cout << "Bonds: " << evo::bond_count(world) << " between the living\n";
    if (world.settings().bonds.two_parents)
        std::cout << "Parents: " << evo::of_two_parents(world) << " of " << world.creatures().size()
                  << " living have two\n";
    if (world.settings().bonds.acts.shares) {
        const auto &[to_kin, to_friends] = std::pair(world.tally().to_kin, world.tally().to_friends);
        std::cout << "Gifts: " << to_kin.count << " to kin, " << to_kin.energy << " of energy, and "
                  << to_friends.count << " to others it has a bond with, " << to_friends.energy << '\n';
    }
    if (one_line)
        print_ladder(ladder, world.settings().tick_seconds);
    for (const auto &line : newcomers.lines())
        std::cout << evo::line_report(line, world) << '\n';
    return world;
}

template <class Adjust> evo::World restored_world(std::istream &file, Adjust adjust) {
    const bool patches = evo::World::restored(file, {}).settings().food_patches > 0;
    auto rules = patches ? evo::with_patches({}) : evo::WorldSettings{};
    adjust(rules);
    file.clear();
    file.seekg(0);
    return evo::World::restored(file, rules);
}

void save_world(const evo::World &world, const std::string &path) {
    std::ofstream file(kinetra_lab::utf8_path(path));
    world.store(file);
    file.flush();
    if (!file)
        throw std::runtime_error("Cannot write " + path);
    std::cout << "Stored the world at tick " << world.ticks() << " in " << path << '\n';
}

#ifdef EVO_RUNTIME
constexpr std::uint64_t default_look_seconds = 600;

evo::ListedScene found_scene(evo::Application &application, std::size_t number, std::uint64_t seconds) {
    const auto found = evo::list_scenes(application, seconds, [number](const evo::ListedScene &listed) {
                           return listed.number == number;
                       }).scenes;
    if (found.size() < number)
        throw std::invalid_argument("No scene " + std::to_string(number) + " in the first " +
                                    std::to_string(seconds) + " seconds of this world, " +
                                    std::to_string(found.size()) +
                                    " found: take one of --scenes, or look longer with --seconds N");
    return found.back();
}
#endif
}

int main(int argc, char **argv) {
    try {
        auto arguments = kinetra_lab::utf8_arguments(argc, argv);
        const auto replayed = replayed_arguments(arguments);
        std::uint32_t seed = 1;
        std::vector<std::string_view> given;
        std::optional<std::string> keep_world, from_world;
        bool open_world = false, admit_graduates = false;
        std::optional<std::uint64_t> seconds;
        std::optional<std::uint64_t> report;
        int frames = 0;
        bool brain = false, code = false, imitation = false, experience = false, tools = false;
        bool patches = false, settle = false, no_bodies = false, evolve_mutation = false;
        bool one_founder = false;
        bool across = true;
        std::optional<std::string> night;
        std::optional<int> night_pack;
        std::optional<int> crafts;
        std::optional<float> diligence, drift, body_drift, temperament_drift, reward;
        std::optional<evo::Handicap> handicap;
        std::optional<evo::BrainKind> brain_kind;
        std::optional<evo::Movement> movement;
        std::optional<evo::Ecology> ecology;
        std::optional<evo::GroundMode> ground;
        std::optional<evo::RoadMode> roads;
        std::optional<bool> stores;
        bool bonds = false, asexual = false;
        std::optional<evo::BondActs> acts;
        std::optional<bool> seasons, carcasses, growth;
        std::optional<std::array<std::string, 2>> duel;
        std::optional<std::vector<std::string>> tournament;
        std::optional<Schools> schools;
        std::optional<HunterSchool> hunters;
        std::optional<int> hunter_count;
        auto habitat = evo::Habitat::meadow;
        std::optional<evo::Region> start_region;
        std::optional<std::string> record, send;
        bool scenes = false;
        std::optional<std::size_t> scene;
        std::optional<int> speed;
        std::optional<std::string> load, keep, school_file, hunter_file, observe;
        std::optional<int> classes;
        std::optional<std::size_t> school_cells;
        bool school_debug_layers = false, school_boids = false;
        bool stored_schools = false, graduates = false, speed_table = false;
        std::optional<std::uint64_t> exam_seconds;
        std::optional<std::uint32_t> school_exam;
        std::optional<std::uint64_t> keep_every;
        std::optional<std::string> data;
        kinetra_lab::LogOptions log_options;
        kinetra_lab::ControlOptions control_options;
        for (std::size_t i = 1; i < arguments.size(); ++i) {
            const std::string &option = arguments[i];
            given.push_back(option);
            if (option == "--seed" && i + 1 < arguments.size())
                seed = kinetra_lab::number_argument<std::uint32_t>(arguments[++i], "Invalid seed");
            else if (option == "--save-world")
                keep_world = has_value(arguments, i) ? arguments[++i] : std::string{};
            else if (option == "--load-world" && i + 1 < arguments.size())
                from_world = arguments[++i];
            else if (option == "--open-world")
                open_world = true;
            else if (option == "--admit-graduates")
                admit_graduates = true;
            else if (option == "--seconds" && i + 1 < arguments.size())
                seconds = kinetra_lab::number_argument<std::uint64_t>(arguments[++i], "Invalid seconds", 1,
                                                                      10'000'000);
            else if (option == "--report" && i + 1 < arguments.size())
                report = kinetra_lab::number_argument<std::uint64_t>(
                    arguments[++i], "Invalid report interval", 1, 10'000'000);
            else if (option == "--frames" && i + 1 < arguments.size())
                frames = kinetra_lab::number_argument<int>(arguments[++i], "Invalid frame count", 1);
            else if (option == "--record" && i + 1 < arguments.size())
                record = arguments[++i];
            else if (option == "--scenes")
                scenes = true;
            else if (option == "--scene" && i + 1 < arguments.size())
                scene = kinetra_lab::number_argument<std::size_t>(
                    arguments[++i], "Invalid scene number: --scene takes one of --scenes, from 1", 1);
            else if (option == "--data" && i + 1 < arguments.size())
                data = arguments[++i];
            else if (option == "--speed" && i + 1 < arguments.size())
                speed = kinetra_lab::number_argument<int>(arguments[++i], "Invalid speed", 1, 1000);
            else if (option == "--load" && i + 1 < arguments.size())
                load = arguments[++i];
            else if (option == "--save")
                keep = has_value(arguments, i) ? arguments[++i] : std::string{};
            else if (option == "--observe" && i + 1 < arguments.size())
                observe = arguments[++i];
            else if (option == "--save-every" && i + 1 < arguments.size())
                keep_every = kinetra_lab::number_argument<std::uint64_t>(
                    arguments[++i], "Invalid save interval", 1, 10'000'000);
            else if (option == "--stored-schools")
                stored_schools = true;
            else if (option == "--speed-table")
                speed_table = true;
            else if (option == "--graduates")
                graduates = true;
            else if (option == "--hold-school" && i + 1 < arguments.size())
                school_file = arguments[++i];
            else if (option == "--hold-hunter" && i + 1 < arguments.size())
                hunter_file = arguments[++i];
            else if (option == "--classes" && i + 1 < arguments.size())
                classes =
                    kinetra_lab::number_argument<int>(arguments[++i], "Invalid number of classes", 1, 1000);
            else if (option == "--exam-seconds" && i + 1 < arguments.size())
                exam_seconds = kinetra_lab::number_argument<std::uint64_t>(
                    arguments[++i], "Invalid exam seconds", 1, 10'000'000);
            else if (option == "--brain")
                brain = true;
            else if (option == "--unschooled" && !schools)
                schools = Schools::none;
            else if (option == "--school" && i + 1 < arguments.size() && !schools)
                schools = schools_of(arguments[++i]);
            else if (option == "--school-cells" && i + 1 < arguments.size())
                school_cells = kinetra_lab::number_argument<std::size_t>(
                    arguments[++i], "Invalid number of school cells", 1, evo::school::most_cells);
            else if (option == "--school-debug-layers")
                school_debug_layers = true;
            else if (option == "--school-boids")
                school_boids = true;
            else if (option == "--school-exam" && i + 1 < arguments.size())
                school_exam = kinetra_lab::number_argument<std::uint32_t>(
                    arguments[++i], "Invalid exam seed count", 1, max_exam_seeds);
            else if (option == "--hunters" && i + 1 < arguments.size())
                hunters = hunter_school_of(arguments[++i]);
            else if (option == "--hunter-count" && i + 1 < arguments.size())
                hunter_count =
                    kinetra_lab::number_argument<int>(arguments[++i], "Invalid hunter count", 1, 1000);
            else if (option == "--habitat" && i + 1 < arguments.size())
                habitat = habitat_of(arguments[++i]);
            else if (option == "--start" && i + 1 < arguments.size())
                start_region = region_of(arguments[++i]);
            else if (option == "--duel" && i + 2 < arguments.size()) {
                duel = {arguments[i + 1], arguments[i + 2]};
                i += 2;
            } else if (option == "--tournament" && !tournament) {
                tournament.emplace();
                while (i + 1 < arguments.size() && !std::string_view(arguments[i + 1]).starts_with("--"))
                    tournament->emplace_back(arguments[++i]);
            } else if (option == "--send" && i + 1 < arguments.size())
                send = arguments[++i];
            else if (option == "--code")
                code = true;
            else if (option == "--imitation")
                imitation = true;
            else if (option == "--experience")
                experience = true;
            else if (option == "--tools")
                tools = true;
            else if (option == "--no-bodies")
                no_bodies = true;
            else if (option == "--patches")
                patches = true;
            else if (option == "--one-founder")
                one_founder = true;
            else if (option == "--no-across")
                across = false;
            else if (option == "--night" && i + 1 < arguments.size()) {
                night = arguments[++i];
                if (*night != "on" && *night != "unsheltered" && *night != "off")
                    throw std::invalid_argument("--night takes on, unsheltered or off");
            } else if (option == "--night-pack" && i + 1 < arguments.size())
                night_pack =
                    kinetra_lab::number_argument<int>(arguments[++i], "Invalid pack of night hunters", 1, 64);
            else if (option == "--settle")
                settle = true;
            else if (option == "--crafts" && i + 1 < arguments.size())
                crafts = kinetra_lab::number_argument<int>(arguments[++i], "Invalid number of crafts", 1,
                                                           static_cast<int>(evo::craft_count));
            else if (option == "--diligence" && i + 1 < arguments.size())
                diligence =
                    kinetra_lab::number_argument<float>(arguments[++i], "Invalid diligence", 0.f, 1.f);
            else if (option == "--drift" && i + 1 < arguments.size())
                drift = kinetra_lab::number_argument<float>(arguments[++i], "Invalid drift", 0.f, 1.f);
            else if (option == "--body-drift" && i + 1 < arguments.size())
                body_drift =
                    kinetra_lab::number_argument<float>(arguments[++i], "Invalid body drift", 0.f, 1.f);
            else if (option == "--temperament-drift" && i + 1 < arguments.size())
                temperament_drift = kinetra_lab::number_argument<float>(
                    arguments[++i], "Invalid temperament drift", 0.f, 1.f);
            else if (option == "--reward" && i + 1 < arguments.size())
                reward = kinetra_lab::number_argument<float>(arguments[++i], "Invalid reward rate", 0.f, 1.f);
            else if (option == "--evolve-mutation")
                evolve_mutation = true;
            else if (option == "--brain-kind" && i + 1 < arguments.size()) {
                brain_kind = evo::brain_kind_named(arguments[++i]);
                if (!brain_kind)
                    throw std::invalid_argument("Invalid brain kind: pass reflex or mind");
            } else if (option == "--movement" && i + 1 < arguments.size()) {
                movement = evo::movement_named(arguments[++i]);
                if (!movement)
                    throw std::invalid_argument("Invalid movement: pass glide or body");
            } else if (option == "--ecology" && i + 1 < arguments.size()) {
                ecology = evo::ecology_named(arguments[++i]);
                if (!ecology)
                    throw std::invalid_argument("Invalid ecology: pass pieces or flow");
            } else if (option == "--ground" && i + 1 < arguments.size()) {
                ground = evo::ground_mode_named(arguments[++i]);
                if (!ground)
                    throw std::invalid_argument("Invalid ground: pass on, watch or off");
            } else if (option == "--roads" && i + 1 < arguments.size()) {
                roads = evo::road_mode_named(arguments[++i]);
                if (!roads)
                    throw std::invalid_argument("Invalid roads: pass on, watch or off");
            } else if (option == "--stores" && i + 1 < arguments.size()) {
                const auto &given_stores = arguments[++i];
                if (given_stores != "on" && given_stores != "off")
                    throw std::invalid_argument("Invalid stores: pass on or off");
                stores = given_stores == "on";
            } else if (option == "--bonds") {
                bonds = true;
            } else if (option == "--asexual") {
                asexual = true;
            } else if (option == "--acts" && i + 1 < arguments.size()) {
                acts = evo::acts_named(arguments[++i]);
                if (!acts)
                    throw std::invalid_argument("Invalid acts: pass all, or one or more of near, share and "
                                                "call with commas between them");
            } else if (option == "--seasons" && i + 1 < arguments.size()) {
                const auto &given_seasons = arguments[++i];
                if (given_seasons != "on" && given_seasons != "off")
                    throw std::invalid_argument("Invalid seasons: pass on or off");
                seasons = given_seasons == "on";
            } else if ((option == "--carcasses" || option == "--growth") && i + 1 < arguments.size()) {
                const auto &switched = arguments[++i];
                if (switched != "on" && switched != "off")
                    throw std::invalid_argument("Invalid " + option.substr(2) + ": pass on or off");
                (option == "--growth" ? growth : carcasses) = switched == "on";
            } else if (option == "--handicap" && i + 1 < arguments.size())
                handicap = handicap_of(arguments[++i]);
            else if (i + 1 < arguments.size() &&
                     (kinetra_lab::log_argument(option, arguments[i + 1], log_options) ||
                      kinetra_lab::control_argument(option, arguments[i + 1], control_options)))
                ++i;
            else
                throw std::invalid_argument(usage);
        }
        const bool commanded = control_options.port || replayed.record;
        if (commanded) {
            std::vector<std::string_view> allowed(founding_options.begin(), founding_options.end());
            allowed.insert(allowed.end(), {"--observe", "--log", "--log-level"});
            if (!replayed.record)
                allowed.insert(allowed.end(), {"--control-port", "--record"});
            refuse_others(given, allowed,
                          "--control-port and --replay run a world without a window by the "
                          "commands they get: they take only the options that found a world, "
                          "--record, --observe, --log and --log-level");
        }
        if (stored_schools) {
            refuse_others(given, stored_schools_options, "--stored-schools takes no other option");
            print_stored_schools();
            return 0;
        }
        if (speed_table) {
            refuse_others(given, speed_table_options,
                          "--speed-table takes only --seed, --seconds, --brain-kind, --reward, "
                          "--movement and --ecology");
            if (reward.value_or(0.f) > 0 && brain_kind != evo::BrainKind::mind)
                throw std::invalid_argument("--reward needs --brain-kind mind");
            print_speed_table(seed, seconds.value_or(default_speed_seconds),
                              brain_kind.value_or(evo::BrainKind::reflex), reward.value_or(0.f),
                              movement.value_or(evo::default_movement),
                              ecology.value_or(evo::Ecology::pieces));
            return 0;
        }
        if (one_founder && (load || duel || from_world || open_world || tournament || school_file ||
                            hunter_file || school_exam))
            throw std::invalid_argument("--one-founder founds a new world: not with --load, --duel, "
                                        "--load-world, --open-world, --tournament, --hold-school, "
                                        "--hold-hunter or --school-exam");
        if (tools && habitat != evo::Habitat::rift)
            throw std::invalid_argument("--tools requires --habitat rift");
        if (start_region && (open_world || from_world))
            throw std::invalid_argument("--start founds a new world: not with --open-world or --load-world");
        if (start_region && habitat != evo::Habitat::regions)
            throw std::invalid_argument("--start requires --habitat regions");
        if (habitat == evo::Habitat::regions && (tournament || school_file))
            throw std::invalid_argument("--tournament and --hold-school keep to the small habitats: not "
                                        "--habitat regions");
        if (habitat == evo::Habitat::regions && ecology == evo::Ecology::flow)
            throw std::invalid_argument(
                "--habitat regions grows its food in pieces: leave --ecology flow out");
        if (tools && settle)
            throw std::invalid_argument("--settle and --tools do not go together yet");
        if ((crafts || diligence || drift) && !settle)
            throw std::invalid_argument("--crafts, --diligence and --drift are for --settle");
        if (admit_graduates && (!open_world || !keep_world))
            throw std::invalid_argument("--admit-graduates requires --open-world and --save-world FILE");
        if (hunter_file) {
            refuse_others(given, hold_hunter_options, "--hold-hunter only takes --seed");
            hold_hunter(seed, *hunter_file);
            return 0;
        }
        if (tournament) {
            refuse_others(given, tournament_options,
                          "--tournament only takes --seconds, --seed, --habitat, "
                          "--imitation, --experience, --tools and --patches");
            if (!seconds)
                throw std::invalid_argument("--tournament requires --seconds N");
            if (tournament->size() < 3)
                throw std::invalid_argument("--tournament needs at least three grazer codes or code files");
            print_tournament(*tournament, {seed, *seconds, habitat, imitation ? imitation_rate : 0.f,
                                           experience ? evo::experience_learning_rate : 0.f, tools, patches});
            return 0;
        }
        if ((classes || exam_seconds) && !school_file)
            throw std::invalid_argument("--classes and --exam-seconds are for --hold-school FILE");
        if (school_exam) {
            refuse_others(given, school_exam_options,
                          "--school-exam only takes --seed, --school demo|dotio|i4sim|all, "
                          "--school-cells, --school-boids, --school-debug-layers and "
                          "--brain-kind");
            print_school_exam(
                seed, schools.value_or(Schools::all), brain_kind.value_or(evo::BrainKind::reflex),
                {school_cells.value_or(evo::school::default_cells), school_debug_layers, school_boids},
                *school_exam);
            return 0;
        }
        if (school_file) {
            refuse_others(given, hold_school_options,
                          "--hold-school only takes --habitat, --seed, --classes, --seconds, "
                          "--exam-seconds, --school-cells, --school-boids and --school or --unschooled");
            evo::Course course;
            course.habitat = habitat;
            course.class_seconds = seconds.value_or(course.class_seconds);
            course.duel_seconds = exam_seconds.value_or(course.duel_seconds);
            hold_school(
                course, seed, classes.value_or(evo::school::default_classes), schools.value_or(Schools::all),
                {school_cells.value_or(evo::school::default_cells), false, school_boids}, *school_file);
            return 0;
        }
        if (stores == true && !settle && !from_world && !open_world)
            throw std::invalid_argument("--stores on is for a world with camps: pass --settle");
        const evo::school::Watching watching{school_cells.value_or(evo::school::default_cells),
                                             school_debug_layers, school_boids};
        if (reward.value_or(0.f) > 0 && brain_kind != evo::BrainKind::mind && !load && !duel && !from_world &&
            !open_world)
            throw std::invalid_argument("--reward needs --brain-kind mind");
        if (seconds && frames)
            throw std::invalid_argument("--frames is for the window and --seconds for a run without one");
        if (keep_world && (!seconds || record))
            throw std::invalid_argument(
                "--save-world [FILE] is for a run without a window: pass --seconds N");
        if (keep_world && (duel || load || one_founder))
            throw std::invalid_argument("--save-world stores a world that lives by the lab's own rules, so "
                                        "not one of --duel, --load or --one-founder");
        if (from_world && open_world)
            throw std::invalid_argument("--open-world is the stored world of the release and --load-world "
                                        "one of a file: pass one of them");
        if (send && !from_world && !open_world)
            throw std::invalid_argument("--send FILE sends a creature into a stored world: pass "
                                        "--open-world or --load-world FILE");
        if (from_world || open_world)
            refuse_others(
                given, stored_world_options,
                "--load-world and --open-world go on with a stored world, which has "
                "its own seed, habitat, founders and shape: they only take "
                "--seconds, --report, "
                "--save, --save-every, --save-world, --admit-graduates, --observe, --code, "
                "--frames, --record, --scenes, --scene, --speed, --brain, --imitation, --experience, "
                "--no-bodies, --body-drift, --temperament-drift, "
                "--evolve-mutation, --brain-kind, --reward, --movement, --ecology, --ground, "
                "--seasons, --carcasses, --growth, --roads, --stores, --bonds, --asexual, --acts, --data, "
                "--log, "
                "--log-level, --control-port and --send");
        if (scenes && (!seconds || record || scene || frames || report || keep || keep_every || keep_world ||
                       observe || code || speed || brain))
            throw std::invalid_argument(
                "--scenes lists the scenes of a run without a window: pass --seconds N, "
                "and leave --record, --scene, --frames, --report, --save, --save-every, "
                "--save-world, --observe, --code, --speed and --brain out");
        if (scene && (!record || speed || brain))
            throw std::invalid_argument("--scene K films one scene at the world's own speed: pass --record "
                                        "FILE.gif, and leave --speed and --brain out");
        if (!record && (speed || brain))
            throw std::invalid_argument("--speed and --brain are for --record FILE.gif");
        if (record && (frames || report))
            throw std::invalid_argument("--record takes --seconds, --speed and --brain only");
        if (keep_every && !keep)
            throw std::invalid_argument("--save-every is for --save [DIR]");
        if (keep && (!seconds || record))
            throw std::invalid_argument("--save [DIR] is for a run without a window: pass --seconds N");
        if (observe && record && !commanded)
            throw std::invalid_argument("--observe DIR observes a run, not a film: leave --record out");
        if (graduates && (schools || load || duel))
            throw std::invalid_argument("--graduates founds a world of the stored schools' graduates, so "
                                        "--school, --unschooled, --load and --duel have no meaning");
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
        if (!commanded && (!seconds || record))
            throw std::invalid_argument("This build has no window: pass --seconds N for a run without one");
#endif
        const auto lives_on = [&](evo::WorldSettings &rules) {
            if (imitation)
                rules.imitation_rate = imitation_rate;
            if (experience)
                rules.experience_rate = evo::experience_learning_rate;
            if (no_bodies)
                rules.bodies = false;
            if (body_drift)
                rules.body_drift = *body_drift;
            if (temperament_drift)
                rules.temperament_drift = *temperament_drift;
            if (evolve_mutation)
                rules.mutation_adaptation = evo::evolved_mutation_adaptation;
            if (brain_kind)
                rules.brain_kind = *brain_kind;
            if (reward)
                rules.reward_rate = *reward;
            if (movement)
                rules.movement = *movement;
            if (ground)
                rules.ground.mode = *ground;
            if (roads)
                rules.roads.mode = *roads;
            if (stores)
                rules.stores.on = *stores;
            if (bonds)
                rules.bonds.on = rules.bonds.two_parents = true;
            if (asexual)
                rules.bonds.two_parents = false;
            if (acts)
                rules.bonds.acts = *acts;
            if (seasons)
                rules.climate.seasons = *seasons;
            if (carcasses)
                rules.carcasses.on = *carcasses;
            if (growth)
                rules.growth.on = *growth;
        };
        const auto live_kind = brain_kind.value_or(evo::BrainKind::reflex);
        std::optional<evo::World> stored;
        Start start;
        if (from_world || open_world) {
            if (from_world) {
                std::ifstream file(kinetra_lab::utf8_path(*from_world));
                if (!file)
                    throw std::runtime_error("Cannot read " + *from_world);
                stored = restored_world(file, lives_on);
            } else {
                std::istringstream file{std::string(evo::stored_open_world_text())};
                stored = restored_world(file, lives_on);
            }
            if (movement == evo::Movement::glide && stored->settings().movement == evo::Movement::body)
                throw std::invalid_argument("This world is of bodies, which --movement glide would drop: "
                                            "leave --movement out, or pass --movement body");
            if (ecology && *ecology != stored->settings().ecology)
                throw std::invalid_argument("This world is of --ecology " +
                                            std::string(evo::ecology_name(stored->settings().ecology)) +
                                            ", which it keeps: leave --ecology out, or pass --ecology " +
                                            std::string(evo::ecology_name(stored->settings().ecology)));
            if (const auto kept = stored->settings().ground.mode; ground && *ground != kept)
                throw std::invalid_argument("This world is of --ground " +
                                            std::string(evo::ground_mode_name(kept)) +
                                            ", which it keeps: leave --ground out, or pass --ground " +
                                            std::string(evo::ground_mode_name(kept)));
            if (const auto kept = stored->settings().roads.mode; roads && *roads != kept)
                throw std::invalid_argument("This world is of --roads " +
                                            std::string(evo::road_mode_name(kept)) +
                                            ", which it keeps: leave --roads out, or pass --roads " +
                                            std::string(evo::road_mode_name(kept)));
            if (seasons == false && stored->settings().climate.seasons)
                throw std::invalid_argument("This world has --seasons on, which it keeps: leave --seasons "
                                            "out, or pass --seasons on");
            if (carcasses == false && stored->settings().carcasses.on)
                throw std::invalid_argument("This world has --carcasses on, which it keeps: leave "
                                            "--carcasses out, or pass --carcasses on");
            if (growth == false && stored->settings().growth.on)
                throw std::invalid_argument("This world has --growth on, which it keeps: leave --growth "
                                            "out, or pass --growth on");
            if (stores == false && stored->settings().stores.on)
                throw std::invalid_argument("This world has --stores on, which it keeps: leave --stores "
                                            "out, or pass --stores on");
            if (asexual && stored->settings().bonds.two_parents)
                throw std::invalid_argument("This world has children of two parents, which it keeps: leave "
                                            "--asexual out");
            if (const auto kept = stored->settings().bonds.acts; acts && *acts != kept)
                throw std::invalid_argument("This world is of --acts " + evo::acts_name(kept) +
                                            ", which it keeps: leave --acts out, or pass --acts " +
                                            evo::acts_name(kept));
            std::cout << "Loaded the " << evo::habitat_name(stored->settings().habitat)
                      << (stored->settings().habitat == evo::Habitat::open ? " world" : "") << " of seed "
                      << stored->seed() << " at tick " << stored->ticks() << " with "
                      << stored->creatures().size() << " creatures from "
                      << (from_world ? *from_world : "this release") << '\n';
            if (stored->settings().movement == evo::Movement::body)
                std::cout << "Movement: bodies\n";
            if (stored->settings().ecology == evo::Ecology::flow)
                std::cout << "Ecology: flow, a star and plants that bear the food\n";
            print_ground(stored->settings().ground.mode);
            print_seasons(stored->settings().climate);
            print_bodies(stored->settings());
            print_roads(stored->settings().roads.mode);
            print_stores(stored->settings().stores);
            print_bonds(stored->settings().bonds);
            if (send)
                send_newcomer(*stored, *send);
        } else {
            start =
                duel   ? read_duel(*duel)
                : load ? loaded(*load)
                : graduates
                    ? Start{graduates_for(seed, hunters, live_kind, watching), {}}
                    : Start{founders_for(seed, schools.value_or(Schools::all), hunters, live_kind, watching),
                            {}};
            if (hunters)
                start.settings.hunters = hunter_count.value_or(evo::school::default_hunters);
            if (patches)
                start.settings = evo::with_patches(start.settings);
            if (handicap) {
                for (auto &founder : start.founders)
                    if (!duel || founder.tribe == 1)
                        founder.handicap = *handicap;
                std::cout << "Handicap: " << (duel ? "tribe 1 is " : "every creature is ")
                          << handicap_name(*handicap) << '\n';
            }
            if (one_founder) {
                evo::found_one_line(start.settings);
                std::cout << "Founders: one grazer, no rescue\n"
                          << "Food: " << evo::one_line_food_at_start << " pieces at the start";
                if (ecology.value_or(evo::Ecology::pieces) == evo::Ecology::pieces)
                    std::cout << ", " << evo::one_line_food_per_second << " a second, at most "
                              << evo::one_line_food_limit;
                std::cout << '\n';
            }
            start.settings.habitat = habitat;
            start.settings.start = start_region.value_or(evo::Region::meadow);
            start.settings.across = across;
            if (evo::has_river(habitat))
                std::cout << "River: a narrow and a wide ford, stone only across"
                          << (across ? "" : "; no grazer learns the ford (--no-across)") << '\n';
            if (std::ranges::any_of(start.founders, [](const evo::Founder &founder) {
                    return founder.brain.kind() == evo::BrainKind::mind;
                }))
                start.settings.brain_kind = evo::BrainKind::mind;
            start.settings.movement = evo::default_movement;
            evo::live_as_in_the_launcher(start.settings);
            lives_on(start.settings);
            if (start.settings.brain_kind == evo::BrainKind::mind)
                std::cout << "Brains: minds\n";
            if (start.settings.reward_rate > 0)
                std::cout << "Reward: rate " << start.settings.reward_rate << '\n';
            if (start.settings.movement == evo::Movement::body)
                std::cout << "Movement: bodies\n";
            start.settings.tools = tools;
            start.settings.settling = settle;
            start.settings.ecology = ecology.value_or(evo::Ecology::pieces);
            if (start.settings.ecology == evo::Ecology::flow)
                std::cout << "Ecology: flow, a star and plants that bear the food\n";
            print_ground(start.settings.ground.mode);
            print_seasons(start.settings.climate);
            print_bodies(start.settings);
            print_roads(start.settings.roads.mode);
            print_stores(start.settings.stores);
            print_bonds(start.settings.bonds);
            start.settings.crafts = crafts.value_or(start.settings.crafts);
            if (start.settings.night.on && !night &&
                (start.settings.hunters > 0 || start.settings.ecology == evo::Ecology::flow)) {
                start.settings.night.on = false;
                start.settings.hunter_rescue_below = evo::WorldSettings{}.hunter_rescue_below;
            }
            if (night) {
                start.settings.night.on = *night != "off";
                start.settings.night.shelter = *night != "unsheltered";
                if (start.settings.night.on)
                    start.settings.hunter_rescue_below = 0;
            }
            start.settings.night.pack = night_pack.value_or(start.settings.night.pack);
            if (start.settings.night.on) {
                std::cout << "Night: " << start.settings.night.day_seconds << " s of day, "
                          << start.settings.night.night_seconds << " s of night, "
                          << (start.settings.night.pack > 0
                                  ? "a pack of " + std::to_string(start.settings.night.pack) + " hunters"
                                  : std::string("a pack of hunters that grows with the family"))
                          << (start.settings.night.shelter ? "" : " that no fire or hut keeps off") << '\n';
            }
            start.settings.diligence = diligence.value_or(start.settings.diligence);
            start.settings.diligence_drift = drift.value_or(start.settings.diligence_drift);
            if (habitat != evo::Habitat::meadow)
                std::cout << "Habitat: " << evo::habitat_name(habitat) << '\n';
            if (habitat == evo::Habitat::regions)
                std::cout << "Start: " << evo::region_name(start.settings.start) << '\n';
            if (patches)
                std::cout << "Food: in " << start.settings.food_patches << " patches\n";
            if (settle)
                std::cout << "Settling: wood and stone appear, and grazers carry them to camps\n";
        }
        const auto world_seed = stored ? stored->seed() : seed;
        kinetra_lab::RunLog run_log(log_options, "evo", world_seed, std::cerr);
        run_log.log().info(
            "evo.run", "configuration",
            {{"mode", replayed.record        ? "replay"
                      : control_options.port ? "control"
                      : scenes               ? "scenes"
                      : seconds && !record   ? "meadow"
                      : scene                ? "scene"
                      : record               ? "record"
                                             : "window"},
             {"habitat", std::string(evo::habitat_name(stored ? stored->settings().habitat : habitat))},
             {"world", stored ? (from_world ? *from_world : std::string("open")) : std::string()},
             {"seconds", seconds.value_or(0)},
             {"observe", observe.value_or(std::string())},
             {"frames", frames}});
        const auto founder_of_hand = [&] {
            return hand_hunter(stored ? stored->founders() : std::span<const evo::Founder>(start.founders),
                               !stored      ? Origin::founded
                               : open_world ? Origin::release
                                            : Origin::stored,
                               schools != Schools::none, seed,
                               stored ? stored->settings().brain_kind : start.settings.brain_kind, watching);
        };
        const bool of_graduates = stored ? std::ranges::any_of(stored->founders(),
                                                               [](const evo::Founder &founder) {
                                                                   return founder.role == evo::Role::grazer &&
                                                                          founder.tribe >= lab_schools.size();
                                                               })
                                         : graduates;
        const auto columns =
            tribe_columns(of_graduates ? TribeNames{habitat_schools} : TribeNames{lab_schools},
                          stored ? &*stored : nullptr);
        const std::vector<std::string_view> tribe_names(columns.begin(), columns.end());
        const TribeNames tribes{tribe_names};
        const auto observed = observe ? std::make_shared<evo::saves::ObservedRuns>(
                                            kinetra_lab::utf8_path(*observe), tribes, &run_log.log())
                                      : nullptr;
        if (commanded) {
            auto hunter = founder_of_hand();
            auto run = stored ? std::make_unique<evo::ControlledRun>(std::move(*stored), std::move(hunter),
                                                                     &run_log.log())
                              : std::make_unique<evo::ControlledRun>(seed, start.founders, start.settings,
                                                                     std::move(hunter), &run_log.log());
            if (observed)
                run->application().watch(observed);
            const auto ended = [&] {
                run.reset();
                if (observed)
                    print_observed(*observed);
            };
            if (replayed.record) {
                const int status =
                    kinetra_lab::replay_and_report(*run, *replayed.record, replayed.options.to,
                                                   record_path(replayed.options.record), std::cout);
                ended();
                return status;
            }
            kinetra::RunRecord header{.kind = std::string(evo::record_kind),
                                      .version = evo::record_version,
                                      .seed = world_seed,
                                      .config = founding_config(arguments)};
            kinetra_lab::control_and_record(*run, *control_options.port, record_path(record),
                                            std::move(header), std::cerr);
            ended();
            return 0;
        }
        if (scenes) {
            evo::Application application(stored ? std::move(*stored)
                                                : evo::World(start.settings, seed, start.founders));
            evo::print_scenes(std::cout, evo::list_scenes(application, *seconds));
            return 0;
        }
        if (seconds && !record) {
            const Saves saves(data, (keep && keep->empty()) || (keep_world && keep_world->empty()));
            auto world =
                print_run(stored ? std::move(*stored) : evo::World(start.settings, seed, start.founders),
                          *seconds, report.value_or(default_report), keep, keep_every.value_or(default_keep),
                          observed.get(), tribes, saves, run_log);
            run_log.log().set_time({world.ticks(), 0});
            run_log.log().info("evo.run", "ended",
                               {{"ticks", world.ticks()},
                                {"seconds", world.seconds()},
                                {"living", static_cast<std::uint64_t>(world.creatures().size())}});
            if (duel)
                print_verdict(world, start);
            if (admit_graduates) {
                const auto admitted = evo::admit_release_graduates(world);
                std::cout << "Admitted " << admitted << " school graduates at tick " << world.ticks() << '\n';
                print_census(world, tribes);
            }
            if (code)
                print_code(world);
            if (keep_world && keep_world->empty())
                saves.world(world);
            else if (keep_world)
                save_world(world, *keep_world);
            return 0;
        }
#ifdef EVO_RUNTIME
        const auto store = kinetra_lab::run_store(data);
        const auto guide = record ? nullptr : kinetra_lab::window_guide_memory(store, "evo");
        kinetra::Runtime runtime("Evo", kinetra_lab::window_width, kinetra_lab::window_height,
                                 &run_log.log());
        auto hunter = founder_of_hand();
        auto session =
            stored ? evo::create_session(std::move(*stored), guide, std::move(hunter))
                   : evo::create_session(seed, start.founders, start.settings, guide, std::move(hunter));
        if (scene) {
            evo::FilmFile file(*record);
            evo::Application looked(evo::World(session->application().world()));
            const auto listed = found_scene(looked, *scene, seconds.value_or(default_look_seconds));
            std::ostringstream film;
            const auto filmed = evo::record_scene(runtime, *session, listed, {}, film);
            file.write(film.view());
            std::cout << "Filmed " << filmed << " frames of scene " << *scene << " into " << *record << '\n';
            return 0;
        }
        if (record) {
            std::ofstream file(kinetra_lab::utf8_path(*record), std::ios::binary);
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
        if (observed)
            session->application().watch(observed);
        run_log.log().info("evo.session", "started", {{"seed", world_seed}});
        launcher::run_alone(runtime, launcher::Variant::evo,
                            {.seed = seed, .guide = guide, .store = store, .log = &run_log.log()},
                            std::move(session), frames);
        if (observed)
            print_observed(*observed);
#endif
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
