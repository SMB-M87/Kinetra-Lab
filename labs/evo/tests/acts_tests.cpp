#include "evo/bonds.h"
#include "evo/ecology.h"
#include "evo/inspection.h"
#include "evo/observatory.h"
#include "evo/regions.h"
#include "evo/relations.h"
#include "evo/river.h"
#include "evo/senses.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::befriended;
using evo::testing::choosing;
using evo::testing::run;
using evo::testing::steady;
using evo::testing::stored;
using evo::testing::with_creature_at;
using evo::testing::with_energy;
using evo::testing::stores::changed;
using evo::testing::stores::hex;
using evo::testing::stores::restored;
using kinetra::Vec2;

constexpr int second = 60;
constexpr evo::BondActs near_only{true, false, false}, share_only{false, true, false},
    call_only{false, false, true}, every_act{true, true, true};

struct Place {
    Vec2 at;
    float energy{3};
    evo::Founder founder{steady(0, 0), 0};
};

evo::WorldSettings doing(const evo::BondActs &acts, int grazers) {
    auto settings = choosing(grazers, grazers);
    settings.rest_cost = 0;
    settings.bonds.acts = acts;
    return settings;
}

evo::World placed(const evo::WorldSettings &settings, const std::vector<Place> &places,
                  const std::vector<evo::testing::Friends> &pairs) {
    std::vector<evo::Founder> founders;
    for (const auto &place : places)
        founders.push_back(place.founder);
    evo::World world(settings, 1, founders);
    world =
        evo::testing::with_creature_words(world, [&](std::size_t creature, std::vector<std::string> &words) {
            words[15] = hex(places[creature].at.x);
            words[16] = hex(places[creature].at.y);
            words[21] = hex(places[creature].energy);
        });
    return pairs.empty() ? world : befriended(world, pairs);
}

evo::Founder shouting() {
    return evo::testing::calling(1e9f);
}

evo::Founder that_is(evo::Handicap handicap) {
    auto founder = evo::Founder{steady(0, 0), 0};
    founder.handicap = handicap;
    return founder;
}

evo::Founder of_size(float size) {
    auto founder = evo::Founder{steady(0, 0), 0};
    founder.body.size = size;
    return founder;
}

std::vector<float> energies_after_a_second(evo::World world) {
    run(world, second);
    std::vector<float> energies;
    for (const auto &creature : world.creatures())
        energies.push_back(creature.energy);
    return energies;
}

bool same(const std::vector<float> &found, const std::vector<float> &wanted) {
    return std::ranges::equal(found, wanted,
                              [](float one, float other) { return std::abs(one - other) < 1e-4f; });
}

std::optional<Vec2> goal_from(const evo::World &world, std::size_t creature) {
    return world.goal_of(world.creatures()[creature]);
}

struct Written final : evo::ObservationSink {
    void open(std::string_view file) override { lines[std::string(file)]; }
    void line(std::string_view file, std::string_view text) override {
        lines[std::string(file)].emplace_back(text);
    }
    void flush() override {}
    void close() override {}
    std::map<std::string, std::vector<std::string>> lines;
};
}

TEST_CASE("the acts are named one by one or all at once, and no other way (#638)") {
    CHECK(evo::acts_named("near") == near_only);
    CHECK(evo::acts_named("share") == share_only);
    CHECK(evo::acts_named("call") == call_only);
    CHECK(evo::acts_named("call,near") == evo::BondActs{true, false, true});
    CHECK(evo::acts_named("all") == every_act);
    CHECK(evo::acts_name(every_act) == "near,share,call");
    CHECK(evo::acts_name({}).empty());
    for (const auto *wrong :
         {"", ",", "near,", ",near", "near,near", "all,near", "near share", "Near", "sleep"})
        CHECK_FALSE_MESSAGE(evo::acts_named(wrong).has_value(), wrong);

    auto settings = doing(near_only, 2);
    settings.bonds.on = settings.bonds.two_parents = false;
    CHECK_THROWS_AS((evo::World{settings, 1, std::vector<evo::Founder>{{steady(0, 0), 0}}}),
                    std::invalid_argument);
}

TEST_CASE("a fed grazer goes to its partner that is out of reach and within hearing, and to nobody else "
          "(#638)") {
    const auto goes = [](const evo::BondActs &acts, float away, float energy, float familiarity) {
        const auto world = placed(doing(acts, 2), {{{0, 0}, energy}, {{away, 0}, 3}}, {{1, 2, familiarity}});
        const auto goal = goal_from(world, 0);
        CHECK((!goal || *goal == world.creatures()[1].position));
        CHECK((evo::goal_words(world, world.creatures()[0]) == "To its partner") == goal.has_value());
        CHECK(world.attractor_of(world.creatures()[0]) == goal);
        return goal.has_value();
    };
    CHECK(goes(near_only, 5, 4.1f, 0.5f));
    CHECK(goes(near_only, 3.01f, 4.1f, 0.5f));
    CHECK_FALSE(goes(near_only, 3, 4.1f, 0.5f));
    CHECK(goes(near_only, 11.9f, 4.1f, 0.5f));
    CHECK_FALSE(goes(near_only, 5, 3.9f, 0.5f));
    CHECK_FALSE(goes(near_only, 5, 4.1f, 0.49f));
    CHECK_FALSE(goes({false, true, true}, 5, 4.1f, 0.5f));
    CHECK_FALSE(goes({}, 5, 4.1f, 0.5f));

    auto wide = doing(near_only, 2);
    wide.half_extents = {32, 20};
    const auto knows_the_way = [&](float away, evo::Handicap handicap) {
        const auto world = placed(wide, {{{0, 0}, 4.1f, that_is(handicap)}, {{away, 0}, 3}}, {{1, 2}});
        return goal_from(world, 0).has_value();
    };
    CHECK(knows_the_way(12.9f, evo::Handicap::none));
    CHECK_FALSE(knows_the_way(13.1f, evo::Handicap::none));
    CHECK(knows_the_way(12.9f, evo::Handicap::mute));
    CHECK(knows_the_way(6.9f, evo::Handicap::deaf));
    CHECK_FALSE(knows_the_way(7.1f, evo::Handicap::deaf));
}

