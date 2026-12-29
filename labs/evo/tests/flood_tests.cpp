#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/hand.h"
#include "evo/open_world.h"
#include "evo/tick_systems.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <kinetra/simulation/random.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::chaser;
using evo::testing::run;
using evo::testing::steady;
using evo::testing::stored;
using evo::testing::stores::changed;
using evo::testing::stores::hex;
using evo::testing::stores::restored;
using kinetra::Vec2;

constexpr float body = 0.5f, slack = 0.01f;
constexpr std::size_t wood = 0, stone = 1;

evo::WorldSettings tireless(int grazers) {
    auto settings = bare(grazers, 0);
    settings.rest_cost = settings.speed_cost = settings.call_cost = 0;
    settings.lifespan = 1e5f;
    settings.population_limit = grazers;
    return settings;
}

evo::World standing(const evo::WorldSettings &settings, const std::vector<Vec2> &places,
                    const evo::Brain &brain = steady(0, 0)) {
    evo::World world(settings, 3, std::vector<evo::Founder>{{brain, 0}});
    for (std::size_t creature = 0; creature < places.size(); ++creature)
        world = evo::testing::with_creature_at(world, creature, places[creature]);
    return world;
}

bool in_water(const evo::World &world, const evo::Creature &creature) {
    return world.flooded(creature.position, evo::body_radius(creature, world.settings()) - slack);
}

void check_washed_out(evo::World &world, int most_ticks) {
    REQUIRE(world.flood());
    std::map<std::uint32_t, bool> inside;
    for (const auto &creature : world.creatures())
        inside[creature.id] = in_water(world, creature);
    REQUIRE(std::ranges::any_of(inside, [](const auto &each) { return each.second; }));
    const auto living = world.creatures().size();
    for (int tick = 0; tick < most_ticks; ++tick) {
        world.tick();
        for (const auto &creature : world.creatures()) {
            const bool wet = in_water(world, creature);
            REQUIRE_MESSAGE((!wet || inside[creature.id]), "nobody enters");
            inside[creature.id] = wet;
        }
    }
    CHECK_MESSAGE(std::ranges::none_of(inside, [](const auto &each) { return each.second; }),
                  "everyone inside gets out");
    CHECK_MESSAGE(world.creatures().size() == living, "nobody drowns");
}
}

TEST_CASE("nobody enters a flood, and whoever stands in it is washed out of it, large and small, gliding "
          "and turning (#694)") {
    for (const auto movement : {evo::Movement::glide, evo::Movement::body}) {
        CAPTURE(evo::movement_name(movement));
        auto settings = tireless(24);
        settings.movement = movement;
        std::vector<evo::Founder> founders{{steady(1, 0.1f), 0}, {steady(1, -0.3f), 1}, {steady(1, 0), 2}};
        founders[1].body.size = 1.6f;
        founders[2].body.size = 0.6f;
        evo::World world(settings, 5, founders);
        run(world, 60);
        REQUIRE(world.start_flood({1, 1}));
        check_washed_out(world, 480);
    }
}

TEST_CASE("the water carries a creature out at its own limited pace, whatever the creature wants (#694)") {
    auto settings = tireless(3);
    settings.bodies = false;
    auto world = standing(settings, {{0, 0}, {2, 1}, {-3, -2}}, steady(1, 1));
    REQUIRE(world.start_flood({0, 0}));
    const float step = settings.flood_wash * settings.tick_seconds;
    const auto least = static_cast<int>(std::lround((settings.flood_radius + body) / step));
    for (int tick = 0; tick < least + 5; ++tick) {
        const std::vector<evo::Creature> before(world.creatures().begin(), world.creatures().end());
        CHECK(in_water(world, world.creatures()[0]) == (tick < least));
        world.tick();
        for (std::size_t creature = 0; creature < before.size(); ++creature)
            if (in_water(world, world.creatures()[creature])) {
                REQUIRE(kinetra::length(world.creatures()[creature].velocity) ==
                        doctest::Approx(settings.flood_wash).epsilon(0.001));
                const auto now = world.creatures()[creature].position, then = before[creature].position;
                REQUIRE(kinetra::distance(now, then) == doctest::Approx(step).epsilon(0.001));
                REQUIRE(kinetra::length(now) - kinetra::length(then) == doctest::Approx(step).epsilon(0.001));
            }
    }
    for (const auto &creature : world.creatures())
        CHECK_FALSE(in_water(world, creature));
}

TEST_CASE("a creature that walks into the water slides along its edge and gets past it (#694)") {
    for (const auto movement : {evo::Movement::glide, evo::Movement::body}) {
        CAPTURE(evo::movement_name(movement));
        auto settings = tireless(1);
        settings.half_extents = {40, 40};
        settings.movement = movement;
        auto world = evo::testing::with_creature_words(
            standing(settings, {{-9, 1.5f}}, steady(1, 0)),
            [](std::size_t, std::vector<std::string> &words) { words[19] = hex(1), words[20] = hex(0); });
        REQUIRE(world.start_flood({0, 0}));
        float reached = -9;
        for (int tick = 0; tick < 1200; ++tick) {
            world.tick();
            const auto &creature = world.creatures()[0];
            REQUIRE_FALSE(in_water(world, creature));
            const auto outward = kinetra::normalized(creature.position);
            if (kinetra::length(creature.position) < settings.flood_radius + body + 1e-4f)
                REQUIRE(kinetra::dot(creature.velocity, outward) > -1e-3f);
            reached = std::max(reached, creature.position.x);
        }
        CHECK(reached > 7);
    }
}

TEST_CASE("a creature that stands with its feet in the water gets no deeper, not beside a wall and not "
          "pushed by another (#694)") {
    const float least = evo::WorldSettings{}.flood_radius + body;
    const auto gets_out = [](evo::World world, Vec2 center) {
        REQUIRE(world.start_flood(center));
        REQUIRE(in_water(world, world.creatures()[0]));
        const float before = kinetra::distance(world.creatures()[0].position, center);
        for (int tick = 0; tick < 120; ++tick) {
            world.tick();
            REQUIRE(kinetra::distance(world.creatures()[0].position, center) > before - 1e-3f);
        }
        CHECK_FALSE(in_water(world, world.creatures()[0]));
    };
    SUBCASE("a wall behind it") {
        for (const float depth : {0.02f, 0.05f, 0.1f})
            for (const float along : {-0.3f, 0.f, 0.2f, 0.45f}) {
                CAPTURE(depth);
                CAPTURE(along);
                const Vec2 at{12 - body, along};
                gets_out(standing(tireless(1), {at}), at - Vec2{least - depth, 0});
            }
    }
    SUBCASE("another behind it") {
        for (const float gap : {0.2f, 0.5f, 0.8f}) {
            CAPTURE(gap);
            gets_out(standing(tireless(2), {{least - 0.05f, 0}, {least - 0.05f + gap, 0}}), {0, 0});
        }
    }
}

