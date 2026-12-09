#include "evo/code.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>
#include <string>

namespace {
evo::Brain grown_brain(std::uint32_t seed) {
    std::mt19937 random(seed);
    return evo::Brain::random(random, 0.8f);
}

void check_refused(const std::string &code, const std::string &reason) {
    CHECK_THROWS_WITH_AS(evo::decode(code), doctest::Contains(reason.c_str()), std::invalid_argument);
}

/// `code` with the character at `at` replaced by another of the alphabet.
std::string changed_at(std::string code, std::size_t at) {
    // replace(), not code[at]: GCC 16 at -O3 warns of an overflow it cannot rule out there.
    return code.replace(at, 1, 1, code.at(at) == 'A' ? 'B' : 'A');
}
} // namespace

TEST_CASE("a creature code keeps the brain within half a step and the role exactly") {
    const auto brain = grown_brain(5);
    for (const auto role : {evo::Role::grazer, evo::Role::hunter}) {
        const auto code = evo::encode(brain, role);
        CHECK(code.starts_with("EVO1-"));
        CHECK(code.size() < 620);
        const auto decoded = evo::decode(code);
        CHECK(decoded.role == role);
        float largest = 0;
        for (const float gene : brain.genome())
            largest = std::max(largest, std::abs(gene));
        const float step = largest / 127;
        for (std::size_t gene = 0; gene < evo::gene_count; ++gene)
            CHECK(std::abs(decoded.brain.genome()[gene] - brain.genome()[gene]) <= step * 0.5001f);
        // A decoded brain gives its own code again.
        CHECK(evo::encode(decoded.brain, role) == code);
    }
    // A brain of zeros is a code of zeros.
    CHECK(evo::decode(evo::encode(evo::Brain{}, evo::Role::grazer)).brain.genome() == evo::Brain{}.genome());
}

TEST_CASE("a decoded brain decides nearly as its original does") {
    const auto brain = grown_brain(6);
    const auto copy = evo::decode(evo::encode(brain, evo::Role::grazer)).brain;
    std::mt19937 random(9);
    for (int trial = 0; trial < 50; ++trial) {
        evo::Senses senses;
        for (auto &value : senses)
            value = static_cast<float>(random() % 2001) / 1000 - 1;
        const auto original = brain.decide(senses), decoded = copy.decide(senses);
        CHECK(std::abs(original.forward - decoded.forward) < 0.05f);
        CHECK(std::abs(original.left - decoded.left) < 0.05f);
        CHECK(std::abs(original.call - decoded.call) < 0.05f);
    }
}

TEST_CASE("a code wrapped over lines and spaces still reads") {
    const auto code = evo::encode(grown_brain(7), evo::Role::hunter);
    std::string wrapped = "  ";
    for (std::size_t at = 0; at < code.size(); at += 70)
        wrapped += code.substr(at, 70) + "\r\n ";
    CHECK(evo::decode(wrapped).brain.genome() == evo::decode(code).brain.genome());
}

TEST_CASE("a code that is not one is refused with what is wrong") {
    const auto code = evo::encode(grown_brain(8), evo::Role::grazer);
    check_refused("", "does not start with EVO1-, EVO2- or EVO3-");
    check_refused("EVO4-" + code.substr(5), "does not start with EVO1-, EVO2- or EVO3-");
    check_refused("EVO3-" + code.substr(5), "its kind of brain 32 is not a mind");
    // A code of today's body read as one of version 2 lacks its genes, or its checksum fails.
    check_refused("EVO2-" + code.substr(5), "Invalid creature code");
    check_refused(code.substr(0, 40) + "!" + code.substr(41), "the character '!'");
    check_refused(code.substr(0, code.size() - 8), "a part is missing or added");
    check_refused(code + "AAAA", "a part is missing or added");
    check_refused(changed_at(code, 300), "checksum does not match");
    // The first four characters after the prefix hold the layout; IAAD is 32, 0 and 3.
    check_refused("EVO1-IAAD" + code.substr(9), "its brain has 32 senses, 0 hidden units");
}

TEST_CASE("a creature of another body shares as EVO2 and keeps its body exactly (#650)") {
    const auto brain = grown_brain(11);
    const evo::Body body{.size = 1.25f, .elongation = 1.75f, .hue = 0.375f, .pattern = 0.8f};
    for (const auto role : {evo::Role::grazer, evo::Role::hunter}) {
        const auto code = evo::encode(brain, role, body);
        CHECK(code.starts_with("EVO2-"));
        const auto decoded = evo::decode(code);
        CHECK(decoded.role == role);
        CHECK(decoded.body == body);
        // The brain is kept as an EVO1 code keeps it.
        CHECK(decoded.brain.genome() == evo::decode(evo::encode(brain, role)).brain.genome());
        CHECK(evo::encode(decoded.brain, role, decoded.body) == code);
    }
    // Today's body keeps the code it had before bodies had genes, and reads as today's body.
    const auto plain = evo::encode(brain, evo::Role::grazer, evo::Body{});
    CHECK(plain == evo::encode(brain, evo::Role::grazer));
    CHECK(plain.starts_with("EVO1-"));
    CHECK(evo::decode(plain).body == evo::Body{});
}

