#include "evo/bonds.h"
#include "evo/relations.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::run;
using evo::testing::stored;
using evo::testing::with_creature_at;

constexpr int second = 60;

std::vector<evo::Founder> idle(std::uint8_t tribes = 1) {
    std::vector<evo::Founder> founders;
    for (std::uint8_t tribe = 0; tribe < tribes; ++tribe)
        founders.push_back({evo::testing::steady(0, 0), tribe});
    return founders;
}

evo::WorldSettings with_bonds(int grazers, int hunters = 0) {
    auto settings = evo::testing::calm(grazers, 320);
    settings.hunters = hunters;
    settings.bodies = false;
    settings.mutation_chance = 0;
    settings.bonds.on = true;
    return settings;
}

evo::World at_places(evo::World world, std::initializer_list<kinetra::Vec2> places) {
    std::size_t creature = 0;
    for (const auto place : places)
        world = with_creature_at(world, creature++, place);
    return world;
}

float knows(const evo::World &world, std::size_t one, std::size_t other) {
    return evo::familiarity_with(world.creatures()[one].known, world.creatures()[other].id);
}

evo::Meeting near(std::uint32_t id, float distance = 1, float gain = 0.05f) {
    return {id, distance, gain};
}
}

TEST_CASE("familiarity grows near, fades apart and is forgotten at nothing (#638)") {
    const evo::BondSettings settings;
    std::vector<evo::Acquaintance> known;
    evo::remember(known, {near(7)}, settings);
    CHECK(evo::familiarity_with(known, 7) == 0.05f);
    evo::remember(known, {near(7, 1, 2)}, settings);
    CHECK(evo::familiarity_with(known, 7) == 1);
    evo::remember(known, {}, settings);
    CHECK(evo::familiarity_with(known, 7) == doctest::Approx(0.99f));
    for (int round = 0; round < 100; ++round)
        evo::remember(known, {}, settings);
    CHECK(known.empty());
    CHECK(evo::familiarity_with(known, 7) == 0);
}

TEST_CASE("of seven the nearest six are known, and only a faint one that is away makes room (#638)") {
    const evo::BondSettings settings;
    std::vector<evo::Meeting> crowd;
    for (std::uint32_t id = 1; id <= 7; ++id)
        crowd.push_back(near(id, static_cast<float>(8 - id)));
    std::vector<evo::Acquaintance> known;
    evo::remember(known, crowd, settings);
    REQUIRE(known.size() == evo::most_known);
    CHECK(evo::familiarity_with(known, 1) == 0);
    CHECK(evo::familiarity_with(known, 7) > 0);

    evo::remember(known, crowd, settings);
    CHECK(evo::familiarity_with(known, 1) == 0);

    known = {{1, 0.9f}, {2, 0.4f}, {3, 0.3f}, {4, 0.2f}, {5, 0.6f}, {6, 0.7f}};
    evo::remember(known, {near(4), near(9)}, settings);
    CHECK(known.size() == evo::most_known);
    CHECK(evo::familiarity_with(known, 3) == 0);
    CHECK(evo::familiarity_with(known, 4) == doctest::Approx(0.25f));
    CHECK(evo::familiarity_with(known, 9) == 0.05f);

    known = {{1, 0.9f}, {2, 0.8f}, {3, 0.7f}, {4, 0.9f}, {5, 0.6f}, {6, 0.7f}};
    evo::remember(known, {near(9)}, settings);
    CHECK(evo::familiarity_with(known, 9) == 0);
}

TEST_CASE("two strangers side by side bond in about ten seconds, and one further off stays unknown (#638)") {
    auto world = at_places(evo::World(with_bonds(3), 1, idle(2)), {{0, 0}, {2, 0}, {8, 8}});
    const auto &bonds = world.settings().bonds;
    REQUIRE(world.creatures()[0].tribe != world.creatures()[1].tribe);
    run(world, second);
    CHECK(knows(world, 0, 1) == bonds.closeness);
    CHECK(knows(world, 1, 0) == bonds.closeness);
    run(world, 7 * second);
    CHECK_FALSE(evo::bonded(world.creatures()[0], world.creatures()[1], bonds));
    run(world, 3 * second);
    CHECK(evo::bonded(world.creatures()[0], world.creatures()[1], bonds));
    CHECK(world.creatures()[2].known.empty());
    CHECK(evo::bond_count(world) == 1);

    auto parted = with_creature_at(world, 1, {-8, -8});
    const float before = knows(parted, 0, 1);
    run(parted, 5 * second);
    CHECK(knows(parted, 0, 1) == doctest::Approx(before - 5 * bonds.fading));
}

