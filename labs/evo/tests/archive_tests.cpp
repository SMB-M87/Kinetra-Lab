#include "evo/archive.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <iterator>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
/// A grazer founder of tribe 4 and a hunter founder of tribe 5.
std::vector<evo::Founder> wanderers() {
    std::mt19937 random(2);
    auto grazer = evo::Brain::random(random, 0.6f);
    return {{grazer, 4}, {evo::Brain::random(random, 0.6f), 5, evo::Role::hunter}};
}

/// A meadow of 48 grazers and 6 hunters after `ticks`.
evo::World grown(int ticks) {
    const auto founders = wanderers();
    evo::WorldSettings settings;
    settings.hunters = 6;
    evo::World world(settings, 11, founders);
    for (int tick = 0; tick < ticks; ++tick)
        world.tick();
    return world;
}

/// `text` with its first `from` replaced by `to`.
std::string changed(std::string text, const std::string &from, const std::string &to) {
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    return text.replace(at, from.size(), to);
}

void check_refused(const std::string &text, const std::string &reason) {
    std::istringstream in(text);
    CHECK_THROWS_WITH_AS(evo::read(in), doctest::Contains(reason.c_str()), std::runtime_error);
}
} // namespace

TEST_CASE("a stored generation reads back bit for bit") {
    const auto world = grown(900);
    const auto taken = evo::snapshot(world, 11);
    REQUIRE(taken.creatures.size() == world.creatures().size());
    REQUIRE(world.tally().births > 0);
    std::ostringstream out;
    evo::write(out, taken);
    std::istringstream in(out.str());
    const auto read = evo::read(in);
    CHECK(read.seed == 11);
    CHECK(read.tick == 900);
    REQUIRE(read.creatures.size() == taken.creatures.size());
    for (std::size_t index = 0; index < read.creatures.size(); ++index) {
        const auto &stored = read.creatures[index], &lived = taken.creatures[index];
        CHECK(stored.id == lived.id);
        CHECK(stored.parent == lived.parent);
        CHECK(stored.generation == lived.generation);
        CHECK(stored.tribe == lived.tribe);
        CHECK(stored.role == lived.role);
        CHECK(stored.eaten == lived.eaten);
        CHECK(stored.children == lived.children);
        CHECK(stored.energy == lived.energy);
        CHECK(stored.age == lived.age);
        CHECK(stored.brain.genome() == lived.brain.genome());
    }
    // Writing what was read gives the same text.
    std::ostringstream again;
    evo::write(again, read);
    CHECK(again.str() == out.str());
}

TEST_CASE("a stored generation founds a meadow of exactly its brains") {
    const auto taken = evo::snapshot(grown(600), 11);
    const auto founders = evo::founders(taken);
    REQUIRE(founders.size() == taken.creatures.size());
    // The meadow makes its grazers first and its hunters after, each in the stored order.
    std::vector<evo::Creature> expected;
    for (const auto role : {evo::Role::grazer, evo::Role::hunter})
        std::copy_if(taken.creatures.begin(), taken.creatures.end(), std::back_inserter(expected),
                     [role](const evo::Creature &creature) { return creature.role == role; });
    evo::WorldSettings settings;
    settings.hunters = static_cast<int>(std::count_if(
        founders.begin(), founders.end(), [](const evo::Founder &f) { return f.role == evo::Role::hunter; }));
    settings.founders = static_cast<int>(founders.size()) - settings.hunters;
    REQUIRE(settings.hunters > 0);
    settings.mutate_founders = false;
    const evo::World world(settings, 3, founders);
    REQUIRE(world.creatures().size() == expected.size());
    for (std::size_t index = 0; index < expected.size(); ++index) {
        const auto &creature = world.creatures()[index];
        CHECK(creature.brain.genome() == expected[index].brain.genome());
        CHECK(creature.role == expected[index].role);
        CHECK(creature.tribe == (creature.role == evo::Role::hunter ? 5 : 4));
        CHECK(creature.generation == 0);
    }
}

TEST_CASE("an empty meadow is stored and read as one") {
    std::ostringstream out;
    evo::write(out, {7, 42, {}});
    std::istringstream in(out.str());
    const auto read = evo::read(in);
    CHECK(read.seed == 7);
    CHECK(read.tick == 42);
    CHECK(read.creatures.empty());
}