TEST_CASE("the water covers ground that nobody has seen yet, and its way out knows the rocks there (#694)") {
    auto settings = tireless(1);
    settings.habitat = evo::Habitat::open;
    settings.flood_radius = 60;
    auto world = standing(settings, {{0, 0}});
    REQUIRE(world.start_flood({0, 0}));
    const auto seen = world.open_terrain()->revealed().size();
    world.tick();
    const auto across = static_cast<std::size_t>(2 * settings.flood_radius / evo::OpenTerrain::tile_size);
    REQUIRE(seen < across * across);
    CHECK(world.open_terrain()->revealed().size() >= across * across);
}

TEST_CASE("a creature between the water's middle and a wall is washed along the wall to dry ground (#694)") {
    SUBCASE("the edge of the world") {
        auto world = standing(tireless(2), {{11.5f, 0}, {0, 9.5f}});
        REQUIRE(world.start_flood({9, 0}));
        check_washed_out(world, 300);
        auto above = standing(tireless(1), {{0, 9.5f}});
        REQUIRE(above.start_flood({0, 10}));
        check_washed_out(above, 300);
    }
    SUBCASE("the river of the large world") {
        auto settings = tireless(1);
        settings.habitat = evo::Habitat::regions;
        settings.bonds = {};
        const float bank = evo::region_river().near_x;
        auto world = standing(settings, {{bank - body - slack, 0}});
        REQUIRE(world.start_flood({bank - 2, 0}));
        check_washed_out(world, 300);
        CHECK(world.creatures()[0].position.x < bank);

        evo::Founder large{steady(0, 0), 0};
        large.body.size = 1.6f;
        const Vec2 beside{bank - 0.8f, 5.327f};
        auto wide = evo::testing::with_creature_at(evo::World(settings, 3, std::vector{large}), 0, beside);
        REQUIRE(wide.start_flood({20.133f, beside.y}));
        check_washed_out(wide, 300);
    }
}

TEST_CASE("in the maze everyone gets out of a flood, wherever it stands (#694)") {
    auto settings = tireless(30);
    settings.half_extents = evo::WorldSettings{}.half_extents;
    settings.habitat = evo::Habitat::maze;
    std::mt19937 random(11);
    const evo::World start(settings, 4, std::vector<evo::Founder>{{steady(1, 0.1f), 0}});
    int floods = 0;
    while (floods < 6) {
        auto world = start;
        const auto at = world.creatures()[static_cast<std::size_t>(kinetra::uniform_index(random, 30))];
        const Vec2 beside{kinetra::uniform_between(random, -2, 2), kinetra::uniform_between(random, -2, 2)};
        if (!world.start_flood(at.position + beside))
            continue;
        CAPTURE(at.position.x);
        CAPTURE(at.position.y);
        check_washed_out(world, 300);
        ++floods;
    }
}

TEST_CASE("a creature with a rock between it and the water's edge is washed round the rock (#694)") {
    for (const auto habitat : {evo::Habitat::meadow, evo::Habitat::open}) {
        CAPTURE(evo::habitat_name(habitat));
        auto settings = tireless(1);
        settings.half_extents = {40, 40};
        settings.habitat = habitat;
        settings.rocks = 5;
        const evo::World land(settings, 3, std::vector<evo::Founder>{{steady(0, 0), 0}});
        std::vector<evo::Neighbor> rocks(land.rocks().begin(), land.rocks().end());
        if (const auto *terrain = land.open_terrain())
            terrain->each(land.bounds(), [&](const evo::OpenTile &tile) {
                if (tile.rock.radius > 0)
                    rocks.push_back(tile.rock);
            });
        int round_a_rock = 0;
        for (const auto &rock : rocks) {
            const auto inward = kinetra::normalized(-rock.position);
            const auto place = rock.position + inward * (rock.radius + body + slack);
            if (!land.can_stand(place, body))
                continue;
            auto world = evo::testing::with_creature_at(land, 0, place);
            REQUIRE(world.start_flood(rock.position + inward * settings.flood_radius));
            check_washed_out(world, 300);
            ++round_a_rock;
        }
        CHECK(round_a_rock >= 2);
    }
}

TEST_CASE("a creature feels the water as it feels a rock of its size, in a walled and in the open world, by "
          "itself and in a tick (#694)") {
    const Vec2 center{1, 2};
    auto settings = tireless(1);
    settings.half_extents = {40, 40};
    const auto dry = standing(settings, {{0, 0}});
    const auto of_rock = restored(changed(stored(dry), "\nrocks 0\n",
                                          "\nrocks 1\nr " + hex(center.x) + ' ' + hex(center.y) + ' ' +
                                              hex(settings.flood_radius) + '\n'),
                                  settings);
    auto flooded = dry;
    REQUIRE(flooded.start_flood(center));
    settings.habitat = evo::Habitat::open;
    auto open = standing(settings, {{0, 0}});
    REQUIRE(open.start_flood(center));
    int felt = 0;
    for (const Vec2 way : {Vec2{1, 0}, {-0.6f, 0.8f}, {0, -1}, {-0.8f, -0.6f}, {0.6f, 0.8f}})
        for (const float gap : {0.f, 0.4f, 1.5f, 30.f}) {
            CAPTURE(way.x);
            CAPTURE(gap);
            const auto place = center + way * (settings.flood_radius + body + gap);
            const auto placed = [&](const evo::World &world) {
                return evo::testing::with_creature_at(world, 0, place);
            };
            auto by_rock = placed(of_rock), by_water = placed(flooded), in_the_open = placed(open);
            const auto senses = by_rock.senses_of(by_rock.creatures()[0]);
            CHECK(by_water.senses_of(by_water.creatures()[0]) == senses);
            if (gap < 30)
                CHECK(in_the_open.senses_of(in_the_open.creatures()[0]) == senses);
            auto by_itself = placed(dry);
            felt += by_itself.senses_of(by_itself.creatures()[0]) != senses ? 1 : 0;
            by_water.tick();
            CHECK(by_water.creatures()[0].felt == senses);
        }
    CHECK(felt == 15);
}

TEST_CASE("food under water is neither smelled nor eaten and lies there when the water falls (#694)") {
    auto settings = tireless(1);
    settings.food_at_start = 1;
    settings.flood_seconds = 1;
    const evo::World fed(settings, 3, std::vector<evo::Founder>{{steady(0, 0), 0}});
    const auto piece = fed.food()[0];
    const auto inward = kinetra::normalized(-piece);
    auto world = evo::testing::with_creature_at(fed, 0, piece - inward * (body + 0.15f));
    REQUIRE(world.attractor_of(world.creatures()[0]) == piece);
    REQUIRE(world.start_flood(piece + inward * (settings.flood_radius - 0.1f)));
    REQUIRE_FALSE(in_water(world, world.creatures()[0]));
    CHECK_FALSE(world.attractor_of(world.creatures()[0]));
    run(world, 59);
    REQUIRE(world.flood());
    CHECK(world.food().size() == 1);
    CHECK(world.food()[0] == piece);
    run(world, 2);
    REQUIRE_FALSE(world.flood());
    CHECK(world.food().empty());
    CHECK(world.tally().eaten == 1);
}