TEST_CASE("a meal that both had since the last round adds to being near, and a meal of one does not (#638)") {
    auto settings = with_bonds(2);
    settings.birth_energy = 1;
    const auto side_by_side = at_places(evo::World(settings, 1, idle()), {{0, 0}, {2.5f, 0}});
    const auto after = [&](bool both) {
        auto world = side_by_side;
        run(world, second);
        const float before = knows(world, 0, 1);
        std::string text = stored(world);
        const std::string meals =
            both
                ? "\nfood 2\np " + evo::testing::stores::hex(0) + ' ' + evo::testing::stores::hex(0) +
                      " 0\np " + evo::testing::stores::hex(2.5f) + ' ' + evo::testing::stores::hex(0) + " 0\n"
                : "\nfood 1\np " + evo::testing::stores::hex(0) + ' ' + evo::testing::stores::hex(0) + " 0\n";
        world = evo::testing::stores::restored(evo::testing::stores::changed(text, "\nfood 0\n", meals),
                                               world.settings());
        run(world, second);
        REQUIRE(world.tally().eaten == (both ? 2 : 1));
        const float gained = knows(world, 0, 1) - before;
        run(world, second);
        CHECK(knows(world, 0, 1) - before - gained == doctest::Approx(world.settings().bonds.closeness));
        return gained;
    };
    CHECK(after(true) == doctest::Approx(0.15f));
    CHECK(after(false) == doctest::Approx(0.05f));
}

TEST_CASE("two that eat from the same body in the same second share a meal, also when the world is stored "
          "before they next look around, and one that eats alone does not (#638)") {
    auto settings = with_bonds(3);
    settings.carcasses.on = true;
    settings.birth_energy = 1;
    settings.rest_cost = 0;
    const auto after = [&](kinetra::Vec2 beside, bool both) {
        auto world = at_places(evo::World(settings, 1, idle()), {{0, 0}, beside, {-0.5f, 0}});
        for (const std::size_t hungry : {0u, 1u})
            world = evo::testing::with_energy(world, hungry, 0.25f);
        world = evo::testing::with_energy(world, 2, 2);
        world = evo::testing::with_last_days(world, {{2, evo::Cause::aged}});
        run(world, second);
        REQUIRE(world.creatures().size() == 2);
        REQUIRE(world.creatures()[0].energy == doctest::Approx(1.25f));
        REQUIRE(world.creatures()[1].energy == doctest::Approx(both ? 1.25f : 0.25f));
        CHECK(knows(world, 0, 1) == 0.05f);
        run(world, second / 2);
        auto taken = evo::testing::stores::restored(stored(world), settings);
        const bool same = stored(taken) == stored(world);
        CHECK(same);
        float gained = 0;
        for (auto *shown : {&world, &taken}) {
            run(*shown, second / 2);
            gained = knows(*shown, 0, 1) - 0.05f;
            CHECK(knows(*shown, 1, 0) - 0.05f == gained);
            run(*shown, second);
            CHECK(knows(*shown, 0, 1) - 0.05f - gained == doctest::Approx(0.05f));
        }
        const bool still_same = stored(taken) == stored(world);
        CHECK(still_same);
        return gained;
    };
    CHECK(after({0.4f, 0}, true) == doctest::Approx(0.15f));
    CHECK(after({2.5f, 0}, false) == doctest::Approx(0.05f));
}

