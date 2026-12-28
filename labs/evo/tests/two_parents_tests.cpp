#include "evo/archive.h"
#include "evo/births_deaths.h"
#include "evo/captions.h"
#include "evo/code.h"
#include "evo/lineage.h"
#include "evo/newcomer.h"
#include "evo/observatory.h"
#include "evo/overlays.h"
#include "evo/relations.h"
#include "evo/stories.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <random>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::befriended;
using evo::testing::choosing;
using evo::testing::couple_with_a_child;
using evo::testing::run;
using evo::testing::stored;
using evo::testing::with_creature_at;
using evo::testing::with_energy;
using evo::testing::stores::changed;
using evo::testing::stores::hex;
using evo::testing::stores::restored;

constexpr int second = 60;

evo::Founder idle(std::uint8_t tribe = 0) {
    return {evo::testing::steady(0, 0), tribe};
}

evo::World in_a_row(const evo::WorldSettings &settings, std::vector<evo::Founder> founders,
                    std::span<const float> energies) {
    evo::World world(settings, 1, founders);
    for (std::size_t creature = 0; creature < energies.size(); ++creature) {
        world = with_creature_at(world, creature, {static_cast<float>(creature), 0});
        world = with_energy(world, creature, energies[creature]);
    }
    return world;
}

double held(const evo::World &world) {
    double energy = 0;
    for (const auto &creature : world.creatures())
        energy += creature.energy;
    return energy;
}

evo::Creature seen(float size, float hue = 0) {
    evo::Creature creature;
    creature.body.size = size;
    creature.body.hue = hue;
    return creature;
}
}

TEST_CASE("each trait a mate is chosen by has a fixed meaning from -1 to 1 (#638)") {
    const auto by = seen(1, 0.9f);
    auto other = seen(1, 0.9f);
    other.temperament.diligence = 0.5f;
    auto traits = evo::traits_seen(by, other);
    CHECK(traits == evo::Preferences{0, 1, 0, -1, -1});

    other = seen(0.5f, 0.4f);
    other.temperament.diligence = 1;
    other.know_how = 127;
    other.action.call = 1;
    traits = evo::traits_seen(by, other);
    CHECK(traits.size == -1);
    CHECK(traits.color == doctest::Approx(-1));
    CHECK(traits.diligence == 1);
    CHECK(traits.know_how == 1);
    CHECK(traits.calling == 1);

    CHECK(evo::traits_seen(by, seen(2)).size == 1);
    CHECK(evo::traits_seen(by, seen(1.5f)).size == 0.5f);
    CHECK(evo::traits_seen(by, seen(0.75f)).size == -0.5f);
    CHECK(evo::traits_seen(by, seen(1, 0.15f)).color == doctest::Approx(0));
    CHECK(evo::traits_seen(seen(1, 0.05f), seen(1, 0.95f)).color == doctest::Approx(0.6f));
    other.know_how = evo::across_know_how;
    other.action.call = -1;
    CHECK(evo::traits_seen(by, other).know_how == -1);
    CHECK(evo::traits_seen(by, other).calling == -1);
}

TEST_CASE("attraction is the sum of likes and traits, held to -1 and 1, and nothing without likes (#638)") {
    auto by = seen(1);
    const auto large = seen(1.5f, 0.5f);
    CHECK(evo::attraction(by, large) == 0);
    by.preferences.size = 0.5f;
    CHECK(evo::attraction(by, large) == 0.25f);
    by.preferences.color = -0.5f;
    CHECK(evo::attraction(by, large) == 0.75f);
    by.preferences.color = -1;
    CHECK(evo::attraction(by, large) == 1);
    by.preferences = {-1, 1, 0, 0, 0};
    CHECK(evo::attraction(by, large) == -1);
}

TEST_CASE("one that is liked grows familiar twice as fast, one that is disliked half as fast, and each side "
          "by its own likes (#638)") {
    auto fond = idle(), averse = idle();
    fond.preferences.color = 1;
    averse.preferences.color = -1;
    const std::array energies{1.f, 1.f, 1.f};
    auto world = in_a_row(choosing(3), {fond, averse, idle()}, energies);
    run(world, second);
    const auto creatures = world.creatures();
    for (const auto &[creature, gain] : {std::pair{0u, 0.1f}, {1u, 0.025f}, {2u, 0.05f}}) {
        CAPTURE(creature);
        REQUIRE(creatures[creature].known.size() == 2);
        for (const auto &entry : creatures[creature].known)
            CHECK(entry.familiarity == doctest::Approx(gain));
    }
    auto settings = choosing(3);
    settings.bonds.two_parents = false;
    auto asexual = in_a_row(settings, {fond, averse, idle()}, energies);
    run(asexual, second);
    for (const auto &creature : asexual.creatures()) {
        CHECK(evo::neutral(creature.preferences));
        for (const auto &entry : creature.known)
            CHECK(entry.familiarity == 0.05f);
    }
}

TEST_CASE("two that are bonded, fed and near have a child: each pays half of what its own body asks, and "
          "the child gets the sum (#638)") {
    auto small = idle(0), large = idle(1);
    large.body.size = 1.5f;
    const std::array energies{4.1f, 4.1f * 2.25f};
    auto settings = choosing(2, 3);
    settings.rest_cost = 0;
    settings.reward_rate = 0.05f;
    settings.brain_kind = evo::BrainKind::mind;
    auto world = befriended(in_a_row(settings, {small, large}, energies), {{1, 2, 0.6f}});
    const double before = held(world);
    world.tick();
    REQUIRE(world.creatures().size() == 3);
    const auto &carrier = world.creatures()[0], &mate = world.creatures()[1], &child = world.creatures()[2];
    CHECK(child.parent == carrier.id);
    REQUIRE(child.second_parent == mate.id);
    CHECK(child.tribe == carrier.tribe);
    CHECK(child.generation == 1);
    CHECK(child.position == carrier.position);
    CHECK(carrier.energy == doctest::Approx(4.1f - 1));
    CHECK(mate.energy == doctest::Approx((4.1f - 1) * 2.25f));
    CHECK(child.energy == doctest::Approx(1 + 2.25f));
    CHECK(held(world) == doctest::Approx(before));
    CHECK(child.body.size == 1.25f);
    CHECK(carrier.children == 1);
    CHECK(mate.children == 1);
    CHECK(carrier.mind.reward == mate.mind.reward);
    CHECK(carrier.mind.reward > 0);
    CHECK(world.tally().births == 1);
    CHECK(evo::of_two_parents(world) == 1);
    const auto parents = evo::parents_of(child);
    CHECK(std::vector(parents.begin(), parents.end()) == std::vector{carrier.id, mate.id});
}