TEST_CASE("the flesh of a body under water is out of reach until the water falls (#694)") {
    auto settings = tireless(2);
    settings.carcasses.on = true;
    settings.flood_seconds = 3;
    const Vec2 fallen{0, 0};
    auto world = standing(settings, {fallen, {0.7f, 0}});
    world = evo::testing::with_last_days(world, {{0, evo::Cause::aged}});
    world = evo::testing::with_energy(world, 1, 0.5f);
    while (world.creatures().size() > 1)
        world.tick();
    REQUIRE(world.carcasses()->lying().size() == 1);
    auto dry = world;
    REQUIRE(world.start_flood({-5.85f, 0}));
    REQUIRE(world.flooded(world.carcasses()->lying()[0].position));
    REQUIRE_FALSE(in_water(world, world.creatures()[0]));
    run(world, 150);
    run(dry, 150);
    CHECK(world.carcasses()->account().eaten_by_grazers == 0);
    CHECK(dry.carcasses()->account().eaten_by_grazers > 0);
    run(world, 120);
    CHECK(world.carcasses()->account().eaten_by_grazers > 0);
}

TEST_CASE("nothing grows under water: no food, on patches or beside them, no wood, no stone and no plant "
          "(#694)") {
    auto settings = tireless(1);
    settings.food_per_second = 120;
    settings.food_limit = settings.material_limit = 1000;
    settings.settling = true;
    settings.material_per_second = 60;
    const std::vector<evo::Founder> founders{{steady(0, 0), 0}};
    const auto under = [](const evo::World &world) {
        return std::ranges::count_if(world.food(), [&](Vec2 piece) { return world.flooded(piece); }) +
               std::ranges::count_if(world.materials(),
                                     [&](const evo::Loose &piece) { return world.flooded(piece.position); });
    };
    for (const int patches : {0, 4}) {
        CAPTURE(patches);
        settings.food_patches = patches;
        evo::World world(settings, 3, founders);
        REQUIRE(world.start_flood(patches > 0 ? world.patches()[0].center : Vec2{}));
        run(world, 120);
        CHECK(under(world) == 0);
        CHECK(world.food().size() > 20);
        CHECK(world.materials().size() > 100);
        settings.flood_radius = 100;
        evo::World sea(settings, 3, founders);
        const auto loose = sea.materials().size();
        REQUIRE(sea.start_flood({}));
        run(sea, 30);
        CHECK(sea.food().empty());
        CHECK(sea.materials().size() == loose);
        settings.flood_radius = 6;
    }
    settings.food_patches = 1;
    settings.patch_pieces = 5;
    settings.flood_radius = 100;
    for (const auto habitat : {evo::Habitat::meadow, evo::Habitat::regions}) {
        CAPTURE(evo::habitat_name(habitat));
        settings.habitat = habitat;
        evo::World world(settings, 3, founders);
        REQUIRE(world.start_flood({}));
        const auto patch = world.patches()[0];
        run(world, 30);
        CHECK_MESSAGE((world.patches()[0].center == patch.center && world.patches()[0].grown == patch.grown),
                      "a patch under water waits");
    }
    settings.habitat = evo::Habitat::meadow;
    settings.food_patches = 0;
    settings.ecology = evo::Ecology::flow;
    settings.flood_seconds = 1;
    settings.flood_radius = 100;
    for (const bool settling : {false, true}) {
        CAPTURE(settling);
        settings.settling = settling;
        evo::World plants(settings, 3, founders);
        run(plants, 600);
        const auto light = plants.plants()->ledger().light;
        REQUIRE(light > 0);
        REQUIRE(plants.start_flood({}));
        run(plants, 60);
        CHECK(plants.plants()->ledger().light == light);
        REQUIRE_FALSE(plants.flood());
        run(plants, 60);
        CHECK(plants.plants()->ledger().light > light);
    }
}

TEST_CASE("the hand lays nothing under water, and beside it only on the dry side (#694)") {
    evo::World world(tireless(1), 3, std::vector<evo::Founder>{{steady(0, 0), 0}});
    auto limit = world.settings();
    limit.population_limit = 100;
    world = restored(stored(world), limit);
    const evo::Founder hunter{chaser(), 1, evo::Role::hunter};
    const Vec2 center{-2, 0}, wet{3, 0}, dry{5, 0};
    REQUIRE(world.start_flood(center));
    CHECK_FALSE(world.hand_reaches(wet));
    CHECK(world.scatter_food(wet) == 0);
    CHECK(world.pack_size(wet, hunter) == 0);
    CHECK(world.release_hunters(wet, hunter) == 0);
    CHECK(world.scatter_food(dry) == world.settings().hand_pieces);
    CHECK(world.release_hunters(dry, hunter) == world.settings().hand_hunters);
    for (const auto piece : world.food())
        CHECK_FALSE(world.flooded(piece, world.settings().food_radius));
    for (const auto &creature : world.creatures())
        if (creature.role == evo::Role::hunter)
            CHECK_FALSE(in_water(world, creature));
}

namespace {
struct Village {
    Vec2 center{};
    Vec2 field{0, 4}, kiln{0, -4}, mine{-3.46f, -2}, hut{-3.46f, 2};
    int wood{8}, stone{3};
    bool fire{true};
};

constexpr std::uint8_t all_crafts = 0x7f;

evo::World with_village(const evo::World &empty, const Village &village) {
    const auto point = [](Vec2 at) { return ' ' + hex(at.x) + ' ' + hex(at.y); };
    std::string line = "\ncamps 1\nk" + point(village.center) + " 0 " + std::to_string(village.wood) + ' ' +
                       std::to_string(village.stone) + " 1 " + (village.fire ? "1 " : "0 ") + hex(5) +
                       " 127 1" + point(village.center + village.hut);
    for (std::size_t hut = 1; hut < evo::hut_limit; ++hut)
        line += point({});
    line += " 2 2 1 " + hex(1) + " 0 1" + point(village.center + village.field) + " 3 " + hex(1) + " 1" +
            point(village.center + village.kiln) + ' ' + hex(1) + " 1 1" +
            point(village.center + village.mine) + " 9 0000000000000000\n";
    return restored(changed(stored(empty), "\ncamps 0\n", line), empty.settings());
}

evo::WorldSettings villagers(int grazers) {
    auto settings = tireless(grazers);
    settings.half_extents = {30, 30};
    settings.settling = true;
    settings.material_per_second = 0;
    settings.flood_seconds = 3;
    return settings;
}

evo::World village(const std::vector<Vec2> &places, const Village &plan = {}, int carried = 0) {
    const auto settings = villagers(static_cast<int>(places.size()));
    evo::World world(
        settings, 3,
        std::vector<evo::Founder>{{steady(0, 0), 0, evo::Role::grazer, evo::Handicap::none, all_crafts}});
    world = evo::testing::with_creature_words(
        world, [&](std::size_t, std::vector<std::string> &words) { words[10] = std::to_string(carried); });
    for (std::size_t creature = 0; creature < places.size(); ++creature) {
        world = evo::testing::with_creature_at(world, creature, places[creature]);
        world = evo::testing::with_energy(world, creature, settings.breed_energy * 0.95f);
    }
    return with_village(world, plan);
}

std::string camp_line(const evo::World &world) {
    const auto text = stored(world);
    const auto at = text.find("\nk ");
    return text.substr(at, text.find('\n', at + 1) - at);
}
}