TEST_CASE("the light of the same fire adds to being near (#638)") {
    auto world = evo::testing::craftsmen();
    for (int tick = 0; tick < 60 * second && (world.camps().empty() || !world.camps()[0].fire); ++tick)
        world.tick();
    REQUIRE(!world.camps().empty());
    REQUIRE(world.camps()[0].fire);
    auto settings = world.settings();
    settings.bonds.on = true;
    settings.bonds.meal = 0;
    settings.bonds.reach = 64;
    const auto center = world.camps()[0].center;
    const kinetra::Vec2 apart{center.x > 0 ? -11.f : 11.f, 0};
    const auto taken = evo::testing::stores::restored(stored(world), settings);
    const auto lit = at_places(taken, {center, center + kinetra::Vec2{0.5f, 0}});
    const auto dark = at_places(taken, {center, apart});
    const auto after_a_round = [](evo::World shown) {
        do
            shown.tick();
        while (shown.ticks() % second != 0);
        return knows(shown, 0, 1);
    };
    CHECK(after_a_round(lit) == doctest::Approx(0.1f));
    CHECK(after_a_round(dark) == doctest::Approx(0.05f));
}

TEST_CASE("kin are known from birth by their parent's id and take no place among the known (#638)") {
    auto settings = with_bonds(2);
    settings.population_limit = 4;
    auto world = at_places(evo::World(settings, 1, idle()), {{0, 0}, {1, 0}});
    world = evo::testing::with_energy(world, 0, settings.breed_energy + 2.5f);
    run(world, 12 * second);
    REQUIRE(world.creatures().size() == 4);
    const auto creatures = world.creatures();
    const auto &parent = creatures[0], &stranger = creatures[1], &child = creatures[2],
               &sibling = creatures[3];
    REQUIRE(child.parent == parent.id);
    REQUIRE(sibling.parent == parent.id);
    CHECK(evo::kin(parent, child));
    CHECK(evo::kin(child, parent));
    CHECK(evo::kin(child, sibling));
    CHECK_FALSE(evo::kin(stranger, child));
    CHECK_FALSE(evo::kin(parent, stranger));
    CHECK(parent.known.size() == 1);
    CHECK(child.known.size() == 1);
    CHECK(knows(world, 2, 1) > 0);

    const auto of_parent = evo::relations_of(world, parent), of_child = evo::relations_of(world, child);
    CHECK(of_parent.parents.empty());
    CHECK(of_parent.children == std::vector{child.id, sibling.id});
    REQUIRE(of_parent.partner.has_value());
    CHECK(of_parent.partner->id == stranger.id);
    CHECK(of_parent.known.size() == 1);
    CHECK(of_child.parents == std::vector<evo::Relations::Parent>{{parent.id, true}});
    CHECK(of_child.children.empty());
}

TEST_CASE("hunters have kin and no acquaintances, and nobody gets to know them (#638)") {
    auto founders = idle();
    founders.push_back({evo::testing::steady(0, 0), 1, evo::Role::hunter});
    auto settings = with_bonds(1, 2);
    auto world = at_places(evo::World(settings, 1, founders), {{0, 0}, {2, 0}, {2.5f, 0}});
    run(world, 3 * second);
    REQUIRE(world.creatures().size() == 3);
    for (const auto &creature : world.creatures())
        CHECK(creature.known.empty());
    CHECK(evo::relations_of(world, world.creatures()[0]).acquainted);
    CHECK_FALSE(evo::relations_of(world, world.creatures()[1]).acquainted);
    const auto of_a_hunter = "\nknows " + std::to_string(world.creatures()[0].id) + " 0 1 " +
                             std::to_string(world.creatures()[1].id) + ' ' + evo::testing::stores::hex(0.5f);
    CHECK_THROWS_WITH_AS(
        evo::testing::stores::restored(evo::testing::stores::changed(stored(world), "\nacquaintances 0",
                                                                     "\nacquaintances 1" + of_a_hunter),
                                       settings),
        doctest::Contains("is a hunter"), std::runtime_error);

    world = evo::testing::with_energy(world, 1, settings.breed_energy + 2.5f);
    run(world, 1);
    REQUIRE(world.creatures().size() == 4);
    const auto &parent = world.creatures()[1], &child = world.creatures()[3];
    REQUIRE(child.role == evo::Role::hunter);
    CHECK(evo::kin(parent, child));
    CHECK(evo::relations_of(world, parent).children == std::vector{child.id});
    CHECK(evo::relations_of(world, child).parents == std::vector<evo::Relations::Parent>{{parent.id, true}});
}