TEST_CASE("a file that is no stored generation is refused with what is wrong") {
    std::ostringstream out;
    evo::write(out, evo::snapshot(grown(0), 11));
    const auto good = out.str();
    check_refused("", "'evo-snapshot' is missing");
    check_refused("GIF89a", "expected 'evo-snapshot'");
    check_refused(changed(good, "evo-snapshot 3", "evo-snapshot 2"), "reads versions 3 and 4");
    check_refused(changed(good, "senses 32 12 3", "senses 29 12 3"), "another layout");
    check_refused(changed(good, "senses 32 12 3", "senses 32 12 2"), "3 outputs");
    check_refused(changed(good, "seed 11", "seed eleven"), "the seed is missing or out of range");
    check_refused(changed(good, "seed 11", "seed 99999999999"), "the seed is missing or out of range");
    check_refused(changed(good, "creatures 54", "creatures 55"), "the line 'c' is missing");
    check_refused(changed(good, "creatures 54", "creatures 9999999999"), "the number of creatures");
    check_refused(changed(good, "\nc 1 1 0 4 ", "\nc 1 1 0 400 "), "creature 1's tribe");
    check_refused(changed(good, "\nc 1 1 0 4 0 ", "\nc 1 1 0 4 2 "), "creature 1's role");
    // A founder's energy of two is 40000000; infinity is 7f800000.
    check_refused(changed(good, " 40000000 ", " 7f800000 "), "creature 1's energy is not finite");
    check_refused(changed(good, " 40000000 ", " 4000000g "), "creature 1's energy is not eight");
    check_refused(good.substr(0, good.size() - 9) + "\n", "genome does not hold 435 genes");
}

TEST_CASE("a generation of other bodies is stored as version 4 and founds them again (#650)") {
    auto taken = evo::snapshot(grown(300), 11);
    REQUIRE(taken.creatures.size() > 1);
    {
        // Today's bodies are written as before bodies had genes.
        std::ostringstream plain;
        evo::write(plain, taken);
        CHECK(plain.str().starts_with("evo-snapshot 3\n"));
    }
    const evo::Body striped{.hue = 0.75f, .pattern = 1};
    taken.creatures[1].body = striped;
    std::ostringstream out;
    evo::write(out, taken);
    CHECK(out.str().starts_with("evo-snapshot 4\n"));
    std::istringstream in(out.str());
    const auto read = evo::read(in);
    REQUIRE(read.creatures.size() == taken.creatures.size());
    CHECK(read.creatures[0].body == evo::Body{});
    CHECK(read.creatures[1].body == striped);
    CHECK(evo::founders(read)[1].body == striped);
    std::ostringstream again;
    evo::write(again, read);
    CHECK(again.str() == out.str());
    check_refused(changed(out.str(), "3f400000", "3f800000"),
                  "genes beside its brain are not those of a body and a temperament");
}

TEST_CASE("a generation of other temperaments is stored as version 4 and founds them again (#650)") {
    auto taken = evo::snapshot(grown(300), 11);
    REQUIRE(taken.creatures.size() > 2);
    const evo::Temperament bold{.boldness = 1.5f, .curiosity = 0.5f, .sociability = 0.5f};
    const evo::Body striped{.hue = 0.75f, .pattern = 1};
    taken.creatures[1].temperament = bold;
    taken.creatures[2].body = striped;
    std::ostringstream out;
    evo::write(out, taken);
    CHECK(out.str().starts_with("evo-snapshot 4\n"));
    std::istringstream in(out.str());
    const auto read = evo::read(in);
    REQUIRE(read.creatures.size() == taken.creatures.size());
    CHECK(read.creatures[0].temperament == evo::Temperament{});
    CHECK(read.creatures[1].temperament == bold);
    CHECK(read.creatures[1].body == evo::Body{});
    CHECK(read.creatures[2].temperament == evo::Temperament{});
    CHECK(read.creatures[2].body == striped);
    const auto founders = evo::founders(read);
    CHECK(founders[1].temperament == bold);
    std::ostringstream again;
    evo::write(again, read);
    CHECK(again.str() == out.str());
}

TEST_CASE("a generation of other mutation factors is stored as version 4 and founds them again (#650)") {
    auto taken = evo::snapshot(grown(300), 12);
    REQUIRE(taken.creatures.size() > 2);
    const evo::Mutation slow{.chance = 0.125f, .strength = 0.5f};
    taken.creatures[1].mutation = slow;
    std::ostringstream out;
    evo::write(out, taken);
    CHECK(out.str().starts_with("evo-snapshot 4\n"));
    std::istringstream in(out.str());
    const auto read = evo::read(in);
    REQUIRE(read.creatures.size() == taken.creatures.size());
    CHECK(read.creatures[0].mutation == evo::Mutation{});
    CHECK(read.creatures[1].mutation == slow);
    CHECK(read.creatures[1].temperament == evo::Temperament{});
    CHECK(evo::founders(read)[1].mutation == slow);
    std::ostringstream again;
    evo::write(again, read);
    CHECK(again.str() == out.str());
}
