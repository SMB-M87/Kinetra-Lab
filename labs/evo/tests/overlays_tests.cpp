#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/overlays.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <numeric>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

using namespace evo::testing;

namespace {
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
}

TEST_CASE("a grid lies on whole cells over the part of its area within the bounds") {
    const kinetra::Aabb bounds{{-12, -10}, {12, 10}};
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
    CHECK(evo::largest(evo::smoke_grid(world, world.bounds(), 2)) == 0);
}

TEST_CASE("on endless ground the overlays cover what the view shows, far from the start as well") {
    const std::vector<evo::Founder> founders{{chaser(), 0}};
    auto settings = evo::regions_settings();
    settings.food_at_start = 0;
    evo::World world(settings, 3, founders);
    const kinetra::Vec2 away{-60, 30};
    const auto view = kinetra::Aabb{away, away}.expanded({12, 12});
    REQUIRE_FALSE(view.overlaps(world.bounds()));
    CHECK(total(evo::food_grid(world, view, evo::overlay_cell)) == 0);
    world.scatter_food(away);
    REQUIRE_FALSE(world.food().empty());
    CHECK(total(evo::food_grid(world, view, evo::overlay_cell)) == static_cast<float>(world.food().size()));
    const evo::Territory empty;
    for (const auto &size : {evo::light_grid(world, view, 2).size(), evo::smoke_grid(world, view, 2).size(),
                             empty.grid(world, view, 2).freshness.size()})
        CHECK(size >= 144);
}

TEST_CASE("a heard call links its listener to its living caller") {
    evo::Genome genome{};
    constexpr std::size_t outputs = (evo::senses::count + 1) * evo::hidden_count;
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
    for (const float size : {0.7f, 1.5f}) {
        CAPTURE(size);
        creature.body.size = size;
        CHECK(evo::most_energy(creature, settings) == doctest::Approx(settings.energy_limit * size * size));
        creature.energy = evo::most_energy(creature, settings) / 2;
        CHECK_MESSAGE(evo::energy_share(creature, settings) == doctest::Approx(0.5f),
                      "what a creature can store grows with its mass, as in the world's own cap");
    }
}