TEST_CASE(
    "the partner is the strongest bond that counts both ways, and the dead are known to nobody (#638)") {
    auto world = at_places(evo::World(with_bonds(3), 1, idle()), {{0, 0}, {2, 0}, {9, 9}});
    run(world, 12 * second);
    world = with_creature_at(world, 2, {0, 2});
    run(world, 12 * second);
    const auto &first = world.creatures()[0];
    CHECK(evo::bond_count(world) == 3);
    auto relations = evo::relations_of(world, first);
    REQUIRE(relations.partner.has_value());
    CHECK(relations.partner->id == world.creatures()[1].id);
    CHECK(relations.known.size() == 2);
    CHECK(relations.known.front().familiarity >= relations.known.back().familiarity);

    world = evo::testing::with_last_days(world, {{1, evo::Cause::aged}});
    const auto gone = world.creatures()[1].id;
    run(world, 1);
    REQUIRE(world.creatures().size() == 2);
    relations = evo::relations_of(world, world.creatures()[0]);
    REQUIRE(relations.partner.has_value());
    CHECK(relations.partner->id == world.creatures()[1].id);
    CHECK(relations.known.size() == 1);
    CHECK(evo::links_shown(world, nullptr, true).size() == 1);
    run(world, second);
    CHECK(evo::familiarity_with(world.creatures()[0].known, gone) == 0);
}

TEST_CASE("the lines are the followed creature's own, or everybody's once each (#638)") {
    const auto world = evo::testing::family_and_friends();
    REQUIRE(world.creatures().size() == 4);
    CHECK(evo::links_shown(world, nullptr, false).empty());

    const auto &parent = world.creatures()[0], &child = world.creatures()[3];
    const auto own = evo::links_shown(world, &child, false);
    CHECK(own.size() == 3);
    CHECK(std::ranges::count(own, evo::LinkKind::family, &evo::Link::kind) == 1);
    CHECK(std::ranges::count(own, evo::LinkKind::bond, &evo::Link::kind) == 2);
    CHECK(std::ranges::all_of(own, &evo::Link::own));

    const auto all = evo::links_shown(world, &parent, true);
    CHECK(all.size() == 6);
    CHECK(std::ranges::count(all, true, &evo::Link::own) == 3);
    CHECK_FALSE(all.front().own);
    CHECK(all.back().own);
    for (const auto &one : all)
        CHECK(std::ranges::count_if(all, [&](const evo::Link &other) {
                  return (one.from == other.from && one.to == other.to) ||
                         (one.from == other.to && one.to == other.from);
              }) == 1);

    const auto without = evo::testing::family_and_friends(false);
    REQUIRE(without.creatures().size() == 4);
    const auto kin_only = evo::links_shown(without, &without.creatures()[0], true);
    REQUIRE(kin_only.size() == 1);
    CHECK(kin_only[0].kind == evo::LinkKind::family);
    CHECK_FALSE(evo::relations_of(without, without.creatures()[0]).acquainted);
}

TEST_CASE("bonds only watch: the living go the same way with them and without (#638)") {
    auto settings = bare(30, 2);
    settings.food_at_start = 60;
    settings.food_per_second = 6;
    auto founders = std::vector<evo::Founder>{{evo::testing::chaser(), 0}};
    founders.push_back({evo::testing::chaser(), 1, evo::Role::hunter});
    evo::World without(settings, 3, founders);
    settings.bonds.on = true;
    evo::World with(settings, 3, founders);
    run(without, 5 * second);
    run(with, 5 * second);
    CHECK(evo::testing::pulse(with) == evo::testing::pulse(without));
    CHECK(std::ranges::any_of(with.creatures(),
                              [](const evo::Creature &creature) { return !creature.known.empty(); }));
    CHECK(stored(without).find("bonds") == std::string::npos);
}