TEST_CASE(
    "a child stands one generation below the later of its parents, whichever of them carries it (#638)") {
    const auto couple = befriended(in_a_row(choosing(2, 3), {idle()}, std::array{4.1f, 4.1f}), {{1, 2}});
    for (const std::size_t later : {0u, 1u}) {
        CAPTURE(later);
        auto world = evo::testing::with_creature_words(
            couple, [&](std::size_t creature, std::vector<std::string> &words) {
                words[3] = creature == later ? "4" : "2";
            });
        world.tick();
        REQUIRE(world.creatures().size() == 3);
        CHECK(world.creatures()[2].generation == 5);
        CHECK(world.creatures()[2].second_parent == 2);
    }
}

TEST_CASE("no child comes of kin, of a hungry one, of one out of reach or of a bond on one side, and a fed "
          "grazer alone waits until it is full (#638)") {
    const auto settings = choosing(2, 3);
    const auto child_of = [&](evo::World world) {
        world.tick();
        if (world.creatures().size() == 2)
            return std::string("none");
        return std::string(world.creatures()[2].second_parent ? "two" : "one");
    };
    const auto pair = [&](float one, float other) {
        return in_a_row(settings, {idle()}, std::array{one, other});
    };
    CHECK(child_of(befriended(pair(4.1f, 4.1f), {{1, 2, 0.5f}})) == "two");
    CHECK(child_of(befriended(pair(4.1f, 4.1f), {{1, 2, 0.49f}})) == "none");
    CHECK(child_of(pair(4.1f, 4.1f)) == "none");
    CHECK(child_of(befriended(pair(4.1f, 3.9f), {{1, 2}})) == "none");
    CHECK(child_of(befriended(pair(3.9f, 4.1f), {{1, 2}})) == "none");
    CHECK(child_of(with_creature_at(befriended(pair(4.1f, 4.1f), {{1, 2}}), 1, {3, 0})) == "two");
    CHECK(child_of(with_creature_at(befriended(pair(4.1f, 4.1f), {{1, 2}}), 1, {3.1f, 0})) == "none");
    const auto one_sided = befriended(pair(4.1f, 4.1f), {{1, 2}});
    CHECK(child_of(restored(
              changed(stored(one_sided), "\nknows 2 0 1 1 " + hex(1), "\nknows 2 0 1 1 " + hex(0.4f)),
              settings)) == "none");
    CHECK(child_of(pair(4.99f, 1)) == "one");
    CHECK(child_of(pair(4.8f, 1)) == "none");
    CHECK(child_of(befriended(pair(4.99f, 4.1f), {{1, 2}})) == "two");
    CHECK(child_of(befriended(pair(4.99f, 3.9f), {{1, 2}})) == "one");

    auto family = pair(4.99f, 1);
    family.tick();
    REQUIRE(family.creatures().size() == 3);
    auto wider = settings;
    wider.population_limit = 4;
    family = restored(stored(family), wider);
    for (const std::size_t kin : {0u, 2u})
        family = with_energy(family, kin, 4.1f);
    REQUIRE(evo::kin(family.creatures()[0], family.creatures()[2]));
    CHECK_THROWS_WITH_AS(befriended(family, {{1, 3}}), doctest::Contains("is family"), std::runtime_error);
    run(family, second);
    CHECK(family.creatures().size() == 3);
}

TEST_CASE("hunters still breed alone at four fifths of their limit where grazers choose (#638)") {
    auto settings = choosing(0, 2);
    settings.hunters = 1;
    auto hunter = idle(1);
    hunter.role = evo::Role::hunter;
    hunter.preferences.size = 1;
    auto world = with_energy(evo::World(settings, 1, std::vector{hunter}), 0, 4.1f);
    CHECK(evo::neutral(world.creatures()[0].preferences));
    world.tick();
    REQUIRE(world.creatures().size() == 2);
    CHECK_FALSE(world.creatures()[1].second_parent.has_value());
}

TEST_CASE("of several mates the most attractive is chosen, then the most familiar, then the oldest (#638)") {
    auto picky = idle(), large = idle();
    picky.preferences.size = 1;
    large.body.size = 1.2f;
    const auto mate = [&](std::vector<evo::Founder> founders, float second_known, float third_known) {
        const auto settings = choosing(3, 4);
        auto world = in_a_row(settings, std::move(founders), std::array{4.1f, 4.1f * 1.44f, 4.1f * 1.44f});
        world = befriended(world, {{1, 2, second_known}, {1, 3, third_known}});
        world.tick();
        REQUIRE(world.creatures().size() == 4);
        const auto &child = world.creatures()[3];
        REQUIRE(evo::is_parent_of(1, child));
        REQUIRE(child.second_parent.has_value());
        return child.parent == 1 ? *child.second_parent : child.parent;
    };
    CHECK(mate({picky, idle(), large}, 0.9f, 0.6f) == 3);
    CHECK(mate({picky, large, idle()}, 0.6f, 0.9f) == 2);
    CHECK(mate({idle(), idle(), large}, 0.9f, 0.6f) == 2);
    CHECK(mate({idle(), idle(), large}, 0.6f, 0.9f) == 3);
    CHECK(mate({idle(), idle(), large}, 0.6f, 0.6f) == 2);

    auto fond = idle(), averse = idle(), half = idle();
    fond.preferences.color = 1;
    averse.preferences.color = -1;
    half.preferences.size = -0.5f;
    CHECK(mate({idle(), idle(), fond}, 0.9f, 0.6f) == 3);
    CHECK(mate({idle(), averse, idle()}, 0.9f, 0.6f) == 3);
    CHECK(mate({picky, large, fond}, 0.9f, 0.6f) == 3);
    CHECK(mate({half, idle(), large}, 0.6f, 0.9f) == 2);
    fond.body.size = 1.2f;
    CHECK(mate({half, idle(), fond}, 0.9f, 0.6f) == 3);
}

