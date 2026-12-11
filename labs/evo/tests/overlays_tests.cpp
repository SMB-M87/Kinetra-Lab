#include "evo/application.h"
#include "evo/overlays.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <string>
#include <vector>

using namespace evo::testing;

namespace {
/// A bare meadow that settles and finds fire at the first try (settling_tests.cpp's settlers()).
evo::WorldSettings fire_finders() {
    auto settings = bare(3, 0);
    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    settings.crafts = 1;
    settings.discovery_chance = 1;
    return settings;
}

float total(const evo::Grid &grid) {
    return std::accumulate(grid.values.begin(), grid.values.end(), 0.f);
}

std::vector<evo::Founder> wanderers(std::uint8_t tribes) {
    std::mt19937 random(2);
    std::vector<evo::Founder> founders;
    for (std::uint8_t tribe = 0; tribe < tribes; ++tribe)
        founders.push_back({evo::Brain::random(random, 0.6f), tribe});
    return founders;
}
} // namespace

TEST_CASE("a grid lies on whole cells over the part of its area within the bounds") {
    const kinetra::Aabb bounds{{-12, -10}, {12, 10}};
    const auto grid = evo::grid_over({{-5, -30}, {30, 3}}, bounds, 4);
    CHECK(grid.corner.x == -8);
    CHECK(grid.corner.y == -12);
    CHECK(grid.columns == 5);
    CHECK(grid.rows == 4);
    CHECK(grid.values.size() == 20);
    CHECK(grid.box(1, 2).min.x == -4);
    CHECK(grid.box(1, 2).min.y == -4);
    CHECK(grid.index_of({-7.9f, -11.9f}) == 0);
    CHECK(grid.index_of({11.9f, 3.5f}) == 19);
    CHECK(grid.index_of({13, 0}) == -1);
    CHECK(grid.largest() == 0);
    CHECK(evo::grid_over({{20, 20}, {30, 30}}, bounds, 4).values.empty());
    CHECK(evo::grid_over(bounds, bounds, 0).values.empty());
}

TEST_CASE("an overlay's cells grow by doubling until the grid stays within its limit") {
    CHECK(evo::overlay_cell_for({{-32, -20}, {32, 20}}) == evo::overlay_cell);
    const kinetra::Aabb far{{-2000, -1500}, {2000, 1500}};
    const float cell = evo::overlay_cell_for(far);
    CHECK(cell > evo::overlay_cell);
    CHECK(std::fmod(cell, evo::overlay_cell) == 0);
    CHECK(evo::grid_over(far, far, cell).values.size() <= evo::overlay_cell_limit);
    CHECK(evo::grid_over(far, far, cell / 2).values.size() > evo::overlay_cell_limit);
}

TEST_CASE("the food grid counts every piece of food once, in the cell it lies in") {
    const std::vector<evo::Founder> founders{{chaser(), 0}};
    evo::World world(bare(1, 0), 3, founders);
    CHECK(total(evo::food_grid(world, world.bounds(), evo::overlay_cell)) == 0);
    world.scatter_food({4, 2});
    world.scatter_food({-6, -5});
    const auto grid = evo::food_grid(world, world.bounds(), evo::overlay_cell);
    CHECK(total(grid) == static_cast<float>(world.food().size()));
    for (const auto piece : world.food())
        CHECK(grid.values[static_cast<std::size_t>(grid.index_of(piece))] >= 1);
    // A grid over half the meadow counts only the pieces in that half.
    const kinetra::Aabb left{world.bounds().min, {0, world.bounds().max.y}};
    const auto half = evo::food_grid(world, left, evo::overlay_cell);
    CHECK(total(half) == static_cast<float>(std::ranges::count_if(
                             world.food(), [](kinetra::Vec2 piece) { return piece.x < 0; })));
}

TEST_CASE("the light grid marks the cells a burning fire lights, and is dark without one") {
    const auto settings = fire_finders();
    const std::vector<evo::Founder> founders{{chaser(), 0}};
    evo::World world(settings, 5, founders);
    CHECK(evo::light_grid(world, world.bounds(), evo::overlay_cell).largest() == 0);
    CHECK(evo::smoke_grid(world, world.bounds(), evo::overlay_cell).largest() == 0);
    for (int tick = 0; tick < 240 * 60 && world.tally().fires_lit == 0; ++tick)
        world.tick();
    REQUIRE(world.tally().fires_lit > 0);
    const auto grid = evo::light_grid(world, world.bounds(), 2);
    CHECK(grid.largest() == 1);
    for (int row = 0; row < grid.rows; ++row)
        for (int column = 0; column < grid.columns; ++column)
            CHECK((grid.at(column, row) == 1) == world.lit(grid.box(column, row).center()));
    // No kiln works in a world of fire alone.
    CHECK(evo::smoke_grid(world, world.bounds(), 2).largest() == 0);
}