TEST_CASE("the territory marks where each tribe's grazers stood and forgets it after a minute") {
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

TEST_CASE("the density grid counts the living per cell of the area (#1202)") {
    const evo::World world(bare(9, 0), 2, wanderers(3));
    const auto grid = evo::density_grid(world, world.bounds(), 4);
    CHECK(total(grid) == static_cast<float>(world.creatures().size()));
    for (const auto &creature : world.creatures())
        CHECK(grid.at(*grid.cell_of(creature.position)) >= 1);
    CHECK(evo::largest(evo::density_grid(world, {{20, 20}, {30, 30}}, 4)) == 0);
}

TEST_CASE("the richness grid gives each cell the ground's own richness, a larger cell their mean, and only a "
          "world whose food follows the ground has one (#632)") {
    auto settings = bare(1, 0);
    settings.half_extents = {24, 16};
    const evo::World plain(settings, 2, wanderers(1));
    CHECK_FALSE(evo::richness_grid(plain, plain.bounds(), 8));
    const std::vector<std::array<int, 2>> cells{{0, 0}, {2, 1}};
    CHECK_FALSE(evo::richness_grid(evo::testing::with_richness(plain, cells, 0.25f, evo::GroundMode::watch),
                                   plain.bounds(), 8));
    const auto world = evo::testing::with_richness(plain, cells, 0.25f);
    const auto grid = evo::richness_grid(world, world.bounds().expanded({50, 50}), 8);
    REQUIRE(grid);
    CHECK(grid->columns() == 6);
    CHECK(grid->rows() == 4);
    for (std::size_t index = 0; index < grid->size(); ++index)
        CHECK(grid->values()[index] == world.ground()->richness(grid->center(grid->cell(index))));
    CHECK(grid->at(*grid->cell_of({4, 4})) == 0.25f);
    CHECK(grid->at(*grid->cell_of({20, 12})) == 0.25f);
    CHECK(grid->at(*grid->cell_of({12, 4})) == 1);
    const auto coarse = evo::richness_grid(world, world.bounds(), 16);
    REQUIRE(coarse);
    CHECK(coarse->at(*coarse->cell_of({4, 4})) == 0.8125f);
    CHECK(coarse->at(*coarse->cell_of({20, 12})) == 0.625f);
}

TEST_CASE(
    "zoomed out, the ground's number counts the worn soil along the edge of the land, also where the edge "
    "cuts its cells in half (#632)") {
    auto settings = bare(1, 0);
    settings.half_extents = {32, 20};
    const evo::World plain(settings, 2, wanderers(1));
    std::vector<std::array<int, 2>> edge;
    for (int column = -4; column < 4; ++column)
        edge.push_back({column, 2});
    const auto world = evo::testing::with_richness(plain, edge, 0);
    const auto single = evo::richness_grid(world, world.bounds(), 8);
    REQUIRE(single);
    CHECK(single->at(*single->cell_of({4, 18})) == 0);
    const auto joined = evo::richness_grid(world, world.bounds(), 32);
    REQUIRE(joined);
    const float by_cell = 2.f / 3, by_area = 0.8f;
    const float worn = joined->at(*joined->cell_of({4, 4}));
    CHECK(worn >= by_cell - 1e-4f);
    CHECK(worn <= by_area + 1e-4f);
    CHECK(joined->at(*joined->cell_of({4, -4})) == 1);
}

namespace {
evo::World large_world_with_ground() {
    auto settings = evo::regions_settings();
    settings.ground.mode = evo::GroundMode::on;
    return {settings, 2, wanderers(1)};
}

float number_at(const evo::World &world, kinetra::Aabb view, float cell, kinetra::Vec2 point) {
    const auto grid = evo::richness_grid(world, view, cell);
    REQUIRE(grid);
    const auto found = grid->cell_of(point);
    REQUIRE(found);
    return grid->at(*found);
}
}

TEST_CASE("in the large world the ground's numbers are those of each place, and a joined square that holds "
          "several places averages them (#632)") {
    const auto world = large_world_with_ground();
    const kinetra::Aabb view{{-256, -128}, {128, 256}};
    for (const float cell : {8.f, 16.f, 32.f}) {
        CAPTURE(cell);
        CHECK(number_at(world, view, cell, {-50, 100}) == doctest::Approx(0.6));
        CHECK(number_at(world, view, cell, {-120, 10}) == doctest::Approx(1.5));
        CHECK(number_at(world, view, cell, {-50, 10}) == doctest::Approx(1));
    }
    const double maze = 12 * 8, rift = 4 * 4, all = 16 * 16;
    CHECK(number_at(world, view, 128, {-50, 100}) ==
          doctest::Approx((maze * 0.6 + rift * 1.5 + (all - maze - rift)) / all));
}

TEST_CASE("a square of the ground keeps its number when the view moves and cuts through it (#632)") {
    const auto world =
        evo::testing::with_richness(large_world_with_ground(), {{-7, 5}, {-2, 1}, {0, 4}}, 0.25f);
    const kinetra::Aabb view{{-150, -10}, {20, 140}}, moved{{-139, 3}, {31, 153}};
    for (const float cell : {8.f, 16.f, 32.f, 64.f}) {
        CAPTURE(cell);
        for (const kinetra::Vec2 point : {kinetra::Vec2{-52, 44}, {-12, 12}, {4, 36}, {-60, 90}})
            CHECK(number_at(world, view, cell, point) == number_at(world, moved, cell, point));
    }
}

TEST_CASE("a joined square of the ground is the mean of the numbers its cells show one by one, on every edge "
          "and corner of the land and in a view that cuts through it (#632)") {
    auto settings = bare(1, 0);
    settings.half_extents = {34, 17};
    const evo::World plain(settings, 2, wanderers(1));
    const auto world = evo::testing::with_richness(
        plain, {{-5, -3}, {-5, 0}, {-1, -3}, {0, 1}, {2, 2}, {4, -1}, {4, 2}}, 0.25f);
    const auto single = evo::richness_grid(world, world.bounds(), 8);
    REQUIRE(single);
    CHECK(single->size() == 60);
    for (const float cell : {16.f, 32.f, 64.f})
        for (const kinetra::Aabb view : {world.bounds(), kinetra::Aabb{{-30, -9}, {-3, 13}}}) {
            CAPTURE(cell);
            const auto joined = evo::richness_grid(world, view, cell);
            REQUIRE(joined);
            std::vector<double> sums(joined->size()), counts(joined->size());
            for (std::size_t index = 0; index < single->size(); ++index)
                if (const auto at = joined->cell_of(single->center(single->cell(index)))) {
                    sums[joined->index(*at)] += static_cast<double>(single->values()[index]);
                    counts[joined->index(*at)] += 1;
                }
            for (std::size_t index = 0; index < joined->size(); ++index) {
                CAPTURE(index);
                REQUIRE(counts[index] > 0);
                CHECK(joined->values()[index] == doctest::Approx(sums[index] / counts[index]));
            }
        }
}

TEST_CASE("the walks keep the last six seconds of each living creature's places, and nothing in the world "
          "(#1202)") {
    evo::World world(bare(4, 0), 2, wanderers(1)), alone(bare(4, 0), 2, wanderers(1));
    evo::Walks walks;
    walks.observe(world);
    const auto id = world.creatures().front().id;
    CHECK(walks.of(id) == std::vector{world.creatures().front().position});
    CHECK(walks.of(9999).empty());
    std::vector<kinetra::Vec2> places{world.creatures().front().position};
    const int every = evo::ticks_per_second(world.settings()) / evo::Walks::steps_per_second;
    for (int tick = 1; tick <= every * 20; ++tick) {
        world.tick();
        alone.tick();
        walks.observe(world);
        if (tick % every == 0 && !world.creatures().empty() && world.creatures().front().id == id)
            places.push_back(world.creatures().front().position);
    }
    REQUIRE(world.creatures().front().id == id);
    const auto path = walks.of(id);
    CHECK(path.size() == evo::Walks::steps);
    CHECK(std::equal(path.rbegin(), path.rend(), places.rbegin()));
    CHECK(world.fingerprint() == alone.fingerprint());
    walks.clear();
    CHECK(walks.of(id).empty());
}

TEST_CASE("the family links join every living child to its living parent, once (#1202)") {
    auto settings = bare(3, 0);
    settings.food_at_start = 200;
    settings.food_per_second = 40;
    evo::World world(settings, 3, wanderers(1));
    CHECK(evo::family_links(world).empty());
    std::size_t most = 0;
    for (int second = 0; second < 60; ++second) {
        run(world, evo::ticks_per_second(world.settings()));
        const auto links = evo::family_links(world);
        most = std::max(most, links.size());
        const auto lives = [&](std::uint32_t id) {
            return std::ranges::any_of(world.creatures(),
                                       [id](const evo::Creature &creature) { return creature.id == id; });
        };
        std::set<std::uint32_t> children;
        for (const auto &link : links) {
            CHECK(link.parent != link.child);
            CHECK(lives(link.parent));
            const auto child = std::ranges::find(world.creatures(), link.child, &evo::Creature::id);
            REQUIRE(child != world.creatures().end());
            CHECK(child->parent == link.parent);
            CHECK_MESSAGE(children.insert(link.child).second, "no child is joined twice");
        }
        CHECK(static_cast<std::size_t>(std::ranges::count_if(world.creatures(), [&](const auto &creature) {
                  return creature.parent != creature.id && lives(creature.parent);
              })) == links.size());
    }
    CHECK(most > 0);
}

TEST_CASE("the density grid misses nobody, wherever in the world a creature stands, a wall's corner too "
          "(#1202)") {
    const std::vector<evo::Founder> runners{{steady(1, 0), 0}, {steady(1, 0.2f), 1}};
    auto settings = bare(40, 0);
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    evo::World world(settings, 6, runners);
    for (int second = 0; second < 40; ++second) {
        run(world, evo::ticks_per_second(world.settings()));
        const float cell = evo::overlay_cell_for(world.bounds());
        CHECK(total(evo::density_grid(world, world.bounds(), cell)) ==
              static_cast<float>(world.creatures().size()));
    }
}

TEST_CASE("a trail belongs to its creature: it starts where the creature was born and ends within half a "
          "second's walk of it, through births, deaths and released hunters (#1202)") {
    auto settings = bare(4, 0);
    settings.food_at_start = 200;
    settings.food_per_second = 40;
    settings.lifespan = 20;
    evo::World world(settings, 3, wanderers(2));
    evo::Walks walks;
    walks.observe(world);
    std::mt19937 random(8);
    const evo::Founder hunter{evo::Brain::random(random, 0.6f), 3, evo::Role::hunter};
    std::unordered_map<std::uint32_t, kinetra::Vec2> born;
    for (const auto &creature : world.creatures())
        born.emplace(creature.id, creature.position);
    const int ticks = evo::ticks_per_second(world.settings());
    const float step = world.settings().max_speed * evo::size_range[1] / evo::Walks::steps_per_second;
    std::size_t young = 0;
    for (int tick = 1; tick <= 40 * ticks; ++tick) {
        if (tick == 10 * ticks)
            CHECK(world.release_hunters({0, 0}, hunter) > 0);
        world.tick();
        walks.observe(world);
        for (const auto &creature : world.creatures())
            born.try_emplace(creature.id, creature.position);
        if (tick % 7 != 0)
            continue;
        for (const auto &creature : world.creatures()) {
            CAPTURE(tick);
            CAPTURE(creature.id);
            const auto path = walks.of(creature.id);
            CHECK(path.size() <= evo::Walks::steps);
            if (path.empty())
                continue;
            CHECK(kinetra::distance(path.back(), creature.position) <= step);
            if (path.size() < evo::Walks::steps) {
                CHECK(kinetra::distance(path.front(), born.at(creature.id)) <= step);
                ++young;
            }
        }
    }
    CHECK(young > 0);
    CHECK(world.tally().births > 0);
    CHECK(world.tally().starved + world.tally().aged > 0);
}

namespace {
evo::World worn(const std::vector<evo::RoadSquare> &squares, evo::RoadMode mode = evo::RoadMode::on) {
    auto settings = bare(1, 0);
    settings.half_extents = {48, 24};
    settings.settling = true;
    settings.material_per_second = 0;
    return with_wear(evo::World(settings, 3, std::vector<evo::Founder>{{steady(0, 0), 0}}), squares, mode);
}

std::vector<evo::RoadSquare> row_of(int low, int high, int row, float wear) {
    std::vector<evo::RoadSquare> squares;
    for (int column = low; column <= high; ++column)
        squares.push_back({column, row, wear});
    return squares;
}

float strongest_near(const std::vector<evo::RoadLine> &lines, kinetra::Vec2 at) {
    float shown = 0;
    for (const auto &line : lines)
        for (const auto &point : line.points)
            if (kinetra::distance(point.at, at) < 1.5f)
                shown = std::max(shown, point.shown);
    return shown;
}

void seconds_later(evo::World &world, int seconds) {
    run(world, seconds * evo::ticks_per_second(world.settings()));
}
}

TEST_CASE(
    "a worn strip gives one line along it with its wear, and only in a world whose roads are on (#580)") {
    const auto strip = row_of(-6, 6, 2, 5);
    const auto world = worn(strip);
    evo::RoadLines lines;
    lines.observe(world);
    const auto shown = lines.at(world.seconds());
    REQUIRE(shown.size() == 1);
    CHECK_FALSE(shown[0].closed);
    REQUIRE(shown[0].points.size() > 5);
    for (const auto &point : shown[0].points) {
        CHECK(point.at.y == doctest::Approx(5));
        CHECK(point.wear == doctest::Approx(5).epsilon(0.01));
        CHECK(point.shown == 1);
    }
    lines.clear();
    CHECK(lines.at(world.seconds()).empty());

    for (const auto &silent : {worn(strip, evo::RoadMode::watch), evo::testing::one_line(),
                               worn(row_of(-6, 6, 2, evo::RoadLines::least_wear / 2))}) {
        evo::RoadLines none;
        none.observe(silent);
        CHECK(none.at(silent.seconds()).empty());
    }
}

TEST_CASE(
    "the lines of the roads are surveyed once a simulated second, however often they are asked for, and "
    "leave the world alone (#580)") {
    const auto strip = row_of(-6, 6, 2, 5);
    auto world = worn(strip), alone = worn(strip);
    evo::RoadLines lines;
    lines.observe(world);
    const auto first = lines.surveys();
    for (int tick = 0; tick < 5 * evo::ticks_per_second(world.settings()); ++tick) {
        world.tick();
        alone.tick();
        for (int frame = 0; frame < 3; ++frame)
            lines.observe(world);
    }
    CHECK(lines.surveys() - first == 5);
    CHECK(world.fingerprint() == alone.fingerprint());
    CHECK(stored(world) == stored(alone));
    seconds_later(world, 40);
    lines.observe(world);
    CHECK(lines.surveys() - first == 6);
}

TEST_CASE("a road that vanishes fades out and one that appears fades in, without a jump (#580)") {
    const kinetra::Vec2 old_place{1, 5}, new_place{1, -15}, lasting{-31, 5};
    auto before = row_of(-20, -12, 2, 5), after = before;
    for (int column = -5; column <= 5; ++column) {
        before.push_back({column, 2, 5});
        after.push_back({column, -8, 5});
    }
    auto world = worn(before), next = worn(after);
    evo::RoadLines lines;
    lines.observe(world);
    seconds_later(next, 1);
    lines.observe(next);
    float fading = 1, coming = 0;
    const int frames = 30;
    for (int second = 0; second < 4; ++second) {
        for (int frame = 0; frame <= frames; ++frame) {
            const auto shown = lines.at(next.seconds() + static_cast<double>(frame) / frames);
            const float old_one = strongest_near(shown, old_place),
                        new_one = strongest_near(shown, new_place);
            CHECK(old_one <= fading);
            CHECK(fading - old_one < 0.05f);
            CHECK(new_one >= coming);
            CHECK(new_one - coming < 0.05f);
            CHECK(strongest_near(shown, lasting) == 1);
            fading = old_one;
            coming = new_one;
        }
        seconds_later(next, 1);
        lines.observe(next);
    }
    CHECK(fading == 0);
    CHECK(coming == 1);
    CHECK(lines.at(next.seconds()).size() == 2);
}

TEST_CASE("on ground worn all over the lines follow the busiest ways (#580)") {
    std::vector<evo::RoadSquare> ground;
    for (int column = -14; column <= 14; ++column)
        for (int row = -9; row <= 9; ++row) {
            const auto from_the_edge =
                static_cast<float>(std::min(15 - std::abs(column), 10 - std::abs(row)));
            ground.push_back(
                {column, row, (row == -4 || row == 5 ? 20.f : 6.f) * std::min(1.f, from_the_edge / 4)});
        }
    const auto world = worn(ground);
    evo::RoadLines lines;
    lines.observe(world);
    const auto shown = lines.at(world.seconds());
    std::set<int> rows;
    for (const auto &line : shown)
        for (const auto &point : line.points)
            if (std::abs(point.at.x) < 18) {
                const float away = std::min(std::abs(point.at.y + 7), std::abs(point.at.y - 11));
                CHECK(away < 1.5f);
                rows.insert(point.at.y < 0 ? -4 : 5);
            }
    CHECK(rows == std::set{-4, 5});
}

TEST_CASE("an application follows its world's roads, and a restart begins them anew (#580)") {
    evo::Application application(worn(row_of(-6, 6, 2, 5)));
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    CHECK(application.road_lines().at(application.world().seconds()).size() == 1);
    const auto first = application.road_lines().surveys();
    for (int frame = 0; frame < 120; ++frame)
        application.advance(1. / 60, {}, camera);
    CHECK(application.road_lines().surveys() - first == 2);
    application.restart();
    CHECK(application.road_lines().surveys() == 1);
    const auto anew = application.road_lines().at(application.world().seconds());
    REQUIRE(anew.size() == 1);
    CHECK(anew[0].points[0].shown == 1);
}

namespace {
float drawn_at(const std::vector<evo::RoadLine> &lines, kinetra::Vec2 place) {
    float shown = 0;
    for (const auto &line : lines) {
        const auto count = line.points.size();
        for (std::size_t at = 0; count > 1 && at + (line.closed ? 0 : 1) < count; ++at) {
            const auto &from = line.points[at], &to = line.points[(at + 1) % count];
            const auto along = to.at - from.at;
            const float length = kinetra::dot(along, along);
            const float share =
                length > 0 ? std::clamp(kinetra::dot(place - from.at, along) / length, 0.f, 1.f) : 0.f;
            if (kinetra::distance(from.at + along * share, place) < 0.5f)
                shown = std::max(shown, kinetra::lerp(from.shown, to.shown, share));
        }
    }
    return shown;
}

std::vector<kinetra::Vec2> middles_of(const std::vector<evo::RoadLine> &lines) {
    std::vector<kinetra::Vec2> middles;
    for (const auto &line : lines)
        for (std::size_t at = 0; at + (line.closed ? 0 : 1) < line.points.size(); ++at)
            middles.push_back(
                kinetra::lerp(line.points[at].at, line.points[(at + 1) % line.points.size()].at, 0.5f));
    return middles;
}

std::vector<evo::RoadSquare> in_order(std::vector<evo::RoadSquare> squares) {
    std::ranges::sort(squares, {}, &evo::RoadSquare::place);
    return squares;
}

evo::RoadLines lines_of(const evo::World &world) {
    evo::RoadLines lines;
    lines.observe(world);
    return lines;
}
}

TEST_CASE("a way shows from a wear of a half, and not below it (#580)") {
    const auto count = [](float wear) {
        const auto world = worn(row_of(-6, 6, 2, wear));
        return lines_of(world).at(world.seconds()).size();
    };
    CHECK(count(0.5f) == 1);
    CHECK(count(0.49f) == 0);
}

TEST_CASE("a way that shows keeps showing until it is worn less than the ground around it (#580)") {
    const auto among = [](float way) {
        std::vector<evo::RoadSquare> ground;
        for (int column = -14; column <= 14; ++column)
            for (int row = -9; row <= 9; ++row) {
                const float edge = static_cast<float>(std::min(15 - std::abs(column), 10 - std::abs(row)));
                ground.push_back({column, row, (row == 0 ? way : 1.f) * 6 * std::min(1.f, edge / 5)});
            }
        return worn(ground);
    };
    const kinetra::Vec2 middle{1, 1};
    const auto clear = among(1.2f), faint = among(1.06f);
    auto fainter = among(1.06f), faintest = among(0.85f);
    CHECK(drawn_at(lines_of(clear).at(clear.seconds()), middle) == 1);
    CHECK(drawn_at(lines_of(faint).at(faint.seconds()), middle) == 0);

    auto lines = lines_of(clear);
    seconds_later(fainter, 1);
    lines.observe(fainter);
    seconds_later(fainter, 4);
    lines.observe(fainter);
    CHECK(drawn_at(lines.at(fainter.seconds()), middle) == 1);
    seconds_later(faintest, 6);
    lines.observe(faintest);
    seconds_later(faintest, 4);
    lines.observe(faintest);
    CHECK(drawn_at(lines.at(faintest.seconds() + 1), middle) == 0);
}

TEST_CASE("a strip that breaks and closes again does so without a jump, and its ends stay (#580)") {
    const auto whole = row_of(-14, 14, 2, 5);
    auto broken = row_of(-14, -5, 2, 5);
    std::ranges::copy(row_of(5, 14, 2, 5), std::back_inserter(broken));
    auto closed = worn(whole), open = worn(broken);
    auto lines = lines_of(closed);
    const auto places = middles_of(lines.at(closed.seconds()));
    REQUIRE(places.size() > 20);
    std::vector<float> last(places.size(), 1);
    for (int second = 1; second <= 12; ++second) {
        seconds_later(closed, 1);
        seconds_later(open, 1);
        lines.observe(second <= 6 ? open : closed);
        for (int frame = 0; frame <= 10; ++frame) {
            const auto shown = lines.at(open.seconds() + frame / 10.);
            for (std::size_t at = 0; at < places.size(); ++at) {
                CAPTURE(second);
                CAPTURE(places[at].x);
                const float here = drawn_at(shown, places[at]);
                CHECK(std::abs(here - last[at]) < 0.11f);
                if (std::abs(places[at].x) > 14)
                    CHECK(here == 1);
                last[at] = here;
            }
        }
        if (second == 5)
            CHECK(drawn_at(lines.at(open.seconds()), {1, 5}) == 0);
    }
    CHECK(std::ranges::all_of(last, [](float shown) { return shown == 1; }));
}

TEST_CASE("a road that goes round in a ring fades out all the way round (#580)") {
    std::vector<evo::RoadSquare> ring;
    for (int column = -6; column <= 6; ++column)
        for (int row = -6; row <= 6; ++row)
            if (std::max(std::abs(column), std::abs(row)) == 6)
                ring.push_back({column, row, 5});
    auto world = worn(ring), bare_again = worn({{20, 0, 0.1f}});
    auto lines = lines_of(world);
    const auto before = lines.at(world.seconds());
    REQUIRE(before.size() == 1);
    REQUIRE(before[0].closed);
    const auto places = middles_of(before);
    seconds_later(bare_again, 1);
    lines.observe(bare_again);
    const auto fading = lines.at(bare_again.seconds());
    for (const auto place : places) {
        CAPTURE(place.x);
        CAPTURE(place.y);
        CHECK(drawn_at(fading, place) == doctest::Approx(1));
    }
    seconds_later(bare_again, 3);
    lines.observe(bare_again);
    const auto gone = lines.at(bare_again.seconds() + 1);
    for (const auto place : places)
        CHECK(drawn_at(gone, place) == 0);
}

TEST_CASE("a road stays in full sight while a way that joins it goes and comes back (#580)") {
    const auto road = row_of(-14, 14, 0, 5);
    auto joined = road;
    for (int row = 1; row <= 9; ++row)
        joined.push_back({0, row, 5});
    auto with_way = worn(in_order(joined)), without = worn(road);
    auto lines = lines_of(with_way);
    for (int second = 1; second <= 8; ++second) {
        seconds_later(with_way, 1);
        seconds_later(without, 1);
        lines.observe(second % 2 == 1 ? without : with_way);
        for (int frame = 0; frame <= 10; ++frame) {
            const auto shown = lines.at(without.seconds() + frame / 10.);
            for (const float x : {-23.f, -15.f, -7.f, -5.f, -3.f, 5.f, 7.f, 9.f, 17.f, 25.f}) {
                CAPTURE(second);
                CAPTURE(frame);
                CAPTURE(x);
                CHECK(strongest_near(shown, {x, 1.4f}) == doctest::Approx(1));
            }
        }
    }
}

TEST_CASE("a road that shifts by less than a unit slides there in a second, in full sight (#580)") {
    const auto lane = row_of(-10, 10, 2, 5);
    auto wider = lane;
    std::ranges::copy(row_of(-10, 10, 3, 2), std::back_inserter(wider));
    auto before = worn(lane), after = worn(in_order(wider));
    const auto height = [](const std::vector<evo::RoadLine> &lines) {
        for (const auto &line : lines)
            for (const auto &point : line.points)
                if (std::abs(point.at.x) < 2 && point.shown == 1)
                    return point.at.y;
        return 0.f;
    };
    auto lines = lines_of(before);
    seconds_later(after, 1);
    const float target = height(lines_of(after).at(after.seconds()));
    REQUIRE(target > 5.1f);
    REQUIRE(target < 6);
    lines.observe(after);
    CHECK(height(lines.at(after.seconds())) == doctest::Approx(5));
    CHECK(height(lines.at(after.seconds() + 0.5)) == doctest::Approx((5 + target) / 2));
    CHECK(height(lines.at(after.seconds() + 1)) == doctest::Approx(target));
}

TEST_CASE(
    "a survey changes nothing at its own moment: every piece of road is still there, at its own strength "
    "(#580)") {
    std::mt19937 random(580);
    std::uniform_int_distribution<int> any(0, 9);
    const auto ground = [&] {
        std::vector<evo::RoadSquare> squares;
        for (const int row : {-7, 0, 7})
            for (int column = -14; column <= 14; ++column)
                if (any(random) > 0)
                    squares.push_back({column, row + (any(random) == 0 ? 1 : 0), 5});
        for (const int column : {-14, 0, 14})
            for (int row = -6; row <= 6; ++row)
                if (row != 0 && row != 1 && any(random) > 0)
                    squares.push_back({column, row, 5});
        std::ranges::sort(squares, {}, &evo::RoadSquare::place);
        const auto same = std::ranges::unique(squares, {}, &evo::RoadSquare::place);
        squares.erase(same.begin(), same.end());
        return worn(squares);
    };
    const auto pieces_of = [](const std::vector<evo::RoadLine> &lines) {
        std::set<std::array<float, 6>> pieces;
        for (const auto &line : lines)
            for (std::size_t at = 0; at + (line.closed ? 0 : 1) < line.points.size(); ++at) {
                auto from = line.points[at], to = line.points[(at + 1) % line.points.size()];
                if (from.at == to.at || from.shown + to.shown <= 0)
                    continue;
                CHECK(from.shown == to.shown);
                if (std::pair{from.at.x, from.at.y} > std::pair{to.at.x, to.at.y})
                    std::swap(from, to);
                pieces.insert({from.at.x, from.at.y, to.at.x, to.at.y, from.shown, to.shown});
            }
        return pieces;
    };
    evo::RoadLines lines;
    std::size_t fading = 0;
    for (int second = 0; second < 15; ++second) {
        auto world = ground();
        seconds_later(world, second);
        const auto before = pieces_of(lines.at(world.seconds()));
        lines.observe(world);
        const auto after = pieces_of(lines.at(world.seconds()));
        CAPTURE(second);
        if (second > 0)
            CHECK((before == after));
        fading += static_cast<std::size_t>(
            std::ranges::count_if(after, [](const auto &piece) { return piece[4] < 1; }));
    }
    CHECK(fading > 50);
}

TEST_CASE("a road that moves aside by a square is in sight all the time (#580)") {
    auto here = worn(row_of(-10, 10, 2, 5)), aside = worn(row_of(-10, 10, 3, 5));
    auto lines = lines_of(here);
    for (int second = 1; second <= 5; ++second) {
        seconds_later(aside, 1);
        lines.observe(aside);
        for (int frame = 0; frame <= 10; ++frame) {
            const auto shown = lines.at(aside.seconds() + frame / 10.);
            CHECK(std::max(drawn_at(shown, {1, 5}), drawn_at(shown, {1, 7})) == 1);
        }
    }
    CHECK(drawn_at(lines.at(aside.seconds()), {1, 5}) == 0);
    CHECK(drawn_at(lines.at(aside.seconds()), {1, 7}) == 1);
}

namespace {
std::vector<evo::RoadSquare> uneven_row(int low, int high, int row, float most, float least) {
    auto squares = row_of(low, high, row, least);
    for (std::size_t at = 0; at < squares.size(); at += 3)
        squares[at].wear = most;
    return squares;
}

float wear_at(const std::vector<evo::RoadLine> &lines, float x) {
    for (const auto &line : lines)
        for (std::size_t at = 0; at + 1 < line.points.size(); ++at) {
            auto from = line.points[at], to = line.points[at + 1];
            if (from.at.x > to.at.x)
                std::swap(from, to);
            if (from.at.x <= x && x < to.at.x)
                return kinetra::lerp(from.wear, to.wear, (x - from.at.x) / (to.at.x - from.at.x));
        }
    return 0;
}
}

TEST_CASE("a way is a road only where the ground under it is worn enough, not near a busier square (#580)") {
    const auto trace = worn(uneven_row(-14, 14, 2, 2.2f, 1));
    const float road_from = trace.settings().roads.road_from;
    std::size_t pieces = 0;
    for (const auto &line : lines_of(trace).at(trace.seconds()))
        for (std::size_t at = 0; at + 1 < line.points.size(); ++at) {
            CAPTURE(line.points[at].at.x);
            CHECK((line.points[at].wear + line.points[at + 1].wear) / 2 < road_from);
            ++pieces;
        }
    CHECK(pieces > 20);

    auto halves = row_of(-14, -1, 2, 5);
    std::ranges::copy(uneven_row(0, 14, 2, 2.2f, 1), std::back_inserter(halves));
    const auto both = worn(halves);
    const auto shown = lines_of(both).at(both.seconds());
    for (float x = -24; x < 24; x += 0.5f) {
        CAPTURE(x);
        if (x < -3)
            CHECK(wear_at(shown, x) == doctest::Approx(5).epsilon(0.01));
        if (x > 3)
            CHECK(wear_at(shown, x) < road_from);
    }
}

TEST_CASE("the wear along a way follows the ground in a second, without a jump (#580)") {
    auto one = worn(uneven_row(-14, 14, 2, 2.2f, 1)), other = worn(uneven_row(-14, 14, 2, 1, 4));
    auto lines = lines_of(one);
    std::vector<float> last;
    for (float x = -20; x <= 20; x += 0.5f)
        last.push_back(wear_at(lines.at(one.seconds()), x));
    const auto start = last;
    constexpr int frames = 20;
    float most_moved = 0;
    for (int second = 1; second <= 4; ++second) {
        seconds_later(one, 1);
        seconds_later(other, 1);
        lines.observe(second % 2 == 1 ? other : one);
        for (int frame = 0; frame <= frames; ++frame) {
            const auto shown = lines.at(one.seconds() + static_cast<double>(frame) / frames);
            for (std::size_t at = 0; at < last.size(); ++at) {
                const float x = -20 + 0.5f * static_cast<float>(at);
                CAPTURE(second);
                CAPTURE(frame);
                CAPTURE(x);
                const float here = wear_at(shown, x);
                CHECK(std::abs(here - last[at]) < 4.f / frames);
                CHECK(drawn_at(shown, {x, 5}) == 1);
                most_moved = std::max(most_moved, std::abs(here - start[at]));
                last[at] = here;
            }
        }
    }
    CHECK(most_moved > 1.5f);
    for (std::size_t at = 0; at < last.size(); ++at)
        CHECK(last[at] == doctest::Approx(start[at]).epsilon(0.01));
}