TEST_CASE("a child has each weight of its brain from one of its parents, about as many from each, and every "
          "gene beside it (#638)") {
    std::mt19937 random(4);
    auto one = idle(), other = idle();
    one.brain = evo::Brain::random(random, 1);
    other.brain = evo::Brain::random(random, 1);
    one.body = {1, 1, 0, 0};
    other.body = {1, 2, 0.5f, 1};
    one.temperament = {0.675f, 0.5f, 0, 0.5f};
    other.temperament = {0.675f, 1.5f, 1, 2};
    one.mutation = {0.5f, 0.5f};
    other.mutation = {2, 2};
    one.preferences = {-0.5f, -0.25f, -0.125f, 0, 0};
    other.preferences = {0.5f, 0.25f, 0.125f, 0, 0};
    const auto cross = [&](std::mt19937 &draws) {
        return evo::crossed({one.body, one.temperament, one.mutation, one.preferences},
                            {other.body, other.temperament, other.mutation, other.preferences}, draws);
    };
    int from_one = 0, from_other = 0;
    const auto count = [&](float gene, float first, float second_gene) {
        CHECK((gene == first || gene == second_gene));
        if (first != second_gene)
            ++(gene == first ? from_one : from_other);
    };
    for (int child = 0; child < 200; ++child) {
        const auto genes = cross(random);
        count(genes.body.elongation, 1, 2);
        count(genes.body.hue, 0, 0.5f);
        count(genes.body.pattern, 0, 1);
        count(genes.temperament.boldness, 0.5f, 1.5f);
        count(genes.temperament.curiosity, 0, 1);
        count(genes.temperament.sociability, 0.5f, 2);
        count(genes.mutation.chance, 0.5f, 2);
        count(genes.mutation.strength, 0.5f, 2);
        count(genes.preferences.size, -0.5f, 0.5f);
        count(genes.preferences.color, -0.25f, 0.25f);
        count(genes.preferences.diligence, -0.125f, 0.125f);
    }
    CHECK(std::abs(from_one - from_other) < 2200 / 10);

    auto world = befriended(in_a_row(choosing(2, 3), {one, other}, std::array{4.1f, 4.1f}), {{1, 2}});
    world.tick();
    REQUIRE(world.creatures().size() == 3);
    const auto &brain = world.creatures()[2].brain.genome();
    from_one = from_other = 0;
    for (std::size_t gene = 0; gene < brain.size(); ++gene)
        count(brain[gene], one.brain.genome()[gene], other.brain.genome()[gene]);
    CHECK(from_one + from_other == static_cast<int>(evo::gene_count));
    CHECK(from_one > static_cast<int>(evo::gene_count) * 2 / 5);
    CHECK(from_other > static_cast<int>(evo::gene_count) * 2 / 5);
}

TEST_CASE(
    "likes drift by a tenth from birth to birth, stay between -1 and 1, and the parents' own stay (#638)") {
    std::mt19937 random(2);
    double sum = 0, squares = 0;
    constexpr int births = 1000;
    for (int birth = 0; birth < births; ++birth) {
        const auto child = evo::drifted(evo::Preferences{}, random, evo::BondSettings{}.preference_drift);
        sum += child.calling;
        squares += static_cast<double>(child.calling) * child.calling;
        const auto edge = evo::drifted(evo::Preferences{1, -1, 1, -1, 1}, random, 0.1f);
        CHECK(edge.size <= 1);
        CHECK(edge.color >= -1);
    }
    CHECK(std::abs(sum / births) < 0.01);
    CHECK(squares / births > 0.0085);
    CHECK(squares / births < 0.0115);

    auto settings = choosing(1, 2);
    settings.bonds.preference_drift = 0.1f;
    auto world = with_energy(evo::World(settings, 1, std::vector{idle()}), 0, 5);
    world.tick();
    REQUIRE(world.creatures().size() == 2);
    CHECK(evo::neutral(world.creatures()[0].preferences));
    CHECK_FALSE(evo::neutral(world.creatures()[1].preferences));
}

TEST_CASE("under flow both parents pay half of the grains, an odd one is the carrier's, and no grain is "
          "lost (#638)") {
    auto settings = choosing(2, 3);
    settings.ecology = evo::Ecology::flow;
    settings.flow.birth_grains = 5;
    auto world = befriended(in_a_row(settings, {idle()}, std::array{2.f, 2.f}), {{1, 2}});
    const auto grains = [&](std::size_t creature) { return world.creatures()[creature].grains; };
    REQUIRE(grains(0) == 5);
    settings.birth_energy = 1;
    settings.breed_energy = 1.5f;
    world = restored(stored(world), settings);
    world.tick();
    REQUIRE(world.creatures().size() == 3);
    REQUIRE(world.creatures()[2].second_parent.has_value());
    CHECK(grains(0) == 2);
    CHECK(grains(1) == 3);
    CHECK(grains(2) == 5);
    REQUIRE(world.plants());
    CHECK(world.plants()->ledger().grain_error() == 0);
    const auto text = stored(world);
    CHECK(stored(restored(text, settings)) == text);
}

TEST_CASE("a world of two parents is stored, restored and runs on as itself, alone, with layers and with "
          "flow (#638)") {
    const auto founders = std::vector<evo::Founder>{{evo::testing::chaser(), 0}, {evo::testing::chaser(), 1}};
    const auto compare = [&](evo::WorldSettings settings) {
        settings.bonds.on = settings.bonds.two_parents = true;
        settings.bonds.closeness = 0.5f;
        settings.bonds.reach = 6;
        settings.breed_energy = 2.5f;
        settings.food_at_start = 80;
        settings.food_per_second = 20;
        evo::World world(settings, 3, founders);
        for (int tick = 0; tick < 8 * second && evo::of_two_parents(world) < 3; ++tick)
            world.tick();
        REQUIRE(evo::of_two_parents(world) >= 3);
        REQUIRE(std::ranges::any_of(world.creatures(), [](const evo::Creature &creature) {
            return !evo::neutral(creature.preferences);
        }));
        auto rules = settings;
        rules.bonds = {};
        evo::testing::restore_and_compare(world, rules, 1, [](bool same) { REQUIRE(same); });
    };
    compare(bare(12, 0));
    auto layered = bare(12, 0);
    layered.growth.on = layered.carcasses.on = true;
    layered.growth.youth = 0.01f;
    compare(layered);
    auto flow = bare(12, 0);
    flow.ecology = evo::Ecology::flow;
    flow.flow.birth_grains = 0;
    compare(flow);
}

TEST_CASE("with one parent a world with bonds lives and is stored as before, and takes two parents when "
          "asked (#638)") {
    auto settings = bare(30, 2);
    settings.food_at_start = 60;
    settings.food_per_second = 6;
    auto founders = std::vector<evo::Founder>{{evo::testing::chaser(), 0}};
    founders.push_back({evo::testing::chaser(), 1, evo::Role::hunter});
    evo::World without(settings, 3, founders);
    settings.bonds.on = true;
    evo::World asexual(settings, 3, founders);
    run(without, 4 * second);
    run(asexual, 4 * second);
    CHECK(evo::testing::pulse(asexual) == evo::testing::pulse(without));
    const auto text = stored(asexual);
    CHECK(text.find("two_parents") == std::string::npos);
    CHECK(text.find("second_parents") == std::string::npos);
    CHECK(text.find("carried_generations") == std::string::npos);
    CHECK(stored(restored(text, {})) == text);

    settings.bonds.two_parents = true;
    const auto taken = restored(text, settings);
    CHECK(taken.settings().bonds.two_parents);
    CHECK(evo::testing::pulse(taken) == evo::testing::pulse(asexual));
    CHECK(stored(restored(stored(taken), {})) == stored(taken));

    settings.bonds.on = false;
    CHECK_THROWS_AS((evo::World{settings, 3, founders}), std::invalid_argument);
}