TEST_CASE("a fed grazer with a brain that follows its goal comes within reach of its partner and then looks "
          "for food again (#638)") {
    auto follower = evo::Founder{evo::testing::chaser(), 0};
    auto world = placed(doing(near_only, 2), {{{-5, 0}, 4.9f, follower}, {{4, 0}, 3}}, {{1, 2}});
    const auto apart = [&] {
        return kinetra::distance(world.creatures()[0].position, world.creatures()[1].position);
    };
    int ticks = 0;
    for (; ticks < 6 * second && apart() > 3; ++ticks)
        world.tick();
    CHECK(apart() <= 3);
    CHECK_FALSE(goal_from(world, 0).has_value());
    CHECK(world.creatures()[1].position == Vec2{4, 0});
}

TEST_CASE("food, work and a wall come before the way to a partner (#638)") {
    auto fertile = doing(near_only, 2);
    fertile.food_at_start = 40;
    const auto hungry = placed(fertile, {{{0, 0}, 3.9f}, {{5, 0}, 3}}, {{1, 2}});
    REQUIRE(goal_from(hungry, 0).has_value());
    CHECK(evo::goal_words(hungry, hungry.creatures()[0]) == "To food");
    const auto fed = with_energy(hungry, 0, 4.1f);
    CHECK(evo::goal_words(fed, fed.creatures()[0]) == "To its partner");

    auto working = doing(near_only, 2);
    working.settling = true;
    working.material_per_second = 8;
    auto world = placed(working, {{{0, 0}, 4.9f}, {{5, 0}, 3}}, {{1, 2}});
    REQUIRE(evo::goal_words(world, world.creatures()[0]) == "To its partner");
    for (int tick = 0; tick < 20 * second && goal_from(world, 0) == world.creatures()[1].position; ++tick)
        world.tick();
    CHECK(evo::goal_words(world, world.creatures()[0]).starts_with("To loose "));

    auto walled = doing(near_only, 2);
    walled.habitat = evo::Habitat::regions;
    constexpr Vec2 left{-58, 110}, right{-53, 110}, beside{-53, 105};
    REQUIRE(evo::region_wall_between(left, right));
    CHECK_FALSE(goal_from(placed(walled, {{left, 4.1f}, {right, 3}}, {{1, 2}}), 0).has_value());
    CHECK(goal_from(placed(walled, {{beside, 4.1f}, {right, 3}}, {{1, 2}}), 0) == right);
}

TEST_CASE(
    "a partner behind a maze wall, across water or behind the gate of the rift is not walked to, and one "
    "past the wall's end or over a ford is (#638)") {
    const auto walks = [](evo::Habitat habitat, Vec2 from, Vec2 to) {
        auto settings = doing(near_only, 2);
        settings.habitat = habitat;
        settings.half_extents = {32, 20};
        const auto world = placed(settings, {{from, 4.1f}, {to, 3}}, {{1, 2}});
        const auto goal = goal_from(world, 0);
        CHECK((!goal || *goal == to));
        return goal.has_value();
    };
    CHECK_FALSE(walks(evo::Habitat::maze, {4, 0}, {10, 0}));
    CHECK(walks(evo::Habitat::maze, {4, 9}, {10, 9}));
    CHECK(walks(evo::Habitat::meadow, {4, 0}, {10, 0}));

    evo::WorldSettings wide;
    wide.half_extents = {32, 20};
    for (const auto &[habitat, river] : {std::pair{evo::Habitat::river, evo::river_of(wide)},
                                         std::pair{evo::Habitat::regions, evo::region_river()}}) {
        CAPTURE(evo::habitat_name(habitat));
        constexpr Vec2 bank{3.5f, 0};
        for (const auto ford : evo::fords) {
            const auto center = river.ford_center(ford);
            CHECK(walks(habitat, center - bank, center + bank));
            CHECK(walks(habitat, center + bank, center - bank));
        }
        const Vec2 water{river.ford_center(evo::Ford::narrow).x, 0};
        CHECK_FALSE(walks(habitat, water - bank, water + bank));
        CHECK_FALSE(walks(habitat, water + bank, water - bank));
        CHECK(walks(habitat, water - bank, water - bank - Vec2{0, 5}));
    }

    const auto gate = evo::region_rift_gate().center();
    CHECK_FALSE(walks(evo::Habitat::regions, gate + Vec2{4, 0}, gate - Vec2{4, 0}));
    CHECK(walks(evo::Habitat::regions, gate + Vec2{4, 0}, gate + Vec2{4, 6}));
}

TEST_CASE(
    "of friends who are as close the nearer one is the partner, whoever came first, and a stronger bond "
    "goes before both (#638)") {
    const auto partner = [](float second_at, float third_at, float third_knows) {
        const auto world =
            placed(doing(near_only, 3), {{{0, 0}, 4.1f}, {{second_at, 0}, 3}, {{third_at, 0}, 3}},
                   {{1, 2, 0.8f}, {1, 3, third_knows}});
        const auto *chosen = evo::partner_of(world, world.creatures()[0]);
        REQUIRE(chosen != nullptr);
        CHECK(evo::relations_of(world, world.creatures()[0]).partner->id == chosen->id);
        CHECK(goal_from(world, 0) == chosen->position);
        return chosen->id;
    };
    CHECK(partner(5, -6, 0.8f) == 2);
    CHECK(partner(6, -5, 0.8f) == 3);
    CHECK(partner(5, -5, 0.8f) == 2);
    CHECK(partner(5, -9, 0.81f) == 3);
}

