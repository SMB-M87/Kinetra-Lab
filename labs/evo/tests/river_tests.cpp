#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/ladder.h"
#include "evo/river.h"
#include "evo/world.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <sstream>
#include <string>

namespace {

evo::World river_world(std::uint32_t seed, bool across = true) {
    auto settings = evo::river_settings();
    settings.across = across;
    return {settings, seed, evo::graduate_founders(evo::stored_schools())};
}

void run(evo::World &world, double seconds) {
    while (world.seconds() < seconds)
        world.tick();
}

bool inside(kinetra::Aabb box, kinetra::Vec2 point) {
    return point.x > box.min.x && point.x < box.max.x && point.y > box.min.y && point.y < box.max.y;
}

}

TEST_CASE("the river is three walls with a narrow and a wide ford between them") {
    const auto settings = evo::river_settings();
    const auto river = evo::river_of(settings);
    const auto walls = river.walls();
    CHECK(walls[0].max.y == doctest::Approx(river.ford_low[1]));
    CHECK(walls[1].min.y == doctest::Approx(river.ford_high[1]));
    CHECK(walls[1].max.y == doctest::Approx(river.ford_low[0]));
    CHECK(walls[2].min.y == doctest::Approx(river.ford_high[0]));
    CHECK(river.ford_center(evo::Ford::narrow).y > 0);
    CHECK(river.stone_ground.center().y == doctest::Approx(river.ford_center(evo::Ford::narrow).y));
    const float narrow = river.ford_high[0] - river.ford_low[0];
    const float wide = river.ford_high[1] - river.ford_low[1];
    CHECK(narrow == doctest::Approx(4 * settings.creature_radius));
    CHECK(wide == doctest::Approx(10 * settings.creature_radius));
    CHECK(river.far_x - river.near_x == doctest::Approx(3));
    CHECK(river.across(river.stone_ground.min));
    CHECK(river.stone_ground.max.x < settings.half_extents.x);
    CHECK(river.ford_at(river.ford_center(evo::Ford::narrow)) == evo::Ford::narrow);
    CHECK(river.ford_at(river.ford_center(evo::Ford::wide)) == evo::Ford::wide);
    CHECK_FALSE(river.ford_at(walls[1].center()).has_value());
    CHECK_FALSE(river.ford_at(river.near_bank().center()).has_value());
}

TEST_CASE("the shortest walk across goes through a ford and never beats the straight line") {
    const auto river = evo::river_of(evo::river_settings());
    const kinetra::Vec2 camp{-10, 0}, stone = river.stone_ground.center();
    const float shortest = river.shortest(camp, stone);
    CHECK(shortest >= kinetra::distance(camp, stone));
    CHECK(shortest <=
          kinetra::polyline_length(std::array{camp, river.ford_center(evo::Ford::narrow), stone}));
    CHECK(river.shortest(camp, {-5, 3}) == doctest::Approx(kinetra::distance(camp, {-5, 3})));
}

TEST_CASE("a river world names its habitat, has the river as its one obstacle and the ACROSS rung") {
    CHECK(evo::habitat_named("river") == evo::Habitat::river);
    CHECK(evo::habitat_name(evo::Habitat::river) == "river");
    const auto world = river_world(1);
    REQUIRE(world.river() != nullptr);
    CHECK(world.walls().size() == 3);
    CHECK(world.rocks().empty());
    CHECK(evo::configuration_of(world.settings()) == evo::Configuration::river);
    CHECK(evo::configuration_label(evo::Configuration::river) == "RIVER");
    CHECK(evo::rungs_of(evo::Habitat::river).back() == evo::Rung::across);
    CHECK(std::ranges::find(evo::rungs_of(evo::Habitat::meadow), evo::Rung::across) ==
          evo::rungs_of(evo::Habitat::meadow).end());
    CHECK(evo::World(evo::one_line_settings(), 1, evo::graduate_founders(evo::stored_schools())).river() ==
          nullptr);
}