TEST_CASE("a stored second parent or preference that cannot be is refused (#638)") {
    const auto world = couple_with_a_child();
    REQUIRE(world.creatures().size() == 3);
    const auto text = stored(world);
    const auto refused = [&](const std::string &from, const std::string &to) {
        CAPTURE(to);
        CHECK_THROWS_AS(restored(changed(text, from, to), {}), std::runtime_error);
    };
    REQUIRE(stored(restored(text, {})) == text);
    const std::string line = "\nsecond_parents 1\nsecond 3 2\n";
    for (const auto *parent : {"0", "1", "3", "4"})
        refused(line, std::string("\nsecond_parents 1\nsecond 3 ") + parent + "\n");
    refused(line, "\nsecond_parents 1\nsecond 2 1\n");
    refused(line, "\nsecond_parents 1\nsecond 9 2\n");
    refused(line, "\nsecond_parents 2\nsecond 3 2\nsecond 3 2\n");
    refused(line, "\n");
    refused(" two_parents ", " three_parents ");
    refused(" two_parents " + hex(0), " two_parents " + hex(-1));
    refused(" two_parents " + hex(0), "");

    const std::string plain = ' ' + hex(1) + hex(1) + hex(0) + hex(0) + ' ',
                      usual =
                          hex(1) + hex(1) + hex(0) + hex(0) + hex(1) + hex(0.25f) + hex(1) + hex(1) + hex(1);
    const auto liking = [&](float like) {
        return ' ' + usual + hex(like) + hex(0) + hex(0) + hex(0) + hex(0) + ' ';
    };
    CHECK_NOTHROW(restored(changed(text, plain, liking(1)), {}));
    refused(plain, liking(1.01f));
    refused(plain, liking(-1.01f));
    auto settings = world.settings();
    settings.bonds.two_parents = false;
    const auto asexual = stored(evo::World(settings, 1, std::vector{idle()}));
    CHECK_THROWS_AS(restored(changed(asexual, plain, liking(1)), {}), std::runtime_error);

    auto friends = stored(world);
    CHECK_THROWS_WITH_AS(
        restored(changed(friends, "\nacquaintances 2", "\nacquaintances 3\nknows 3 0 1 2 " + hex(1)), {}),
        doctest::Contains("is family"), std::runtime_error);
}

TEST_CASE("a stored child of two that are family is refused, also when one of them is gone (#638)") {
    auto world = in_a_row(choosing(2, 4), {idle()}, std::array{4.99f, 1.f});
    world.tick();
    REQUIRE(world.creatures().size() == 3);
    world = with_energy(world, 0, 4.99f);
    world.tick();
    REQUIRE(world.creatures().size() == 4);
    REQUIRE(world.creatures()[3].parent == 1);
    const auto refused = [](const evo::World &family) {
        std::string text = stored(evo::testing::with_creature_words(
            family, [&](std::size_t creature, std::vector<std::string> &words) {
                if (family.creatures()[creature].id == 2 || family.creatures()[creature].id == 3)
                    words[9] = "1";
            }));
        text = changed(changed(text, "\nc 4 1 1 ", "\nc 4 1 2 "), "\ncarried_generations 0",
                       "\ncarried_generations 1\ncarried 4 1");
        CHECK_THROWS_WITH_AS(
            restored(changed(text, "\nsecond_parents 0", "\nsecond_parents 1\nsecond 4 3"), {}),
            doctest::Contains("the parents of creature 4 are family"), std::runtime_error);
        CHECK_NOTHROW(restored(changed(text, "\nsecond_parents 0", "\nsecond_parents 1\nsecond 4 2"), {}));
    };
    refused(world);
    auto widowed = evo::testing::with_last_days(world, {{0, evo::Cause::aged}});
    widowed.tick();
    REQUIRE(widowed.creatures().size() == 3);
    refused(widowed);
}

TEST_CASE("a code holds the likes of its creature in EVO4 only, whatever its brain (#638)") {
    std::mt19937 random(5);
    const evo::Preferences likes{0.5f, -1, 0, 0.25f, 1};
    for (const auto kind : {evo::BrainKind::reflex, evo::BrainKind::mind}) {
        const auto brain = evo::Brain::random(random, 0.5f, kind);
        CHECK_FALSE(evo::encode(brain, evo::Role::grazer, {}, {}, {}, {}).starts_with("EVO4-"));
        const auto code = evo::encode(brain, evo::Role::grazer, {}, {}, {}, likes);
        REQUIRE(code.starts_with("EVO4-"));
        const auto read = evo::decode(code);
        CHECK(read.preferences == likes);
        CHECK(read.brain.kind() == kind);
        CHECK(read.body == evo::Body{});
        CHECK(evo::encode(read.brain, read.role, read.body, read.temperament, read.mutation,
                          read.preferences) == code);
        const auto refused = [](const std::string &text, const std::string &why) {
            CHECK_THROWS_WITH_AS(evo::decode(text), doctest::Contains(why.c_str()), std::invalid_argument);
        };
        refused("EVO3-" + code.substr(5),
                kind == evo::BrainKind::mind ? "this program knows 9" : "not a mind");
        refused("EVO2-" + code.substr(5), "Invalid creature code");
        refused(code.substr(0, code.size() - 9), "a part is missing or added");
        auto typo = code;
        typo[40] = typo[40] == 'A' ? 'B' : 'A';
        refused(typo, "Invalid creature code");
        refused(evo::encode(brain, evo::Role::grazer, {}, {}, {}, {2, 0, 0, 0, 0}), "out of its range");
    }
}

TEST_CASE("a stored generation keeps second parents and likes, as version 6 only when it has them (#638)") {
    auto taken = evo::snapshot(couple_with_a_child(), 1);
    REQUIRE(taken.creatures.size() == 3);
    taken.creatures[0].preferences.know_how = 0.5f;
    const auto written = [](const evo::Snapshot &snapshot) {
        std::ostringstream out;
        evo::write(out, snapshot);
        return out.str();
    };
    const auto text = written(taken);
    CHECK(text.starts_with("evo-snapshot 6\n"));
    std::istringstream in(text);
    const auto read = evo::read(in);
    CHECK(read.creatures[2].second_parent == 2);
    CHECK_FALSE(read.creatures[1].second_parent.has_value());
    CHECK(written(read) == text);
    CHECK(evo::founders(read)[0].preferences.know_how == 0.5f);
    for (const auto *parent : {" 1\n", " 3\n"}) {
        std::istringstream damaged(changed(text + "end", " 2\nend", parent));
        CHECK_THROWS_AS(evo::read(damaged), std::runtime_error);
    }
    taken.creatures[0].preferences = {};
    taken.creatures[2].second_parent.reset();
    CHECK(written(taken).starts_with("evo-snapshot 3\n"));
}