TEST_CASE(
    "a grazer gives a hungry one it is close to one meal a second at most and keeps what a newborn gets "
    "(#638)") {
    const auto after = [](const evo::BondActs &acts, float giver, float hungry, float away,
                          float familiarity) {
        return energies_after_a_second(
            placed(doing(acts, 2), {{{0, 0}, giver}, {{away, 0}, hungry}}, {{1, 2, familiarity}}));
    };
    CHECK(same(after(share_only, 4, 0.9f, 2.5f, 0.8f), {3, 1.9f}));
    CHECK(same(after(share_only, 4, 1.01f, 2.5f, 0.8f), {4, 1.01f}));
    CHECK(same(after(share_only, 2.3f, 0.5f, 2.5f, 0.8f), {2, 0.8f}));
    CHECK(same(after(share_only, 1.9f, 0.5f, 2.5f, 0.8f), {1.9f, 0.5f}));
    CHECK(same(after(share_only, 4, 0.9f, 3.1f, 0.8f), {4, 0.9f}));
    CHECK(same(after(share_only, 4, 0.9f, 2.5f, 0.3f), {4, 0.9f}));
    CHECK(same(after({true, false, true}, 4, 0.9f, 2.5f, 0.8f), {4, 0.9f}));
    CHECK(same(after(share_only, 0.9f, 4, 2.5f, 0.8f), {1.9f, 3}));

    const auto askew =
        energies_after_a_second(placed(doing(share_only, 2), {{{0, 0}, 4}, {{2.5f, 2.5f}, 0.9f}}, {{1, 2}}));
    CHECK(same(askew, {4, 0.9f}));

    auto world = placed(doing(share_only, 2), {{{0, 0}, 4.5f}, {{2, 0}, 0.1f}}, {{1, 2}});
    run(world, second);
    CHECK(world.creatures()[0].energy == doctest::Approx(3.5f));
    CHECK(world.tally().to_friends.count == 1);
    CHECK(world.tally().to_friends.energy == doctest::Approx(1));
    run(world, second);
    CHECK(world.tally().to_friends.count == 1);
    CHECK(world.tally().to_kin == evo::Gifts{});
}

TEST_CASE("what a grazer keeps and when it is hungry go by its own body (#638)") {
    const auto after = [](const Place &giver, const Place &hungry) {
        return energies_after_a_second(placed(doing(share_only, 2), {giver, hungry}, {{1, 2}}));
    };
    CHECK(same(after({{0, 0}, 5, of_size(1.5f)}, {{2, 0}, 0.9f}), {4.5f, 1.4f}));
    CHECK(same(after({{0, 0}, 4}, {{2, 0}, 2.2f, of_size(1.5f)}), {3, 3.2f}));
    CHECK(same(after({{0, 0}, 4}, {{2, 0}, 2.3f, of_size(1.5f)}), {4, 2.3f}));
    const float small = 0.36f * 2;
    CHECK(same(after({{0, 0}, 4}, {{2, 0}, 0.3f, of_size(0.6f)}), {4 - (small - 0.3f), small}));
}

TEST_CASE("the hungriest is given to, and several givers share what it lacks alike, whoever came first "
          "(#638)") {
    for (const bool turned : {false, true}) {
        CAPTURE(turned);
        const float one = turned ? 0.8f : 0.4f, other = turned ? 0.4f : 0.8f;
        const auto two_hungry = energies_after_a_second(
            placed(doing(share_only, 3), {{{-2, 0}, one}, {{0, 0}, 4}, {{2, 0}, other}}, {{1, 2}, {2, 3}}));
        CHECK(same(two_hungry, turned ? std::vector{0.8f, 3.f, 1.4f} : std::vector{1.4f, 3.f, 0.8f}));

        const float near = turned ? 2.f : 1.f, far = turned ? 1.f : 2.f;
        const auto as_hungry = energies_after_a_second(placed(
            doing(share_only, 3), {{{-near, 0}, 0.5f}, {{0, 0}, 4}, {{far, 0}, 0.5f}}, {{1, 2}, {2, 3}}));
        CHECK(same(as_hungry, turned ? std::vector{0.5f, 3.f, 1.5f} : std::vector{1.5f, 3.f, 0.5f}));

        const std::size_t place = turned ? 2 : 0;
        std::vector<Place> row{{{-2, 0}, 4}, {{0, 0}, 4}, {{2, 0}, 4}};
        row[place].energy = 0.5f;
        const auto two_givers = energies_after_a_second(
            placed(doing(share_only, 3), {row[0], row[1], row[2]}, {{1, 2}, {2, 3}, {1, 3}}));
        CHECK(two_givers[place] == doctest::Approx(1.5f));
    }
    const auto two_givers = energies_after_a_second(
        placed(doing(share_only, 3), {{{-2, 0}, 4}, {{0, 0}, 0.5f}, {{2, 0}, 5}}, {{1, 2}, {2, 3}}));
    CHECK(same(two_givers, {3.25f, 2, 4.25f}));
}