TEST_CASE(
    "a world with bonds is stored, restored and runs on as itself, alone, with layers and with flow (#638)") {
    const auto founders = std::vector<evo::Founder>{{evo::testing::chaser(), 0}};
    const auto compare = [&](evo::WorldSettings settings) {
        settings.bonds.on = true;
        settings.bonds.closeness = 0.06f;
        settings.food_at_start = 40;
        settings.food_per_second = 6;
        evo::World world(settings, 3, founders);
        const auto between_meal_and_round = [&] {
            return std::ranges::any_of(world.creatures(), [](const evo::Creature &creature) {
                return !creature.known.empty() && creature.ate;
            });
        };
        run(world, 3 * second + 7);
        for (int tick = 0; tick < 2 * second && !between_meal_and_round(); ++tick)
            world.tick();
        REQUIRE(between_meal_and_round());
        REQUIRE(world.ticks() % second != 0);
        REQUIRE(stored(world).starts_with("evo-world 13\n"));
        settings.bonds = {};
        evo::testing::restore_and_compare(world, settings, 2, [](bool same) { REQUIRE(same); });
    };
    compare(bare(16, 0));
    auto layered = bare(16, 0);
    layered.growth.on = layered.carcasses.on = true;
    compare(layered);
    auto flow = bare(16, 0);
    flow.ecology = evo::Ecology::flow;
    compare(flow);
}

TEST_CASE("a stored world without bonds takes them, counting only the meals from then on (#638)") {
    auto settings = bare(12, 0);
    settings.food_at_start = 60;
    evo::World world(settings, 3, std::vector<evo::Founder>{{evo::testing::chaser(), 0}});
    run(world, 5 * second + 1);
    settings.bonds.on = true;
    const auto taken = evo::testing::stores::restored(stored(world), settings);
    CHECK(taken.settings().bonds.on);
    CHECK(std::ranges::any_of(taken.creatures(),
                              [](const evo::Creature &creature) { return creature.eaten > 0; }));
    for (const auto &creature : taken.creatures()) {
        CHECK(creature.known.empty());
        CHECK_FALSE(creature.ate);
    }
    CHECK(evo::testing::pulse(taken) == evo::testing::pulse(world));
}

TEST_CASE("a stored acquaintance that cannot be is refused (#638)") {
    auto world = at_places(evo::World(with_bonds(2), 1, idle()), {{0, 0}, {2, 0}});
    run(world, second);
    const auto text = stored(world), line = "\nknows 1 0 1 2 " + evo::testing::stores::hex(0.05f);
    const auto refused = [&](const std::string &from, const std::string &to) {
        CAPTURE(to);
        CHECK_THROWS_AS(evo::testing::stores::restored(evo::testing::stores::changed(text, from, to), {}),
                        std::runtime_error);
    };
    CHECK_NOTHROW(evo::testing::stores::restored(text, {}));
    refused(line, "\nknows 1 0 1 1 " + evo::testing::stores::hex(0.05f));
    refused(line, "\nknows 1 0 1 99 " + evo::testing::stores::hex(0.05f));
    refused(line, "\nknows 1 0 1 2 " + evo::testing::stores::hex(1.5f));
    refused(line, "\nknows 1 4 1 2 " + evo::testing::stores::hex(0.05f));
    refused("\nknows 2 0 1 1 ", "\nknows 1 0 1 2 ");
    refused(" reach ", " rich ");
    refused("\nbonds 0", "\nbonds 1");

    const auto knowing = [&](std::uint32_t many) {
        std::string known = "\nknows 1 0 " + std::to_string(many);
        for (std::uint32_t other = 2; other < 2 + many; ++other)
            known += ' ' + std::to_string(other) + ' ' + evo::testing::stores::hex(0.05f);
        return evo::testing::stores::changed(evo::testing::stores::changed(text, "\nnext 3 ", "\nnext 9 "),
                                             line, known);
    };
    CHECK_NOTHROW(evo::testing::stores::restored(knowing(6), {}));
    CHECK_THROWS_AS(evo::testing::stores::restored(knowing(7), {}), std::runtime_error);
}