TEST_CASE("both parents are named, linked and told of at a birth, in the lineage, the family's lines and the "
          "captions (#638)") {
    auto before = befriended(in_a_row(choosing(2, 3), {idle(0), idle(1)}, std::array{4.1f, 4.1f}), {{1, 2}});
    evo::BirthsDeaths news(before);
    evo::Lineage lineage;
    evo::Stories stories;
    lineage.observe(before);
    const std::vector<std::uint32_t> named{2};
    stories.observe(before, named);
    auto world = before;
    world.tick();
    REQUIRE(world.creatures().size() == 3);
    const auto &carrier = world.creatures()[0], &mate = world.creatures()[1], &child = world.creatures()[2];

    news.observe(world, {{1, "ADA"}, {2, "CY"}, {3, "BO"}});
    REQUIRE(news.told().size() == 2);
    CHECK(news.told()[0].name == "ADA");
    CHECK(news.told()[1].name == "CY");
    CHECK(news.told()[1].tribe == 1);
    for (const auto &event : news.told()) {
        CHECK(event.children == 1);
        CHECK(event.child == "BO");
    }

    lineage.observe(world);
    REQUIRE(lineage.kin().size() == 3);
    CHECK(lineage.kin()[2].parent == 0);
    CHECK(lineage.kin()[2].second_parent == 1);

    stories.observe(world, named);
    REQUIRE(stories.fresh().size() == 1);
    CHECK(stories.fresh()[0].other == carrier.id);
    CHECK(stories.fresh()[0].second == mate.id);
    CHECK(stories.fresh()[0].named);

    CHECK(evo::family_links(world).size() == 2);
    const auto links = evo::links_shown(world, &mate, false);
    CHECK(std::ranges::count(links, evo::LinkKind::family, &evo::Link::kind) == 1);
    CHECK(evo::links_shown(world, &child, false).size() == 2);
    CHECK(evo::relations_of(world, mate).children == std::vector{child.id});
    CHECK(evo::relations_of(world, child).parents ==
          std::vector<evo::Relations::Parent>{{carrier.id, true}, {mate.id, true}});
    CHECK(evo::kin(mate, child));
    CHECK(evo::kin(child, mate));

    evo::Scene scene;
    scene.story.kind = evo::StoryKind::birth;
    scene.other_name = "ADA";
    scene.second_name = "CY";
    CHECK(evo::caption_lines(scene) == std::vector<std::string>{"Ada and Cy have a child."});
    scene.subject_name = "BO";
    CHECK(evo::caption_lines(scene) == std::vector<std::string>{"Bo is born,", "Ada and Cy's child."});
    scene.other_name.clear();
    CHECK(evo::caption_lines(scene) == std::vector<std::string>{"Bo is born,", "Cy's child."});
}

namespace {
struct Written final : evo::ObservationSink {
    void open(std::string_view) override {}
    void line(std::string_view file, std::string_view text) override {
        lines[std::string(file)].emplace_back(text);
    }
    void flush() override {}
    void close() override {}
    std::map<std::string, std::vector<std::string>> lines;
};
}

TEST_CASE("the observatory writes a second parent, the likes of a tribe and the setting only where two "
          "parents choose (#638)") {
    for (const bool two : {true, false}) {
        CAPTURE(two);
        auto settings = choosing(2, 3);
        settings.bonds.two_parents = two;
        auto fond = idle();
        fond.preferences.calling = 0.5f;
        auto world = befriended(in_a_row(settings, {fond}, std::array{4.99f, 4.1f}), {{1, 2}});
        Written sink;
        constexpr std::array<std::string_view, 1> tribes{"meadow"};
        evo::Observatory observatory(sink, world, tribes);
        for (int tick = 0; tick < 2; ++tick) {
            world.tick();
            observatory.observe(world);
        }
        observatory.close(world);
        REQUIRE(world.tally().births == 1);
        const auto &lineage = sink.lines["lineage.jsonl"];
        REQUIRE(lineage.size() == 3);
        CHECK((lineage.back().find("\"parent\":1,\"second_parent\":2,") != std::string::npos) == two);
        CHECK((sink.lines["tribes.jsonl"].back().find("\"calling\":0.5}") != std::string::npos) == two);
        CHECK((sink.lines["run.json"].back().find("\"two_parents\":true") != std::string::npos) == two);
    }
}

TEST_CASE("half brothers are kin by either parent, and a parent that is gone stays named (#638)") {
    evo::Creature one, other;
    one.id = 8;
    one.parent = 1;
    one.second_parent = 2;
    other.id = 9;
    other.parent = 3;
    other.second_parent = 1;
    CHECK(evo::kin(one, other));
    CHECK(evo::kin(other, one));
    other.second_parent = 2;
    CHECK(evo::kin(one, other));
    other.second_parent = 4;
    CHECK_FALSE(evo::kin(one, other));
    CHECK_FALSE(evo::kin(other, one));

    auto world = evo::testing::with_last_days(couple_with_a_child(), {{1, evo::Cause::aged}});
    world.tick();
    REQUIRE(world.creatures().size() == 2);
    CHECK(evo::relations_of(world, world.creatures()[1]).parents ==
          std::vector<evo::Relations::Parent>{{1, true}, {2, false}});
    CHECK(evo::testing::stored(restored(stored(world), {})) == stored(world));
}

namespace {
struct Couples {
    evo::World world;
    std::size_t many{};
    const evo::Creature &older(std::size_t couple) const { return world.creatures()[2 * couple]; }
    const evo::Creature &younger(std::size_t couple) const { return world.creatures()[2 * couple + 1]; }
    const evo::Creature &child(std::size_t couple) const { return world.creatures()[2 * many + couple]; }
    bool younger_carried(std::size_t couple) const { return child(couple).parent == younger(couple).id; }
    const evo::Creature &carrier(std::size_t couple) const {
        return younger_carried(couple) ? younger(couple) : older(couple);
    }
    const evo::Creature &mate(std::size_t couple) const {
        return younger_carried(couple) ? older(couple) : younger(couple);
    }
};

Couples couples_with_children(const evo::Founder &older, const evo::Founder &younger, std::size_t many,
                              evo::WorldSettings settings = choosing(0), float younger_diligence = 0.675f) {
    settings.founders = static_cast<int>(2 * many);
    settings.population_limit = static_cast<int>(3 * many);
    settings.half_extents = {static_cast<float>(12 + 4 * many), 10};
    evo::World world(settings, 1, std::vector{older, younger});
    world =
        evo::testing::with_creature_words(world, [&](std::size_t creature, std::vector<std::string> &words) {
            const float size = (creature % 2 == 0 ? older : younger).body.size;
            const auto place = static_cast<float>(creature) - static_cast<float>(many);
            words[15] = hex(place);
            words[16] = hex(0);
            words[21] = hex(4.1f * size * size);
            if (creature % 2 == 1)
                words[23] = hex(younger_diligence);
        });
    std::vector<evo::testing::Friends> pairs;
    for (std::uint32_t couple = 0; couple < many; ++couple)
        pairs.push_back({2 * couple + 1, 2 * couple + 2});
    Couples couples{befriended(world, pairs), many};
    couples.world.tick();
    REQUIRE(couples.world.creatures().size() == 3 * many);
    for (std::size_t couple = 0; couple < many; ++couple) {
        REQUIRE(couples.child(couple).parent == couples.carrier(couple).id);
        REQUIRE(couples.child(couple).second_parent == couples.mate(couple).id);
    }
    return couples;
}
}