TEST_CASE(
    "kin are given to without a bond, across tribes and hands of newcomers friends are too, and hunters "
    "give nothing (#638)") {
    auto settings = doing(share_only, 1);
    settings.population_limit = 2;
    settings.bonds.two_parents = false;
    evo::World world(settings, 1, std::vector<evo::Founder>{{steady(0, 0), 0}});
    world = with_energy(world, 0, 4.1f);
    world.tick();
    REQUIRE(world.creatures().size() == 2);
    REQUIRE(world.creatures()[1].parent == world.creatures()[0].id);
    for (const std::size_t hungry : {0u, 1u}) {
        CAPTURE(hungry);
        auto family = with_energy(with_energy(world, hungry, 0.5f), 1 - hungry, 3);
        run(family, second);
        CHECK(family.creatures()[hungry].energy == doctest::Approx(1.5f));
        CHECK(family.creatures()[1 - hungry].energy == doctest::Approx(2));
        CHECK(family.tally().to_kin.count == 1);
        CHECK(family.tally().to_kin.energy == doctest::Approx(1));
        CHECK(family.tally().to_friends == evo::Gifts{});
    }

    settings.growth = {.on = true, .youth = 1, .smallest = 0.2f, .slowest = 1};
    const auto young = with_energy(with_energy(restored(stored(world), settings), 1, 0.5f), 0, 4);
    const float most = evo::most_energy(young.creatures()[1], settings);
    REQUIRE(most < 1.1f);
    const auto filled = energies_after_a_second(young);
    CHECK(filled[1] >= most);
    CHECK(filled[1] < most + 0.1f);
    CHECK(filled[0] == doctest::Approx(4.5f - filled[1]));

    const evo::Founder resident{steady(0, 0), 0}, newcomer{steady(0, 0), evo::first_newcomer_tribe};
    for (const bool resident_gives : {true, false}) {
        const auto across = energies_after_a_second(placed(doing(share_only, 2),
                                                           {{{0, 0}, resident_gives ? 4.f : 0.5f, resident},
                                                            {{2, 0}, resident_gives ? 0.5f : 4.f, newcomer}},
                                                           {{1, 2}}));
        CHECK(same(across, resident_gives ? std::vector{3.f, 1.5f} : std::vector{1.5f, 3.f}));
    }

    auto wild = doing(share_only, 0);
    wild.hunters = 1;
    wild.population_limit = 2;
    evo::World pack(wild, 1, std::vector<evo::Founder>{{steady(0, 0), 0, evo::Role::hunter}});
    pack = with_energy(pack, 0, 4.1f);
    pack.tick();
    REQUIRE(pack.creatures().size() == 2);
    pack = with_energy(with_energy(pack, 0, 0.5f), 1, 3);
    CHECK(same(energies_after_a_second(pack), {0.5f, 3}));
}

TEST_CASE("one that has a bond out of reach calls at full loudness at the usual cost, and no other does "
          "(#638)") {
    const auto calls = [](const evo::BondActs &acts, float away, float familiarity, evo::Handicap handicap) {
        auto settings = doing(acts, 2);
        settings.half_extents = {32, 20};
        settings.call_cost = 0.6f;
        auto world =
            placed(settings, {{{0, 0}, 3, that_is(handicap)}, {{away, 0}, 3}}, {{1, 2, familiarity}});
        run(world, second);
        const auto &creature = world.creatures()[0];
        CHECK(creature.energy == doctest::Approx(creature.action.call > 0 ? 2.4f : 3));
        return creature.action.call;
    };
    CHECK(calls(call_only, 8, 0.6f, evo::Handicap::none) == 1);
    CHECK(calls(call_only, 12.9f, 0.6f, evo::Handicap::none) == 1);
    CHECK(calls(call_only, 8, 0.6f, evo::Handicap::deaf) == 1);
    CHECK(calls(call_only, 3, 0.6f, evo::Handicap::none) == 0);
    CHECK(calls(call_only, 13.1f, 0.6f, evo::Handicap::none) == 0);
    CHECK(calls(call_only, 8, 0.4f, evo::Handicap::none) == 0);
    CHECK(calls(call_only, 8, 0.6f, evo::Handicap::mute) == 0);
    CHECK(calls({true, true, false}, 8, 0.6f, evo::Handicap::none) == 0);
}

TEST_CASE("one calls where the other can hear it, and goes where it can hear the other itself (#638)") {
    auto settings = doing(every_act, 2);
    settings.half_extents = {32, 20};
    auto world = placed(settings, {{{0, 0}, 4.1f}, {{15, 0}, 9.9f, of_size(1.5f)}}, {{1, 2}});
    CHECK_FALSE(goal_from(world, 0).has_value());
    CHECK(goal_from(world, 1) == Vec2{0, 0});
    run(world, 12);
    CHECK(world.creatures()[0].action.call == 1);
    CHECK(world.creatures()[1].action.call == 0);
    CHECK(world.creatures()[1].heard_from == 1u);
    CHECK_FALSE(world.creatures()[0].heard_from.has_value());
}

TEST_CASE("the call of a friend or of kin is heard before a stranger's, however loud and near that is "
          "(#638)") {
    const auto heard = [](const evo::BondActs &acts, evo::Handicap handicap) {
        auto world = placed(
            doing(acts, 3),
            {{{0, 0}, 3, that_is(handicap)}, {{1.5f, 0}, 3, shouting()}, {{-9, 0}, 3, shouting()}}, {{1, 3}});
        run(world, 12);
        const auto &listener = world.creatures()[0];
        std::optional<std::uint32_t> now;
        const auto felt = world.senses_of(listener, &now);
        CHECK(now == listener.heard_from);
        if (now)
            CHECK(felt[evo::senses::heard_loud] ==
                  (*now == 2 ? doctest::Approx(1 - 0.5f / 12) : doctest::Approx(1 - 8.f / 12)));
        return listener.heard_from;
    };
    CHECK(heard(call_only, evo::Handicap::none) == 3u);
    CHECK(heard({true, true, false}, evo::Handicap::none) == 2u);
    CHECK_FALSE(heard(call_only, evo::Handicap::deaf).has_value());

    auto settings = doing(call_only, 2);
    settings.population_limit = 3;
    settings.bonds.two_parents = false;
    auto family = placed(settings, {{{0, 0}, 4.1f, shouting()}, {{8, 0}, 3, shouting()}}, {});
    family.tick();
    REQUIRE(family.creatures().size() == 3);
    REQUIRE(family.creatures()[2].parent == 1);
    family = with_creature_at(with_creature_at(family, 1, {1.5f, 0}), 2, {-9, 0});
    run(family, 12);
    CHECK(family.creatures()[0].heard_from == 3u);
    CHECK(family.creatures()[2].heard_from == 1u);
    CHECK(family.creatures()[1].heard_from == 1u);
}