TEST_CASE("settings of the bonds that make no sense are refused (#638)") {
    const auto refused = [](auto change) {
        auto settings = with_bonds(1);
        change(settings);
        CHECK_THROWS_AS((evo::World{settings, 1, idle()}), std::invalid_argument);
    };
    refused([](evo::WorldSettings &settings) { settings.bonds.reach = 0; });
    refused([](evo::WorldSettings &settings) { settings.bonds.closeness = 0; });
    refused([](evo::WorldSettings &settings) { settings.bonds.meal = -1; });
    refused([](evo::WorldSettings &settings) { settings.bonds.bond = 1.5f; });
    refused([](evo::WorldSettings &settings) { settings.tick_seconds = 0.017f; });
}

namespace {
evo::World full_crowd() {
    auto world = at_places(evo::World(with_bonds(9), 1, idle()), {{0, 0},
                                                                  {1, 0},
                                                                  {0.5f, 0.8f},
                                                                  {-0.5f, 0.8f},
                                                                  {-1, 0},
                                                                  {-0.5f, -0.8f},
                                                                  {0.5f, -0.8f},
                                                                  {12, 0},
                                                                  {-12, 0}});
    run(world, 12 * second);
    world = with_creature_at(world, 7, {1.9f, 0});
    run(world, 11 * second);
    return world;
}
}

TEST_CASE(
    "ten seconds side by side make a bond and nine do not, and a full one outlasts fifty apart (#638)") {
    const evo::BondSettings settings;
    std::vector<evo::Acquaintance> known;
    for (int round = 0; round < 9; ++round)
        evo::remember(known, {near(7)}, settings);
    CHECK(evo::familiarity_with(known, 7) < settings.bond);
    evo::remember(known, {near(7)}, settings);
    CHECK(evo::familiarity_with(known, 7) >= settings.bond);

    known = {{7, 1.f}};
    for (int round = 0; round < 50; ++round)
        evo::remember(known, {}, settings);
    CHECK(evo::familiarity_with(known, 7) >= settings.bond);
    evo::remember(known, {}, settings);
    CHECK(evo::familiarity_with(known, 7) < settings.bond);
}

TEST_CASE("in a crowd each gets to know its nearest six within reach, whoever they are (#638)") {
    constexpr int many = 40;
    std::mt19937 random(638);
    const auto coordinate = [&] { return static_cast<float>(random() % 1201) / 100 - 6; };
    evo::World world(with_bonds(many), 1, idle(2));
    for (std::size_t creature = 0; creature < many; ++creature) {
        const float x = coordinate();
        world = with_creature_at(world, creature, {x, coordinate()});
    }
    run(world, second);
    REQUIRE(world.creatures().size() == many);
    std::size_t full = 0, partly = 0;
    for (const auto &creature : world.creatures()) {
        std::vector<std::tuple<float, std::uint32_t>> nearest;
        for (const auto &other : world.creatures())
            if (const float distance = kinetra::distance(creature.position, other.position);
                other.id != creature.id && distance <= 3)
                nearest.emplace_back(distance, other.id);
        std::ranges::sort(nearest);
        (nearest.size() > 6 ? full : partly) += 1;
        nearest.resize(std::min<std::size_t>(nearest.size(), 6));
        CAPTURE(creature.id);
        CHECK(creature.known.size() == nearest.size());
        for (const auto &[distance, id] : nearest)
            CHECK(evo::familiarity_with(creature.known, id) == 0.05f);
    }
    CHECK(full > 0);
    CHECK(partly > 0);
}

TEST_CASE("three units apart is near, and a hair more is not (#638)") {
    const auto met = [](float apart) {
        auto world = at_places(evo::World(with_bonds(2), 1, idle()), {{0, 0}, {apart, 0}});
        run(world, second);
        return knows(world, 0, 1) > 0 && knows(world, 1, 0) > 0;
    };
    CHECK(met(3));
    CHECK_FALSE(met(3.001f));
}

TEST_CASE("getting to know goes by the second, whatever the length of a tick (#638)") {
    auto settings = with_bonds(2);
    settings.tick_seconds = 1.f / 30;
    REQUIRE(evo::ticks_per_second(settings) == 30);
    auto world = at_places(evo::World(settings, 1, idle()), {{0, 0}, {1, 0}});
    run(world, 29);
    CHECK(knows(world, 0, 1) == 0);
    run(world, 1);
    CHECK(knows(world, 0, 1) == 0.05f);
    run(world, 29);
    CHECK(knows(world, 0, 1) == 0.05f);
    run(world, 1);
    CHECK(knows(world, 0, 1) == doctest::Approx(0.1f));
}