TEST_CASE("a fire in the water goes out and the camp stands still with its stock, until the water falls and "
          "it can be lit again (#694)") {
    auto world = village({{20, 20}});
    auto dry = world;
    REQUIRE(world.start_flood({1, 0}));
    const auto &camp = world.camps()[0];
    CHECK_FALSE(camp.fire);
    CHECK(camp.burn_left == 0);
    CHECK(camp.stock[wood] == 8);
    CHECK(camp.stock[stone] == 3);
    REQUIRE_FALSE(world.chronicle().empty());
    CHECK(world.chronicle().back().kind == evo::EventKind::fire_out);
    CHECK_FALSE(world.light_camp_fire({}));
    CHECK_FALSE(world.give_wood({}));
    CHECK_FALSE(world.give_stone({}));
    run(world, 1);
    const auto before = camp_line(world);
    run(world, 170);
    run(dry, 171);
    REQUIRE(world.flood());
    CHECK(camp_line(world) == before);
    CHECK(camp_line(dry) != before);
    CHECK(dry.tally().ripened > 0);
    CHECK(world.tally().ripened == 0);
    run(world, 10);
    REQUIRE_FALSE(world.flood());
    CHECK(world.give_wood({}));
    CHECK(world.light_camp_fire({}));
    CHECK(world.camps()[0].fire);
}

TEST_CASE("a fire on dry ground burns on beside the water, and its kiln, engine and field stop under it "
          "(#694)") {
    for (const Vec2 covered : {Village{}.field, Village{}.kiln}) {
        CAPTURE(covered.y);
        auto world = village({{20, 20}}, {.wood = 30, .stone = 20});
        auto dry = world;
        REQUIRE(world.start_flood(covered * 2.25f));
        REQUIRE(world.flooded(covered));
        run(world, 120);
        run(dry, 120);
        const auto &camp = world.camps()[0], &free = dry.camps()[0];
        REQUIRE(camp.fire);
        const bool kiln = covered == Village{}.kiln;
        CHECK((camp.kiln->smelt_due == free.kiln->smelt_due) != kiln);
        CHECK(camp.kiln->working != kiln);
        CHECK((camp.engine_due == free.engine_due) == kiln);
        CHECK((camp.field->ripe_due == free.field->ripe_due) == kiln);
    }
}

TEST_CASE("nobody brings wood to a camp under water or takes a cart there, from the dry side (#694)") {
    auto world = village({{1.6f, 0}}, {.fire = false}, 2);
    auto dry = world;
    REQUIRE(world.start_flood({-5.2f, 0}));
    REQUIRE(world.flooded({0, 0}));
    REQUIRE_FALSE(in_water(world, world.creatures()[0]));
    run(world, 60);
    run(dry, 60);
    CHECK(world.camps()[0].stock[wood] == 8);
    CHECK_FALSE(world.camps()[0].fire);
    CHECK(world.creatures()[0].carried[wood] == 2);
    CHECK(dry.creatures()[0].carried[wood] == 0);
    CHECK(dry.camps()[0].fire);
}

TEST_CASE("nobody takes a cart out of a camp under water, from the dry side (#694)") {
    const auto settings_of = [](const evo::World &world) {
        auto settings = world.settings();
        settings.sense.radii = 64;
        return settings;
    };
    auto world = village({{1.6f, 0}}, {.wood = 0, .fire = false});
    world = restored(
        changed(stored(world), "\nmaterials 0\n", "\nmaterials 1\nm " + hex(12) + ' ' + hex(0) + " 0\n"),
        settings_of(world));
    auto dry = world;
    REQUIRE(world.start_flood({-5.2f, 0}));
    run(world, 30);
    run(dry, 30);
    CHECK_FALSE(world.creatures()[0].cart);
    CHECK(world.camps()[0].carts == 2);
    CHECK(dry.creatures()[0].cart);
    CHECK(dry.camps()[0].carts == 1);
}

TEST_CASE("no camp is founded where it would stand in the water (#694)") {
    auto settings = villagers(1);
    const evo::World empty(
        settings, 3,
        std::vector<evo::Founder>{{steady(0, 0), 0, evo::Role::grazer, evo::Handicap::none, all_crafts}});
    auto world = evo::testing::with_energy(
        evo::testing::with_creature_at(
            evo::testing::with_creature_words(
                empty, [](std::size_t, std::vector<std::string> &words) { words[10] = "2"; }),
            0, {7, 0}),
        0, 3.9f);
    auto dry = world;
    REQUIRE(world.start_flood({0, 0}));
    run(world, 30);
    run(dry, 30);
    CHECK(world.camps().empty());
    CHECK(dry.camps().size() == 1);
}

TEST_CASE("no errand leads into the water: not to a piece, a mine, a field or a hut (#694)") {
    const auto goes = [](const evo::World &world) { return world.attractor_of(world.creatures()[0]); };
    const Vec2 flood{-9, 0};
    SUBCASE("a loose piece") {
        const auto world = village({{0, 1}}, {.mine = {20, 0}});
        auto with_wood = restored(changed(stored(world), "\nmaterials 0\n",
                                          "\nmaterials 1\nm " + hex(-3.2f) + ' ' + hex(1) + " 0\n"),
                                  world.settings());
        REQUIRE(goes(with_wood) == Vec2{-3.2f, 1});
        REQUIRE(with_wood.start_flood(flood));
        CHECK(goes(with_wood) != Vec2{-3.2f, 1});
        run(with_wood, 180);
        CHECK(goes(with_wood) == Vec2{-3.2f, 1});
    }
    SUBCASE("a mine") {
        auto world = village({{0, 1}}, {.stone = 0});
        REQUIRE(goes(world) == Village{}.mine);
        REQUIRE(world.start_flood(flood));
        CHECK(goes(world) != Village{}.mine);
    }
    SUBCASE("a field") {
        const Vec2 field{-4, 0};
        auto world = village({{0, 1}}, {.field = field, .mine = {20, 0}, .wood = 30, .stone = 30});
        REQUIRE(goes(world) == field);
        REQUIRE(world.start_flood(flood));
        CHECK(goes(world) != field);
        const auto seeds = world.camps()[0].field->seeds;
        auto beside = evo::testing::with_creature_at(world, 0, {-2.45f, 0});
        REQUIRE_FALSE(in_water(beside, beside.creatures()[0]));
        run(beside, 12);
        CHECK(beside.camps()[0].field->seeds == seeds);
    }
    SUBCASE("a hut") {
        auto world = village({{0, 1}}, {.fire = false});
        const evo::Founder hunter{steady(0, 0), 1, evo::Role::hunter};
        auto rules = world.settings();
        rules.population_limit = 5;
        world = restored(stored(world), rules);
        REQUIRE(world.release_hunters({4, 1}, hunter) > 0);
        REQUIRE(goes(world) == Village{}.hut);
        REQUIRE(world.start_flood(flood));
        CHECK(goes(world) != Village{}.hut);
    }
}