TEST_CASE("of several close ones the loudest is heard, and a silent close one hides no stranger (#638)") {
    const evo::Sensor sensor;
    const auto heard = [&](std::vector<evo::Neighbor> neighbors) {
        std::optional<std::uint32_t> from;
        evo::sense(sensor, neighbors, {}, {}, &from);
        std::ranges::reverse(neighbors);
        std::optional<std::uint32_t> turned;
        evo::sense(sensor, neighbors, {}, {}, &turned);
        CHECK(turned == from);
        return from;
    };
    const auto caller = [](float at, float call, std::uint32_t id, bool close) {
        evo::Neighbor neighbor{{at, 0}, 0.5f, false, call, id};
        neighbor.close = close;
        return neighbor;
    };
    CHECK(heard({caller(2, 1, 1, false), caller(6, 0.5f, 2, true), caller(-9, 0.5f, 3, true)}) == 2u);
    CHECK(heard({caller(2, 1, 1, false), caller(6, 0, 2, true)}) == 1u);
    CHECK(heard({caller(2, 1, 1, false), caller(14, 1, 2, true)}) == 1u);
}

namespace {
double check_books(const evo::World &world, double started = 0) {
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
    const double bound = 1e-9 * std::max(1.0, kept.body_flowed);
    if (started != 0)
        CHECK(std::abs(counted.body_residual() - started) <= bound);
    return counted.body_residual();
}

evo::WorldSettings busy(const evo::BondActs &acts, bool two_parents) {
    auto settings = bare(30, 1);
    settings.ecology = evo::Ecology::flow;
    settings.flow.birth_grains = 0;
    settings.breed_energy = 2.5f;
    settings.birth_energy = 1.25f;
    settings.lifespan = 20;
    settings.population_limit = 36;
    settings.rest_cost = 0.1f;
    settings.bonds.on = true;
    settings.bonds.two_parents = two_parents;
    settings.bonds.closeness = 0.5f;
    settings.bonds.acts = acts;
    return settings;
}

struct Lived {
    std::size_t walks{}, calls{};
    evo::Gifts to_kin{}, to_friends{};
};

Lived life(const evo::BondActs &acts, bool two_parents, evo::Handicap handicap, int seconds) {
    auto founder = evo::Founder{evo::testing::chaser(), 0};
    founder.handicap = handicap;
    const auto settings = busy(acts, two_parents);
    evo::World world(settings, 3,
                     std::vector<evo::Founder>{founder,
                                               {evo::testing::chaser(), 1},
                                               {evo::testing::chaser(), 2, evo::Role::hunter}});
    std::string kin_at;
    world =
        evo::testing::with_creature_words(world, [&](std::size_t creature, std::vector<std::string> &words) {
            words[21] = hex(creature % 3 == 0 ? 0.6f : creature % 3 == 1 ? 2.4f : 4.5f);
            if (creature % 5 == 3)
                kin_at = words[15] + ' ' + words[16];
            if (creature % 5 != 4 || creature >= 30)
                return;
            words[2] = std::to_string(creature);
            words[3] = "1";
            words[15] = kin_at.substr(0, 8);
            words[16] = kin_at.substr(9);
        });
    std::vector<evo::testing::Friends> pairs;
    for (std::uint32_t one = 1; one <= 15; ++one)
        pairs.push_back({one, one + 15});
    world = befriended(world, pairs);
    const double given = check_books(world);
    REQUIRE(given != 0);
    Lived lived;
    for (int part = 0; part < 2 * seconds; ++part) {
        run(world, second / 2 - 1);
        check_books(world, given);
        const auto text = stored(world);
        auto rules = settings;
        rules.bonds = {};
        auto taken = restored(text, rules);
        CHECK(stored(taken) == text);
        CHECK(taken.settings().bonds.acts == acts);
        for (const auto &creature : world.creatures()) {
            lived.walks += evo::goal_words(world, creature).starts_with("To its partner") ? 1u : 0u;
            lived.calls += creature.action.call == 1 ? 1u : 0u;
            if (creature.handicap == evo::Handicap::mute)
                CHECK(creature.action.call == 0);
            if (creature.handicap == evo::Handicap::deaf)
                CHECK_FALSE(creature.heard_from.has_value());
        }
        world.tick();
        taken.tick();
        CHECK(stored(taken) == stored(world));
    }
    lived.to_kin = world.tally().to_kin;
    lived.to_friends = world.tally().to_friends;
    return lived;
}
}

TEST_CASE("staying near keeps the books of plants closed and is stored in the middle of a walk (#638)") {
    const auto lived = life(near_only, true, evo::Handicap::none, 2);
    CHECK(lived.walks > 0);
    CHECK(lived.calls == 0);
    CHECK(lived.to_kin.count + lived.to_friends.count == 0);
}

TEST_CASE("sharing keeps the books of plants closed and is stored between two rounds of gifts (#638)") {
    const auto lived = life(share_only, true, evo::Handicap::none, 2);
    CHECK(lived.walks == 0);
    CHECK(lived.to_kin.count + lived.to_friends.count > 0);
}

TEST_CASE("calling friends keeps the books of plants closed and is stored in the middle of a call (#638)") {
    const auto lived = life(call_only, true, evo::Handicap::none, 2);
    CHECK(lived.walks == 0);
    CHECK(lived.calls > 0);
    CHECK(lived.to_kin.count + lived.to_friends.count == 0);
}

TEST_CASE("all acts together keep the books closed with one parent, where a line is mute (#638)") {
    const auto lived = life(every_act, false, evo::Handicap::mute, 2);
    CHECK(lived.walks > 0);
    CHECK(lived.calls > 0);
    CHECK(lived.to_kin.count > 0);
    CHECK(lived.to_friends.count > 0);
}

TEST_CASE("all acts together keep the books closed with one parent, where a line is deaf (#638)") {
    const auto lived = life(every_act, false, evo::Handicap::deaf, 2);
    CHECK(lived.walks > 0);
    CHECK(lived.calls > 0);
    CHECK(lived.to_kin.count > 0);
    CHECK(lived.to_friends.count > 0);
}

