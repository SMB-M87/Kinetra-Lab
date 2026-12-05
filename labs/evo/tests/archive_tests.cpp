#include "evo/archive.h"

#include <doctest/doctest.h>

#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
std::vector<evo::Founder> wanderers() {
    std::mt19937 random(2);
    return {{evo::Brain::random(random, 0.6f), 4}};
}

evo::World grown(int ticks) {
    const auto founders = wanderers();
    evo::World world({}, 11, founders);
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
    evo::WorldSettings settings;
    settings.founders = static_cast<int>(founders.size());
    settings.mutate_founders = false;
    const evo::World world(settings, 3, founders);
    REQUIRE(world.creatures().size() == founders.size());
    for (std::size_t index = 0; index < founders.size(); ++index) {
        CHECK(world.creatures()[index].brain.genome() == taken.creatures[index].brain.genome());
        CHECK(world.creatures()[index].tribe == 4);
        CHECK(world.creatures()[index].generation == 0);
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
    check_refused(changed(good, "evo-snapshot 1", "evo-snapshot 2"), "reads version 1");
    check_refused(changed(good, "senses 21 12", "senses 21 16"), "another layout");
    check_refused(changed(good, "seed 11", "seed eleven"), "the seed is missing or out of range");
    check_refused(changed(good, "seed 11", "seed 99999999999"), "the seed is missing or out of range");
    check_refused(changed(good, "creatures 48", "creatures 49"), "the line 'c' is missing");
    check_refused(changed(good, "creatures 48", "creatures 9999999999"), "the number of creatures");
    check_refused(changed(good, "\nc 1 1 0 4 ", "\nc 1 1 0 400 "), "creature 1's tribe");
    // A founder's energy of two is 40000000; infinity is 7f800000.
    check_refused(changed(good, " 40000000 ", " 7f800000 "), "creature 1's energy is not finite");
    check_refused(changed(good, " 40000000 ", " 4000000g "), "creature 1's energy is not eight");
    check_refused(good.substr(0, good.size() - 9) + "\n", "genome does not hold 290 genes");
}
