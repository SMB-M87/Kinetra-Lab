#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/inspection.h"
#include "evo/ladder.h"
#include "evo/observatory.h"
#include "evo/open_world.h"
#include "evo/regions.h"
#include "evo/saves.h"
#include "evo/tick_systems.h"
#include "evo/world.h"
#include "record_lines.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {
using evo::Habitat;
using evo::Region;
using evo::testing::steady;
using evo::testing::stored;

constexpr kinetra::Aabb whole_map{{-170, -70}, {70, 170}};
constexpr float tile = evo::OpenTerrain::tile_size;

evo::World line_from(Region start, std::uint32_t seed) {
    return {evo::regions_settings(start), seed, evo::graduate_founders(evo::stored_schools())};
}
evo::World line_from(Region start, std::uint32_t seed, bool carcasses) {
    auto settings = evo::regions_settings(start);
    settings.carcasses.on = carcasses;
    return {settings, seed, evo::graduate_founders(evo::stored_schools())};
}
std::vector<std::pair<Region, bool>> starts_with_and_without_carcasses() {
    std::vector<std::pair<Region, bool>> starts;
    for (const bool carcasses : {false, true})
        for (const auto start : evo::all_regions)
            starts.emplace_back(start, carcasses);
    return starts;
}

evo::World again(const std::string &text, const evo::WorldSettings &rules) {
    std::istringstream in(text);
    return evo::World::restored(in, rules);
}

bool holds(kinetra::Aabb box, kinetra::Vec2 point) {
    return point.x > box.min.x && point.x < box.max.x && point.y > box.min.y && point.y < box.max.y;
}

bool blocked(const evo::World &world, kinetra::Vec2 point, float radius) {
    constexpr float slack = 0.001f;
    const kinetra::Vec2 reach{radius - slack, radius - slack};
    const auto near = kinetra::Aabb{point, point}.expanded({radius, radius});
    for (const auto &wall : evo::region_walls(near))
        if (holds(wall.expanded(reach), point))
            return true;
    if (const auto gate = world.rift_gate();
        gate && (holds(gate->expanded(reach), point) || holds(evo::region_place(Region::rift).area, point)))
        return true;
    bool on_rock = false;
    world.open_terrain()->each(near, [&](const evo::OpenTile &square) {
        on_rock |= square.rock.radius > 0 &&
                   kinetra::distance(point, square.rock.position) < square.rock.radius + radius - slack;
    });
    return on_rock;
}

struct Walker {
    kinetra::Vec2 position, heading;
    float size{1};
};

std::string hex(float value) {
    std::ostringstream out;
    evo::record::put_float(out, value);
    return out.str();
}

std::string edited(const std::string &text, const std::string &key,
                   const std::function<void(std::size_t, std::vector<std::string> &)> &edit) {
    std::istringstream in(text);
    std::string out;
    std::size_t index = 0;
    for (std::string line; std::getline(in, line);) {
        if (line.starts_with(key + ' ')) {
            std::istringstream words(line);
            std::vector<std::string> parts{std::istream_iterator<std::string>(words), {}};
            edit(index++, parts);
            line.clear();
            for (const auto &part : parts)
                line += (line.empty() ? "" : " ") + part;
        }
        out += line + '\n';
    }
    REQUIRE(index > 0);
    return out;
}

constexpr std::size_t carried_word = 10, position_word = 15;

std::string with_walkers(const std::string &text, std::span<const Walker> walkers, float speed) {
    return edited(text, "c", [&](std::size_t index, std::vector<std::string> &parts) {
        const auto &walker = walkers[index];
        const std::array numbers{walker.position.x,        walker.position.y, walker.heading.x * speed,
                                 walker.heading.y * speed, walker.heading.x,  walker.heading.y};
        for (std::size_t number = 0; number < numbers.size(); ++number)
            parts[position_word + number] = hex(numbers[number]);
    });
}

evo::WorldSettings walking() {
    auto settings = evo::testing::bare(1, 0);
    settings.half_extents = {32, 20};
    settings.habitat = Habitat::regions;
    settings.bodies = false;
    settings.rest_cost = settings.speed_cost = settings.call_cost = 0;
    settings.lifespan = 100'000;
    return settings;
}

evo::World walking_world(std::span<const Walker> walkers, evo::WorldSettings settings) {
    settings.founders = settings.population_limit = static_cast<int>(walkers.size());
    std::vector<evo::Founder> founders;
    for (const auto &walker : walkers)
        founders.push_back({.brain = steady(1, 0), .body = {.size = walker.size}});
    const evo::World world(settings, 1, founders);
    return again(with_walkers(stored(world), walkers, settings.max_speed), settings);
}

std::vector<kinetra::Aabb> all_walls(const evo::World &world) {
    auto walls = evo::region_walls(whole_map);
    if (const auto gate = world.rift_gate())
        walls.push_back(*gate);
    return walls;
}

std::vector<float> stops_along(float low, float high) {
    std::vector<float> stops{low + 0.1f, (low + high) / 2, high - 0.1f};
    for (float edge = -6 * tile; edge <= 6 * tile; edge += tile)
        for (const float beside : {-1.f, -0.01f, 0.f, 0.01f, 1.f})
            if (edge + beside > low && edge + beside < high)
                stops.push_back(edge + beside);
    return stops;
}
}

TEST_CASE("the places of the large world lie apart, and a line starts on clear ground in each") {
    const auto world = line_from(Region::meadow, 1);
    for (const auto region : evo::all_regions) {
        const auto name = evo::region_name(region);
        CAPTURE(name);
        CHECK(evo::region_named(name) == region);
        const auto &place = evo::region_place(region);
        CHECK(place.region == region);
        CHECK_FALSE(blocked(world, place.start, evo::size_range[1]));
        for (const auto &other : evo::region_places())
            if (other.region != region)
                CHECK_FALSE(
                    (holds(other.area, place.area.center()) || holds(place.area, other.area.center())));
    }
    CHECK_FALSE(evo::region_named("desert").has_value());
    const auto river = evo::region_river();
    CHECK(river.near_x == doctest::Approx(22));
    CHECK(river.far_x == doctest::Approx(25));
    CHECK(river.ford_low[0] == doctest::Approx(8));
    CHECK(river.ford_high[0] == doctest::Approx(10));
    CHECK(river.ford_low[1] == doctest::Approx(-15.5f));
    CHECK(river.ford_high[1] == doctest::Approx(-10.5f));
    CHECK(evo::region_place(Region::river).area.overlaps(river.stone_ground));
    for (const auto &wall : evo::region_stone_walls(whole_map))
        CHECK_FALSE((wall.min.x < river.far_x && wall.max.x > river.near_x));
}

TEST_CASE("the river start is the river map of today, moved") {
    const auto today = evo::river_of(evo::river_settings()), moved = evo::region_river();
    const float shift = evo::region_place(Region::river).start.x;
    CHECK(moved.near_x == doctest::Approx(today.near_x + shift));
    CHECK(moved.far_x == doctest::Approx(today.far_x + shift));
    CHECK(moved.ford_low == today.ford_low);
    CHECK(moved.ford_high == today.ford_high);
    CHECK(moved.stone_ground.min.x == doctest::Approx(today.stone_ground.min.x + shift));
    CHECK(moved.stone_ground.max.y == doctest::Approx(today.stone_ground.max.y));
}

