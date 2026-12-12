#include "evo/graduates.h"
#include "evo/school_summaries.h"

#include "evo/code.h"
#include "evo/trials.h"
#include "test_worlds.h"

#include "stored_school_texts.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <random>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
/// `brain` as a grazer's creature code holds it.
evo::Brain coded(const evo::Brain &brain) {
    return evo::decode(evo::encode(brain, evo::Role::grazer)).brain;
}

/// A short course in the maze: classes of a minute, duels of a quarter of one, foraging for ten
/// seconds. A quarter of a minute is long enough for a walker to have children a sitter has not.
evo::Course short_course() {
    return {evo::Habitat::maze, 60, 15, 10};
}

/// A record of two graduates with random brains and exams made up for the test.
evo::SchoolRecord sample_record() {
    std::mt19937 random(3);
    evo::SchoolRecord record{{evo::Habitat::rift, 900, 600, 60}, {}};
    record.graduates.push_back({1, 0, 22, 5, coded(evo::Brain::random(random, 0.8f)), 6, 0, 0, 1155, 222});
    record.graduates.push_back(
        {2, 2, 18, 6, coded(evo::Brain::random(random, 0.8f)), 3, 1, 2, 700, 4000000000});
    return record;
}

std::string written(const evo::SchoolRecord &record) {
    std::ostringstream out;
    evo::write(out, record);
    return out.str();
}

/// `text` with its first `from` replaced by `to`.
std::string changed(std::string text, const std::string &from, const std::string &to) {
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    return text.replace(at, from.size(), to);
}

void check_refused(const std::string &text, const std::string &reason) {
    std::istringstream in(text);
    CHECK_THROWS_WITH_AS(evo::read_school(in), doctest::Contains(reason.c_str()), std::runtime_error);
}

void check_same(const evo::SchoolRecord &read, const evo::SchoolRecord &kept) {
    CHECK(read.course.habitat == kept.course.habitat);
    CHECK(read.course.class_seconds == kept.course.class_seconds);
    CHECK(read.course.duel_seconds == kept.course.duel_seconds);
    CHECK(read.course.forage_seconds == kept.course.forage_seconds);
    REQUIRE(read.graduates.size() == kept.graduates.size());
    for (std::size_t index = 0; index < read.graduates.size(); ++index) {
        const auto &stored = read.graduates[index], &held = kept.graduates[index];
        CAPTURE(index);
        CHECK(stored.seed == held.seed);
        CHECK(stored.tribe == held.tribe);
        CHECK(stored.generation == held.generation);
        CHECK(stored.children == held.children);
        CHECK(stored.won == held.won);
        CHECK(stored.level == held.level);
        CHECK(stored.lost == held.lost);
        CHECK(stored.eaten == held.eaten);
        CHECK(stored.pupil_eaten == held.pupil_eaten);
        CHECK(stored.brain.genome() == held.brain.genome());
    }
}
} // namespace

TEST_CASE("the graduate of a class is its living grazer with the most children, as its code holds it") {
    // Walkers among food: within a minute several have had children.
    auto settings = evo::testing::bare(12, 0);
    settings.food_at_start = 60;
    settings.food_per_second = 6;
    const std::vector<evo::Founder> founders{{evo::testing::chaser(), 3}};
    evo::World world(settings, 5, founders);
    evo::testing::run(world, 60 * 60);
    const auto most = std::ranges::max_element(world.creatures(), {}, &evo::Creature::children);
    REQUIRE(most != world.creatures().end());
    REQUIRE(most->children > 0);

    const auto graduate = evo::graduate_of(world, 9);
    REQUIRE(graduate);
    CHECK(graduate->seed == 9);
    CHECK(graduate->tribe == 3);
    CHECK(graduate->children == most->children);
    // The oldest of equals: the first in the world's order with that many children.
    const auto first = std::ranges::find(world.creatures(), most->children, &evo::Creature::children);
    CHECK(graduate->generation == first->generation);
    CHECK(graduate->brain.genome() == coded(first->brain).genome());
    // Not examined yet.
    CHECK(graduate->won + graduate->level + graduate->lost == 0);
    CHECK(graduate->eaten + graduate->pupil_eaten == 0);
}