TEST_CASE("knowing somebody who does not know you is no bond, no partner and one thin line (#638)") {
    const auto world = full_crowd();
    REQUIRE(world.creatures().size() == 9);
    const auto &late = world.creatures()[7];
    REQUIRE(late.known.size() == 6);
    for (std::size_t other = 0; other < 7; ++other)
        CHECK(knows(world, other, 7) == 0);
    for (const auto &entry : late.known)
        CHECK(entry.familiarity >= world.settings().bonds.bond);

    const auto relations = evo::relations_of(world, late);
    CHECK_FALSE(relations.partner.has_value());
    CHECK(relations.known.size() == 6);
    CHECK(evo::bond_count(world) == 21);
    const auto everybody = evo::links_shown(world, nullptr, true);
    CHECK(everybody.size() == 27);
    CHECK(std::ranges::count(everybody, evo::LinkKind::known, &evo::Link::kind) == 6);
    const auto own = evo::links_shown(world, &late, false);
    CHECK(own.size() == 6);
    CHECK(std::ranges::count(own, evo::LinkKind::bond, &evo::Link::kind) == 0);
}

TEST_CASE("one who is away and never knew you back is no bond, so it makes room for a stranger (#638)") {
    auto world = full_crowd();
    REQUIRE(world.creatures()[7].known.size() == 6);
    world = with_creature_at(world, 7, {-12, 1});
    run(world, second);
    CHECK(knows(world, 8, 7) > 0);
    CHECK(knows(world, 7, 8) > 0);
}

TEST_CASE("the place of a friend who died goes to a stranger in the same second (#638)") {
    auto world = full_crowd();
    REQUIRE(knows(world, 0, 1) >= world.settings().bonds.bond);
    REQUIRE(knows(world, 0, 7) == 0);
    world = evo::testing::with_last_days(world, {{1, evo::Cause::aged}});
    const auto gone = world.creatures()[1].id, late = world.creatures()[7].id;
    run(world, second);
    REQUIRE(world.creatures().size() == 8);
    const auto &first = world.creatures()[0];
    CHECK(evo::familiarity_with(first.known, gone) == 0);
    CHECK(evo::familiarity_with(first.known, late) > 0);
    CHECK(first.known.size() == 6);
}

TEST_CASE("brother and sister stay kin when their parent is gone, and the parent is still named (#638)") {
    auto settings = with_bonds(2);
    settings.population_limit = 4;
    auto world = at_places(evo::World(settings, 1, idle()), {{0, 0}, {1, 0}});
    world = evo::testing::with_energy(world, 0, settings.breed_energy + 2.5f);
    run(world, second);
    REQUIRE(world.creatures().size() == 4);
    const auto parent = world.creatures()[0].id, stranger = world.creatures()[1].id;
    world = evo::testing::with_last_days(world, {{0, evo::Cause::aged}});
    run(world, 3 * second);
    REQUIRE(world.creatures().size() == 3);
    const auto &one = world.creatures()[1], &other = world.creatures()[2];
    CHECK(evo::kin(one, other));
    for (const auto *child : {&one, &other}) {
        REQUIRE(child->known.size() == 1);
        CHECK(child->known.front().id == stranger);
        CHECK(evo::relations_of(world, *child).parents ==
              std::vector<evo::Relations::Parent>{{parent, false}});
    }
}