TEST_CASE("each tile lists every wall within reach of its edges, and has a rock only where it lists none") {
    evo::OpenTerrain open(7, 1, 1.2f, 3), large(7, 1, 1.2f, 3, true);
    std::size_t walled = 0, rocky = 0;
    for (int column = -8; column < 5; ++column)
        for (int row = -5; row < 8; ++row) {
            const kinetra::Vec2 middle{(static_cast<float>(column) + 0.5f) * tile,
                                       (static_cast<float>(row) + 0.5f) * tile};
            const auto &square = large.reveal_at(middle);
            const auto &plain = open.reveal_at(middle);
            CAPTURE(column);
            CAPTURE(row);
            CHECK(square.shaded == plain.shaded);
            const auto near = square.area.expanded({evo::region_wall_reach, evo::region_wall_reach});
            CHECK(square.walls().size() == evo::region_walls(near).size());
            CHECK(plain.walls().empty());
            if (square.walls().empty()) {
                ++rocky;
                CHECK(square.rock.position == plain.rock.position);
                CHECK(square.rock.radius == plain.rock.radius);
            } else {
                ++walled;
                CHECK(square.rock.radius == 0);
            }
        }
    CHECK(walled > 20);
    CHECK(rocky > 100);
    CHECK(large.reveal_at({evo::region_place(Region::river).start.x + 15, 5'000}).walls().size() == 1);
    CHECK(large.reveal_at({evo::region_place(Region::river).start.x + 15, -5'000}).walls().size() == 1);
}

TEST_CASE("the smallest and the largest body run at every wall at top speed, across tile edges, and none "
          "passes") {
    auto settings = walking();
    const auto still = line_from(Region::meadow, 1);
    const auto walls = all_walls(still);
    REQUIRE(walls.size() == 18 + 5 + 3 + 1);
    std::vector<Walker> walkers;
    for (const float size : {evo::size_range[0], evo::size_range[1]})
        for (const auto &wall : walls) {
            const float radius = settings.creature_radius * size, away = radius + 1;
            for (const float y :
                 stops_along(std::max(wall.min.y, whole_map.min.y), std::min(wall.max.y, whole_map.max.y)))
                for (const float slant : {0.f, 0.6f, -0.6f}) {
                    const float ahead = slant == 0 ? 1.f : 0.8f;
                    walkers.push_back({{wall.min.x - away, y}, {ahead, slant}, size});
                    walkers.push_back({{wall.max.x + away, y}, {-ahead, slant}, size});
                }
            for (const float x : stops_along(wall.min.x, wall.max.x))
                for (const float slant : {0.f, 0.6f, -0.6f}) {
                    const float ahead = slant == 0 ? 1.f : 0.8f;
                    walkers.push_back({{x, wall.min.y - away}, {slant, ahead}, size});
                    walkers.push_back({{x, wall.max.y + away}, {slant, -ahead}, size});
                }
        }
    std::erase_if(walkers, [&](const Walker &walker) {
        const float radius = settings.creature_radius * walker.size;
        const kinetra::Vec2 reach{radius, radius};
        const auto near = kinetra::Aabb{walker.position, walker.position}.expanded(reach);
        const auto inside = [&](kinetra::Aabb wall) { return holds(wall.expanded(reach), walker.position); };
        return std::ranges::any_of(walls, inside) || std::ranges::any_of(evo::region_walls(near), inside);
    });
    REQUIRE(walkers.size() > 1000);
    for (const auto movement : {evo::Movement::glide, evo::Movement::body}) {
        settings.movement = movement;
        std::size_t passes = 0, stopped = 0;
        for (std::size_t first = 0; first < walkers.size(); first += 250) {
            const auto group =
                std::span(walkers).subspan(first, std::min<std::size_t>(250, walkers.size() - first));
            auto world = walking_world(group, settings);
            REQUIRE(kinetra::switch_system(world.tick_pipeline(), evo::tick_systems, "open_rift", false));
            for (int tick = 0; tick < 90; ++tick) {
                world.tick();
                for (const auto &creature : world.creatures()) {
                    const float radius = settings.creature_radius * creature.body.size - 0.001f;
                    for (const auto &wall : walls) {
                        if (!holds(wall.expanded({radius, radius}), creature.position))
                            continue;
                        ++passes;
                        CAPTURE(creature.position.x);
                        CAPTURE(creature.position.y);
                        CAPTURE(wall.min.x);
                        CAPTURE(wall.min.y);
                        FAIL_CHECK("a body stands in a wall");
                    }
                }
            }
            for (const auto &creature : world.creatures())
                stopped += kinetra::length(creature.velocity) < 0.5f ? 1u : 0u;
        }
        CHECK(passes == 0);
        CHECK(stopped > walkers.size() / 4);
    }
}

TEST_CASE("a creature crosses the endless river only by a ford") {
    auto settings = walking();
    settings.movement = evo::Movement::glide;
    const auto river = evo::region_river();
    std::vector<Walker> walkers;
    for (float y = -120; y <= 120; y += 0.5f)
        walkers.push_back({{river.near_x - 2, y}, {1, 0}, 1});
    auto world = walking_world(walkers, settings);
    evo::testing::run(world, 180);
    std::size_t across = 0;
    for (std::size_t index = 0; index < walkers.size(); ++index) {
        const float y = walkers[index].position.y;
        const bool ford = (y >= 8.5f && y <= 9.5f) || (y >= -15 && y <= -11);
        CAPTURE(y);
        CHECK(river.across(world.creatures()[index].position) == ford);
        across += ford ? 1u : 0u;
    }
    CHECK(across == 12);
}

TEST_CASE("founders, food and materials start on clear ground from every start") {
    const auto founders = evo::graduate_founders(evo::stored_schools());
    for (const auto start : evo::all_regions)
        for (std::uint32_t seed = 1; seed <= 100; ++seed) {
            auto settings = evo::regions_settings(start);
            settings.founders = 12;
            const evo::World world(settings, seed, founders);
            CAPTURE(evo::region_name(start));
            CAPTURE(seed);
            CHECK(world.creatures().size() == 12);
            const auto box =
                kinetra::Aabb{evo::region_place(start).start, evo::region_place(start).start}.expanded(
                    settings.half_extents);
            for (const auto &creature : world.creatures()) {
                CHECK_FALSE(blocked(world, creature.position, settings.creature_radius * creature.body.size));
                CHECK(holds(box, creature.position));
                CHECK_FALSE((start == Region::meadow && creature.position.x > world.river()->near_x));
            }
            CHECK(world.food().size() == static_cast<std::size_t>(settings.food_at_start));
            for (const auto piece : world.food()) {
                CHECK_FALSE(blocked(world, piece, settings.food_radius));
                CHECK_FALSE((start == Region::meadow && piece.x > world.river()->near_x));
            }
            CHECK(world.materials().size() == static_cast<std::size_t>(settings.hearth_stones));
            for (const auto &piece : world.materials()) {
                CHECK_FALSE(blocked(world, piece.position, settings.creature_radius));
                const auto founder = world.creatures().front().position;
                CHECK((world.river()->across(founder) || kinetra::distance(piece.position, founder) < 10));
                CHECK_FALSE(world.river()->across(piece.position));
            }
        }
}

TEST_CASE("what grows and each camp stay off the walls, the water and the shut rift, and no camp lies across "
          "the river") {
    for (const auto start : evo::all_regions) {
        auto world = line_from(start, 3);
        const auto &settings = world.settings();
        CAPTURE(evo::region_name(start));
        std::vector<kinetra::Vec2> food(world.food().begin(), world.food().end());
        std::size_t camps = 0;
        while (world.seconds() < 150) {
            const std::vector<evo::Creature> before(world.creatures().begin(), world.creatures().end());
            const std::vector<evo::Loose> earlier(world.materials().begin(), world.materials().end());
            world.tick();
            const auto beside = [&](kinetra::Vec2 point, float reach) {
                return std::ranges::any_of(before, [&](const evo::Creature &creature) {
                    return kinetra::distance(creature.position, point) < reach;
                });
            };
            for (const auto &piece : world.materials()) {
                const bool lay = std::ranges::any_of(
                    earlier, [&](const evo::Loose &old) { return old.position == piece.position; });
                if (lay)
                    continue;
                if (piece.kind == evo::Material::wood) {
                    CHECK(beside(piece.position, 2 * kinetra::length(settings.half_extents)));
                    CHECK((beside(piece.position, 1) || !world.river()->across(piece.position)));
                } else {
                    CHECK((beside(piece.position, 1) || holds(world.river()->stone_ground, piece.position)));
                }
                CHECK_FALSE(blocked(world, piece.position, settings.creature_radius * evo::size_range[0]));
            }
            for (; camps < world.camps().size(); ++camps) {
                const auto &camp = world.camps()[camps];
                CHECK_FALSE(blocked(world, camp.center, settings.camp_radius));
                CHECK_FALSE(world.river()->across(camp.center));
            }
        }
        for (const auto piece : world.food())
            CHECK_FALSE(blocked(world, piece, settings.food_radius));
        CHECK(camps > 0);
        CHECK(world.tally().eaten > 0);
    }
}

TEST_CASE("a line keeps to its start until its first fire, and then founds camps round its hearths") {
    std::size_t founded = 0, lit = 0;
    for (const auto start : evo::all_regions)
        for (std::uint32_t seed = 1; seed <= 3; ++seed) {
            CAPTURE(evo::region_name(start));
            CAPTURE(seed);
            auto world = line_from(start, seed);
            const auto &settings = world.settings();
            const auto home = evo::region_place(start).start;
            const kinetra::Vec2 glow{settings.fire_glow, settings.fire_glow};
            const auto box = [&](kinetra::Vec2 center) {
                return kinetra::Aabb{center - settings.half_extents, center + settings.half_extents};
            };
            while (world.seconds() < 240) {
                std::vector<kinetra::Vec2> hearths{home};
                for (const auto &camp : world.camps())
                    if (camp.hearth)
                        hearths.push_back(camp.center);
                const auto camps = world.camps().size();
                world.tick();
                const bool unlit = world.tally().fires_lit == 0;
                if (unlit)
                    for (const auto food : world.food())
                        CHECK((holds(box(home), food) &&
                               (start != Region::meadow || food.x < world.river()->near_x)));
                if (world.camps().size() <= camps)
                    continue;
                ++founded;
                const auto older = std::span(world.camps()).first(camps);
                const bool awaits_stones = std::ranges::any_of(older, [&](const evo::Camp &camp) {
                    return !camp.hearth && camp.stock[static_cast<std::size_t>(evo::Material::stone)] <
                                               settings.hearth_stones;
                });
                CAPTURE(world.ticks());
                CHECK_FALSE((unlit && awaits_stones));
                const auto center = world.camps().back().center;
                CHECK(std::ranges::any_of(hearths, [&](kinetra::Vec2 hearth) {
                    return holds(box(hearth).expanded(-glow), center);
                }));
            }
            lit += world.tally().fires_lit > 0 ? 1u : 0u;
        }
    CHECK(founded > 12);
    CHECK(lit >= 6);
}

TEST_CASE("a failed try at a hut in the large world costs its wood and keeps its stones") {
    auto settings = evo::regions_settings(Region::river);
    settings.craft_chance = 0;
    settings.discovery_chance = 1;
    settings.fire_wood_seconds = 1e6f;
    const auto failed = [](const evo::World &world) { return world.tally().tries - world.tally().found; };
    const auto stocked = [](const evo::World &world) {
        std::uint64_t pieces = 0;
        for (const auto &camp : world.camps())
            for (const int kind : camp.stock)
                pieces += static_cast<std::uint64_t>(kind);
        return pieces;
    };
    int tried = 0;
    for (std::uint32_t seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        evo::World world(settings, seed, evo::graduate_founders(evo::stored_schools()));
        for (int found = 0; world.seconds() < 480 && found < 4;) {
            const auto before = failed(world), stock = stocked(world), delivered = world.tally().delivered,
                       fires = world.tally().fires_lit;
            const auto camps = world.camps().size();
            world.tick();
            if (failed(world) != before + 1 || world.tally().fires_lit != fires ||
                world.camps().size() != camps)
                continue;
            ++found;
            ++tried;
            CHECK(stocked(world) + static_cast<std::uint64_t>(settings.hut_wood) ==
                  stock + world.tally().delivered - delivered);
        }
        CHECK(world.tally().huts == 0);
    }
    CHECK(tried >= 4);
}

TEST_CASE("the gate counts a bump once, stays shut at eleven, and opens at twelve on a store of food") {
    auto settings = walking();
    settings.movement = evo::Movement::glide;
    settings.food_limit = 160;
    const std::vector<Walker> walkers{{{-94, 0}, {-1, 0}, 1}};
    auto world = walking_world(walkers, settings);
    REQUIRE(world.rift_gate().has_value());
    CHECK(world.rift_gate()->min == evo::region_rift_gate().min);
    evo::testing::run(world, 240);
    CHECK(world.rift_hits() == 1);
    CHECK(world.rift_gate().has_value());
    CHECK(world.creatures()[0].position.x == doctest::Approx(-95.5f));

    const auto rift = evo::region_place(Region::rift).area;
    const auto hit = [&](const std::string &hits) {
        return again(edited(with_walkers(stored(world), walkers, 4), "rift",
                            [&](std::size_t, std::vector<std::string> &parts) { parts[1] = hits; }),
                     settings);
    };
    auto shut = hit("10");
    evo::testing::run(shut, 240);
    CHECK(shut.rift_hits() == 11);
    CHECK(shut.rift_gate().has_value());
    CHECK(shut.scatter_food({-128, 0}) == 0);

    auto open = hit("11");
    evo::testing::run(open, 60);
    CHECK_FALSE(open.rift_gate().has_value());
    REQUIRE(open.beyond_rift().has_value());
    const auto store =
        std::ranges::count_if(open.food(), [&](kinetra::Vec2 piece) { return holds(rift, piece); });
    CHECK(store == evo::rift_store);
    evo::testing::run(open, 300);
    CHECK(rift.overlaps({open.creatures()[0].position, open.creatures()[0].position}));
    CHECK(open.scatter_food({-128, 0}) > 0);
    CHECK(stored(again(stored(open), settings)) == stored(open));
}

TEST_CASE("the night's pack enters on clear ground beside a living grazer, wherever the line lives") {
    for (const auto start : evo::all_regions)
        for (std::uint32_t seed = 1; seed <= 6; ++seed) {
            auto settings = evo::regions_settings(start);
            settings.night.day_seconds = 20;
            settings.night.pack = 8;
            evo::World world(settings, seed, evo::graduate_founders(evo::stored_schools()));
            while (!world.night())
                world.tick();
            CAPTURE(evo::region_name(start));
            CAPTURE(seed);
            std::size_t pack = 0;
            for (const auto &hunter : world.creatures()) {
                if (hunter.role != evo::Role::hunter)
                    continue;
                ++pack;
                CHECK_FALSE(blocked(world, hunter.position, settings.creature_radius * hunter.body.size));
                CHECK(std::ranges::any_of(world.creatures(), [&](const evo::Creature &prey) {
                    return prey.role == evo::Role::grazer &&
                           kinetra::distance(prey.position, hunter.position) < 40;
                }));
            }
            CHECK(pack == 8);
        }
}

TEST_CASE(
    "the launcher's worlds share one switch for carcasses and never have growth, and no other world has "
    "either (#637)") {
    for (const auto start : evo::all_regions) {
        const auto settings = evo::regions_settings(start);
        CHECK(settings.carcasses.on == evo::launcher_carcasses);
        CHECK_FALSE(settings.growth.on);
        auto founded = evo::WorldSettings{};
        evo::found_one_line(founded);
        founded.habitat = evo::Habitat::regions;
        founded.start = start;
        evo::live_as_in_the_launcher(founded);
        CHECK(founded.carcasses.on == evo::launcher_carcasses);
        CHECK_FALSE(founded.growth.on);
    }
    for (auto settings : {evo::WorldSettings{}, evo::one_line_settings(), evo::river_settings(),
                          evo::stored_open_world().settings()}) {
        evo::live_as_in_the_launcher(settings);
        CHECK_FALSE(settings.carcasses.on);
        CHECK_FALSE(settings.growth.on);
    }
}

namespace {
void lives_as_recorded(Region start, std::uint64_t recorded) {
    CAPTURE(evo::region_name(start));
    auto world = line_from(start, 5);
    evo::testing::run(world, 180 * 60);
    CHECK(world.fingerprint() == recorded);
}

evo::World two_minutes_without_carcasses(Region start) {
    auto settings = evo::regions_settings(start);
    settings.carcasses.on = false;
    evo::World world(settings, 5, evo::graduate_founders(evo::stored_schools()));
    evo::testing::run(world, 120 * 60);
    return world;
}

const std::map<Region, std::uint64_t> recorded_without_carcasses{{Region::meadow, 4202698888050051260u},
                                                                 {Region::river, 18133075189401539342u},
                                                                 {Region::maze, 5581818962719277128u},
                                                                 {Region::rift, 11728660944339755233u}};

void lives_as_recorded_without_carcasses(Region start) {
    CAPTURE(evo::region_name(start));
    auto world = two_minutes_without_carcasses(start);
    evo::testing::run(world, 60 * 60);
    CHECK(world.tally().starved + world.tally().aged + world.tally().caught > 0);
    CHECK(world.carcasses() == nullptr);
    CHECK(world.fingerprint() == recorded_without_carcasses.at(start));
}

void lives_as_recorded_once_opened_again(Region start) {
    CAPTURE(evo::region_name(start));
    const auto world = two_minutes_without_carcasses(start);
    CHECK_FALSE(again(evo::testing::stored(world), {}).settings().carcasses.on);
    auto opened = again(evo::testing::stored(world), world.settings());
    CHECK_FALSE(opened.settings().carcasses.on);
    evo::testing::run(opened, 60 * 60);
    CHECK(opened.fingerprint() == recorded_without_carcasses.at(start));
}
static_assert(evo::all_regions.size() == 4);
}

TEST_CASE("the launcher's line from the meadow lives its recorded life (#637)") {
    lives_as_recorded(Region::meadow, 13178837208410348907u);
}

TEST_CASE("the launcher's line from the river lives its recorded life (#637)") {
    lives_as_recorded(Region::river, 4072798326743675653u);
}

TEST_CASE("the launcher's line from the maze lives its recorded life (#637)") {
    lives_as_recorded(Region::maze, 12000890872593060149u);
}

TEST_CASE("the launcher's line from the rift lives its recorded life (#637)") {
    lives_as_recorded(Region::rift, 8443397610163521903u);
}

TEST_CASE(
    "without carcasses the line from the meadow lives the life recorded before the launcher's worlds had "
    "them (#637)") {
    lives_as_recorded_without_carcasses(Region::meadow);
}

TEST_CASE("without carcasses the line from the meadow lives that recorded life also stored and opened again "
          "(#637)") {
    lives_as_recorded_once_opened_again(Region::meadow);
}

TEST_CASE(
    "without carcasses the line from the river lives the life recorded before the launcher's worlds had "
    "them (#637)") {
    lives_as_recorded_without_carcasses(Region::river);
}

TEST_CASE("without carcasses the line from the river lives that recorded life also stored and opened again "
          "(#637)") {
    lives_as_recorded_once_opened_again(Region::river);
}

TEST_CASE("without carcasses the line from the maze lives the life recorded before the launcher's worlds had "
          "them (#637)") {
    lives_as_recorded_without_carcasses(Region::maze);
}

TEST_CASE("without carcasses the line from the maze lives that recorded life also stored and opened again "
          "(#637)") {
    lives_as_recorded_once_opened_again(Region::maze);
}

TEST_CASE("without carcasses the line from the rift lives the life recorded before the launcher's worlds had "
          "them (#637)") {
    lives_as_recorded_without_carcasses(Region::rift);
}

TEST_CASE("without carcasses the line from the rift lives that recorded life also stored and opened again "
          "(#637)") {
    lives_as_recorded_once_opened_again(Region::rift);
}

TEST_CASE("the same seed lives the same life from each start, and another start another") {
    std::set<std::uint64_t> lives;
    for (const auto start : evo::all_regions) {
        auto one = line_from(start, 5), other = line_from(start, 5);
        evo::testing::run(one, 60 * 60);
        evo::testing::run(other, 60 * 60);
        CHECK(one.fingerprint() == other.fingerprint());
        lives.insert(one.fingerprint());
    }
    CHECK(lives.size() == evo::region_count);
}

TEST_CASE("a large world stored mid-life goes on tick for tick, with its rules, its start and its places") {
    for (const auto &[start, carcasses] : starts_with_and_without_carcasses()) {
        CAPTURE(carcasses);
        auto world = line_from(start, 2, carcasses);
        auto rules = world.rules();
        rules.food_share = 1.5f;
        rules.night_hunters = 3;
        world.set_rules(rules);
        evo::testing::run(world, 60 * 60);
        const auto text = stored(world);
        CHECK(text.starts_with(carcasses ? "evo-world 12\n" : "evo-world 11\n"));
        CHECK(text.find("\nregions " + std::to_string(evo::region_layout) + " " +
                        std::string(evo::region_name(start)) + '\n') != std::string::npos);
        CHECK(text.find("\nsquares 0\n") != std::string::npos);
        auto unnamed = evo::regions_settings();
        unnamed.carcasses.on = false;
        auto back = again(text, unnamed);
        CAPTURE(evo::region_name(start));
        CHECK(back.settings().start == start);
        CHECK(back.settings().carcasses.on == carcasses);
        CHECK(back.rules() == rules);
        CHECK(back.fingerprint() == world.fingerprint());
        for (const auto region : evo::all_regions)
            CHECK(back.reached(region) == world.reached(region));
        REQUIRE(back.river() != nullptr);
        evo::testing::run(world, 30 * 60);
        evo::testing::run(back, 30 * 60);
        CHECK(stored(back) == stored(world));
    }
}

TEST_CASE("looking around the large world changes nothing in it") {
    auto world = line_from(Region::meadow, 4), watched = line_from(Region::meadow, 4);
    for (int second = 0; second < 40; ++second) {
        const auto &place = evo::region_places()[static_cast<std::size_t>(second) % evo::region_count];
        watched.explore(place.area);
        CHECK(watched.fingerprint() == world.fingerprint());
        evo::testing::run(world, 60);
        evo::testing::run(watched, 60);
    }
    CHECK(watched.fingerprint() == world.fingerprint());
}

TEST_CASE("only ground a creature has been near counts as explored, not where food or the view fell") {
    using Cells = std::set<std::pair<int, int>>;
    const auto cells_of = [](const std::vector<kinetra::GridCell> &cells) {
        Cells found;
        for (const auto &cell : cells)
            found.emplace(cell.column, cell.row);
        return found;
    };
    auto open = walking();
    open.habitat = Habitat::open;
    open.settling = true;
    open.founders = 1;
    open.food_at_start = open.food_limit = 40;
    open.food_per_second = 6;
    const std::vector<evo::Founder> walker{{.brain = steady(1, 0)}};
    for (auto world : {line_from(Region::meadow, 4), evo::World(open, 43, walker)}) {
        const auto &terrain = *world.open_terrain();
        constexpr float reach = 12;
        Cells near, stood;
        world.explore({{300, 300}, {340, 340}});
        for (int tick = 0; tick < 100 * 60; ++tick) {
            for (const auto &creature : world.creatures()) {
                stood.merge(cells_of({kinetra::grid_cell(creature.position, tile)}));
                for (const float x : {-reach, reach})
                    for (const float y : {-reach, reach})
                        near.merge(
                            cells_of({kinetra::grid_cell(creature.position + kinetra::Vec2{x, y}, tile)}));
            }
            evo::testing::run(world, 1);
        }
        auto cells = terrain.revealed();
        std::erase_if(cells, [&](const kinetra::GridCell &cell) {
            return !terrain.at(kinetra::grid_cell_center(cell, tile))->explored;
        });
        const auto explored = cells_of(cells);
        CHECK(stood.size() > 1);
        CHECK(std::ranges::includes(near, explored));
        CHECK(std::ranges::includes(explored, stood));
        CHECK(terrain.size() > explored.size());
    }
}

TEST_CASE("a stored large world of another layout, version or habitat is refused with the reason") {
    const auto settings = evo::regions_settings();
    auto text = stored(line_from(Region::maze, 1, false));
    const auto refusal = [&](const std::string &changed) {
        try {
            again(changed, settings);
        } catch (const std::runtime_error &error) {
            return std::string(error.what());
        }
        return std::string();
    };
    const auto swapped = [&](const std::string &from, const std::string &to) {
        auto changed = text;
        const auto at = changed.find(from);
        REQUIRE(at != std::string::npos);
        return changed.replace(at, from.size(), to);
    };
    CHECK(refusal(text).empty());
    CHECK(refusal(swapped("regions 4 maze", "regions 3 maze")).find("layout 3") != std::string::npos);
    CHECK(refusal(swapped("regions 4 maze", "regions 4 desert")).find("names no place") != std::string::npos);
    CHECK(refusal(swapped("evo-world 11", "evo-world 10")).find("cannot be the large world") !=
          std::string::npos);
    CHECK(refusal(swapped("habitat regions", "habitat open")).find("must be the large world") !=
          std::string::npos);
    CHECK(refusal(swapped("evo-world 11", "evo-world 13")).find("versions 2 to 12") != std::string::npos);
    text = stored(line_from(Region::maze, 1, true));
    CHECK(refusal(text).empty());
    CHECK(refusal(swapped("regions 4 maze", "regions 3 maze")).find("layout 3") != std::string::npos);
    CHECK(refusal(swapped("regions 4 maze", "regions 4 desert")).find("names no place") != std::string::npos);
    CHECK(refusal(swapped("evo-world 12", "evo-world 10")).find("cannot be the large world") !=
          std::string::npos);
    CHECK(refusal(swapped("evo-world 12", "evo-world 11")).find("expected 'squares' and found 'layers'") !=
          std::string::npos);
    CHECK(
        refusal(swapped("habitat regions", "habitat open")).find("expected 'extents' and found 'regions'") !=
        std::string::npos);
    CHECK(refusal(swapped("evo-world 12", "evo-world 13")).find("versions 2 to 12") != std::string::npos);
}

TEST_CASE("the chronicle tells once when a grazer comes in sight of a place, and never of its start") {
    auto settings = walking();
    settings.movement = evo::Movement::glide;
    const std::vector<Walker> walkers{{{-20, 50}, {0, 1}, 1}, {{-24, 50}, {0, 1}, 1}};
    auto world = walking_world(walkers, settings);
    CHECK(world.reached(Region::meadow));
    CHECK_FALSE(world.reached(Region::maze));
    evo::testing::run(world, 60);
    CHECK(world.chronicle().empty());
    evo::testing::run(world, 600);
    CHECK(world.reached(Region::maze));
    CHECK_FALSE(world.reached(Region::rift));
    REQUIRE(world.chronicle().size() == 1);
    CHECK(world.chronicle()[0].kind == evo::EventKind::reached);
    CHECK(world.chronicle()[0].region == Region::maze);
    CHECK(world.chronicle()[0].tick > 60);
    CHECK_FALSE(evo::rung_of(world.chronicle()[0]).has_value());
    auto back = again(stored(world), settings);
    evo::testing::run(back, 60);
    CHECK(back.chronicle().size() == 1);

    const auto directory = std::filesystem::temp_directory_path() / "kinetra_evo_regions_reached";
    std::filesystem::remove_all(directory);
    {
        auto observed = walking_world(walkers, settings);
        evo::saves::ObservationFolder folder(directory);
        const std::array<std::string_view, 1> tribes{"one"};
        evo::Observatory observatory(folder, observed, tribes);
        evo::testing::run(observed, 660);
        observatory.observe(observed);
        observatory.close(observed);
    }
    std::ifstream file(directory / "events.jsonl", std::ios::binary);
    std::string line;
    REQUIRE(std::getline(file, line));
    file.close();
    std::filesystem::remove_all(directory);
    CHECK(line.find("\"kind\":\"reached\"") != std::string::npos);
    CHECK(line.find("\"place\":\"maze\"") != std::string::npos);
}

TEST_CASE("a grazer feels a wall and the shut gate of the large world, and its panel counts them") {
    const auto settings = walking();
    const float bank = evo::region_river().near_x - 2;
    const std::vector<Walker> walkers{
        {{-94, 0}, {-1, 0}, 1}, {{-26, 74}, {1, 0}, 1}, {{bank, 0}, {1, 0}, 1}, {{0, 0}, {1, 0}, 1}};
    const auto world = walking_world(walkers, settings);
    const auto felt = [&](std::size_t index) {
        const auto senses = world.senses_of(world.creatures()[index]);
        return std::pair{*std::max_element(senses.begin() + evo::senses::obstacles,
                                           senses.begin() + evo::senses::obstacles + evo::senses::sectors),
                         evo::sense_bars(world, world.creatures()[index], senses)[evo::rocks_bar].label};
    };
    for (const std::size_t beside : {0u, 1u, 2u}) {
        const auto [strength, words] = felt(beside);
        CAPTURE(beside);
        CHECK(strength > 0.5f);
        CHECK(words == "ROCKS  1");
    }
    CHECK(felt(3).first < 0.5f);
}

TEST_CASE("a grazer with a full load and no camp is not sent back to the start") {
    auto settings = walking();
    settings.settling = true;
    settings.material_per_second = 0;
    const std::vector<Walker> walkers{{{-60, 70}, {1, 0}, 1}};
    const auto world = walking_world(walkers, settings);
    const auto loaded =
        again(edited(with_walkers(stored(world), walkers, 0), "c",
                     [](std::size_t, std::vector<std::string> &parts) { parts[carried_word] = "2"; }),
              settings);
    REQUIRE(loaded.creatures()[0].carried[0] == 2);
    CHECK_FALSE(loaded.attractor_of(loaded.creatures()[0]).has_value());
}

TEST_CASE("the large world is one line with the river's rungs, and refuses what it cannot hold") {
    CHECK(evo::rungs_of(Habitat::regions).back() == evo::Rung::across);
    CHECK(evo::habitat_named("regions") == Habitat::regions);
    CHECK(evo::configuration_of(evo::regions_settings()) == evo::Configuration::one_line);
    CHECK(evo::configuration_of(evo::regions_settings(Region::maze)) == evo::Configuration::maze);
    CHECK(evo::configuration_of(evo::regions_settings(Region::rift)) == evo::Configuration::rift);
    CHECK(evo::configuration_of(evo::regions_settings(Region::river)) == evo::Configuration::river);
    auto settings = evo::regions_settings();
    CHECK_NOTHROW(evo::validate(settings));
    settings.night.on = false;
    settings.ecology = evo::Ecology::flow;
    CHECK_THROWS_WITH_AS(evo::validate(settings), doctest::Contains("grows its food in pieces"),
                         std::invalid_argument);
    settings = evo::regions_settings();
    settings.creature_radius = 1;
    CHECK_THROWS_WITH_AS(evo::validate(settings), doctest::Contains("smaller radius"), std::invalid_argument);
    settings = evo::one_line_settings();
    settings.start = Region::river;
    CHECK_THROWS_WITH_AS(evo::validate(settings), doctest::Contains("--habitat regions"),
                         std::invalid_argument);
}

namespace {
std::vector<evo::World> river_pair(std::span<const Walker> walkers) {
    auto small = walking();
    small.habitat = Habitat::river;
    small.movement = evo::Movement::glide;
    auto large = small;
    large.habitat = Habitat::regions;
    std::vector<Walker> moved(walkers.begin(), walkers.end());
    for (auto &walker : moved)
        walker.position += evo::region_place(Region::river).start;
    std::vector<evo::World> pair;
    pair.push_back(walking_world(walkers, small));
    pair.push_back(walking_world(moved, large));
    return pair;
}

std::size_t inside_rift(const evo::World &world) {
    const auto rift = evo::region_place(Region::rift).area;
    return static_cast<std::size_t>(
        std::ranges::count_if(world.food(), [&](kinetra::Vec2 piece) { return holds(rift, piece); }));
}

evo::World at_gate(std::span<const Walker> walkers, const evo::WorldSettings &settings, int hits) {
    const auto world = walking_world(walkers, settings);
    return again(
        edited(stored(world), "rift",
               [&](std::size_t, std::vector<std::string> &parts) { parts[1] = std::to_string(hits); }),
        settings);
}

std::size_t times_reached(const evo::World &world, Region region) {
    return static_cast<std::size_t>(std::ranges::count_if(world.chronicle(), [&](const evo::Event &event) {
        return event.kind == evo::EventKind::reached && event.region == region;
    }));
}
}

TEST_CASE("outside its places the large world has the open world's ground, tile for tile, also far away") {
    for (std::uint32_t seed = 1; seed <= 5; ++seed) {
        evo::OpenTerrain open(seed, 1, 1.2f, 3), large(seed, 1, 1.2f, 3, true);
        std::size_t rocks = 0, places = 0;
        for (const kinetra::Vec2 center :
             {kinetra::Vec2{0, 0}, {-160, 160}, {-160, -160}, {4000, -7000}, {-90'000, 50'000}})
            for (float x = -200; x < 200; x += tile)
                for (float y = -200; y < 200; y += tile) {
                    const auto point = center + kinetra::Vec2{x, y};
                    const auto &plain = open.reveal_at(point), &tiled = large.reveal_at(point);
                    CHECK(plain.walls().empty());
                    CHECK(plain.shaded == tiled.shaded);
                    CHECK(plain.area.min == tiled.area.min);
                    if (!tiled.walls().empty()) {
                        ++places;
                        continue;
                    }
                    CHECK(plain.rock.position == tiled.rock.position);
                    CHECK(plain.rock.radius == tiled.rock.radius);
                    rocks += tiled.rock.radius > 0 ? 1u : 0u;
                }
        CHECK(rocks > 50);
        CHECK(places > 10);
    }
}

TEST_CASE("at the river a creature feels and walks in the large world as it does in the river map of today") {
    std::vector<Walker> walkers;
    for (float y = -13.3f; y <= 13.4f; y += 0.7f)
        for (const float x : {9.f, 13.f, 18.f, 21.f})
            for (const kinetra::Vec2 heading : {kinetra::Vec2{1, 0}, {-1, 0}, {0.6f, 0.8f}, {-0.6f, -0.8f}})
                walkers.push_back({{x, y}, heading, 1});
    auto pair = river_pair(walkers);
    auto &small = pair[0], &large = pair[1];
    const auto shift = evo::region_place(Region::river).start;
    std::size_t felt = 0;
    for (std::size_t index = 0; index < walkers.size(); ++index) {
        const auto here = small.senses_of(small.creatures()[index]),
                   there = large.senses_of(large.creatures()[index]);
        CAPTURE(walkers[index].position.x);
        CAPTURE(walkers[index].position.y);
        for (std::size_t sense = 0; sense < here.size(); ++sense) {
            CAPTURE(sense);
            CHECK(there[sense] == doctest::Approx(here[sense]).epsilon(0.001));
            felt += here[sense] != 0 ? 1u : 0u;
        }
    }
    CHECK(felt > walkers.size());
    evo::testing::run(small, 75);
    evo::testing::run(large, 75);
    std::size_t crossed = 0;
    for (std::size_t index = 0; index < walkers.size(); ++index) {
        const auto here = small.creatures()[index].position, there = large.creatures()[index].position;
        CAPTURE(walkers[index].position.x);
        CAPTURE(walkers[index].position.y);
        CHECK(kinetra::distance(here + shift, there) < 0.01f);
        crossed += small.river()->across(walkers[index].position) != small.river()->across(here) ? 1u : 0u;
    }
    CHECK(crossed > 0);
}

TEST_CASE("a ford lets through the body that fits between its banks, from either side, and no other") {
    const auto river = evo::region_river();
    auto settings = walking();
    settings.movement = evo::Movement::glide;
    std::vector<Walker> walkers;
    std::vector<bool> fits;
    const auto offer = [&](float y, float size, bool passes) {
        const float away = settings.creature_radius * size + 0.5f;
        walkers.push_back({{river.near_x - away, y}, {1, 0}, size});
        walkers.push_back({{river.far_x + away, y}, {-1, 0}, size});
        fits.insert(fits.end(), 2, passes);
    };
    constexpr float beside = 0.02f;
    for (const std::size_t ford : {0u, 1u})
        for (const float size : {0.5f, 1.f, 1.9f}) {
            const float radius = settings.creature_radius * size;
            const float low = river.ford_low[ford] + radius, high = river.ford_high[ford] - radius;
            offer(low + beside, size, true);
            offer(high - beside, size, true);
            offer(low - beside, size, false);
            offer(high + beside, size, false);
        }
    for (const float y : {-50'000.f, -700.f, 700.f, 50'000.f})
        for (const float size : evo::size_range)
            offer(y, size, false);
    auto world = walking_world(walkers, settings);
    evo::testing::run(world, 240);
    for (std::size_t index = 0; index < walkers.size(); ++index) {
        CAPTURE(walkers[index].position.x);
        CAPTURE(walkers[index].position.y);
        CAPTURE(walkers[index].size);
        const bool moved_over =
            river.across(walkers[index].position) != river.across(world.creatures()[index].position);
        CHECK(moved_over == fits[index]);
    }
}

TEST_CASE("a child born larger than its parent against a wall, the water or the gate stays on its side") {
    auto settings = walking();
    settings.movement = evo::Movement::glide;
    const auto walls = all_walls(line_from(Region::meadow, 1));
    constexpr float child = 1.5f;
    const float parent = settings.creature_radius;
    struct Side {
        kinetra::Aabb wall;
        kinetra::Vec2 heading;
    };
    std::vector<Walker> walkers;
    std::vector<Side> sides;
    for (const auto &wall : walls) {
        const auto low = kinetra::Vec2{std::max(wall.min.x, whole_map.min.x),
                                       std::max(wall.min.y, whole_map.min.y)},
                   high = kinetra::Vec2{std::min(wall.max.x, whole_map.max.x),
                                        std::min(wall.max.y, whole_map.max.y)};
        const auto middle = (low + high) / 2;
        const auto offer = [&](kinetra::Vec2 position, kinetra::Vec2 heading) {
            for (const auto &other : walls)
                if (holds(other.expanded({parent - 0.01f, parent - 0.01f}), position))
                    return;
            walkers.push_back({position, heading, child});
            sides.push_back({wall, heading});
        };
        if (high.y - low.y > 2 * child) {
            for (const float y : {low.y + 0.1f, middle.y, high.y - 0.1f}) {
                offer({wall.min.x - parent, y}, {1, 0});
                offer({wall.max.x + parent, y}, {-1, 0});
            }
        }
        if (high.x - low.x > 2 * child) {
            for (const float x : {low.x + 0.1f, middle.x, high.x - 0.1f}) {
                offer({x, wall.min.y - parent}, {0, 1});
                offer({x, wall.max.y + parent}, {0, -1});
            }
        }
    }
    REQUIRE(walkers.size() > 100);
    auto world = walking_world(walkers, settings);
    REQUIRE(kinetra::switch_system(world.tick_pipeline(), evo::tick_systems, "open_rift", false));
    evo::testing::run(world, 120);
    for (std::size_t index = 0; index < walkers.size(); ++index) {
        const auto heading = sides[index].heading;
        const auto from = walkers[index].position, to = world.creatures()[index].position;
        CAPTURE(from.x);
        CAPTURE(from.y);
        CAPTURE(heading.x);
        CAPTURE(heading.y);
        CHECK(kinetra::dot(to - from, heading) < 0.01f);
    }
}

TEST_CASE("only a bump against the gate itself counts, and two at once at the last hit open it once") {
    auto settings = walking();
    settings.movement = evo::Movement::glide;
    settings.food_limit = 160;
    const auto rift = evo::region_place(Region::rift).area;
    const auto gate = evo::region_rift_gate();
    const std::vector<Walker> beside{{{rift.max.x + 2, gate.max.y + 2}, {-1, 0}, 1},
                                     {{rift.max.x + 2, gate.min.y - 2}, {-1, 0}, 1},
                                     {{rift.min.x - 2, 0}, {1, 0}, 1},
                                     {{rift.center().x, rift.max.y + 2}, {0, -1}, 1},
                                     {{rift.center().x, rift.min.y - 2}, {0, 1}, 1},
                                     {{rift.max.x + 2, 0}, {1, 0}, 1}};
    auto walls = walking_world(beside, settings);
    evo::testing::run(walls, 240);
    CHECK(walls.rift_hits() == 0);

    const std::vector<Walker> two{{{rift.max.x + 2, 5}, {-1, 0}, 1}, {{rift.max.x + 2, -5}, {-1, 0}, 1}};
    auto both = at_gate(two, settings, 11);
    evo::testing::run(both, 60);
    CHECK_FALSE(both.rift_gate().has_value());
    CHECK(both.rift_hits() == 12);
    CHECK(inside_rift(both) == static_cast<std::size_t>(evo::rift_store));
}

TEST_CASE("the store behind the gate keeps to the world's limit of food") {
    const std::vector<Walker> walkers{{{-94, 0}, {-1, 0}, 1}};
    for (const auto &[limit, before, store, total] :
         {std::array<int, 4>{160, 160, 40, 160}, {160, 130, 40, 160}, {160, 20, 40, 60}, {25, 25, 25, 25}}) {
        auto settings = walking();
        settings.movement = evo::Movement::glide;
        settings.food_limit = limit;
        settings.food_at_start = before;
        settings.start = Region::maze;
        CAPTURE(limit);
        CAPTURE(before);
        auto world = at_gate(walkers, settings, 11);
        REQUIRE(world.food().size() == static_cast<std::size_t>(before));
        CHECK(inside_rift(world) == 0);
        while (world.rift_gate() && world.ticks() < 60)
            world.tick();
        REQUIRE_FALSE(world.rift_gate().has_value());
        CHECK(inside_rift(world) == static_cast<std::size_t>(store));
        CHECK(world.food().size() == static_cast<std::size_t>(total));
    }
}

TEST_CASE("a large world stored with a body leaning on the gate, or with the rift open, goes on alike") {
    auto settings = walking();
    settings.movement = evo::Movement::glide;
    settings.food_limit = 160;
    const std::vector<Walker> walkers{{{-94, 0}, {-1, 0}, 1}, {{-94, 6}, {-1, 0}, 2}};
    for (const auto &[hits, later, open] :
         {std::tuple{0, 2, false}, std::tuple{9, 11, false}, std::tuple{10, 12, true}}) {
        CAPTURE(hits);
        auto world = at_gate(walkers, settings, hits);
        evo::testing::run(world, 60);
        CHECK(world.rift_hits() == later);
        auto back = again(stored(world), settings);
        CHECK(back.rift_gate().has_value() != open);
        CHECK(back.beyond_rift().has_value() == open);
        evo::testing::run(world, 300);
        evo::testing::run(back, 300);
        CHECK(back.rift_hits() == later);
        CHECK(stored(back) == stored(world));
    }
}

TEST_CASE("the hand drops food and hunters of the large world on clear ground only") {
    const auto river = evo::region_river();
    const std::vector<evo::Founder> grazers = evo::graduate_founders(evo::stored_schools());
    evo::Founder hunter = grazers.front();
    hunter.role = evo::Role::hunter;
    hunter.body.size = 1.4f;
    int dropped = 0, released = 0;
    for (std::uint32_t seed = 1; seed <= 5; ++seed) {
        auto world = line_from(Region::meadow, seed);
        const float body = world.settings().creature_radius * hunter.body.size;
        for (const kinetra::Vec2 center :
             {kinetra::Vec2{(river.near_x + river.far_x) / 2, 3}, kinetra::Vec2{river.near_x, 9},
              kinetra::Vec2{-87.75f, 74}, kinetra::Vec2{-55, 96}, kinetra::Vec2{-94.5f, 0},
              kinetra::Vec2{-96, 14}, kinetra::Vec2{-128, 33}}) {
            CAPTURE(center.x);
            CAPTURE(center.y);
            const auto food = world.food().size(), living = world.creatures().size();
            dropped += world.scatter_food(center);
            released += world.release_hunters(center, hunter);
            for (std::size_t piece = food; piece < world.food().size(); ++piece)
                CHECK_FALSE(blocked(world, world.food()[piece], world.settings().food_radius));
            for (std::size_t index = living; index < world.creatures().size(); ++index)
                CHECK_FALSE(blocked(world, world.creatures()[index].position, body));
        }
        const auto rift = evo::region_place(Region::rift).area;
        CHECK(world.release_hunters(rift.center(), hunter) == 0);
        CHECK(world.scatter_food(rift.center()) == 0);
    }
    CHECK(dropped > 50);
    CHECK(released > 20);
}

TEST_CASE("a place comes in sight at the creature's sight, and the river along its whole length") {
    const auto river = evo::region_river();
    constexpr float sight = 6, beside = 0.1f;
    for (const float y : {-90'000.f, -20.f, 0.f, 300.f, 90'000.f}) {
        CAPTURE(y);
        CHECK(evo::region_in_sight(Region::river, {river.near_x - sight + beside, y}, sight));
        CHECK_FALSE(evo::region_in_sight(Region::river, {river.near_x - sight - beside, y}, sight));
        CHECK(evo::region_in_sight(Region::river, {river.far_x + sight - beside, y}, sight));
        CHECK_FALSE(evo::region_in_sight(Region::river, {river.far_x + sight + beside, y}, sight));
    }
    for (const auto region : {Region::maze, Region::rift}) {
        const auto area = evo::region_place(region).area;
        const auto middle = area.center();
        CHECK(evo::region_in_sight(region, middle, sight));
        CHECK(evo::region_in_sight(region, {area.max.x + sight - beside, middle.y}, sight));
        CHECK_FALSE(evo::region_in_sight(region, {area.max.x + sight + beside, middle.y}, sight));
        CHECK(evo::region_in_sight(region, {middle.x, area.min.y - sight + beside}, sight));
        CHECK_FALSE(evo::region_in_sight(region, {middle.x, area.min.y - sight - beside}, sight));
    }
}

TEST_CASE("a place found before the world was stored is not found again after it") {
    auto settings = walking();
    settings.movement = evo::Movement::glide;
    const std::vector<Walker> walkers{{{10, 9}, {1, 0}, 1}, {{-85, 40}, {0, 1}, 1}, {{-80, 20}, {-1, 0}, 1}};
    auto whole = walking_world(walkers, settings), broken = walking_world(walkers, settings);
    for (int second = 0; second < 10; ++second) {
        evo::testing::run(whole, 60);
        evo::testing::run(broken, 60);
        broken = again(stored(broken), settings);
    }
    for (const auto region : {Region::maze, Region::rift, Region::river}) {
        CAPTURE(evo::region_name(region));
        CHECK(times_reached(whole, region) == 1);
        CHECK(times_reached(broken, region) == 1);
        CHECK(broken.reached(region));
    }
    CHECK(times_reached(broken, Region::meadow) == 0);
    CHECK(stored(broken) == stored(whole));
}

TEST_CASE("the river map of today is stored as before, and knows no place that is reached") {
    const auto founders = evo::graduate_founders(evo::stored_schools());
    evo::World world(evo::river_settings(), 3, founders);
    evo::testing::run(world, 120 * 60);
    REQUIRE_FALSE(world.chronicle().empty());
    const auto text = stored(world);
    CHECK_FALSE(text.starts_with("evo-world 11"));
    CHECK(text.find("\nregions ") == std::string::npos);
    edited(text, "e", [](std::size_t, std::vector<std::string> &parts) { CHECK(parts.size() == 5); });
    for (const auto region : evo::all_regions)
        CHECK(times_reached(world, region) == 0);
    const auto reached = edited(text, "e", [](std::size_t, std::vector<std::string> &parts) {
        parts[2] = std::to_string(static_cast<unsigned>(evo::EventKind::reached));
    });
    CHECK_THROWS_AS(again(reached, evo::river_settings()), std::runtime_error);
    CHECK_NOTHROW(again(text, evo::river_settings()));
}

TEST_CASE("in the river map of today a failed try at a hut still uses up its stones") {
    auto settings = evo::river_settings();
    settings.craft_chance = 0;
    settings.discovery_chance = 1;
    settings.fire_wood_seconds = 1e6f;
    const auto stocked = [](const evo::World &world) {
        std::uint64_t pieces = 0;
        for (const auto &camp : world.camps())
            for (const int kind : camp.stock)
                pieces += static_cast<std::uint64_t>(kind);
        return pieces;
    };
    int tried = 0;
    for (std::uint32_t seed = 1; seed <= 4 && tried < 4; ++seed) {
        CAPTURE(seed);
        evo::World world(settings, seed, evo::graduate_founders(evo::stored_schools()));
        while (world.seconds() < 480 && tried < 4) {
            const auto before = world.tally().tries - world.tally().found, stock = stocked(world),
                       delivered = world.tally().delivered, fires = world.tally().fires_lit;
            const auto camps = world.camps().size();
            world.tick();
            if (world.tally().tries - world.tally().found != before + 1 || world.tally().fires_lit != fires ||
                world.camps().size() != camps)
                continue;
            ++tried;
            CHECK(stocked(world) + static_cast<std::uint64_t>(settings.hut_wood + settings.hut_stone) ==
                  stock + world.tally().delivered - delivered);
        }
    }
    CHECK(tried >= 1);
}

TEST_CASE("no creature is drawn to anything behind a stone wall of the large world, as a line lives on") {
    const auto walled_off = [](kinetra::Vec2 from, kinetra::Vec2 to) {
        constexpr int steps = 400;
        const auto walls = evo::region_stone_walls(kinetra::Aabb{from, from}.merged({to, to}));
        for (int step = 0; step <= steps && !walls.empty(); ++step) {
            const auto point = from + (to - from) * (static_cast<float>(step) / steps);
            if (std::ranges::any_of(walls, [&](kinetra::Aabb wall) { return holds(wall, point); }))
                return true;
        }
        return false;
    };
    std::size_t to_food = 0, to_material = 0, to_known = 0, past_hidden = 0, clipped = 0;
    for (std::uint32_t seed = 1; seed <= 8; ++seed) {
        auto world = line_from(Region::maze, seed);
        while (world.seconds() < 60 && !world.creatures().empty()) {
            evo::testing::run(world, 30);
            for (const auto &creature : world.creatures()) {
                const auto goal = world.attractor_of(creature);
                if (!goal)
                    continue;
                const auto hidden = [&](kinetra::Vec2 point) { return walled_off(creature.position, point); };
                const bool food = std::ranges::find(world.food(), *goal) != world.food().end();
                const bool material = std::ranges::any_of(
                    world.materials(), [&](const evo::Loose &piece) { return piece.position == *goal; });
                CAPTURE(seed);
                CAPTURE(world.seconds());
                CHECK_FALSE(hidden(*goal));
                (food ? to_food : material ? to_material : to_known) += 1;
                if (!food)
                    continue;
                const float away = kinetra::distance(*goal, creature.position);
                for (const auto piece : world.food())
                    if (kinetra::distance(piece, creature.position) < away) {
                        const bool wall_between = evo::region_wall_between(creature.position, piece);
                        CHECK(wall_between);
                        ++past_hidden;
                        clipped += hidden(piece) ? 0u : 1u;
                    }
            }
        }
    }
    CHECK(to_food > 100);
    CHECK(to_material > 100);
    CHECK(to_known > 100);
    CHECK(past_hidden > 100);
    CHECK(clipped * 50 < past_hidden);
}

namespace {
struct Placed {
    kinetra::Vec2 position{};
    evo::Role role{evo::Role::grazer};
    std::uint8_t tribe{};
    unsigned know_how{};
    int wood{}, stone{};
    bool cart{};
    float energy{5};
};

std::string point_words(kinetra::Vec2 point) {
    return hex(point.x) + ' ' + hex(point.y);
}

struct Settled {
    std::optional<kinetra::Vec2> camp{};
    bool hearth{}, fire{};
    std::optional<kinetra::Vec2> hut{}, field{}, mine{};
    int carts{};
    bool ford{};
    std::optional<kinetra::Vec2> food{}, wood{};
};

evo::World placed_world(const Settled &land, std::span<const Placed> creatures,
                        evo::WorldSettings settings = walking()) {
    settings.settling = true;
    settings.founders = settings.population_limit = static_cast<int>(creatures.size());
    std::vector<evo::Founder> founders;
    for (const auto &creature : creatures)
        founders.push_back({.brain = steady(0, 0), .tribe = creature.tribe});
    auto text = edited(stored(evo::World(settings, 1, founders)), "c",
                       [&](std::size_t index, std::vector<std::string> &parts) {
                           const auto &creature = creatures[index];
                           parts[5] = std::to_string(static_cast<unsigned>(creature.role));
                           parts[7] = std::to_string(creature.know_how);
                           parts[10] = std::to_string(creature.wood);
                           parts[11] = std::to_string(creature.stone);
                           parts[12] = creature.cart ? "1" : "0";
                           parts[15] = hex(creature.position.x);
                           parts[16] = hex(creature.position.y);
                           parts[17] = parts[18] = hex(0);
                           parts[21] = hex(creature.energy);
                       });
    const auto lay = [&text](const std::string &key, const std::string &lines) {
        std::istringstream in(text);
        std::string out;
        for (std::string line; std::getline(in, line);) {
            const bool counted = line.starts_with(key + ' ');
            out += counted ? lines : line + '\n';
            if (counted)
                for (int pieces = std::stoi(line.substr(key.size())); pieces > 0; --pieces)
                    std::getline(in, line);
        }
        text = out;
    };
    if (land.fire)
        text = edited(text, "tally", [](std::size_t, std::vector<std::string> &parts) { parts[15] = "1"; });
    lay("materials", land.wood ? "materials 1\nm " + point_words(*land.wood) + " 0\n" : "materials 0\n");
    if (land.food)
        lay("food", "food 1\np " + point_words(*land.food) + " 0\n");
    if (land.camp) {
        const auto none = point_words({}), zero = hex(0);
        std::string camp = "camps 1\nk " + point_words(*land.camp) + " 0 0 0 " + (land.hearth ? "1 " : "0 ") +
                           (land.fire ? "1 " : "0 ") + hex(1000) + " 0 " + (land.hut ? "1 " : "0 ") +
                           point_words(land.hut.value_or(kinetra::Vec2{})) + ' ' + none + ' ' + none + ' ' +
                           std::to_string(land.carts) + " 0 0 " + zero + " 0";
        camp += land.field ? " 1 " + point_words(*land.field) + " 0 " + zero : " 0";
        camp += " 0";
        camp += land.mine ? " 1 " + point_words(*land.mine) + " 9 0000000000000000" : " 0";
        camp += land.ford ? " 1 0 600\n" : " 0\n";
        lay("camps", camp);
    }
    return again(text, settings);
}

constexpr unsigned knows_fire = 1, knows_building = 2, knows_farming = 4, knows_wheel = 8, knows_mining = 64;
}

TEST_CASE("a target that a grazer knows draws it only while no stone wall lies between") {
    constexpr kinetra::Vec2 camp{-49, 110}, behind{-58.5f, 110}, clear{-51, 104};
    struct Known {
        std::string_view name;
        Settled land;
        Placed grazer;
        kinetra::Vec2 goal;
        kinetra::Vec2 clear;
        bool hunted{};
    };
    const auto across = static_cast<unsigned>(evo::across_know_how);
    const auto river = evo::region_river();
    const std::array known{
        Known{"the camp for its load", {.camp = camp}, {.wood = 1}, camp, clear},
        Known{"the camp's fire",
              {.camp = camp, .hearth = true, .fire = true},
              {.know_how = knows_fire},
              camp,
              clear,
              true},
        Known{"the camp's hut",
              {.camp = camp, .hearth = true, .hut = camp + kinetra::Vec2{0, 4}},
              {.know_how = knows_building},
              camp + kinetra::Vec2{0, 4},
              {-51, 110},
              true},
        Known{"the camp's field",
              {.camp = camp, .hearth = true, .field = camp + kinetra::Vec2{0, -4}},
              {.know_how = knows_farming},
              camp + kinetra::Vec2{0, -4},
              clear},
        Known{"the camp's mine",
              {.camp = camp, .mine = camp + kinetra::Vec2{-4, 0}},
              {.know_how = knows_mining, .cart = true},
              camp + kinetra::Vec2{-4, 0},
              clear},
        Known{"the camp, with its cart", {.camp = camp, .hearth = true}, {.cart = true}, camp, clear},
        Known{"the camp, for a cart",
              {.camp = camp, .hearth = true, .carts = 1, .wood = kinetra::Vec2{-60, 94}},
              {.know_how = knows_wheel},
              camp,
              {-51, 95}},
        Known{"the ford",
              {.camp = camp, .ford = true},
              {.know_how = across},
              river.ford_beyond(evo::Ford::narrow, false),
              {0, 40}},
    };
    for (const auto &[name, land, grazer, goal, open, hunted] : known) {
        CAPTURE(name);
        for (const bool walled : {true, false}) {
            CAPTURE(walled);
            std::vector<Placed> creatures{grazer};
            creatures[0].position = walled ? behind : open;
            if (hunted)
                creatures.push_back({creatures[0].position + kinetra::Vec2{0, 3}, evo::Role::hunter, 1});
            REQUIRE(evo::region_wall_between(creatures[0].position, goal) == walled);
            const auto world = placed_world(land, creatures);
            CHECK(world.attractor_of(world.creatures()[0]) == (walled ? std::nullopt : std::optional(goal)));
        }
    }
}

TEST_CASE("a hunter smells no prey behind a stone wall, and water hides nothing from anyone") {
    const auto river = evo::region_river();
    const kinetra::Vec2 near{river.near_x - 1, 0}, far{river.far_x + 1, 0};
    constexpr kinetra::Vec2 wall_left{-58, 110}, wall_right{-53, 110}, beside{-53, 105};
    REQUIRE(evo::region_wall_between(wall_left, wall_right));
    REQUIRE_FALSE(evo::region_wall_between(beside, wall_right));
    REQUIRE_FALSE(evo::region_wall_between(near, far));
    const auto drawn = [](kinetra::Vec2 from, kinetra::Vec2 to, evo::Role role) {
        const bool hunter = role == evo::Role::hunter;
        std::vector<Placed> creatures{{from, role}};
        if (hunter)
            creatures.push_back({to, evo::Role::grazer, 1});
        const auto world = placed_world({.food = hunter ? std::nullopt : std::optional(to)}, creatures);
        return world.attractor_of(world.creatures()[0]);
    };
    for (const auto role : {evo::Role::hunter, evo::Role::grazer}) {
        CAPTURE(static_cast<int>(role));
        CHECK(drawn(beside, wall_right, role) == wall_right);
        CHECK_FALSE(drawn(wall_left, wall_right, role).has_value());
        CHECK_FALSE(drawn(wall_right, wall_left, role).has_value());
        CHECK(drawn(near, far, role) == far);
        CHECK(drawn(far, near, role) == near);
    }
    const std::array seeker{Placed{near}};
    const auto world = placed_world({.wood = far}, seeker);
    CHECK(world.attractor_of(world.creatures()[0]) == far);
}

TEST_CASE("before the first fire a camp that lacks its stones holds back its own tribe and no other") {
    for (const std::uint8_t tribe : {std::uint8_t{0}, std::uint8_t{1}}) {
        CAPTURE(tribe);
        const std::array grazers{Placed{.position = {0, 0}, .tribe = tribe, .wood = 2}, Placed{{-24, 3}}};
        auto world = placed_world({.camp = kinetra::Vec2{-24, 0}}, grazers);
        world.tick();
        REQUIRE(world.camps().size() == (tribe == 0 ? 1u : 2u));
        CHECK(world.camps().back().tribe == tribe);
    }
}

TEST_CASE("food grows round a home where a grazer lives, and not round one where only a hunter stands") {
    auto settings = walking();
    settings.food_per_second = 60;
    settings.food_limit = 400;
    const std::array creatures{Placed{{-300, -300}}, Placed{{0, 0}, evo::Role::hunter, 1}};
    auto world =
        placed_world({.camp = kinetra::Vec2{-300, -300}, .hearth = true, .fire = true}, creatures, settings);
    evo::testing::run(world, 400);
    const auto start = kinetra::Aabb{-settings.half_extents, settings.half_extents};
    REQUIRE(world.food().size() > 300);
    const auto beside_hunter =
        std::ranges::count_if(world.food(), [&](kinetra::Vec2 piece) { return holds(start, piece); });
    CHECK(beside_hunter > 0);
    CHECK(static_cast<std::size_t>(beside_hunter) * 4 < world.food().size());
}

TEST_CASE("a line at the river has no hut before stone came across, and builds one after") {
    for (const std::uint32_t seed : {3u, 59u}) {
        CAPTURE(seed);
        auto world = line_from(Region::river, seed);
        std::size_t dry = 0;
        while (world.seconds() < 240 && world.tally().huts == 0) {
            world.tick();
            if (world.tally().crossings > 0)
                continue;
            ++dry;
            CHECK(world.tally().huts == 0);
        }
        CHECK(dry > 3600);
        CHECK(world.tally().crossings > 0);
        CHECK_FALSE(world.trips().empty());
        CHECK(world.tally().huts > 0);
    }
}

TEST_CASE("a founder in the maze does not starve against a wall") {
    for (const std::uint32_t seed : {7u, 24u, 37u, 38u, 52u, 67u, 72u, 83u, 88u}) {
        CAPTURE(seed);
        auto world = line_from(Region::maze, seed);
        while (world.seconds() < 100 && !world.creatures().empty())
            world.tick();
        CHECK_FALSE(world.creatures().empty());
        CHECK(world.tally().births > 0);
    }
}

TEST_CASE("a line that dies out comes back on clear ground at its own start") {
    for (const auto start : evo::all_regions) {
        CAPTURE(evo::region_name(start));
        auto settings = walking();
        settings.start = start;
        settings.lifespan = 0.5f;
        settings.rescue_below = 1;
        settings.rescue_seconds = 0.05f;
        const std::vector<evo::Founder> founders{{.brain = steady(0, 0), .body = {.size = 1.8f}}};
        evo::World world(settings, 7, founders);
        std::uint64_t rescued = 0;
        while (rescued < 60 && world.seconds() < 300) {
            world.tick();
            if (world.tally().rescued == rescued)
                continue;
            rescued = world.tally().rescued;
            const auto &founder = world.creatures().back();
            CHECK_FALSE(blocked(world, founder.position, settings.creature_radius * founder.body.size));
            CHECK(
                holds(kinetra::Aabb{evo::region_place(start).start, evo::region_place(start).start}.expanded(
                          settings.half_extents),
                      founder.position));
            if (start == Region::meadow)
                CHECK_FALSE(world.river()->across(founder.position));
        }
        CHECK(rescued >= 60);
    }
}

TEST_CASE(
    "the night's pack finds a line that moved away, also in the maze, the open rift and over the river") {
    for (const kinetra::Vec2 home : {kinetra::Vec2{-20, 140}, kinetra::Vec2{-128, 0}, kinetra::Vec2{40, 3000},
                                     kinetra::Vec2{-4000, -4000}}) {
        CAPTURE(home.x);
        CAPTURE(home.y);
        auto settings = evo::regions_settings();
        settings.night.day_seconds = 4;
        settings.night.pack = 8;
        settings.food_at_start = 0;
        const evo::World founded(settings, 5, evo::graduate_founders(evo::stored_schools()));
        const std::vector<Walker> walkers(founded.creatures().size(), Walker{home, {1, 0}, 1});
        auto text = with_walkers(stored(founded), walkers, 0);
        const auto rift = evo::region_place(Region::rift).area;
        const bool in_rift = holds(rift, home);
        if (in_rift)
            text = edited(text, "rift", [&](std::size_t, std::vector<std::string> &parts) {
                parts = {"rift",
                         "12",
                         "0",
                         "1",
                         hex(rift.min.x + 1),
                         hex(rift.min.y + 1),
                         hex(rift.max.x - 1),
                         hex(rift.max.y - 1),
                         "0"};
            });
        auto world = again(text, settings);
        while (!world.night() && world.seconds() < 10)
            world.tick();
        REQUIRE(world.night());
        std::size_t pack = 0;
        for (const auto &hunter : world.creatures()) {
            if (hunter.role != evo::Role::hunter)
                continue;
            ++pack;
            CHECK(kinetra::distance(hunter.position, home) < 60);
            const auto near = kinetra::Aabb{hunter.position, hunter.position};
            const float radius = settings.creature_radius * hunter.body.size - 0.001f;
            for (const auto &wall : evo::region_walls(near.expanded({radius, radius})))
                CHECK_FALSE(holds(wall.expanded({radius, radius}), hunter.position));
            CHECK((in_rift || !rift.overlaps(near)));
        }
        CHECK(pack >= 1);
        CHECK(pack <= 8);
    }
}