TEST_CASE("a class in which only hunters live has no graduate") {
    auto settings = evo::testing::bare(0, 3);
    const std::vector<evo::Founder> founders{{evo::testing::chaser(), 0, evo::Role::hunter}};
    const evo::World world(settings, 5, founders);
    REQUIRE(world.creatures().size() == 3);
    CHECK_FALSE(evo::graduate_of(world, 1));
}

TEST_CASE("an exam is six duels against the pupil, both ways round, and three foraging trials for each") {
    const auto course = short_course();
    evo::Graduate walker;
    walker.brain = coded(evo::testing::chaser());
    evo::examine(walker, evo::Brain(), course);
    CHECK(walker.won == evo::exam_duels);
    CHECK(walker.level == 0);
    CHECK(walker.lost == 0);
    CHECK(walker.eaten > walker.pupil_eaten);
    // The trials are the foraging trials of the exam's seeds, for each of the two.
    std::uint64_t walked = 0, sat = 0;
    for (const auto seed : evo::exam_seeds) {
        walked += evo::forage(walker.brain, course.habitat, seed, static_cast<double>(course.forage_seconds));
        sat += evo::forage(evo::Brain(), course.habitat, seed, static_cast<double>(course.forage_seconds));
    }
    CHECK(walker.eaten == walked);
    CHECK(walker.pupil_eaten == sat);

    // A graduate that sits loses every duel to a pupil that walks, and an exam taken again
    // counts from zero: nothing of the walker's is left in it.
    evo::examine(walker, evo::testing::chaser(), course);
    CHECK(walker.won + walker.level + walker.lost == evo::exam_duels);
    CHECK(walker.eaten == walked);
    CHECK(walker.pupil_eaten == walked);
    evo::Graduate sitter;
    evo::examine(sitter, evo::testing::chaser(), course);
    CHECK(sitter.won == 0);
    CHECK(sitter.lost == evo::exam_duels);
    CHECK(sitter.eaten == sat);
}

TEST_CASE("a class lives in its habitat from its founders, and its graduate is examined against its line's") {
    const auto course = short_course();
    // Two lines: walkers as tribe 3 and sitters as tribe 5, which starve within the minute.
    const std::vector<evo::Founder> founders{{evo::testing::chaser(), 3}, {evo::Brain(), 5}};
    const auto graduate = evo::hold_class(course, 4, founders);
    REQUIRE(graduate);
    CHECK(graduate->seed == 4);
    CHECK(graduate->tribe == 3);
    CHECK(graduate->children > 0);
    CHECK(graduate->won + graduate->level + graduate->lost == evo::exam_duels);
    // Its pupil is the founder of tribe 3: the walker's trials, not the sitter's.
    std::uint64_t pupil = 0;
    for (const auto seed : evo::exam_seeds)
        pupil += evo::forage(coded(evo::testing::chaser()), course.habitat, seed,
                             static_cast<double>(course.forage_seconds));
    CHECK(graduate->pupil_eaten == pupil);
    // The same class again gives the same graduate.
    const auto again = evo::hold_class(course, 4, founders);
    REQUIRE(again);
    CHECK(again->brain.genome() == graduate->brain.genome());
    CHECK(again->won == graduate->won);
    CHECK(again->eaten == graduate->eaten);
}

TEST_CASE("a school's record reads back as it was written") {
    const auto record = sample_record();
    const auto text = written(record);
    CHECK(text.starts_with("evo-school 1\nhabitat rift\nclass-seconds 900\nduel-seconds 600\n"
                           "forage-seconds 60\ngraduates 2\ng 1 0 22 5 6 0 0 1155 222 EVO1-"));
    std::istringstream in(text);
    check_same(evo::read_school(in), record);
    // What was read writes the same text again.
    std::istringstream second(text);
    CHECK(written(evo::read_school(second)) == text);
    // A checkout on Windows may end its lines with a carriage return too.
    std::string windows;
    for (const char character : text)
        windows += character == '\n' ? std::string("\r\n") : std::string(1, character);
    std::istringstream crlf(windows);
    check_same(evo::read_school(crlf), record);
    // A school without a graduate is a record too.
    std::istringstream empty("evo-school 1\nhabitat maze\nclass-seconds 1\nduel-seconds 1\n"
                             "forage-seconds 1\ngraduates 0\n");
    CHECK(evo::read_school(empty).graduates.empty());
}