TEST_CASE("in the rift nobody goes for a stone under water or picks it up (#694)") {
    auto settings = tireless(1);
    settings.habitat = evo::Habitat::rift;
    settings.tools = true;
    const evo::World shop(settings, 3, std::vector<evo::Founder>{{steady(0, 0), 0}});
    std::optional<Vec2> stone_at, away;
    for (const auto at : shop.stones())
        for (const auto way : {Vec2{1, 0}, {-1, 0}, {0, 1}, {0, -1}})
            if (shop.can_stand(at + way * 0.7f, body) &&
                shop.flood_reaches(at - way * (settings.flood_radius - 0.1f))) {
                stone_at = at;
                away = way;
            }
    REQUIRE(stone_at);
    const Vec2 near = *stone_at, center = near - *away * (settings.flood_radius - 0.1f);
    auto world = evo::testing::with_creature_at(shop, 0, near + *away * 0.7f);
    REQUIRE(world.attractor_of(world.creatures()[0]) == near);
    auto dry = world;
    REQUIRE(world.start_flood(center));
    CHECK(world.attractor_of(world.creatures()[0]) != near);
    run(world, 12);
    run(dry, 12);
    CHECK(world.tally().stones_collected == 0);
    CHECK(dry.tally().stones_collected == 1);
}

TEST_CASE("in the rift nobody carries a wedge to a work site under water or uses it there (#694)") {
    auto settings = tireless(1);
    settings.habitat = evo::Habitat::rift;
    settings.tools = true;
    const evo::World shop(settings, 3, std::vector<evo::Founder>{{steady(0, 0), 0}});
    const auto site = (*shop.work_sites())[0];
    auto world = evo::testing::with_creature_at(
        evo::testing::with_creature_words(
            shop, [](std::size_t, std::vector<std::string> &words) { words[27] = "3", words[28] = "0"; }),
        0, site - Vec2{0, 0.65f});
    REQUIRE(world.creatures()[0].crafting.materials == evo::Materials::wedge);
    REQUIRE(world.goal_of(world.creatures()[0]) == site);
    auto dry = world;
    REQUIRE(world.start_flood(site + Vec2{0, 5.9f}));
    REQUIRE_FALSE(in_water(world, world.creatures()[0]));
    CHECK(world.goal_of(world.creatures()[0]) != site);
    run(world, 12);
    run(dry, 12);
    CHECK(world.tally().wedges_used == 0);
    CHECK(dry.tally().wedges_used == 1);
}

TEST_CASE("a rift that opens while water stands before it is a way out of that water (#694)") {
    auto settings = tireless(2);
    settings.habitat = evo::Habitat::rift;
    const float wall = settings.half_extents.x - body;
    const auto shut = standing(settings, {{9, 0}, {wall - 0.2f, 3.6f}}, steady(1, 0));
    REQUIRE(shut.rift_gate());
    auto world = restored(
        changed(stored(shut), "\nrift 0 ", "\nrift " + std::to_string(evo::rift_hits_to_open - 1) + ' '),
        settings);
    REQUIRE(world.start_flood({5.6f, 0}));
    REQUIRE_FALSE(world.can_stand({wall, 0}, body));
    REQUIRE_FALSE(in_water(world, world.creatures()[1]));
    run(world, 3);
    REQUIRE(world.rift_gate());
    int ticks = 0;
    while (in_water(world, world.creatures()[0]) && ++ticks < 120)
        world.tick();
    REQUIRE_FALSE(world.rift_gate());
    CHECK(world.creatures()[0].position.x > wall);
    CHECK(std::abs(world.creatures()[0].position.y) < 1);
}

TEST_CASE("a hut under water shelters nobody, not on the dry ground beside it either (#694)") {
    auto world = village({{0, 1}}, {.fire = false});
    const auto beside = Village{}.hut + Vec2{1.2f, 0};
    auto rules = world.settings();
    rules.population_limit = 5;
    world = restored(stored(evo::testing::with_creature_at(world, 0, beside)), rules);
    REQUIRE(world.release_hunters({4, 1}, {steady(0, 0), 1, evo::Role::hunter}) > 0);
    const auto hunted = [](const evo::World &seen) {
        return seen.goal_of(seen.creatures().back()) == seen.creatures()[0].position;
    };
    REQUIRE(world.sheltered(beside));
    REQUIRE_FALSE(hunted(world));
    REQUIRE(world.start_flood(Village{}.hut - Vec2{5.5f, 0}));
    REQUIRE_FALSE(in_water(world, world.creatures()[0]));
    CHECK_FALSE(world.sheltered(beside));
    CHECK(hunted(world));
    auto other = village({{0, 1}}, {.fire = false});
    REQUIRE(other.start_flood({20, 0}));
    CHECK_MESSAGE(other.sheltered(beside), "a dry hut shelters while water stands elsewhere");
}

TEST_CASE("one question tells where a creature can stand: not in a rock, a wall, the water or outside the "
          "world (#694)") {
    auto settings = tireless(1);
    settings.half_extents = {40, 40};
    settings.rocks = 3;
    evo::World world(settings, 3, std::vector<evo::Founder>{{steady(0, 0), 0}});
    const auto rock = world.rocks()[0];
    const auto beside = kinetra::normalized(-rock.position);
    CHECK_FALSE(world.can_stand(rock.position + beside * (rock.radius + body - slack), body));
    CHECK(world.can_stand(rock.position + beside * (rock.radius + body + slack), body));
    CHECK(world.can_stand({40 - body - slack, 39}, body));
    CHECK_FALSE(world.can_stand({40 - body + slack, 39}, body));
    CHECK_FALSE(world.can_stand({std::numeric_limits<float>::quiet_NaN(), 0}, body));
    const std::vector<Vec2> places{{0, 0}, {20, 20}, {-20, 20}, {20, -20}};
    const auto free = std::ranges::find_if(places, [&](Vec2 at) { return world.can_stand(at, 8); });
    REQUIRE(free != places.end());
    const Vec2 center = *free;
    REQUIRE(world.start_flood(center));
    CHECK_FALSE(world.can_stand(center, body));
    CHECK_FALSE(world.can_stand(center + Vec2{6 + body - slack, 0}, body));
    CHECK(world.can_stand(center + Vec2{6 + body + slack, 0}, body));

    settings.habitat = evo::Habitat::maze;
    const evo::World maze(settings, 3, std::vector<evo::Founder>{{steady(0, 0), 0}});
    const auto wall = maze.walls()[0];
    CHECK_FALSE(maze.can_stand(wall.center(), body));
    CHECK_FALSE(maze.can_stand({wall.min.x - body + slack, wall.center().y}, body));
    CHECK(maze.can_stand({wall.min.x - body - slack, wall.center().y}, body));

    settings.habitat = evo::Habitat::open;
    const evo::World open(settings, 3, std::vector<evo::Founder>{{steady(0, 0), 0}});
    CHECK_FALSE(open.can_stand({std::numeric_limits<float>::infinity(), 0}, body));
    settings.habitat = evo::Habitat::regions;
    const evo::World large(settings, 3, std::vector<evo::Founder>{{steady(0, 0), 0}});
    const auto river = evo::region_river();
    CHECK_FALSE(large.can_stand({river.near_x + 0.2f, 0}, body));
    CHECK(large.can_stand({river.near_x - body - slack, 0}, body));
    CHECK_FALSE(large.can_stand(evo::region_place(evo::Region::rift).area.center(), body));
}

