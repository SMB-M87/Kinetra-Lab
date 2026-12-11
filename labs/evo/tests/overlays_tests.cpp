#include "evo/application.h"
#include "evo/overlays.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <stdexcept>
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
    return std::accumulate(grid.values().begin(), grid.values().end(), 0.f);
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
    // The area within the bounds runs from (-5, -10) to (12, 3): from the corner of the cell of
    // the one to the far corner of the cell of the other.
    const auto grid = evo::grid_over({{-5, -30}, {30, 3}}, bounds, 4);
    CHECK(grid.bounds().min.x == -8);
    CHECK(grid.bounds().min.y == -12);
    CHECK(grid.bounds().max.x == 16);
    CHECK(grid.bounds().max.y == 4);
    CHECK(grid.columns() == 6);
    CHECK(grid.rows() == 4);
    CHECK(grid.cell_of({-7.9f, -11.9f}) == kinetra::GridCell{0, 0});
    CHECK_FALSE(grid.cell_of({17, 0}).has_value());
    CHECK(evo::largest(grid) == 0);
    const auto apart = evo::grid_over({{20, 20}, {30, 30}}, bounds, 4);
    CHECK(apart.size() == 1);
    CHECK(evo::largest(apart) == 0);
    CHECK_THROWS_AS(evo::grid_over(bounds, bounds, 0), std::invalid_argument);
}

TEST_CASE("an overlay's cells grow by doubling until the grid stays within its limit") {
    CHECK(evo::overlay_cell_for({{-32, -20}, {32, 20}}) == evo::overlay_cell);
    const kinetra::Aabb far{{-2000, -1500}, {2000, 1500}};
    const float cell = evo::overlay_cell_for(far);
    CHECK(cell > evo::overlay_cell);
    CHECK(std::fmod(cell, evo::overlay_cell) == 0);
    CHECK(evo::grid_over(far, far, cell).size() <= evo::overlay_cell_limit);
    CHECK(evo::grid_over(far, far, cell / 2).size() > evo::overlay_cell_limit);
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
        CHECK(grid.at(*grid.cell_of(piece)) >= 1);
    // A grid over the left half of the meadow ends with the column of cells at x = 0, which
    // reaches to x = overlay_cell: it counts only the pieces left of that.
    const kinetra::Aabb left{world.bounds().min, {0, world.bounds().max.y}};
    const auto half = evo::food_grid(world, left, evo::overlay_cell);
    CHECK(total(half) == static_cast<float>(std::ranges::count_if(
                             world.food(), [](kinetra::Vec2 piece) { return piece.x < evo::overlay_cell; })));
}

TEST_CASE("the light grid marks the cells a burning fire lights, and is dark without one") {
    const auto settings = fire_finders();
    const std::vector<evo::Founder> founders{{chaser(), 0}};
    evo::World world(settings, 5, founders);
    CHECK(evo::largest(evo::light_grid(world, world.bounds(), evo::overlay_cell)) == 0);
    CHECK(evo::largest(evo::smoke_grid(world, world.bounds(), evo::overlay_cell)) == 0);
    for (int tick = 0; tick < 240 * 60 && world.tally().fires_lit == 0; ++tick)
        world.tick();
    REQUIRE(world.tally().fires_lit > 0);
    const auto grid = evo::light_grid(world, world.bounds(), 2);
    CHECK(evo::largest(grid) == 1);
    for (std::size_t index = 0; index < grid.size(); ++index)
        CHECK((grid.values()[index] == 1) == world.lit(grid.center(grid.cell(index))));
    // No kiln works in a world of fire alone.
    CHECK(evo::largest(evo::smoke_grid(world, world.bounds(), 2)) == 0);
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
        const auto cell = fresh.freshness.cell_of(creature.position);
        REQUIRE(cell.has_value());
        CHECK(fresh.freshness.at(*cell) == 1);
        CHECK((fresh.tribes.at(*cell) == 2 || fresh.tribes.at(*cell) == 5));
    }
    // Unobserved for longer than a minute, every mark has gone stale; the next observation
    // forgets them and marks only where the grazers stand now.
    run(world, static_cast<int>(61 / world.settings().tick_seconds));
    const auto stale = territory.grid(world, world.bounds(), evo::overlay_cell);
    CHECK(evo::largest(stale.freshness) == 0);
    CHECK(stale.shown.empty());
    REQUIRE(world.creatures().size() == 4);
    territory.observe(world);
    CHECK(territory.marks() <= world.creatures().size());
    CHECK(evo::largest(territory.grid(world, world.bounds(), evo::overlay_cell).freshness) == 1);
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
        const auto food = evo::food_grid(world, world.bounds(), cell);
        std::vector<float> values(food.values().begin(), food.values().end());
        values.insert(values.end(), land.freshness.values().begin(), land.freshness.values().end());
        for (const auto tribe : land.tribes.values())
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