TEST_CASE("read_school refuses what is no record of a school, and says why") {
    const auto text = written(sample_record());
    check_refused("", "the line 'evo-school' is missing");
    check_refused(changed(text, "evo-school 1", "evo-snapshot 3"),
                  "expected 'evo-school' and found 'evo-snapshot'");
    check_refused(changed(text, "evo-school 1", "evo-school 2"), "this program reads version 1");
    check_refused(changed(text, "habitat rift", "habitat desert"), "unknown habitat 'desert'");
    check_refused(changed(text, "class-seconds 900\n", ""),
                  "expected 'class-seconds' and found 'duel-seconds'");
    check_refused(changed(text, "duel-seconds 600", "duel-seconds soon"),
                  "the value of 'duel-seconds' is missing or out of range");
    check_refused(changed(text, "forage-seconds 60", "forage-seconds 99999999"),
                  "the value of 'forage-seconds' is missing or out of range");
    check_refused(changed(text, "graduates 2", "graduates 3"), "the line 'g' is missing");
    check_refused(changed(text, "graduates 2", "graduates 1001"),
                  "the value of 'graduates' is missing or out of range");
    check_refused(changed(text, "g 2 2 18", "g 2 256 18"), "graduate 2's tribe is missing or out of range");
    check_refused(changed(text, "g 1 0 22 5 6 0 0 1155 222 EVO1-", "g 1 0 22 5 6 0 0 1155 EVO1-"),
                  "graduate 1's pupil's food is missing or out of range");
    check_refused(changed(text, " EVO1-", " EVO9-"), "graduate 1's code: Invalid creature code");
    // A hunter's code is a creature, and no graduate.
    std::mt19937 random(8);
    const auto hunter = evo::encode(evo::Brain::random(random, 0.5f), evo::Role::hunter);
    const auto first_code =
        text.substr(text.find("EVO1-"), text.find('\n', text.find("EVO1-")) - text.find("EVO1-"));
    check_refused(changed(text, first_code, hunter), "graduate 1 is no grazer");
}

TEST_CASE("the exams of a school add up to its totals") {
    const auto totals = evo::exam_totals(sample_record());
    CHECK(totals.won == 9);
    CHECK(totals.level == 1);
    CHECK(totals.lost == 2);
    CHECK(totals.duels() == 12);
    CHECK(totals.eaten == 1855);
    CHECK(totals.pupil_eaten == 4000000222);
    CHECK(evo::exam_totals({}).duels() == 0);
}

TEST_CASE("every habitat has a stored school: eight examined graduates of the classes 1 to 8") {
    const auto &schools = evo::stored_schools();
    // A new habitat brings a school with it: one per habitat, in the habitats' order.
    REQUIRE(schools.size() == evo::habitats.size());
    for (std::size_t place = 0; place < schools.size(); ++place) {
        const auto &school = schools[place];
        CAPTURE(evo::habitat_name(evo::habitats[place]));
        CHECK(school.course.habitat == evo::habitats[place]);
        CHECK(&evo::stored_school(evo::habitats[place]) == &school);
        // Held as the program holds a school unless told otherwise.
        CHECK(school.course.class_seconds == evo::Course{}.class_seconds);
        CHECK(school.course.duel_seconds == evo::Course{}.duel_seconds);
        CHECK(school.course.forage_seconds == evo::Course{}.forage_seconds);
        REQUIRE(school.graduates.size() == 8);
        for (std::size_t index = 0; index < school.graduates.size(); ++index) {
            const auto &graduate = school.graduates[index];
            CAPTURE(index);
            CHECK(graduate.seed == index + 1);
            CHECK(graduate.won + graduate.level + graduate.lost == evo::exam_duels);
            CHECK(graduate.generation > 0);
        }
        // What the release says of its schools: the graduates outlive the pupils they began as.
        const auto totals = evo::exam_totals(school);
        CHECK(totals.won * 2 > totals.duels());
        CHECK(totals.eaten > totals.pupil_eaten);
    }
    // The same schools every time they are asked for.
    CHECK(&evo::stored_schools() == &schools);
    // Held before bodies had genes (#650), each reads as held and is written as it was stored:
    // its graduates' codes are still EVO1, of today's body.
    for (std::size_t place = 0; place < schools.size(); ++place) {
        std::ostringstream again;
        evo::write(again, schools[place]);
        CHECK(again.str() == evo::detail::stored_school_texts[place]);
        for (const auto &founder : evo::graduate_founders(std::span(&schools[place], 1)))
            CHECK(founder.body == evo::Body{});
    }
    CHECK_THROWS_AS(evo::stored_school(static_cast<evo::Habitat>(99)), std::invalid_argument);
}