TEST_CASE("the hand's WOOD, STONE and FIRE beside a camp under water say why they do nothing there (#694)") {
    evo::Application application(village({{20, 20}}));
    application.set_view(evo::View::lab);
    application.touch(evo::HandTool::flood, {-5.2f, 0});
    const Vec2 edge{1.5f, 0};
    REQUIRE_FALSE(application.world().flooded(edge));
    for (const auto tool : {evo::HandTool::wood, evo::HandTool::stone, evo::HandTool::fire}) {
        CHECK(application.touch_refusal(tool, edge) == "This camp lies under water.");
        CHECK(application.touch_refusal(tool, {2.5f, 0}) == "No camp stands here.");
        CHECK(application.touch_refusal(tool, {0, 0}) == "This lies under water.");
    }
}

TEST_CASE("a second flood, or one outside the world, is refused and changes nothing (#694)") {
    evo::World world(bare(4, 0), 3, std::vector<evo::Founder>{{steady(1, 0), 0}});
    const auto before = stored(world);
    const float none = std::numeric_limits<float>::quiet_NaN();
    for (const Vec2 outside : {Vec2{12.1f, 0}, {0, -10.1f}, {none, 0}, {0, none}})
        CHECK_FALSE(world.start_flood(outside));
    CHECK(stored(world) == before);
    CHECK(before.find("flood") == std::string::npos);
    REQUIRE(world.start_flood({12, 10}));
    CHECK(world.tally().floods == 1);
    CHECK(world.tally().touched());
    CHECK(world.flood()->ticks_left == 3600);
    CHECK(world.flood_left() == doctest::Approx(60));
    const auto running = stored(world);
    CHECK_FALSE(world.start_flood({-6, 0}));
    CHECK(stored(world) == running);
}

TEST_CASE("a flood falls when its time is up, stays while its system is off, and leaves the world as free as "
          "before (#694)") {
    auto settings = tireless(1);
    settings.flood_seconds = 0.5f;
    auto world = standing(settings, {{9, 0}}, steady(1, 0));
    REQUIRE(world.start_flood({0, 0}));
    auto kept = world;
    REQUIRE(kinetra::switch_system(kept.tick_pipeline(), evo::tick_systems, "count_flood", false));
    run(world, 29);
    CHECK(world.flood());
    run(world, 1);
    CHECK_FALSE(world.flood());
    CHECK(world.flood_left() == 0);
    CHECK(world.can_stand({0, 0}, body));
    CHECK(world.start_flood({0, 0}));
    CHECK(world.tally().floods == 2);
    run(kept, 90);
    REQUIRE(kept.flood());
    CHECK(kept.flood()->ticks_left == 30);

    auto twice = standing(settings, {{0.5f, 0}});
    REQUIRE(twice.start_flood({0, 0}));
    run(twice, 30);
    REQUIRE_FALSE(twice.flood());
    const auto before = twice.creatures()[0].position;
    REQUIRE(twice.start_flood(before + Vec2{1, 0}));
    run(twice, 10);
    CHECK_MESSAGE(twice.creatures()[0].position.x < before.x, "the way out is that of the flood that runs");
}

TEST_CASE("a world in a flood is stored with its place and the ticks it has left, and goes on tick for tick, "
          "with creatures still in the water (#694)") {
    const auto founders = std::vector<evo::Founder>{{steady(1, 0.1f), 0}, {chaser(), 1}};
    auto settings = bare(12, 0);
    settings.food_per_second = 10;
    settings.flood_seconds = 2;
    evo::World world(settings, 2, founders);
    REQUIRE(world.start_flood({1, 2}));
    run(world, 30);
    REQUIRE(std::ranges::any_of(world.creatures(),
                                [&](const evo::Creature &creature) { return in_water(world, creature); }));
    const auto text = stored(world);
    const auto line = "\nhand floods 1 flood_ticks 90 " + hex(1) + ' ' + hex(2) + '\n';
    REQUIRE(text.find(line) != std::string::npos);
    evo::testing::restore_and_compare(world, settings, 2, [](bool same) { REQUIRE(same); });
    CHECK_FALSE(world.flood());
    CHECK(stored(world).find("\nhand floods 1\n") != std::string::npos);

    const auto refused = [&](const std::string &instead, const char *reason) {
        CAPTURE(reason);
        CHECK_THROWS_WITH_AS(restored(changed(text, line, instead), settings), doctest::Contains(reason),
                             std::runtime_error);
    };
    const auto place = hex(1) + ' ' + hex(2);
    refused("\nhand flood_ticks 90 " + place + '\n', "holds a flood that no hand started");
    refused("\nhand floods 1 flood_ticks 0 " + place + '\n', "holds a flood that is over");
    refused("\nhand floods 1 flood_ticks 90 " + hex(100) + ' ' + hex(2) + '\n',
            "its flood lies outside the world");
}

TEST_CASE("a flood goes on tick for tick in every kind of world that is stored in it (#694)") {
    const auto founders = std::vector<evo::Founder>{{steady(1, 0.1f), 0}};
    for (const int kind : {0, 1, 2, 3}) {
        CAPTURE(kind);
        auto settings = bare(8, 0);
        settings.flood_seconds = 1.5f;
        settings.rocks = 4;
        settings.half_extents = {16, 16};
        if (kind == 0)
            settings.habitat = evo::Habitat::maze;
        else if (kind == 1)
            settings.habitat = evo::Habitat::regions;
        else
            settings.ecology = evo::Ecology::flow;
        if (kind == 3)
            settings.habitat = evo::Habitat::open;
        evo::World world(settings, 7, founders);
        run(world, 10);
        REQUIRE(world.start_flood(world.creatures()[0].position));
        run(world, 40);
        evo::testing::restore_and_compare(world, settings, 1, [](bool same) { REQUIRE(same); });
    }
}