TEST_CASE("a river world starts with the hearth's stones near the founder and grows stone only across") {
    for (const std::uint32_t seed : {1u, 2u}) {
        auto world = river_world(seed);
        const auto &river = *world.river();
        const auto stones = std::ranges::count_if(world.materials(), [&](const evo::Loose &piece) {
            return piece.kind == evo::Material::stone && !river.across(piece.position);
        });
        CHECK(stones == world.settings().hearth_stones);
        run(world, 60);
        for (const auto &piece : world.materials()) {
            if (piece.kind == evo::Material::wood)
                CHECK(piece.position.x < river.near_x);
        }
        const auto grown = std::ranges::count_if(world.materials(), [&](const evo::Loose &piece) {
            return piece.kind == evo::Material::stone && inside(river.stone_ground, piece.position);
        });
        CHECK(grown > 0);
    }
}

TEST_CASE("no creature stands in the river outside its fords") {
    auto world = river_world(3);
    const auto walls = world.river()->walls();
    while (world.seconds() < 120) {
        world.tick();
        for (const auto &creature : world.creatures())
            for (const auto &wall : walls)
                CHECK_FALSE(inside(wall, creature.position));
    }
}

TEST_CASE("a line brings stone across, its camp keeps a ford, and its grazers learn ACROSS at the fire") {
    auto world = river_world(1);
    run(world, 300);
    REQUIRE_FALSE(world.trips().empty());
    CHECK(std::ranges::any_of(world.chronicle(),
                              [](const evo::Event &event) { return event.kind == evo::EventKind::crossed; }));
    CHECK(std::ranges::any_of(world.camps(), [](const evo::Camp &camp) {
        return camp.ford.has_value() && (camp.shows & evo::across_know_how) != 0;
    }));
    CHECK(std::ranges::any_of(world.creatures(), [](const evo::Creature &creature) {
        return (creature.know_how & evo::across_know_how) != 0;
    }));
    CHECK(world.tally().crossings > 0);
    for (const auto &trip : world.trips()) {
        CHECK(trip.end_tick > trip.start_tick);
        CHECK(trip.shortest <= trip.walked * 1.0001f);
        CHECK(trip.path.size() <= evo::trip_path_limit + 1);
    }
}

TEST_CASE("without ACROSS a line still crosses, but no grazer learns the ford") {
    auto world = river_world(1, false);
    run(world, 300);
    CHECK(world.tally().crossings > 0);
    CHECK(std::ranges::none_of(world.creatures(), [](const evo::Creature &creature) {
        return (creature.know_how & evo::across_know_how) != 0;
    }));
    CHECK(std::ranges::none_of(world.trips(), [](const evo::Trip &trip) { return trip.knew; }));
}

TEST_CASE("the ladder reaches ACROSS on the river map from the crossed event") {
    auto world = river_world(1);
    evo::Ladder ladder;
    while (world.seconds() < 300) {
        world.tick();
        ladder.observe(world);
    }
    CHECK(ladder.rungs().size() == evo::rung_count);
    REQUIRE(ladder.reached(evo::Rung::across).has_value());
    const auto crossed = std::ranges::find_if(
        world.chronicle(), [](const evo::Event &event) { return event.kind == evo::EventKind::crossed; });
    CHECK(ladder.reached(evo::Rung::across)->tick == crossed->tick);
}

TEST_CASE("a stored river world keeps its river and its camps' fords") {
    auto world = river_world(1);
    run(world, 300);
    std::ostringstream out;
    world.store(out);
    std::istringstream in(out.str());
    const auto again = evo::World::restored(in, world.settings());
    REQUIRE(again.river() != nullptr);
    REQUIRE(again.camps().size() == world.camps().size());
    for (std::size_t index = 0; index < world.camps().size(); ++index) {
        CHECK(again.camps()[index].ford == world.camps()[index].ford);
        CHECK(again.camps()[index].ford_ticks == world.camps()[index].ford_ticks);
    }
    CHECK(again.fingerprint() == world.fingerprint());
}