TEST_CASE(
    "a world stored without acts takes them, one with acts keeps its own, and a line of them that cannot "
    "be is refused (#638)") {
    auto settings = doing({}, 2);
    const auto plain = stored(placed(settings, {{{0, 0}, 4}, {{2, 0}, 0.5f}}, {{1, 2}}));
    CHECK(plain.find("acts") == std::string::npos);
    CHECK(plain.find("gifts") == std::string::npos);
    settings.bonds.acts = {false, true, true};
    auto world = restored(plain, settings);
    CHECK(world.settings().bonds.acts == settings.bonds.acts);
    run(world, second);
    const auto text = stored(world);
    settings.bonds.acts = near_only;
    CHECK(restored(text, settings).settings().bonds.acts == evo::BondActs{false, true, true});
    CHECK(stored(restored(text, {})) == text);
    CHECK(restored(text, {}).tally().to_friends.count == 1);

    REQUIRE(text.find(" acts share,call\n") != std::string::npos);
    for (const auto *acts : {" acts call,share\n", " acts all\n", " acts\n", " acts share,call near\n",
                             " acts sleep\n", " deeds share,call\n"})
        CHECK_THROWS_AS(restored(changed(text, " acts share,call\n", acts), {}), std::runtime_error);

    const std::string none = "0 0000000000000000", one = "1 3ff0000000000000";
    const std::string gifts = "\ngifts " + none + ' ' + one + '\n';
    REQUIRE(text.find(gifts) != std::string::npos);
    CHECK_NOTHROW(restored(changed(text, gifts, "\ngifts " + one + ' ' + one + '\n'), {}));
    for (const auto &wrong : std::vector<std::string>{
             "\n", "\ngifts " + none + '\n', "\ngifts " + none + " 0 3ff0000000000000\n",
             "\ngifts " + none + " 1 0000000000000000\n", "\ngifts " + none + " 1 bff0000000000000\n",
             "\ngifts " + none + " 0 bff0000000000000\n", "\ngifts " + none + " 1 7ff0000000000000\n",
             "\ngifts " + none + " 1 7ff8000000000000\n"})
        CHECK_THROWS_AS(restored(changed(text, gifts, wrong), {}), std::runtime_error);
}

TEST_CASE(
    "the observatory writes the acts and the gifts to kin and to friends apart, each since the last look "
    "(#638)") {
    for (const bool shares : {true, false}) {
        CAPTURE(shares);
        auto settings = doing(shares ? evo::BondActs{true, true, false} : near_only, 2);
        auto world = placed(settings, {{{0, 0}, 4}, {{2, 0}, 0.5f}}, {{1, 2}});
        Written sink;
        constexpr std::array<std::string_view, 1> tribes{"meadow"};
        evo::Observatory observatory(sink, world, tribes);
        for (int tick = 0; tick < 61 * second; ++tick) {
            world.tick();
            observatory.observe(world);
        }
        observatory.close(world);
        CHECK(sink.lines["run.json"].front().find(shares ? "\"acts\":\"near,share\"" : "\"acts\":\"near\"") !=
              std::string::npos);
        CHECK(sink.lines.contains("gifts.jsonl") == shares);
        if (!shares)
            continue;
        const auto &gifts = sink.lines["gifts.jsonl"];
        REQUIRE(gifts.size() == 2);
        CHECK(gifts.front().ends_with(
            "\"to_kin\":0,\"energy_to_kin\":0,\"to_friends\":1,\"energy_to_friends\":1}"));
        CHECK(gifts.back().ends_with(
            "\"to_kin\":0,\"energy_to_kin\":0,\"to_friends\":0,\"energy_to_friends\":0}"));
    }
}

namespace {
std::vector<Place> crowd() {
    constexpr std::array<float, 7> energies{0.8f, 3.7f, 1.6f, 0.85f, 2.3f, 3.1f, 0.55f};
    std::vector<Place> places;
    for (int row = 0; row < 5; ++row)
        for (int column = 0; column < 7; ++column) {
            const int place = row * 7 + column;
            const float jitter = 0.01f * static_cast<float>(place * 11 % 29);
            places.push_back({{-5 + 1.5f * static_cast<float>(column) + jitter,
                               -4 + 1.5f * static_cast<float>(row) - jitter * 0.7f},
                              energies[static_cast<std::size_t>(place * 3 + row) % energies.size()] +
                                  0.003f * static_cast<float>(place)});
        }
    return places;
}

evo::World brothers(const evo::BondActs &acts, const std::array<Place, 3> &places) {
    auto world = placed(doing(acts, 3), {places[0], places[1], places[2]}, {});
    return evo::testing::with_creature_words(world,
                                             [](std::size_t creature, std::vector<std::string> &words) {
                                                 if (creature == 0)
                                                     return;
                                                 words[2] = "1";
                                                 words[3] = "1";
                                             });
}
}

TEST_CASE("what a crowd gives does not depend on who came first, loses nothing, and leaves no giver hungry "
          "and nobody beyond a newborn's start (#638)") {
    const auto places = crowd();
    const auto many = static_cast<std::uint32_t>(places.size());
    std::vector<evo::testing::Friends> pairs;
    for (std::uint32_t one = 1; one <= many; ++one)
        for (const std::uint32_t further : {1u, 7u, 8u})
            if (one + further <= many)
                pairs.push_back({one, one + further});
    auto turned_places = places;
    std::ranges::reverse(turned_places);
    auto turned_pairs = pairs;
    for (auto &[one, other, familiarity] : turned_pairs) {
        one = many + 1 - one;
        other = many + 1 - other;
    }
    auto world = placed(doing(share_only, static_cast<int>(many)), places, pairs);
    run(world, second);
    auto turned = energies_after_a_second(
        placed(doing(share_only, static_cast<int>(many)), turned_places, turned_pairs));
    std::ranges::reverse(turned);

    std::uint64_t givers = 0;
    std::size_t helped = 0;
    double given = 0, taken = 0;
    REQUIRE(world.creatures().size() == places.size());
    for (std::size_t creature = 0; creature < places.size(); ++creature) {
        CAPTURE(creature);
        const float before = places[creature].energy, after = world.creatures()[creature].energy;
        CHECK(after == doctest::Approx(turned[creature]).epsilon(1e-5));
        if (before < 1) {
            CHECK(after >= before);
            CHECK(after <= 2 + 1e-5f);
            helped += after > before ? 1u : 0u;
            taken += after - before;
        } else {
            CHECK(after <= before);
            CHECK(after >= std::min(before, 2.f) - 1e-5f);
            CHECK(before - after <= 1 + 1e-5f);
            givers += after < before ? 1u : 0u;
            given += before - after;
        }
    }
    CHECK(helped > 3);
    CHECK(givers > helped);
    CHECK(given == doctest::Approx(taken).epsilon(1e-5));
    CHECK(world.tally().to_friends.count == givers);
    CHECK(world.tally().to_friends.energy == doctest::Approx(taken).epsilon(1e-5));
    CHECK(world.tally().to_kin == evo::Gifts{});
}