TEST_CASE("the hand's FLOOD shows its reach and its time, refuses with its reason and tells what it did "
          "(#694)") {
    auto settings = bare(1, 0);
    settings.half_extents = {30, 30};
    evo::Application application(1, {{steady(0, 0), 0}}, settings);
    application.set_view(evo::View::lab);
    const auto told = [&](evo::HandTool tool, Vec2 at) { return application.hand_preview(tool, at); };
    const Vec2 center{2, 3};
    const auto free = told(evo::HandTool::flood, center);
    CHECK(free.ready);
    CHECK(free.center == center);
    CHECK(free.radius == settings.flood_radius);
    CHECK(free.hint == "Water closes the ring for 60 s.");
    CHECK(application.touch_refusal(evo::HandTool::flood, {31, 0}) == "This lies outside the world.");
    CHECK(application.flood_countdown().empty());
    CHECK(application.touched().empty());

    application.touch(evo::HandTool::flood, center);
    REQUIRE(application.world().flood());
    CHECK(application.world().flood()->center == center);
    CHECK(application.flood_countdown() == "FLOOD 60 S");
    CHECK(application.touched().size() == 1);
    CHECK(application.status().find(" floods 1") != std::string::npos);
    auto later = application.world();
    run(later, 1);
    CHECK(evo::Application(later).flood_countdown() == "FLOOD 60 S");
    run(later, 60);
    CHECK(evo::Application(later).flood_countdown() == "FLOOD 59 S");
    CHECK(application.touch_refusal(evo::HandTool::flood, {-20, 0}) == "A flood runs: 60 s to go.");
    CHECK(application.touch_refusal(evo::HandTool::food, center) == "This lies under water.");
    CHECK(application.touch_refusal(evo::HandTool::food, {-20, 0}).empty());
    CHECK(application.touch_refusal(evo::HandTool::drought, center).empty());
    application.touch(evo::HandTool::flood, {-20, 0});
    CHECK(application.world().tally().floods == 1);
}

TEST_CASE("nobody walks to a partner across the water or in it, and a world with a flood and every act is "
          "stored with both (#638, #694)") {
    auto settings = evo::testing::choosing(2, 2);
    settings.rest_cost = 0;
    settings.bonds.acts = {true, true, true};
    settings.flood_radius = 1;
    settings.flood_seconds = 2;
    const Vec2 partner{5, 0};
    auto world = standing(settings, {{0, 0}, partner});
    world = evo::testing::befriended(evo::testing::with_energy(world, 0, 4.1f), {{1, 2}});
    const auto goal = [](const evo::World &seen) { return seen.goal_of(seen.creatures()[0]); };
    REQUIRE(goal(world) == partner);
    for (const Vec2 center : {Vec2{2.5f, 0}, partner}) {
        CAPTURE(center.x);
        auto flooded = world;
        REQUIRE(flooded.start_flood(center));
        CHECK_FALSE(goal(flooded).has_value());
    }
    auto beside = world;
    REQUIRE(beside.start_flood({2.5f, 1.6f}));
    CHECK(goal(beside) == partner);

    const auto dry = stored(world);
    CHECK(dry.find("flood") == std::string::npos);
    REQUIRE(world.start_flood({2.5f, 0}));
    run(world, 50);
    const auto text = stored(world);
    CHECK(text.find("flood_ticks 70 ") != std::string::npos);
    CHECK(text.find("near,share,call") != std::string::npos);
    CHECK(text.find("\ngifts ") != std::string::npos);
    evo::testing::restore_and_compare(world, settings, 2, [](bool same) { REQUIRE(same); });
}

namespace {
std::vector<std::uint32_t> ids_of(const evo::World &world) {
    std::vector<std::uint32_t> ids;
    for (const auto &creature : world.creatures())
        ids.push_back(creature.id);
    return ids;
}

void check_arrivals_are_dry(evo::World &world, int ticks, std::ptrdiff_t least) {
    std::ptrdiff_t arrived = 0;
    for (int tick = 0; tick < ticks; ++tick) {
        const auto known = ids_of(world);
        world.tick();
        REQUIRE(world.flood());
        for (const auto &creature : world.creatures())
            if (std::ranges::find(known, creature.id) == known.end()) {
                ++arrived;
                REQUIRE_FALSE(in_water(world, creature));
            }
    }
    CHECK(arrived >= least);
}
}

TEST_CASE("nothing grows under water on ground that is first seen while the water stands (#694)") {
    auto settings = tireless(1);
    settings.habitat = evo::Habitat::open;
    settings.ecology = evo::Ecology::flow;
    const auto start = evo::testing::with_creature_words(
        standing(settings, {{-2, 0}}, steady(1, 0)),
        [](std::size_t, std::vector<std::string> &words) { words[19] = hex(1), words[20] = hex(0); });
    const Vec2 center{42, 0};
    const auto wet_plants = [&](const evo::World &seen) {
        std::int64_t sum = 0;
        for (const auto &block : seen.plants()->blocks())
            for (std::size_t cell = 0; cell < block.plants.values().size(); ++cell)
                if (kinetra::distance(block.plants.center(block.plants.cell(cell)), center) < 5)
                    sum += block.plants.values()[cell];
        return sum;
    };
    const auto grown = [&](bool flooded, bool seen_first) {
        auto world = start;
        const auto look = [&] { world.explore(kinetra::Aabb{center, center}.expanded({8, 8})); };
        if (seen_first)
            look();
        if (flooded)
            REQUIRE(world.start_flood(center));
        run(world, 2);
        REQUIRE((wet_plants(world) > 0) == seen_first);
        look();
        run(world, 600);
        REQUIRE(world.creatures()[0].position.x > 5);
        return wet_plants(world);
    };
    const auto under_water = grown(true, true);
    CHECK(grown(false, true) > under_water);
    CHECK_MESSAGE(grown(true, false) <= under_water, "ground seen later is under water as well");
}

TEST_CASE("a flood that covers the whole world drowns nobody and pushes nobody out of it, and falls (#694)") {
    for (const auto movement : {evo::Movement::glide, evo::Movement::body}) {
        CAPTURE(evo::movement_name(movement));
        auto settings = tireless(8);
        settings.movement = movement;
        settings.rocks = 2;
        settings.flood_radius = 40;
        settings.flood_seconds = 2;
        evo::World world(settings, 5, std::vector<evo::Founder>{{steady(1, 0.2f), 0}});
        REQUIRE(world.start_flood({3, 2}));
        CHECK_FALSE(world.can_stand({-11, -9}, body));
        run(world, 60);
        evo::testing::restore_and_compare(world, settings, 1, [](bool same) { REQUIRE(same); });
        CHECK_FALSE(world.flood());
        REQUIRE(world.creatures().size() == 8);
        for (const auto &creature : world.creatures()) {
            CHECK(std::abs(creature.position.x) <= settings.half_extents.x);
            CHECK(std::abs(creature.position.y) <= settings.half_extents.y);
        }
        CHECK(std::ranges::all_of(world.creatures(), [&](const evo::Creature &creature) {
            return world.can_stand(creature.position, evo::body_radius(creature, settings) - slack);
        }));
    }
}