TEST_CASE("a child born in a world takes every gene, diligence too, from either parent and not always from "
          "the one that carries it (#638)") {
    auto carrier = idle(), mate = idle();
    carrier.body = {1, 1, 0.25f, 0};
    mate.body = {1, 2, 0.5f, 1};
    carrier.temperament = {0.675f, 0.5f, 0, 0.5f};
    mate.temperament = {0.675f, 1.5f, 1, 2};
    carrier.mutation = {0.5f, 0.25f};
    mate.mutation = {2, 4};
    carrier.preferences = {0.125f, 0.25f, 0.375f, 0.5f, 0.625f};
    mate.preferences = {-0.125f, -0.25f, -0.375f, -0.5f, -0.625f};
    constexpr std::size_t many = 30;
    const auto couples = couples_with_children(carrier, mate, many, choosing(0), 0.25f);
    const auto genes = [](const evo::Creature &creature) {
        const auto &[body, temperament, likes] =
            std::tie(creature.body, creature.temperament, creature.preferences);
        return std::vector{body.elongation,
                           body.hue,
                           body.pattern,
                           temperament.diligence,
                           temperament.boldness,
                           temperament.curiosity,
                           temperament.sociability,
                           creature.mutation.chance,
                           creature.mutation.strength,
                           likes.size,
                           likes.color,
                           likes.diligence,
                           likes.know_how,
                           likes.calling};
    };
    const auto one = genes(couples.older(0)), other = genes(couples.younger(0));
    for (std::size_t gene = 0; gene < one.size(); ++gene) {
        CAPTURE(gene);
        REQUIRE(one[gene] != other[gene]);
        std::size_t from_carrier = 0, from_mate = 0;
        for (std::size_t couple = 0; couple < many; ++couple) {
            const float value = genes(couples.child(couple))[gene];
            from_carrier += value == genes(couples.carrier(couple))[gene];
            from_mate += value == genes(couples.mate(couple))[gene];
        }
        CHECK(from_carrier + from_mate == many);
        CHECK(from_carrier > 0);
        CHECK(from_mate > 0);
    }
}

TEST_CASE("a child has the tribe, handicap and know-how of the parent that carries it, whichever that is "
          "(#638)") {
    auto learned = idle(0), deaf = idle(1);
    learned.know_how = 5;
    deaf.know_how = 2;
    deaf.handicap = evo::Handicap::deaf;
    for (const auto &[older, younger] : {std::pair{learned, deaf}, {deaf, learned}}) {
        const auto couples = couples_with_children(older, younger, 8);
        std::size_t carried_by_younger = 0;
        for (std::size_t couple = 0; couple < couples.many; ++couple) {
            const auto &child = couples.child(couple);
            const auto &carrier = couples.younger_carried(couple) ? younger : older;
            carried_by_younger += couples.younger_carried(couple);
            CHECK(child.tribe == carrier.tribe);
            CHECK(child.handicap == carrier.handicap);
            CHECK(child.know_how == carrier.know_how);
            CHECK(child.role == evo::Role::grazer);
            CHECK(child.position == couples.carrier(couple).position);
        }
        CHECK(carried_by_younger > 0);
        CHECK(carried_by_younger < couples.many);
    }
}

TEST_CASE("of two parents either carries about half of the time, the one that came later too (#638)") {
    constexpr std::size_t many = 100;
    const auto couples = couples_with_children(idle(0), idle(1), many);
    std::size_t by_younger = 0;
    for (std::size_t couple = 0; couple < many; ++couple) {
        REQUIRE(couples.older(couple).id < couples.younger(couple).id);
        by_younger += couples.younger_carried(couple);
    }
    CHECK(by_younger > 35);
    CHECK(by_younger < 65);
}

TEST_CASE(
    "the energy at which one splits alone is nearly the most it can hold for a grazer who could choose, "
    "and what a child asks for everybody else (#638)") {
    auto settings = choosing(1, 2);
    settings.rest_cost = 0;
    auto alone = seen(1), hunter = seen(1);
    hunter.role = evo::Role::hunter;
    CHECK(evo::split_energy(alone, settings) == doctest::Approx(4.9f));
    CHECK(evo::split_energy(seen(1.5f), settings) == doctest::Approx(4.9f * 2.25f));
    CHECK(evo::split_energy(hunter, settings) == 4);
    auto growing = settings;
    growing.growth.on = true;
    alone.id = 2;
    alone.parent = 1;
    CHECK(evo::split_energy(alone, growing) == 4);
    alone.age = growing.lifespan;
    CHECK(evo::split_energy(alone, growing) == doctest::Approx(4.9f));
    for (const bool two : {true, false}) {
        CAPTURE(two);
        settings.bonds.two_parents = two;
        CHECK(evo::split_energy(alone, settings) == doctest::Approx(two ? 4.9f : 4.f));
        const evo::World world(settings, 1, std::vector{idle()});
        const float enough = evo::split_energy(alone, settings);
        for (const bool full : {true, false}) {
            CAPTURE(full);
            auto grazing = with_energy(world, 0, full ? enough : std::nextafter(enough, 0.f));
            grazing.tick();
            CHECK(grazing.tally().births == (full ? 1 : 0));
        }
    }
}

TEST_CASE(
    "the child of the smallest and the largest is not born ready to breed, whichever carries it (#638)") {
    auto small = idle(), large = idle();
    small.body.size = evo::size_range[0];
    large.body.size = evo::size_range[1];
    for (const auto &[older, younger] : {std::pair{small, large}, {large, small}}) {
        const auto couples = couples_with_children(older, younger, 8);
        for (std::size_t couple = 0; couple < couples.many; ++couple) {
            const auto &child = couples.child(couple);
            CHECK(child.energy == doctest::Approx(4.25f));
            CHECK(child.energy < couples.world.settings().breed_energy * child.body.size * child.body.size);
        }
    }
}