TEST_CASE("one with half a newborn's energy is not hungry, one a hair below is, exactly at reach is within "
          "it, and of two that are alike the lowest id is given to (#638)") {
    const auto after = [](float hungry, float away) {
        return energies_after_a_second(
            placed(doing(share_only, 2), {{{0, 0}, 3.5f}, {{away, 0}, hungry}}, {{1, 2}}));
    };
    const float below = std::nextafter(1.f, 0.f);
    CHECK(after(1, 2) == std::vector{3.5f, 1.f});
    CHECK(same(after(below, 2), {2.5f, 2}));
    CHECK(same(after(0.5f, 3), {2.5f, 1.5f}));
    CHECK(after(0.5f, std::nextafter(3.f, 4.f)) == std::vector{3.5f, 0.5f});
    CHECK(
        same(energies_after_a_second(placed(
                 doing(share_only, 3), {{{2, 0}, 0.5f}, {{-2, 0}, 0.5f}, {{0, 0}, 3.5f}}, {{1, 3}, {2, 3}})),
             {1.5f, 0.5f, 2.5f}));
}

TEST_CASE("a gift is no meal: those who were fed do not know each other better for it and have eaten "
          "nothing (#638)") {
    const auto known = [](const evo::BondActs &acts) {
        auto settings = doing(acts, 4);
        settings.bonds.meal = 0.2f;
        auto world =
            placed(settings, {{{-2, 0}, 3.5f}, {{-1, 1.5f}, 0.3f}, {{1, 1.5f}, 0.3f}, {{2, 0}, 3.5f}},
                   {{1, 2}, {3, 4}});
        run(world, second);
        CHECK(world.tally().to_friends.count == (acts.shares ? 2u : 0u));
        for (const auto &creature : world.creatures()) {
            CHECK_FALSE(creature.ate);
            CHECK(creature.eaten == 0);
        }
        CHECK(world.tally().eaten == 0);
        run(world, second);
        return evo::mutual_familiarity(world.creatures()[1], world.creatures()[2]);
    };
    const float strangers = known({});
    REQUIRE(strangers > 0);
    CHECK(known(share_only) == strangers);
}

TEST_CASE("a second parent and a brother give as kin (#638)") {
    auto settings = evo::testing::couple_with_a_child().settings();
    settings.bonds.acts = share_only;
    const auto family = restored(stored(evo::testing::couple_with_a_child()), settings);
    const auto &child = family.creatures()[2];
    REQUIRE(child.second_parent.has_value());
    REQUIRE(child.parent != *child.second_parent);
    for (const std::size_t giver : {0u, 1u}) {
        CAPTURE(giver);
        auto world = with_energy(with_energy(with_energy(family, 2, 0.5f), giver, 3.5f), 1 - giver, 1.5f);
        const float before = world.creatures()[giver].energy;
        run(world, second);
        CHECK(world.tally().to_kin.count == 1);
        CHECK(world.tally().to_friends == evo::Gifts{});
        CHECK(world.creatures()[giver].energy < before - 0.9f);
        CHECK(world.creatures()[2].energy > 1.4f);
    }

    auto world = brothers(share_only, {{{{9, 9}, 3.5f}, {{0, 0}, 3.5f}, {{2, 0}, 0.5f}}});
    run(world, second);
    CHECK(same({world.creatures()[1].energy, world.creatures()[2].energy}, {2.5f, 1.5f}));
    CHECK(world.tally().to_kin.count == 1);
    CHECK(world.tally().to_friends == evo::Gifts{});
}

TEST_CASE("kin alone make nobody call or walk, and one calls to any friend out of reach while it stays with "
          "its partner (#638)") {
    const evo::BondActs near_and_call{true, false, true};
    auto family = brothers(near_and_call, {{{{0, 0}, 4.1f}, {{6, 0}, 4.1f}, {{-6, 0}, 4.1f}}});
    family.tick();
    for (std::size_t creature = 0; creature < 3; ++creature) {
        CHECK(family.creatures()[creature].action.call == 0);
        CHECK_FALSE(goal_from(family, creature).has_value());
    }

    auto friends = placed(doing(near_and_call, 3), {{{0, 0}, 4.1f}, {{2, 0}, 3}, {{-7, 0}, 3}},
                          {{1, 2, 0.9f}, {1, 3, 0.7f}});
    friends.tick();
    CHECK(friends.creatures()[0].action.call == 1);
    CHECK(friends.creatures()[1].action.call == 0);
    CHECK(friends.creatures()[2].action.call == 1);
    CHECK_FALSE(goal_from(friends, 0).has_value());
}

TEST_CASE("a call to a friend is what others see it do, and a mute one is seen silent (#638)") {
    const auto calling = [](const evo::BondActs &acts, evo::Handicap handicap) {
        auto world =
            placed(doing(acts, 3), {{{0, 0}, 3, that_is(handicap)}, {{7, 0}, 3}, {{0, 4}, 3}}, {{1, 2}});
        world.tick();
        return evo::traits_seen(world.creatures()[2], world.creatures()[0]).calling;
    };
    CHECK(calling(call_only, evo::Handicap::none) == 1);
    CHECK(calling(call_only, evo::Handicap::mute) == -1);
    CHECK(calling({}, evo::Handicap::none) == -1);
}

