#include "evo/graduates.h"

#include "evo/code.h"
#include "evo/trials.h"
#include "record_lines.h"

#include <algorithm>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace evo {
namespace {
constexpr std::string_view magic = "evo-school", kind = "school";
constexpr int version = 1;
/// More graduates than any school has classes, and more seconds than any run lasts; a file
/// that claims more is refused.
constexpr std::uint64_t most_graduates = 1000, most_seconds = 10'000'000;
constexpr std::uint64_t most32 = 0xffffffffu;

/// `brain` as a grazer's creature code holds it.
Brain coded(const Brain &brain) {
    return decode(encode(brain, Role::grazer)).brain;
}

std::uint64_t number(std::istringstream &line, const std::string &what, std::uint64_t most) {
    return record::number(line, kind, what, most);
}

/// The one number of the line `key`.
std::uint64_t keyed_number(std::istream &in, std::string_view key, std::uint64_t most) {
    auto line = record::keyed_line(in, kind, key);
    return number(line, "the value of '" + std::string(key) + "'", most);
}
} // namespace

std::optional<Graduate> graduate_of(const World &world, std::uint32_t seed) {
    const Creature *best = nullptr;
    for (const auto &creature : world.creatures())
        if (creature.role == Role::grazer && (!best || creature.children > best->children))
            best = &creature;
    if (!best)
        return std::nullopt;
    Graduate graduate;
    graduate.seed = seed;
    graduate.tribe = best->tribe;
    graduate.generation = best->generation;
    graduate.children = best->children;
    graduate.brain = coded(best->brain);
    return graduate;
}

void examine(Graduate &graduate, const Brain &pupil, const Course &course) {
    const Decoded examined{graduate.brain, Role::grazer}, began{coded(pupil), Role::grazer};
    graduate.won = graduate.level = graduate.lost = 0;
    graduate.eaten = graduate.pupil_eaten = 0;
    const auto score = [&](DuelOutcome outcome, DuelOutcome win) {
        ++(outcome == DuelOutcome::draw ? graduate.level : outcome == win ? graduate.won : graduate.lost);
    };
    for (const auto seed : exam_seeds) {
        // Both ways round, so each of the two takes each start.
        auto duel = duel_between({examined, began});
        duel.settings.habitat = course.habitat;
        score(fight(duel, seed, static_cast<double>(course.duel_seconds)).outcome(), DuelOutcome::first);
        duel = duel_between({began, examined});
        duel.settings.habitat = course.habitat;
        score(fight(duel, seed, static_cast<double>(course.duel_seconds)).outcome(), DuelOutcome::second);
        const auto seconds = static_cast<double>(course.forage_seconds);
        graduate.eaten += forage(examined.brain, course.habitat, seed, seconds);
        graduate.pupil_eaten += forage(began.brain, course.habitat, seed, seconds);
    }
}

std::optional<Graduate> hold_class(const Course &course, std::uint32_t seed,
                                   std::span<const Founder> founders) {
    WorldSettings settings;
    settings.habitat = course.habitat;
    World world(settings, seed, founders);
    while (world.seconds() < static_cast<double>(course.class_seconds))
        world.tick();
    auto graduate = graduate_of(world, seed);
    if (!graduate)
        return std::nullopt;
    // A world makes its grazers from the grazer founders in turn, so the line's founder is
    // among them.
    const auto pupil = std::ranges::find_if(founders, [&](const Founder &founder) {
        return founder.role == Role::grazer && founder.tribe == graduate->tribe;
    });
    if (pupil == founders.end())
        throw std::logic_error("A graduate's tribe has no founder");
    examine(*graduate, pupil->brain, course);
    return graduate;
}