TEST_CASE("a world of graduates has a founder per graduate, a tribe per school, and a school in turn") {
    const auto two = sample_record();
    auto one = sample_record();
    one.graduates.erase(one.graduates.begin());
    const std::vector<evo::SchoolRecord> schools{two, one};
    const auto founders = evo::graduate_founders(schools);
    // The first class of each school, then the second of the school that has one.
    REQUIRE(founders.size() == 3);
    CHECK(founders[0].tribe == 0);
    CHECK(founders[0].brain.genome() == two.graduates[0].brain.genome());
    CHECK(founders[1].tribe == 1);
    CHECK(founders[1].brain.genome() == one.graduates[0].brain.genome());
    CHECK(founders[2].tribe == 0);
    CHECK(founders[2].brain.genome() == two.graduates[1].brain.genome());
    for (const auto &founder : founders) {
        CHECK(founder.role == evo::Role::grazer);
        CHECK(founder.handicap == evo::Handicap::none);
        CHECK(founder.know_how == 0);
    }
    CHECK(evo::graduate_founders({}).empty());
    CHECK_THROWS_AS(evo::graduate_founders(std::vector<evo::SchoolRecord>(257)), std::invalid_argument);

    // The release's schools found a world in which every school has as many creatures.
    const auto release = evo::graduate_founders(evo::stored_schools());
    CHECK(release.size() == 32);
    const evo::World world(evo::WorldSettings{}, 1, release);
    const auto count = evo::census(world);
    REQUIRE(count.tribes.size() == evo::habitats.size());
    for (const auto living : count.tribes)
        CHECK(living == 12);
}

namespace {
/// Lines `text` takes in the launcher's text panel: 41 columns, wrapped at a space where one is,
/// a line break starting a new line, as kinetra's LaunchMenu wraps it.
std::size_t panel_lines(std::string_view text) {
    constexpr std::size_t columns = 41;
    std::size_t lines = 0;
    while (!text.empty()) {
        const auto line_end = std::min(text.find('\n'), text.size());
        auto length = std::min(line_end, columns);
        if (length < line_end && text[length] != ' ') {
            const auto space = text.rfind(' ', length);
            if (space != 0 && space != std::string_view::npos)
                length = space;
        }
        text.remove_prefix(length);
        while (text.starts_with(' '))
            text.remove_prefix(1);
        if (text.starts_with('\n'))
            text.remove_prefix(1);
        ++lines;
    }
    return lines;
}
} // namespace

TEST_CASE("the schools' reports name the labs' schools, then the habitats', and fit the launcher's panel") {
    const auto reports = evo::school_summaries();
    std::vector<std::string> names;
    for (const auto &report : reports) {
        names.push_back(report.name);
        CAPTURE(report.name);
        CHECK_MESSAGE(panel_lines(report.text) <= 17, "the launcher's panel shows seventeen lines");
        CHECK(report.text.find("tribe") != std::string::npos);
    }
    CHECK(names == std::vector<std::string>{"LAB: DEMO", "LAB: DOTIO", "LAB: I4SIM", "HABITAT: MEADOW",
                                            "HABITAT: MAZE", "HABITAT: RIFT", "HABITAT: OPEN WORLD"});
}

TEST_CASE("a habitat's report counts its exam from the stored school") {
    const auto reports = evo::school_summaries();
    const auto &maze = evo::stored_school(evo::Habitat::maze);
    const auto totals = evo::exam_totals(maze);
    const auto &text = reports[4].text;
    CAPTURE(text);
    CHECK(text.find("won " + std::to_string(totals.won) + " of " + std::to_string(totals.duels())) !=
          std::string::npos);
    CHECK(text.find("tribe 1, sky blue") != std::string::npos);
    CHECK(text.find(std::to_string(maze.course.class_seconds / 60) + " simulated minutes") !=
          std::string::npos);
}