TEST_CASE("a child's likes drift by a tenth times its own mutation strength (#638)") {
    constexpr std::size_t many = 60;
    auto settings = choosing(0);
    settings.bonds.preference_drift = evo::BondSettings{}.preference_drift;
    for (const float strength : {0.25f, 1.f}) {
        CAPTURE(strength);
        auto parent = idle();
        parent.mutation.strength = strength;
        const auto couples = couples_with_children(parent, parent, many, settings);
        double squares = 0;
        for (std::size_t couple = 0; couple < many; ++couple) {
            const auto &likes = couples.child(couple).preferences;
            for (const float like : {likes.size, likes.color, likes.diligence, likes.know_how, likes.calling})
                squares += static_cast<double>(like) * like;
        }
        const double spread = std::sqrt(squares / (5 * many)) / (0.1 * strength);
        CHECK(spread > 0.85);
        CHECK(spread < 1.15);
    }
}

TEST_CASE("no child comes of a partner caught in the same tick, and the one left pays nothing (#638)") {
    for (const bool caught : {false, true}) {
        CAPTURE(caught);
        auto settings = choosing(2, 4);
        settings.hunters = 1;
        auto hunter = idle(2);
        hunter.role = evo::Role::hunter;
        auto world = in_a_row(settings, {idle(0), idle(1), hunter}, std::array{4.1f, 4.1f, 1.f});
        world = with_creature_at(world, 2, {caught ? 1.f : 9.f, 0});
        world = befriended(world, {{1, 2}});
        world.tick();
        CHECK(world.tally().caught == (caught ? 1 : 0));
        CHECK(world.tally().births == (caught ? 0 : 1));
        const auto &carrier = world.creatures()[0];
        REQUIRE(carrier.id == 1);
        CHECK(carrier.children == (caught ? 0 : 1));
        CHECK(carrier.energy == doctest::Approx(caught ? 4.1f : 3.1f).epsilon(0.001));
    }
}

TEST_CASE("in a world that is full two that are bonded have no child and neither pays (#638)") {
    auto world = befriended(in_a_row(choosing(2, 2), {idle()}, std::array{4.1f, 4.1f}), {{1, 2}});
    world.tick();
    REQUIRE(world.creatures().size() == 2);
    for (const auto &creature : world.creatures()) {
        CHECK(creature.energy == doctest::Approx(4.1f).epsilon(0.001));
        CHECK(creature.children == 0);
    }
}

TEST_CASE("a creature sent to another world brings its likes to all eight of its line, and leaves them where "
          "one parent is enough (#638)") {
    auto sent = couple_with_a_child().creatures()[2];
    sent.preferences = {-1, 0.5f, 0.25f, -0.125f, 1};
    const auto newcomer = evo::read_newcomer(evo::newcomer_text("Ada", sent));
    CHECK(newcomer.code.starts_with("EVO4-"));
    for (const bool two : {true, false}) {
        CAPTURE(two);
        auto settings = choosing(2, 40);
        settings.bonds.two_parents = two;
        evo::World world(settings, 1, std::vector{idle()});
        const auto tribe = world.admit_line(newcomer.founder, newcomer.name);
        const auto likes = two ? sent.preferences : evo::Preferences{};
        const auto theirs = [&](const evo::World &in) {
            return std::ranges::count_if(in.creatures(), [&](const evo::Creature &creature) {
                return creature.tribe == tribe && creature.preferences == likes;
            });
        };
        CHECK(theirs(world) == static_cast<std::ptrdiff_t>(evo::newcomer_count));
        CHECK(theirs(restored(stored(world), {})) == static_cast<std::ptrdiff_t>(evo::newcomer_count));
    }
}

namespace {
struct Arrived {
    evo::World world;
    std::uint8_t tribe{};
    const evo::Creature &child() const { return world.creatures().back(); }
};

Arrived newcomer_and_resident(std::uint32_t seed) {
    evo::World world(choosing(2, 12), seed, std::vector{idle()});
    const auto tribe = world.admit_line(idle(), "Ada");
    REQUIRE(world.creatures().size() == 10);
    world =
        evo::testing::with_creature_words(world, [](std::size_t creature, std::vector<std::string> &words) {
            words[3] = creature == 0 ? "40" : words[3];
        });
    for (const auto &[creature, place] : {std::pair{0u, 0.f}, {2u, 1.f}})
        world = with_energy(with_creature_at(world, creature, {place, 0}), creature, 4.1f);
    world = befriended(world, {{1, 3}});
    world.tick();
    REQUIRE(world.creatures().size() == 11);
    REQUIRE(world.creatures().back().generation == 41);
    return {world, tribe};
}
}

TEST_CASE("a line from elsewhere counts its own generations, not those of a resident it has a child with, "
          "and a child is of the line of the one that carries it (#638)") {
    int carried_by_newcomer = 0, carried_by_resident = 0;
    for (std::uint32_t seed = 1; seed <= 20 && (carried_by_newcomer == 0 || carried_by_resident == 0);
         ++seed) {
        CAPTURE(seed);
        const auto arrived = newcomer_and_resident(seed);
        const bool newcomer = arrived.child().parent == 3;
        ++(newcomer ? carried_by_newcomer : carried_by_resident);
        CHECK(arrived.child().tribe == (newcomer ? arrived.tribe : 0));
        for (const auto &world : {arrived.world, restored(stored(arrived.world), {})}) {
            CHECK(world.creatures().back().carried_generation == (newcomer ? 1 : 41));
            evo::NewcomerWatch watch;
            watch.observe(world);
            REQUIRE(watch.lines().size() == 1);
            CHECK(watch.lines()[0].living == (newcomer ? 9 : 8));
            CHECK(evo::line_report(watch.lines()[0], world)
                      .find(newcomer ? "generation 1)" : "generation 0)") != std::string::npos);
        }
        if (!newcomer)
            continue;
        auto next = with_energy(arrived.world, 10, 4.99f);
        next.tick();
        REQUIRE(next.creatures().size() == 12);
        CHECK(next.creatures()[11].parent == 11);
        CHECK(next.creatures()[11].generation == 42);
        CHECK(next.creatures()[11].carried_generation == 2);
    }
    CHECK(carried_by_newcomer > 0);
    CHECK(carried_by_resident > 0);
}