std::vector<Founder> graduate_founders(std::span<const SchoolRecord> schools) {
    if (schools.size() > 256)
        throw std::invalid_argument("A world of graduates takes 256 schools at most");
    std::size_t classes = 0;
    for (const auto &school : schools)
        classes = std::max(classes, school.graduates.size());
    std::vector<Founder> founders;
    for (std::size_t held = 0; held < classes; ++held)
        for (std::size_t place = 0; place < schools.size(); ++place)
            if (held < schools[place].graduates.size())
                founders.push_back(
                    {schools[place].graduates[held].brain, static_cast<std::uint8_t>(place), Role::grazer});
    return founders;
}

ExamTotals exam_totals(const SchoolRecord &record) {
    ExamTotals totals;
    for (const auto &graduate : record.graduates) {
        totals.won += graduate.won;
        totals.level += graduate.level;
        totals.lost += graduate.lost;
        totals.eaten += graduate.eaten;
        totals.pupil_eaten += graduate.pupil_eaten;
    }
    return totals;
}

void write(std::ostream &out, const SchoolRecord &record) {
    out << magic << ' ' << version << '\n'
        << "habitat " << habitat_name(record.course.habitat) << '\n'
        << "class-seconds " << record.course.class_seconds << '\n'
        << "duel-seconds " << record.course.duel_seconds << '\n'
        << "forage-seconds " << record.course.forage_seconds << '\n'
        << "graduates " << record.graduates.size() << '\n';
    for (const auto &graduate : record.graduates)
        out << "g " << graduate.seed << ' ' << static_cast<unsigned>(graduate.tribe) << ' '
            << graduate.generation << ' ' << graduate.children << ' ' << graduate.won << ' ' << graduate.level
            << ' ' << graduate.lost << ' ' << graduate.eaten << ' ' << graduate.pupil_eaten << ' '
            << encode(graduate.brain, Role::grazer) << '\n';
}

SchoolRecord read_school(std::istream &in) {
    if (keyed_number(in, magic, most32) != version)
        record::refuse(kind, "this program reads version " + std::to_string(version));
    SchoolRecord school;
    auto habitat = record::keyed_line(in, kind, "habitat");
    std::string name;
    habitat >> name;
    const auto named = habitat_named(name);
    if (!named)
        record::refuse(kind, "unknown habitat '" + name + "'");
    school.course.habitat = *named;
    school.course.class_seconds = keyed_number(in, "class-seconds", most_seconds);
    school.course.duel_seconds = keyed_number(in, "duel-seconds", most_seconds);
    school.course.forage_seconds = keyed_number(in, "forage-seconds", most_seconds);
    const auto count = keyed_number(in, "graduates", most_graduates);
    for (std::uint64_t index = 0; index < count; ++index) {
        const std::string where = "graduate " + std::to_string(index + 1);
        auto line = record::keyed_line(in, kind, "g");
        Graduate graduate;
        graduate.seed = static_cast<std::uint32_t>(number(line, where + "'s class", most32));
        graduate.tribe = static_cast<std::uint8_t>(number(line, where + "'s tribe", 255));
        graduate.generation = static_cast<std::uint32_t>(number(line, where + "'s generation", most32));
        graduate.children = static_cast<std::uint32_t>(number(line, where + "'s children", most32));
        graduate.won = static_cast<std::uint32_t>(number(line, where + "'s duels won", most32));
        graduate.level = static_cast<std::uint32_t>(number(line, where + "'s level duels", most32));
        graduate.lost = static_cast<std::uint32_t>(number(line, where + "'s duels lost", most32));
        graduate.eaten = number(line, where + "'s food", ~std::uint64_t{0});
        graduate.pupil_eaten = number(line, where + "'s pupil's food", ~std::uint64_t{0});
        std::string code;
        line >> code;
        try {
            const auto decoded = decode(code);
            if (decoded.role != Role::grazer)
                record::refuse(kind, where + " is no grazer");
            graduate.brain = decoded.brain;
        } catch (const std::invalid_argument &error) {
            record::refuse(kind, where + "'s code: " + error.what());
        }
        school.graduates.push_back(graduate);
    }
    return school;
}

} // namespace evo