TEST_CASE("a stored world with bonds that takes on growth and carcasses keeps who knows whom (#638)") {
    auto world = at_places(evo::World(with_bonds(3), 1, idle()), {{0, 0}, {2, 0}, {0, 2}});
    run(world, 3 * second + 7);
    auto rules = world.settings();
    rules.bonds = {};
    rules.growth.on = rules.carcasses.on = true;
    const auto taken = evo::testing::stores::restored(stored(world), rules);
    CHECK(taken.settings().bonds.on);
    CHECK(taken.settings().growth.on);
    CHECK(taken.settings().carcasses.on);
    const auto again = evo::testing::stores::restored(stored(taken), {});
    CHECK(again.settings().growth.on);
    REQUIRE(again.creatures().size() == 3);
    for (std::size_t creature = 0; creature < 3; ++creature) {
        CHECK(world.creatures()[creature].known.size() == 2);
        CHECK(taken.creatures()[creature].known == world.creatures()[creature].known);
        CHECK(again.creatures()[creature].known == world.creatures()[creature].known);
    }
}

TEST_CASE("parent and child are never each other's partner, even if a stored world says they bonded (#638)") {
    const auto world = evo::testing::family_and_friends();
    REQUIRE(world.creatures().size() == 4);
    const auto parent = std::to_string(world.creatures()[0].id),
               child = std::to_string(world.creatures()[3].id);
    REQUIRE(evo::kin(world.creatures()[0], world.creatures()[3]));
    auto text = stored(world);
    for (const auto &[knower, known] : {std::pair{parent, child}, std::pair{child, parent}})
        text = evo::testing::stores::changed(text, "\nknows " + knower + " 0 2 ",
                                             "\nknows " + knower + " 0 3 " + known + ' ' +
                                                 evo::testing::stores::hex(1) + ' ');
    const auto partnered_with_kin = [&] {
        try {
            const auto taken = evo::testing::stores::restored(text, {});
            const auto partner = evo::relations_of(taken, taken.creatures()[0]).partner;
            return partner && std::to_string(partner->id) == child;
        } catch (const std::runtime_error &) {
            return false;
        }
    };
    CHECK_FALSE(partnered_with_kin());
}

TEST_CASE("one whose six are all bonds both ways keeps them when it walks away to a stranger (#638)") {
    auto world = full_crowd();
    const auto known = world.creatures()[0].known;
    REQUIRE(known.size() == 6);
    for (std::size_t other = 1; other < 7; ++other)
        REQUIRE(evo::bonded(world.creatures()[0], world.creatures()[other], world.settings().bonds));
    world = with_creature_at(world, 0, {-12, 1});
    run(world, second);
    CHECK(knows(world, 0, 8) == 0);
    REQUIRE(world.creatures()[0].known.size() == 6);
    for (const auto &entry : known)
        CHECK(evo::familiarity_with(world.creatures()[0].known, entry.id) > 0);
}

TEST_CASE(
    "a stored world that names a parent, a child, a brother or a sister as acquaintance is refused, the "
    "dead parent too (#638)") {
    auto settings = with_bonds(2);
    settings.population_limit = 4;
    auto world = at_places(evo::World(settings, 1, idle()), {{0, 0}, {1, 0}});
    world = evo::testing::with_energy(world, 0, settings.breed_energy + 2.5f);
    run(world, second);
    REQUIRE(world.creatures().size() == 4);
    const auto orphans = [&] {
        auto shown = evo::testing::with_last_days(world, {{0, evo::Cause::aged}});
        run(shown, 1);
        REQUIRE(shown.creatures().size() == 3);
        return shown;
    }();
    const auto refused = [](const evo::World &shown, std::uint32_t knower, std::uint32_t known) {
        CAPTURE(knower);
        CAPTURE(known);
        const auto text = stored(shown), line = "\nknows " + std::to_string(knower) + " 0 1 ";
        CHECK_NOTHROW(evo::testing::stores::restored(text, {}));
        CHECK_THROWS_WITH_AS(evo::testing::stores::restored(
                                 evo::testing::stores::changed(text, line,
                                                               "\nknows " + std::to_string(knower) + " 0 2 " +
                                                                   std::to_string(known) + ' ' +
                                                                   evo::testing::stores::hex(0.5f) + ' '),
                                 {}),
                             doctest::Contains("is family"), std::runtime_error);
    };
    const auto parent = world.creatures()[0].id, one = world.creatures()[2].id,
               other = world.creatures()[3].id;
    refused(world, parent, one);
    refused(world, one, parent);
    refused(world, one, other);
    refused(orphans, one, parent);
    refused(orphans, other, one);
}