TEST_CASE("an EVO2 code that is not one is refused with what is wrong (#650)") {
    const auto code = evo::encode(grown_brain(12), evo::Role::grazer, {.hue = 0.5f});
    REQUIRE(code.starts_with("EVO2-"));
    check_refused(changed_at(code, code.size() - 10), "checksum does not match");
    check_refused(code.substr(0, code.size() - 4), "a part is missing or added");
    check_refused("EVO1-" + code.substr(5), "a part is missing or added");
    // A hue outside [0, 1) is out of its range, with a checksum that matches.
    check_refused(evo::encode(grown_brain(12), evo::Role::grazer, {.hue = 1.5f}), "out of its range");
}

TEST_CASE("a creature of another temperament shares as EVO2 with seven genes and keeps them exactly (#650)") {
    const auto brain = grown_brain(13);
    const evo::Temperament temperament{.boldness = 0.625f, .curiosity = 0.875f, .sociability = 1.75f};
    const evo::Body body{.size = 0.75f, .elongation = 2.5f, .hue = 0.5f, .pattern = 0.25f};
    for (const auto &given : {evo::Body{}, body}) {
        const auto code = evo::encode(brain, evo::Role::grazer, given, temperament);
        CHECK(code.starts_with("EVO2-"));
        const auto decoded = evo::decode(code);
        CHECK(decoded.body == given);
        CHECK(decoded.temperament == temperament);
        CHECK(evo::encode(decoded.brain, decoded.role, decoded.body, decoded.temperament) == code);
    }
    // A code of step 2, four genes of a body, reads with today's temperament; diligence is not
    // carried, so a temperament that differs only in it shares as today's.
    const auto bodily = evo::encode(brain, evo::Role::grazer, body);
    CHECK(evo::decode(bodily).temperament == evo::Temperament{});
    CHECK(evo::encode(brain, evo::Role::grazer, body, {.diligence = 0.5f}) == bodily);
    CHECK(evo::encode(brain, evo::Role::grazer, {}, {.diligence = 0.5f}) ==
          evo::encode(brain, evo::Role::grazer));
    // Seven genes are three more bytes' worth of floats than four: 12 bytes, 16 characters.
    CHECK(evo::encode(brain, evo::Role::grazer, body, temperament).size() == bodily.size() + 16);
    check_refused(evo::encode(brain, evo::Role::grazer, {}, {.curiosity = 1.5f}), "out of its range");
}

TEST_CASE("a line of other mutation factors shares as EVO2 with nine genes and keeps them exactly (#650)") {
    const auto brain = grown_brain(14);
    const evo::Mutation fast{.chance = 4, .strength = 0.25f};
    const evo::Temperament shy{.boldness = 0.625f, .curiosity = 0.875f, .sociability = 1.75f};
    for (const auto &temperament : {evo::Temperament{}, shy}) {
        const auto code = evo::encode(brain, evo::Role::hunter, {}, temperament, fast);
        CHECK(code.starts_with("EVO2-"));
        const auto decoded = evo::decode(code);
        CHECK(decoded.mutation == fast);
        CHECK(decoded.temperament == temperament);
        CHECK(evo::encode(decoded.brain, decoded.role, decoded.body, decoded.temperament, decoded.mutation) ==
              code);
    }
    // A code of fewer genes reads with factors of 1, and factors of 1 add none.
    CHECK(evo::decode(evo::encode(brain, evo::Role::grazer, {}, shy)).mutation == evo::Mutation{});
    CHECK(evo::encode(brain, evo::Role::grazer, {}, {}, {}) == evo::encode(brain, evo::Role::grazer));
    // Nine genes are two floats more than seven: 8 bytes, 10 or 11 characters.
    CHECK(evo::encode(brain, evo::Role::grazer, {}, {}, fast).size() >
          evo::encode(brain, evo::Role::grazer, {}, shy).size());
    check_refused(evo::encode(brain, evo::Role::grazer, {}, {}, {.chance = 9}), "out of its range");
    check_refused(evo::encode(brain, evo::Role::grazer, {}, {}, {.strength = 0.1f}), "out of its range");
}