TEST_CASE(
    "what is shown of a brain is the call the creature makes: full to a friend, none by a mute one, and "
    "of every other the brain's own (#638)") {
    const auto shown = [](const evo::BondActs &acts, float bias, evo::Handicap handicap) {
        auto founder = evo::testing::calling(bias);
        founder.handicap = handicap;
        auto world = placed(doing(acts, 2), {{{0, 0}, 3, founder}, {{7, 0}, 3}}, {{1, 2}});
        world.tick();
        const auto &creature = world.creatures()[0];
        const auto state = evo::brain_state(world, creature);
        const auto own = creature.learned.think(state.felt).action;
        CHECK(state.thought.action.forward == own.forward);
        CHECK(state.thought.action.left == own.left);
        const auto work = evo::brain_at_work(creature.learned.genome(), state.felt, state.thought.hidden,
                                             state.thought.action);
        CHECK(work.outputs[2] == creature.action.call);
        return std::pair{work.outputs[2], own.call};
    };
    for (const float bias : {-1e9f, -0.5f, 0.f, 0.5f, 1e9f}) {
        CAPTURE(bias);
        const auto [friendly, wanted] = shown(call_only, bias, evo::Handicap::none);
        CHECK(friendly == 1);
        CHECK((wanted < 1 || bias == 1e9f));
        CHECK(shown(call_only, bias, evo::Handicap::mute).first == 0);
        CHECK(shown({}, bias, evo::Handicap::mute).first == 0);
        const auto [plain, own] = shown({true, true, false}, bias, evo::Handicap::none);
        CHECK(plain == own);
        CHECK((plain > 0) == (bias > 0));
        CHECK((plain < 0) == (bias < 0));
    }
}

TEST_CASE("one whose friend died calls, walks and gives to nobody any more (#638)") {
    auto settings = doing(every_act, 2);
    auto world = placed(settings, {{{0, 0}, 4.1f}, {{7, 0}, 3}}, {{1, 2}});
    world.tick();
    REQUIRE(world.creatures()[0].action.call == 1);
    REQUIRE(goal_from(world, 0).has_value());
    world = evo::testing::with_last_days(world, {{1, evo::Cause::aged}});
    world.tick();
    REQUIRE(world.creatures().size() == 1);
    CHECK_FALSE(goal_from(world, 0).has_value());
    CHECK(evo::partner_of(world, world.creatures()[0]) == nullptr);
    run(world, second / 5);
    CHECK(world.creatures()[0].action.call == 0);
    run(world, second);
    CHECK(world.tally().to_friends == evo::Gifts{});
}

TEST_CASE("a fed grazer walks to its hungry partner and feeds it there, which neither act does alone "
          "(#638)") {
    const evo::Founder follower{evo::testing::chaser(), 0};
    const auto fed = [&](const evo::BondActs &acts) {
        auto world = placed(doing(acts, 2), {{{-4, 0}, 4.5f, follower}, {{3, 0}, 0.4f}}, {{1, 2}});
        run(world, 8 * second);
        REQUIRE(world.creatures().size() == 2);
        CHECK(world.tally().to_friends.count == (world.creatures()[1].energy > 0.4f ? 1u : 0u));
        return world.creatures()[1].energy;
    };
    CHECK(fed({true, true, false}) == doctest::Approx(1.4f));
    CHECK(fed(near_only) == doctest::Approx(0.4f));
    CHECK(fed(share_only) == doctest::Approx(0.4f));
}

TEST_CASE("where nobody has kin or a bond, a world with all acts goes as one without them (#638)") {
    const auto lived = [](const evo::BondActs &acts) {
        auto settings = bare(12, 2);
        settings.food_at_start = 40;
        settings.food_per_second = 4;
        settings.breed_energy = settings.energy_limit = 50;
        settings.experience_rate = 0.1f;
        settings.imitation_rate = 0.1f;
        settings.bonds.on = settings.bonds.two_parents = true;
        settings.bonds.closeness = 1e-4f;
        settings.bonds.fire = settings.bonds.meal = 0;
        settings.bonds.acts = acts;
        evo::World world(settings, 7,
                         std::vector<evo::Founder>{{evo::testing::chaser(), 0},
                                                   shouting(),
                                                   {evo::testing::chaser(), 1},
                                                   {shouting().brain, 1},
                                                   {evo::testing::chaser(), 2, evo::Role::hunter}});
        run(world, 20 * second);
        CHECK(world.tally().births == 0);
        CHECK(std::ranges::any_of(world.creatures(),
                                  [](const evo::Creature &one) { return one.heard_from.has_value(); }));
        return stored(world);
    };
    const auto with = lived(every_act);
    const auto without = changed(with, " acts near,share,call\n", "\n");
    const bool alike = changed(without, "\ngifts 0 0000000000000000 0 0000000000000000\n", "\n") == lived({});
    CHECK(alike);
}

TEST_CASE("an observatory that opens on a world with gifts behind it counts only those that follow "
          "(#638)") {
    auto settings = doing(share_only, 3);
    auto world = placed(settings, {{{0, 0}, 3.9f}, {{2, 0}, 0.5f}, {{0, 9}, 3}}, {{1, 2}});
    run(world, second);
    REQUIRE(world.tally().to_friends.count == 1);
    world = with_energy(world, 1, 0.25f);
    REQUIRE(world.tally().to_friends.count == 1);
    Written sink;
    constexpr std::array<std::string_view, 1> tribes{"meadow"};
    evo::Observatory observatory(sink, world, tribes);
    for (int tick = 0; tick < 61 * second; ++tick) {
        world.tick();
        observatory.observe(world);
    }
    CHECK(world.tally().to_friends.count == 2);
    const auto &gifts = sink.lines["gifts.jsonl"];
    REQUIRE_FALSE(gifts.empty());
    CHECK(gifts.front().find("\"to_friends\":1,") != std::string::npos);
}