TEST_CASE("a heard call links its listener to its living caller") {
    // Grazers of two tribes that wander and call at half loudness, heard across most of the
    // meadow (with_patches()).
    evo::Genome genome{};
    constexpr std::size_t outputs = (evo::senses::count + 1) * evo::hidden_count;
    // The biases of forward, left and call (steady() in test_worlds.h).
    genome[outputs + evo::hidden_count] = 1;
    genome[outputs + (evo::hidden_count + 1) + evo::hidden_count] = 0.4f;
    genome[outputs + 2 * (evo::hidden_count + 1) + evo::hidden_count] = 1;
    const evo::Brain calling(genome);
    auto settings = evo::with_patches(bare(6, 0));
    settings.rest_cost = settings.speed_cost = settings.call_cost = 0;
    const std::vector<evo::Founder> founders{{calling, 0}, {calling, 1}};
    evo::World world(settings, 4, founders);
    run(world, 120);
    const auto calls = evo::heard_calls(world);
    CHECK_FALSE(calls.empty());
    std::size_t listeners = 0;
    for (const auto &creature : world.creatures())
        listeners += creature.heard_from.has_value() &&
                     std::ranges::any_of(world.creatures(), [&](const evo::Creature &caller) {
                         return caller.id == *creature.heard_from;
                     });
    CHECK(calls.size() == listeners);
    for (const auto &call : calls) {
        const auto caller = std::ranges::find_if(world.creatures(), [&](const evo::Creature &creature) {
            return creature.position == call.caller;
        });
        REQUIRE(caller != world.creatures().end());
        CHECK(caller->tribe == call.tribe);
    }
}

TEST_CASE("a creature's energy share is its energy over what it can store, within 0 and 1") {
    evo::WorldSettings settings;
    evo::Creature creature;
    creature.energy = settings.energy_limit / 4;
    CHECK(evo::energy_share(creature, settings) == doctest::Approx(0.25f));
    creature.energy = 2 * settings.energy_limit;
    CHECK(evo::energy_share(creature, settings) == 1);
    creature.energy = -1;
    CHECK(evo::energy_share(creature, settings) == 0);
}

TEST_CASE("the territory marks where each tribe's grazers stood and forgets it after a minute") {
    // Grazers that stand still and live on without food.
    auto settings = bare(4, 0);
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    const std::vector<evo::Founder> founders{{steady(0, 0), 2}, {steady(0, 0), 5}};
    evo::World world(settings, 6, founders);
    evo::Territory territory;
    territory.observe(world);
    const auto fresh = territory.grid(world, world.bounds(), evo::overlay_cell);
    CHECK(fresh.shown == std::vector<std::uint8_t>{2, 5});
    for (const auto &creature : world.creatures()) {
        const auto index = static_cast<std::size_t>(fresh.freshness.index_of(creature.position));
        CHECK(fresh.freshness.values[index] == 1);
        CHECK((fresh.tribes[index] == 2 || fresh.tribes[index] == 5));
    }
    // Unobserved for longer than a minute, every mark has gone stale; the next observation
    // forgets them and marks only where the grazers stand now.
    run(world, static_cast<int>(61 / world.settings().tick_seconds));
    const auto stale = territory.grid(world, world.bounds(), evo::overlay_cell);
    CHECK(stale.freshness.largest() == 0);
    CHECK(stale.shown.empty());
    REQUIRE(world.creatures().size() == 4);
    territory.observe(world);
    CHECK(territory.marks() <= world.creatures().size());
    CHECK(territory.grid(world, world.bounds(), evo::overlay_cell).freshness.largest() == 1);
    territory.clear();
    CHECK(territory.marks() == 0);
}

TEST_CASE("the overlays of two runs of the same world are the same") {
    const auto overlays = [] {
        evo::WorldSettings settings;
        evo::World world(settings, 7, wanderers(3));
        evo::Territory territory;
        for (int tick = 0; tick < 900; ++tick) {
            world.tick();
            territory.observe(world);
        }
        const auto cell = evo::overlay_cell;
        const auto land = territory.grid(world, world.bounds(), cell);
        auto values = evo::food_grid(world, world.bounds(), cell).values;
        values.insert(values.end(), land.freshness.values.begin(), land.freshness.values.end());
        for (const auto tribe : land.tribes)
            values.push_back(tribe);
        for (const auto &call : evo::heard_calls(world))
            values.insert(values.end(), {call.listener.x, call.listener.y, call.caller.x, call.caller.y});
        return values;
    };
    const auto first = overlays();
    CHECK(first == overlays());
    CHECK(std::ranges::any_of(first, [](float value) { return value > 0; }));
}

TEST_CASE("an application observes the territory every tick and forgets it at a restart") {
    evo::Application application(1, wanderers(1));
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    application.advance(0, {}, camera);
    CHECK(application.territory().marks() == 0);
    application.advance(0.5, {}, camera);
    CHECK(application.territory().marks() > 0);
    application.restart();
    CHECK(application.territory().marks() == 0);
    // The OVERLAYS section of the debug menu holds a row per overlay, each with its card.
    for (auto &entry : application.debug_entries())
        if (entry.label == "OVERLAYS")
            entry.action();
    std::vector<std::string> cards;
    for (const auto &entry : application.debug_entries())
        if (entry.card.starts_with("evo.overlay."))
            cards.push_back(entry.card);
    CHECK(cards == std::vector<std::string>{"evo.overlay.territory", "evo.overlay.food", "evo.overlay.light",
                                            "evo.overlay.smoke", "evo.overlay.hearing",
                                            "evo.overlay.energy"});
}