TEST_CASE("a flood out of everyone's reach changes nothing for those who live, however far it is (#694)") {
    for (const auto habitat : {evo::Habitat::meadow, evo::Habitat::open}) {
        CAPTURE(evo::habitat_name(habitat));
        auto settings = tireless(3);
        settings.half_extents = {60, 60};
        settings.rocks = 3;
        settings.habitat = habitat;
        const auto dry = standing(settings, {{-8, 0}, {-9, 5}, {0, -8}}, steady(1, 0.3f));
        const auto places = habitat == evo::Habitat::open ? std::vector<Vec2>{{400, 0}, {0, 1e9f}, {1e30f, 0}}
                                                          : std::vector<Vec2>{{60, 60}, {55, 0}};
        for (const Vec2 center : places) {
            CAPTURE(center.x);
            auto world = dry, still = dry;
            REQUIRE(world.start_flood(center));
            for (int tick = 0; tick < 90; ++tick) {
                world.tick();
                still.tick();
                REQUIRE(evo::testing::pulse(world) == evo::testing::pulse(still));
                REQUIRE(std::ranges::equal(world.creatures(), still.creatures(), {}, &evo::Creature::felt,
                                           &evo::Creature::felt));
            }
        }
    }
}

TEST_CASE("a flood anywhere it can be set is stored and restored: far out in the endless worlds, and beyond "
          "the opened rift (#694)") {
    const auto check_kept = [](evo::World &world, Vec2 center) {
        CAPTURE(center.x);
        REQUIRE(world.start_flood(center));
        run(world, 2);
        const auto text = stored(world);
        std::optional<evo::World> again;
        CHECK_NOTHROW(again = restored(text, world.settings()));
        if (again)
            CHECK(stored(*again) == text);
    };
    SUBCASE("open") {
        auto settings = tireless(1);
        settings.habitat = evo::Habitat::open;
        const auto dry = standing(settings, {{0, 0}});
        for (const Vec2 center : {Vec2{11, 0}, {13, 0}, {0, -40}, {400, 300}}) {
            auto world = dry;
            check_kept(world, center);
        }
    }
    SUBCASE("regions") {
        auto settings = tireless(1);
        settings.habitat = evo::Habitat::regions;
        settings.bonds = {};
        auto world = standing(settings, {{0, 0}});
        check_kept(world, evo::region_place(evo::Region::maze).area.center());
    }
    SUBCASE("beyond the rift") {
        auto settings = tireless(1);
        settings.half_extents = evo::WorldSettings{}.half_extents;
        settings.habitat = evo::Habitat::rift;
        settings.tools = true;
        const evo::World shut(settings, 3, std::vector<evo::Founder>{{steady(0, 0), 0}});
        const Vec2 beyond{settings.half_extents.x * 1.5f, 0};
        REQUIRE_FALSE(shut.flood_reaches(beyond));
        auto world = restored(
            changed(stored(shut), "\nrift 0 ", "\nrift " + std::to_string(evo::rift_hits_to_open) + ' '),
            settings);
        run(world, 1);
        REQUIRE_FALSE(world.rift_gate());
        check_kept(world, beyond);
    }
}

TEST_CASE("a drought and a flood run side by side, each for its own time (#694)") {
    auto settings = tireless(1);
    settings.drought_seconds = 1;
    settings.flood_seconds = 2;
    auto world = standing(settings, {{9, 0}});
    REQUIRE(world.start_flood({0, 0}));
    run(world, 30);
    REQUIRE(world.start_drought());
    world = restored(stored(world), settings);
    run(world, 59);
    CHECK(world.drought_ticks() == 1);
    REQUIRE(world.flood());
    CHECK(world.flood()->ticks_left == 31);
    run(world, 1);
    CHECK(world.drought_ticks() == 0);
    run(world, 29);
    CHECK(world.flood());
    run(world, 1);
    CHECK_FALSE(world.flood());
    CHECK(world.tally().floods == 1);
    CHECK(world.tally().droughts == 1);
}

TEST_CASE("a flood shorter than a tick lasts one tick (#694)") {
    auto settings = tireless(1);
    settings.flood_seconds = 1e-4f;
    auto world = standing(settings, {{9, 0}});
    REQUIRE(world.start_flood({0, 0}));
    CHECK(world.flood()->ticks_left == 1);
    run(world, 1);
    CHECK_FALSE(world.flood());
}

TEST_CASE("whoever arrives during a flood arrives on dry ground: rescued grazers and a pack of the night "
          "(#694)") {
    SUBCASE("rescued") {
        auto settings = bare(1, 0);
        settings.rescue_below = 40;
        settings.rescue_seconds = 0.05f;
        settings.population_limit = 60;
        evo::World world(settings, 7, std::vector<evo::Founder>{{steady(0, 0), 0}});
        REQUIRE(world.start_flood({1, 1}));
        check_arrivals_are_dry(world, 120, 30);
    }
    SUBCASE("hunters of the night") {
        auto settings = tireless(2);
        settings.population_limit = 60;
        settings.night.on = true;
        settings.night.day_seconds = 0.2f;
        settings.night.night_seconds = 0.2f;
        settings.night.pack = 6;
        settings.night.edge = 4;
        const std::vector<evo::Founder> founders{{steady(0, 0), 0}, {chaser(), 1, evo::Role::hunter}};
        evo::World world(settings, 7, founders);
        REQUIRE(world.start_flood({-12, 0}));
        check_arrivals_are_dry(world, 120, 12);
    }
}

TEST_CASE("a hunter senses the prey that stands in the water, and does not go in after it (#694)") {
    auto settings = tireless(1);
    settings.population_limit = 10;
    settings.hand_hunters = 1;
    settings.flood_wash = 0.01f;
    auto world = standing(settings, {{-2, 0}});
    REQUIRE(world.release_hunters({9, 0}, {chaser(), 1, evo::Role::hunter}) == 1);
    world = evo::testing::with_creature_at(world, 1, {7, 0});
    REQUIRE(world.start_flood({0, 0}));
    CHECK(world.attractor_of(world.creatures()[1]) == Vec2{-2, 0});
    for (int tick = 0; tick < 120; ++tick) {
        world.tick();
        REQUIRE(world.creatures().size() == 2);
        REQUIRE_FALSE(in_water(world, world.creatures()[1]));
    }
    CHECK(world.tally().caught == 0);
}

TEST_CASE("the hand floods in LAB alone, and costs no charge of PLAY (#694)") {
    evo::Application application(1, {{steady(0, 0), 0}}, bare(1, 0));
    application.set_view(evo::View::play);
    CHECK(application.touch_refusal(evo::HandTool::flood, {0, 0}) == "FLOOD is a tool of LAB");
    application.touch(evo::HandTool::flood, {0, 0});
    CHECK_FALSE(application.world().flood());
    CHECK_FALSE(application.world().tally().touched());
    const auto food = application.charges().left(evo::HandTool::food);
    application.set_view(evo::View::lab);
    application.touch(evo::HandTool::flood, {0, 0});
    CHECK(application.world().flood());
    CHECK(application.touched() ==
          std::vector<std::pair<evo::HandTool, std::uint64_t>>{{evo::HandTool::flood, 1}});
    CHECK(application.charges().left(evo::HandTool::food) == food);
}