TEST_CASE("a stored generation along the carriers that cannot be is refused (#638)") {
    std::uint32_t seed = 1;
    while (seed < 20 && newcomer_and_resident(seed).child().parent != 3)
        ++seed;
    const auto text = stored(newcomer_and_resident(seed).world);
    REQUIRE(stored(restored(text, {})) == text);
    const std::string line = "\ncarried_generations 1\ncarried 11 1\n";
    for (const auto *rows : {"0", "1\ncarried 11 0", "1\ncarried 11 2", "1\ncarried 11 41", "1\ncarried 3 1",
                             "1\ncarried 12 1", "2\ncarried 11 1\ncarried 11 1"}) {
        CAPTURE(rows);
        CHECK_THROWS_AS(
            restored(changed(text, line, std::string("\ncarried_generations ") + rows + "\n"), {}),
            std::runtime_error);
    }

    auto orphaned = evo::testing::with_last_days(restored(text, {}), {{2, evo::Cause::aged}});
    orphaned.tick();
    const auto left = stored(orphaned);
    const auto after = [&](const std::string &generation) {
        return restored(changed(left, line, "\ncarried_generations 1\ncarried 11 " + generation + "\n"), {});
    };
    CHECK_NOTHROW(after("40"));
    CHECK_THROWS_AS(after("41"), std::runtime_error);
    CHECK_THROWS_AS(after("0"), std::runtime_error);
}

TEST_CASE("children of one carrier that is gone are stored along it as one generation, or refused (#638)") {
    auto settings = choosing(1, 3);
    auto world = with_energy(evo::World(settings, 1, std::vector{idle()}), 0, 4.95f);
    world.tick();
    world = with_energy(world, 0, 4.95f);
    world.tick();
    REQUIRE(world.creatures().size() == 3);
    world = evo::testing::with_last_days(world, {{0, evo::Cause::aged}});
    world.tick();
    REQUIRE(world.creatures().size() == 2);
    REQUIRE(world.creatures()[0].parent == world.creatures()[1].parent);
    world = evo::testing::with_creature_words(
        world, [](std::size_t, std::vector<std::string> &words) { words[3] = "5"; });
    const auto text = stored(world);
    const auto with = [&](const std::string &rows) {
        return restored(changed(text, "\ncarried_generations 0\n", "\ncarried_generations " + rows + "\n"),
                        {});
    };
    CHECK_NOTHROW(with("2\ncarried 2 2\ncarried 3 2"));
    CHECK_THROWS_AS(with("2\ncarried 2 2\ncarried 3 3"), std::runtime_error);
    CHECK_THROWS_AS(with("1\ncarried 2 2"), std::runtime_error);
    CHECK_THROWS_AS(with("1\ncarried 3 2"), std::runtime_error);
}

TEST_CASE("a world stored without any bonds takes two parents when asked, and its grazers then have a child "
          "together (#638)") {
    auto settings = choosing(2, 3);
    settings.bonds = {};
    const auto before = in_a_row(settings, {idle()}, std::array{4.1f, 4.1f});
    REQUIRE(stored(before).find("\nbonds ") == std::string::npos);
    settings.bonds.on = settings.bonds.two_parents = true;
    settings.rest_cost = 0;
    auto world = befriended(restored(stored(before), settings), {{1, 2}});
    CHECK(world.settings().bonds.two_parents);
    world.tick();
    REQUIRE(world.creatures().size() == 3);
    CHECK(world.creatures()[2].second_parent == 2);
}

namespace {
std::set<std::uint32_t> own_family(const evo::Creature &creature) {
    return {creature.id, creature.parent, creature.second_parent.value_or(creature.parent)};
}

void check_books(const evo::World &world) {
    std::vector<float> energies;
    std::vector<std::int32_t> grains;
    for (const auto &creature : world.creatures()) {
        energies.push_back(creature.energy);
        grains.push_back(creature.grains);
    }
    const auto &kept = world.plants()->ledger();
    const auto counted = world.plants()->audited(world.food().size(), energies, grains);
    CHECK(counted.energy_error() == 0);
    CHECK(counted.grain_error() == 0);
    CHECK(counted.body_grains == kept.body_grains);
    const double bound = 1e-9 * std::max(1.0, kept.body_flowed);
    CHECK(std::abs(counted.bodies - kept.bodies) <= bound);
    CHECK(std::abs(counted.body_residual()) <= bound);
}

std::size_t born_of_two_in_a_life(evo::WorldSettings settings, std::uint32_t seed, int seconds) {
    auto small = evo::Founder{evo::testing::chaser(), 0}, large = evo::Founder{evo::testing::chaser(), 1};
    small.body.size = 0.8f;
    large.body.size = 1.3f;
    const auto hunter = evo::Founder{evo::testing::chaser(), 2, evo::Role::hunter};
    evo::World world(settings, seed, std::vector{small, large, hunter});
    std::map<std::uint32_t, evo::Creature> lived;
    for (const auto &creature : world.creatures())
        lived.emplace(creature.id, creature);
    std::size_t of_two = 0;
    for (int time = 0; time < seconds; ++time) {
        CAPTURE(seed);
        CAPTURE(time);
        for (int tick = 0; tick < second; ++tick) {
            world.tick();
            for (const auto &creature : world.creatures()) {
                if (!lived.emplace(creature.id, creature).second || !creature.second_parent)
                    continue;
                ++of_two;
                const auto &one = lived.at(creature.parent), &other = lived.at(*creature.second_parent);
                CHECK(one.role == evo::Role::grazer);
                CHECK(other.role == evo::Role::grazer);
                auto family = own_family(one);
                family.merge(own_family(other));
                CHECK(family.size() == own_family(one).size() + own_family(other).size());
                CHECK(creature.generation == std::max(one.generation, other.generation) + 1);
                CHECK(creature.carried_generation == one.carried_generation + 1);
            }
        }
        if (world.plants())
            check_books(world);
        const auto text = stored(world);
        CHECK(stored(restored(text, {})) == text);
    }
    return of_two;
}

evo::WorldSettings full_of_change() {
    auto settings = bare(24, 3);
    settings.population_limit = 80;
    settings.food_at_start = 80;
    settings.food_per_second = 30;
    settings.flow.birth_grains = 1;
    settings.growth.on = true;
    settings.body_drift = settings.temperament_drift = 0.1f;
    settings.mutation_adaptation = 0.2f;
    settings.breed_energy = 2.5f;
    settings.birth_energy = 1.25f;
    settings.lifespan = 12;
    settings.bonds.on = settings.bonds.two_parents = true;
    settings.bonds.closeness = 0.5f;
    settings.bonds.reach = 6;
    return settings;
}
}

TEST_CASE("whatever a world of two parents lives through, every child stands below two grazers who are no "
          "family, and it can always be stored and restored (#638)") {
    CHECK(born_of_two_in_a_life(full_of_change(), 5, 5) >= 5);
}

TEST_CASE(
    "whatever a world of plants and two parents of unequal size lives through, its books close (#638)") {
    auto settings = full_of_change();
    settings.growth.on = false;
    settings.ecology = evo::Ecology::flow;
    CHECK(born_of_two_in_a_life(settings, 5, 5) >= 5);
}
