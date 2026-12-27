#include "evo/carcass.h"
#include "evo/graduates.h"
#include "evo/observatory.h"
#include "evo/open_world.h"
#include "evo/regions.h"
#include "evo/tick_systems.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <kinetra/simulation/physics.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::run;
using evo::testing::stored;

constexpr int per_second = 60, minute = 60 * per_second;
constexpr std::uint64_t minute_of_ticks = 3600;

struct Placed {
    kinetra::Vec2 position;
    float energy{2};
    float age{};
    bool born{};
};

evo::World restored(const std::string &text, const evo::WorldSettings &rules) {
    std::istringstream in(text);
    return evo::World::restored(in, rules);
}

std::string hex(float value) {
    std::ostringstream out;
    out << std::hex << std::setw(8) << std::setfill('0') << std::bit_cast<std::uint32_t>(value);
    return out.str();
}

evo::WorldSettings idle(int grazers, int hunters) {
    auto settings = bare(grazers, hunters);
    settings.carcasses.on = settings.growth.on = true;
    settings.rest_cost = settings.speed_cost = settings.call_cost = 0;
    settings.breed_energy = settings.energy_limit = 5;
    settings.population_limit = grazers + hunters;
    settings.lifespan = 1e6f;
    settings.bodies = false;
    return settings;
}

evo::World placed(const evo::WorldSettings &settings, const std::vector<Placed> &places,
                  const evo::Founder &grazer = {evo::testing::steady(0, 0), 0}) {
    std::vector<evo::Founder> founders{grazer};
    if (settings.hunters > 0)
        founders.push_back({evo::testing::steady(0, 0), 1, evo::Role::hunter});
    const evo::World world(settings, 3, founders);
    REQUIRE(world.creatures().size() == places.size());
    constexpr std::size_t parent_word = 2, position_word = 15, energy_word = 21, age_word = 22;
    std::istringstream in(stored(world));
    std::ostringstream out;
    std::size_t next = 0;
    for (std::string line; std::getline(in, line);) {
        if (!line.starts_with("c ")) {
            out << line << '\n';
            continue;
        }
        const auto &place = places.at(next++);
        std::vector<std::string> words;
        std::istringstream split(line);
        for (std::string word; split >> word;)
            words.push_back(word);
        if (place.born)
            words[parent_word] = words[1] == "1" ? "2" : "1";
        words[position_word] = hex(place.position.x);
        words[position_word + 1] = hex(place.position.y);
        words[energy_word] = hex(place.energy);
        words[age_word] = hex(place.age);
        for (std::size_t word = 0; word < words.size(); ++word)
            out << (word == 0 ? "" : " ") << words[word];
        out << '\n';
    }
    auto changed = restored(out.str(), settings);
    for (std::size_t index = 0; index < places.size(); ++index) {
        REQUIRE(changed.creatures()[index].position == places[index].position);
        REQUIRE(changed.creatures()[index].energy == places[index].energy);
        REQUIRE(changed.creatures()[index].age == places[index].age);
    }
    return changed;
}

evo::Carcass body_of(float energy) {
    evo::Carcass carcass;
    carcass.id = 1;
    carcass.laid = carcass.left = energy;
    return carcass;
}

constexpr float far_away = 8;
constexpr float hunter_reach_to_newborn = 0.75f;
}

TEST_CASE("a hunter that holds more than its size allows catches nothing and loses nothing (#637)") {
    auto world = placed(idle(1, 1), {{{0, 0}, 1}, {{0, 0}, 4, 0, true}});
    REQUIRE(world.creatures()[1].role == evo::Role::hunter);
    REQUIRE(evo::most_energy(world.creatures()[1], world.settings()) < 4);
    run(world, 2);
    CHECK(world.tally().caught == 0);
    CHECK(world.creatures().back().role == evo::Role::hunter);
    CHECK(world.creatures().back().energy == 4);
}

TEST_CASE("a young hunter swallows what its small body has room for, the rest stays on the carcass (#637)") {
    auto world = placed(idle(1, 1), {{{0, 0}, 1}, {{0, 0}, 2.4f, 0, true}});
    world.tick();
    REQUIRE(world.tally().caught == 1);
    CHECK(world.creatures()[0].energy == doctest::Approx(2.5));
    REQUIRE(world.carcasses()->lying().size() == 1);
    CHECK(world.carcasses()->lying()[0].laid == doctest::Approx(1 + 0.6 - 0.1));
}

TEST_CASE("a newborn is caught only within the reach of its small body (#637)") {
    const auto catches = [](float distance, bool born) {
        auto world = placed(idle(1, 1), {{{distance, 0}, 1, 0, born}, {{0, 0}, 1}});
        world.tick();
        return world.tally().caught;
    };
    CHECK(catches(hunter_reach_to_newborn - 0.01f, true) == 1);
    CHECK(catches(hunter_reach_to_newborn + 0.01f, true) == 0);
    CHECK(catches(hunter_reach_to_newborn + 0.01f, false) == 1);
}

TEST_CASE(
    "the carcass of a child holds flesh by the square of its size, and is touched at that size (#637)") {
    auto settings = idle(3, 0);
    const float halfway = 0.5f * settings.growth.youth * settings.lifespan;
    const auto world_with_eater_at = [&](float distance) {
        auto world = placed(
            settings, {{{0, 0}, 0, halfway, true}, {{distance, 0}, 1.9f}, {{-far_away, 0}, 0, 0, true}});
        world.tick();
        return world;
    };
    constexpr float reach = 0.5f + 0.375f;
    const auto dead = world_with_eater_at(reach + 0.01f);
    const auto lying = dead.carcasses()->lying();
    REQUIRE(lying.size() == 2);
    CHECK(lying[0].cause == evo::Cause::starved);
    CHECK(lying[0].grown == doctest::Approx(0.75));
    CHECK(lying[0].laid == doctest::Approx(0.6 * 0.75 * 0.75));
    CHECK(lying[1].grown == doctest::Approx(0.5));
    CHECK(lying[1].laid == doctest::Approx(0.6 * 0.5 * 0.5));

    const auto eaten = [&](float distance) {
        auto world = world_with_eater_at(distance);
        run(world, per_second);
        return world.carcasses()->account().eaten_by_grazers;
    };
    CHECK(eaten(reach - 0.01f) == doctest::Approx(0.6 * 0.75 * 0.75));
    CHECK(eaten(reach + 0.01f) == 0);
}

TEST_CASE("a hungry newborn eats from a carcass until its small body is full, and it is no meal (#637)") {
    const auto fed = [](bool born) {
        auto world = placed(idle(2, 0), {{{0, 0}, 1.9f, 0, born}, {{0, 0}, 5, 2e6f}});
        run(world, per_second);
        REQUIRE(world.tally().aged == 1);
        REQUIRE(world.creatures().size() == 1);
        CHECK(world.creatures()[0].eaten == 0);
        CHECK(world.tally().eaten == 0);
        CHECK(world.carcasses()->account().eaten_by_grazers ==
              doctest::Approx(static_cast<double>(world.creatures()[0].energy) - 1.9));
        return world.creatures()[0].energy;
    };
    CHECK(fed(true) == doctest::Approx(2.5));
    CHECK(fed(false) == doctest::Approx(2.9));
}

TEST_CASE("a body eaten empty still lies until its minute is over, and gives the ground nothing (#637)") {
    evo::Carcasses carcasses({.on = true}, per_second);
    carcasses.lay(body_of(1));
    CHECK(carcasses.eat(0, 3, evo::Role::hunter) == 1);
    CHECK(carcasses.eat(0, 3, evo::Role::grazer) == 0);
    for (std::uint64_t tick = 0; tick < minute_of_ticks; ++tick) {
        CHECK(carcasses.decay(tick).empty());
        REQUIRE(carcasses.lying().size() == 1);
    }
    CHECK(carcasses.decay(minute_of_ticks).empty());
    CHECK(carcasses.lying().empty());
    CHECK(carcasses.account() ==
          evo::CarcassAccount{.laid = 1, .eaten_by_hunters = 1, .eaten_by_grazers = 0, .returned = 0});
}

TEST_CASE("what is left after a meal returns in equal parts over the seconds that remain (#637)") {
    evo::Carcasses carcasses({.on = true}, per_second);
    carcasses.lay(body_of(60));
    std::vector<float> parts;
    for (std::uint64_t tick = 0; tick <= minute_of_ticks; ++tick) {
        for (const auto &part : carcasses.decay(tick))
            parts.push_back(part.energy);
        if (tick == minute_of_ticks / 2)
            CHECK(carcasses.eat(0, 15, evo::Role::grazer) == 15);
    }
    REQUIRE(parts.size() == 60);
    for (std::size_t second = 0; second < parts.size(); ++second)
        CHECK(parts[second] == doctest::Approx(second < 30 ? 1 : 0.5));
    CHECK(carcasses.lying().empty());
    CHECK(carcasses.account().returned == doctest::Approx(45));
    CHECK(evo::balances(carcasses.state()));
}

TEST_CASE("fertility says how many meals the ground gains for a meal of a carcass (#637)") {
    const auto gained = [](float fertility) {
        auto settings = idle(1, 0);
        settings.half_extents = {16, 16};
        settings.food_per_second = 0.01f;
        settings.carcasses.fertility = fertility;
        settings.ground.mode = evo::GroundMode::on;
        settings.ground.recovery_seconds = 1e5f;
        settings.ground.balance = 0.01f;
        settings.ground.richest = 100;
        auto world = placed(settings, {{{4, 4}, 5, 2e6f}});
        const float meal = world.ground()->meal(1);
        REQUIRE(meal > 0);
        run(world, minute + 1);
        CHECK(world.carcasses()->account().returned == doctest::Approx(5.6));
        return (world.ground()->richness({4, 4}) - 1) / meal;
    };
    CHECK(gained(0) == 0);
    CHECK(gained(1) == doctest::Approx(5.6).epsilon(0.01));
    CHECK(gained(4) == doctest::Approx(4 * 5.6).epsilon(0.01));
}

TEST_CASE("bodies lie, fade and are eaten the same without a ground as above one that is watched (#637)") {
    const auto account = [](evo::GroundMode mode) {
        evo::WorldSettings settings;
        settings.hunters = 8;
        settings.carcasses.on = settings.growth.on = true;
        settings.ground.mode = mode;
        evo::World world(settings, 5,
                         std::vector<evo::Founder>{{evo::testing::chaser(), 0},
                                                   {evo::testing::chaser(), 1, evo::Role::hunter}});
        run(world, 2 * minute);
        return world.carcasses()->account();
    };
    const auto without = account(evo::GroundMode::off);
    CHECK(without.returned > 0);
    CHECK(without == account(evo::GroundMode::watch));
}

TEST_CASE("a child breeds only from eighty percent of its size (#637)") {
    const auto youngest_parent = [](bool growth) {
        evo::WorldSettings settings;
        settings.growth.on = growth;
        settings.food_per_second = 60;
        settings.population_limit = 100;
        settings.founders = 8;
        settings.rest_cost = settings.speed_cost = 0;
        evo::World world(settings, 5, std::vector<evo::Founder>{{evo::testing::chaser(), 0}});
        float youngest = std::numeric_limits<float>::max();
        std::uint32_t newest = 0;
        for (int tick = 0; tick < 40 * per_second; ++tick) {
            world.tick();
            const auto creatures = world.creatures();
            const auto before = newest;
            for (const auto &creature : creatures) {
                newest = std::max(newest, creature.id);
                if (creature.id <= before || creature.parent == creature.id)
                    continue;
                const auto parent = std::ranges::find(creatures, creature.parent, &evo::Creature::id);
                if (parent != creatures.end() && parent->parent != parent->id)
                    youngest = std::min(youngest, parent->age);
            }
        }
        return youngest;
    };
    constexpr float eighty_percent_grown = 0.6f * 18;
    CHECK(youngest_parent(false) < eighty_percent_grown);
    const float grown = youngest_parent(true);
    CHECK(grown >= doctest::Approx(eighty_percent_grown));
    CHECK(grown < 90);
}

TEST_CASE("a small kind of body is grown sooner, as its life is shorter (#637)") {
    const auto settings = idle(1, 0);
    evo::Creature creature;
    creature.id = 2;
    creature.parent = 1;
    creature.body.size = 0.5f;
    const float youth = 0.2f * settings.lifespan * evo::scale_of(creature.body).lifetime;
    REQUIRE(youth < 0.2f * settings.lifespan);
    creature.age = 0.99f * youth;
    CHECK(evo::body_radius(creature, settings) < 0.25f);
    creature.age = 1.01f * youth;
    CHECK(evo::body_radius(creature, settings) == 0.25f);
}

TEST_CASE("a newborn smells food only as far as its small body reaches (#637)") {
    auto settings = idle(1, 0);
    settings.half_extents = {24, 20};
    auto world = placed(settings, {{{0, 0}, 1}});
    REQUIRE(world.scatter_food({13, 0}) > 0);
    auto creature = world.creatures()[0];
    CHECK(world.attractor_of(creature).has_value());
    creature.parent = creature.id + 1;
    CHECK_FALSE(world.attractor_of(creature).has_value());
}

TEST_CASE("who walks into a world that grows its children is grown (#637)") {
    auto rules = evo::WorldSettings{};
    rules.growth.on = true;
    auto world = evo::stored_open_world(rules);
    REQUIRE(world.settings().growth.on);
    auto founder = evo::graduate_founders(evo::stored_schools()).front();
    founder.role = evo::Role::grazer;
    const auto tribe = world.admit_line(founder, "Yara");
    std::size_t arrived = 0;
    for (const auto &creature : world.creatures())
        if (creature.tribe == tribe) {
            ++arrived;
            CHECK(evo::scale_of(creature, world.settings()).grown == 1);
        }
    CHECK(arrived == evo::newcomer_count);
}

TEST_CASE("a child that rests against a wall, a rock or the edge of the world grows out of it (#637)") {
    const auto grown_at = [](evo::WorldSettings settings, kinetra::Vec2 place) {
        settings.lifespan = 90;
        auto world = placed(settings, {{place, 1, 0, true}});
        run(world, 19 * per_second);
        REQUIRE(world.creatures().size() == 1);
        REQUIRE(evo::body_radius(world.creatures()[0], world.settings()) == 0.5f);
        return world.creatures()[0].position;
    };
    constexpr float newborn = 0.25f, grown = 0.5f, slack = 0.001f;

    auto maze = idle(1, 0);
    maze.habitat = evo::Habitat::maze;
    const evo::World with_walls(maze, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    REQUIRE_FALSE(with_walls.walls().empty());
    const auto wall = with_walls.walls()[0];
    const float middle = std::clamp(0.f, wall.min.y, wall.max.y);
    CHECK(wall.min.x - grown_at(maze, {wall.min.x - newborn, middle}).x >= grown - slack);

    auto rocky = idle(1, 0);
    rocky.rocks = 1;
    const evo::World with_rock(rocky, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    REQUIRE(with_rock.rocks().size() == 1);
    const auto rock = with_rock.rocks()[0];
    const kinetra::Vec2 inward{rock.position.x > 0 ? -1.f : 1.f, 0};
    const auto beside = grown_at(rocky, rock.position + inward * (rock.radius + newborn));
    CHECK(kinetra::distance(beside, rock.position) >= rock.radius + grown - slack);

    const auto plain = idle(1, 0);
    const float edge = plain.half_extents.x;
    CHECK(edge - grown_at(plain, {edge - newborn, 0}).x >= grown - slack);
}

namespace {
std::vector<kinetra::Aabb> walls_around(const evo::World &world, kinetra::Aabb area) {
    if (world.settings().habitat != evo::Habitat::regions)
        return {world.walls().begin(), world.walls().end()};
    auto walls = evo::region_walls(area);
    if (const auto gate = world.rift_gate())
        walls.push_back(*gate);
    return walls;
}

float deepest_in_a_wall(const evo::World &world) {
    float deepest = 0;
    for (const auto &creature : world.creatures()) {
        const float radius = evo::body_radius(creature, world.settings());
        const auto body = kinetra::circle_body(creature.position, radius, kinetra::Motion::dynamic);
        const auto area = kinetra::Aabb{creature.position, creature.position}.expanded({radius, radius});
        for (const auto &wall : walls_around(world, area)) {
            if (!wall.overlaps(area))
                continue;
            if (const auto contact = kinetra::collide(body, kinetra::box_body(wall)))
                deepest = std::max(deepest, contact->penetration);
        }
    }
    return deepest;
}

bool passes_a_wall(const evo::World &world, kinetra::Vec2 from, kinetra::Vec2 to) {
    const kinetra::Aabb way{{std::min(from.x, to.x), std::min(from.y, to.y)},
                            {std::max(from.x, to.x), std::max(from.y, to.y)}};
    return std::ranges::any_of(walls_around(world, way), [&](const kinetra::Aabb &wall) {
        return kinetra::swept_box_overlaps(from, to, {}, kinetra::box_body(wall));
    });
}

evo::WorldSettings narrow_maze() {
    auto settings = idle(1, 0);
    settings.habitat = evo::Habitat::maze;
    settings.half_extents = {5, 10};
    settings.rock_radius_min = settings.rock_radius_max = 0.2f;
    settings.body_drift = 0;
    settings.lifespan = 90;
    return settings;
}
}

TEST_CASE("growing bodies that move never sink into a wall and never pass one (#637)") {
    using evo::Region;
    for (const auto habitat : {evo::Habitat::maze, evo::Habitat::river, evo::Habitat::regions})
        for (const auto &[seed, start] :
             {std::pair{4U, Region::maze}, {5U, Region::rift}, {6U, Region::river}}) {
            CAPTURE(evo::habitat_name(habitat));
            CAPTURE(evo::region_name(start));
            CAPTURE(seed);
            evo::WorldSettings settings;
            settings.habitat = habitat;
            if (habitat == evo::Habitat::regions)
                settings.start = start;
            settings.growth.on = true;
            settings.food_per_second = 40;
            settings.bodies = false;
            evo::World world(settings, seed, std::vector<evo::Founder>{{evo::testing::chaser(), 0}});
            float deepest = 0;
            std::size_t passed = 0, young = 0;
            for (int tick = 0; tick < 40 * per_second; ++tick) {
                const std::vector<evo::Creature> before(world.creatures().begin(), world.creatures().end());
                world.tick();
                deepest = std::max(deepest, deepest_in_a_wall(world));
                for (const auto &creature : world.creatures()) {
                    young += evo::scale_of(creature, world.settings()).grown < 1 ? 1U : 0U;
                    const auto same = std::ranges::find(before, creature.id, &evo::Creature::id);
                    if (same != before.end())
                        passed += passes_a_wall(world, same->position, creature.position) ? 1U : 0U;
                }
            }
            CHECK(young > 0);
            CHECK(deepest < 0.001f);
            CHECK(passed == 0);
        }
}

TEST_CASE("a child that rests against the closed gate of the large world grows out of it (#637)") {
    auto settings = idle(1, 0);
    settings.habitat = evo::Habitat::regions;
    settings.start = evo::Region::rift;
    settings.lifespan = 90;
    constexpr float newborn = 0.25f, grown = 0.5f, slack = 0.001f;
    const auto gate = evo::region_rift_gate();
    const kinetra::Vec2 place{gate.max.x + newborn, gate.center().y};
    auto world = placed(settings, {{place, 1, 0, true}});
    REQUIRE(world.walls().empty());
    REQUIRE(world.rift_gate().has_value());
    REQUIRE(evo::body_radius(world.creatures()[0], settings) == newborn);
    float deepest = 0;
    for (int tick = 0; tick < 19 * per_second; ++tick) {
        world.tick();
        deepest = std::max(deepest, deepest_in_a_wall(world));
    }
    REQUIRE(world.creatures().size() == 1);
    REQUIRE(evo::body_radius(world.creatures()[0], settings) == grown);
    REQUIRE(world.rift_gate().has_value());
    CHECK(deepest < slack);
    CHECK(world.creatures()[0].position.x >= gate.max.x + grown - slack);
    CHECK(world.creatures()[0].position.y == place.y);
}

TEST_CASE("a child that grows into the closed gate is no hit, and one that drives into it is (#637)") {
    constexpr float newborn = 0.25f;
    const auto child_at_the_gate = [&](evo::Habitat habitat, float forward) {
        auto settings = idle(1, 0);
        settings.habitat = habitat;
        if (habitat == evo::Habitat::regions)
            settings.start = evo::Region::rift;
        settings.lifespan = 90;
        const evo::World empty(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
        const auto gate = habitat == evo::Habitat::rift ? *empty.rift_gate() : evo::region_rift_gate();
        const kinetra::Vec2 place{habitat == evo::Habitat::rift ? empty.bounds().max.x - newborn
                                                                : gate.max.x + newborn,
                                  gate.center().y};
        auto world = placed(settings, {{place, 1, 0, true}}, {evo::testing::steady(forward, 0), 0});
        evo::testing::run(world, 19 * per_second);
        REQUIRE(world.creatures().size() == 1);
        REQUIRE(evo::body_radius(world.creatures()[0], settings) == settings.creature_radius);
        return world;
    };
    for (const auto habitat : {evo::Habitat::regions, evo::Habitat::rift}) {
        CAPTURE(evo::habitat_name(habitat));
        const auto still = child_at_the_gate(habitat, 0);
        CHECK(still.rift_hits() == 0);
        const bool gate_on_the_right = habitat == evo::Habitat::rift;
        const auto faces_right = still.creatures()[0].facing.x > 0;
        CHECK(child_at_the_gate(habitat, gate_on_the_right == faces_right ? 1.f : -1.f).rift_hits() > 0);
    }
}

TEST_CASE("a child without room to grow stays between the walls, or a wall and the edge (#637)") {
    const auto settings = narrow_maze();
    constexpr float newborn = 0.5f, grown = 1, large = 2;
    const evo::World empty(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    const auto walls = empty.walls();
    REQUIRE(walls.size() == 4);
    const auto child = [&](kinetra::Vec2 at, float forward) {
        evo::Founder founder{evo::testing::steady(forward, 0), 0};
        founder.body.size = large;
        return placed(settings, {{at, 1, 0, true}}, founder);
    };
    const float edge = -settings.half_extents.x;
    for (const auto &[low, high] : {std::pair{edge, walls[0].min.x}, {walls[0].max.x, walls[1].min.x}})
        for (const float start : {low + newborn, high - newborn}) {
            CAPTURE(start);
            REQUIRE(high - low > 2 * newborn);
            REQUIRE(high - low < 2 * grown);
            auto still = child({start, 0}, 0);
            run(still, 30 * per_second);
            REQUIRE(still.creatures().size() == 1);
            CHECK(evo::body_radius(still.creatures()[0], settings) == grown);
            CHECK(still.creatures()[0].position.x == doctest::Approx((low + high) / 2).epsilon(1e-3));
            CHECK(still.creatures()[0].position.y == 0);

            auto walking = child({start, 0}, 1);
            std::size_t passed = 0, outside = 0;
            for (int tick = 0; tick < 60 * per_second; ++tick) {
                const auto from = walking.creatures()[0].position;
                walking.tick();
                REQUIRE(walking.creatures().size() == 1);
                const auto to = walking.creatures()[0].position;
                passed += passes_a_wall(walking, from, to) ? 1U : 0U;
                outside += walking.bounds().overlaps({to, to}) ? 0U : 1U;
            }
            CHECK(passed == 0);
            CHECK(outside == 0);
        }
}

TEST_CASE("a child between a wall and a rock grows out along the wall, not into it (#637)") {
    auto settings = idle(1, 0);
    settings.habitat = evo::Habitat::maze;
    settings.lifespan = 90;
    const evo::World empty(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    const auto wall = empty.walls()[0];
    constexpr float newborn = 0.25f, grown = 0.5f, gap = 0.6f, slack = 0.001f;
    const evo::Neighbor rock{{wall.max.x + gap + 1, 0}, 1};
    for (const float beside : {0.f, 0.1f}) {
        CAPTURE(beside);
        auto text = stored(placed(settings, {{{wall.max.x + newborn, beside}, 1, 0, true}}));
        const std::string none = "\nrocks 0\n";
        const auto at = text.find(none);
        REQUIRE(at != std::string::npos);
        text.replace(at, none.size(),
                     "\nrocks 1\nr " + hex(rock.position.x) + ' ' + hex(rock.position.y) + ' ' +
                         hex(rock.radius) + '\n');
        auto world = restored(text, settings);
        REQUIRE(world.rocks().size() == 1);
        for (int tick = 0; tick < 20 * per_second; ++tick) {
            world.tick();
            REQUIRE(world.creatures()[0].position.x > wall.max.x);
        }
        const auto rests = world.creatures()[0].position;
        CHECK(deepest_in_a_wall(world) < slack);
        if (beside > 0)
            CHECK(kinetra::distance(rests, rock.position) >= rock.radius + grown - slack);
        else
            CHECK(rests.y == 0);
    }
}

TEST_CASE("a stored world of the ecology flow takes neither carcasses nor growth (#637)") {
    auto settings = bare(2, 0);
    settings.ecology = evo::Ecology::flow;
    const auto text = stored(evo::World(settings, 3, std::vector<evo::Founder>{{evo::testing::chaser(), 0}}));
    evo::WorldSettings carcasses, growth;
    carcasses.carcasses.on = true;
    growth.growth.on = true;
    CHECK_NOTHROW(restored(text, {}));
    CHECK_THROWS_WITH(restored(text, carcasses), doctest::Contains("leave --carcasses out"));
    CHECK_THROWS_WITH(restored(text, growth), doctest::Contains("leave --growth out"));
}

namespace {
struct Lines final : evo::ObservationSink {
    void open(std::string_view) override {}
    void line(std::string_view file, std::string_view text) override {
        if (file == "carcasses.jsonl")
            lines.emplace_back(text);
    }
    void flush() override {}
    void close() override {}

    double sum(const std::string &key) const {
        double total = 0;
        for (const auto &line : lines) {
            const auto at = line.find("\"" + key + "\":");
            REQUIRE(at != std::string::npos);
            total += std::stod(line.substr(at + key.size() + 3));
        }
        return total;
    }

    std::vector<std::string> lines;
};
}

TEST_CASE("an observatory over a stored world counts only the energy of the dead since it opened (#637)") {
    constexpr std::array<std::string_view, 1> schools{"meadow"};
    evo::WorldSettings settings;
    settings.hunters = 8;
    settings.carcasses.on = true;
    evo::World first(settings, 5,
                     std::vector<evo::Founder>{{evo::testing::chaser(), 0},
                                               {evo::testing::chaser(), 1, evo::Role::hunter}});
    run(first, 2 * minute);
    auto world = restored(stored(first), settings);
    const auto before = world.carcasses()->account();
    REQUIRE(before.laid > 0);
    Lines sink;
    evo::Observatory observatory(sink, world, schools);
    for (int tick = 0; tick < 2 * minute; ++tick) {
        world.tick();
        observatory.observe(world);
    }
    REQUIRE(sink.lines.size() == 2);
    const auto now = world.carcasses()->account();
    CHECK(sink.sum("laid") == doctest::Approx(now.laid - before.laid).epsilon(1e-3));
    CHECK(sink.sum("eaten_by_hunters") ==
          doctest::Approx(now.eaten_by_hunters - before.eaten_by_hunters).epsilon(1e-3));
    CHECK(sink.sum("eaten_by_grazers") ==
          doctest::Approx(now.eaten_by_grazers - before.eaten_by_grazers).epsilon(1e-3));
    CHECK(sink.sum("returned") == doctest::Approx(now.returned - before.returned).epsilon(1e-3));
}

TEST_CASE(
    "a hunter that catches two in one tick leaves what it had no room for, and nothing is lost (#637)") {
    auto world = placed(idle(3, 1), {{{0, 0}, 1}, {{0, 0}, 1}, {{0, 0}, 1}, {{0, 0}, 4.1f}});
    world.tick();
    REQUIRE(world.tally().caught == 2);
    REQUIRE(world.creatures().size() == 2);
    CHECK(world.creatures()[1].energy == doctest::Approx(5));
    const auto lying = world.carcasses()->lying();
    REQUIRE(lying.size() == 2);
    CHECK(lying[0].laid + lying[1].laid == doctest::Approx(2 * 1.6 - 0.9));
    CHECK(std::max(lying[0].laid, lying[1].laid) == doctest::Approx(1.3));
}

TEST_CASE("a body lies for its seconds and feeds once a second at another tick rate too (#637)") {
    constexpr int ticks = 30;
    auto settings = idle(2, 0);
    settings.tick_seconds = 1.f / ticks;
    auto world = placed(settings, {{{0, 0}, 0.5f}, {{0, 0}, 5, 2e6f}});
    const auto eaten = [&] { return world.carcasses()->account().eaten_by_grazers; };
    run(world, ticks - 1);
    REQUIRE(world.carcasses()->lying().size() == 1);
    CHECK(eaten() == 0);
    world.tick();
    CHECK(eaten() == doctest::Approx(1));
    run(world, ticks - 1);
    CHECK(eaten() == doctest::Approx(1));
    world.tick();
    CHECK(eaten() == doctest::Approx(2));
    run(world, 58 * ticks);
    REQUIRE(world.carcasses()->lying().size() == 1);
    CHECK(world.carcasses()->lying()[0].left > 0);
    world.tick();
    CHECK(world.carcasses()->lying().empty());
    CHECK(world.carcasses()->account().returned == doctest::Approx(5.6 - 2));
}

TEST_CASE("a body that lies for one second returns whole at its end (#637)") {
    auto settings = idle(1, 0);
    settings.carcasses.seconds = 1;
    auto world = placed(settings, {{{0, 0}, 5, 2e6f}});
    run(world, per_second);
    REQUIRE(world.carcasses()->lying().size() == 1);
    CHECK(world.carcasses()->account().returned == 0);
    world.tick();
    CHECK(world.carcasses()->lying().empty());
    CHECK(world.carcasses()->account().returned == doctest::Approx(5.6));
}

TEST_CASE("bodies fade in their minute with every system of the menu switched off (#637)") {
    auto world = placed(idle(1, 0), {{{0, 0}, 5, 2e6f}});
    world.tick();
    REQUIRE(world.carcasses()->lying().size() == 1);
    std::size_t off = 0;
    for (const auto &system : evo::tick_systems)
        if (system.row) {
            REQUIRE(kinetra::switch_system(world.tick_pipeline(), evo::tick_systems,
                                           kinetra::system_name(system), false));
            ++off;
        }
    REQUIRE(off > 0);
    run(world, minute - 1);
    CHECK(world.carcasses()->lying().size() == 1);
    world.tick();
    CHECK(world.carcasses()->lying().empty());
    CHECK(world.carcasses()->account().returned == doctest::Approx(5.6));
}

TEST_CASE("a stored world keeps carcasses or growth when it has only the one (#637)") {
    for (const bool carcasses : {true, false}) {
        CAPTURE(carcasses);
        evo::WorldSettings settings;
        settings.hunters = 8;
        settings.carcasses.on = carcasses;
        settings.growth.on = !carcasses;
        evo::World world(settings, 5,
                         std::vector<evo::Founder>{{evo::testing::chaser(), 0},
                                                   {evo::testing::chaser(), 1, evo::Role::hunter}});
        run(world, 30 * per_second + 17);
        const auto again = restored(stored(world), {});
        CHECK((again.carcasses() != nullptr) == carcasses);
        CHECK(again.settings().growth.on == !carcasses);
        evo::testing::restore_and_compare(world, {}, 2, [](bool holds) { REQUIRE(holds); });
    }
}

TEST_CASE("a stored world that takes growth makes only its children small, by their age (#637)") {
    evo::WorldSettings settings;
    evo::World plain(settings, 5, std::vector<evo::Founder>{{evo::testing::chaser(), 0}});
    run(plain, 12 * per_second);
    settings.growth.on = true;
    const auto world = restored(stored(plain), settings);
    REQUIRE(world.creatures().size() == plain.creatures().size());
    std::size_t children = 0, young_founders = 0;
    for (std::size_t index = 0; index < world.creatures().size(); ++index) {
        const auto &creature = world.creatures()[index];
        CHECK(creature.position == plain.creatures()[index].position);
        CHECK(creature.energy == plain.creatures()[index].energy);
        const bool founder = creature.parent == creature.id;
        const float share = founder ? 1 : std::min(1.f, creature.age / 18);
        children += founder ? 0U : 1U;
        young_founders += founder && creature.age < 18 ? 1U : 0U;
        CHECK(evo::body_radius(creature, world.settings()) == doctest::Approx(0.25f + 0.25f * share));
    }
    CHECK(children > 0);
    CHECK(young_founders > 0);
}

TEST_CASE("in the large world with every layer each death leaves one body for a minute (#637)") {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::regions;
    settings.start = evo::Region::maze;
    settings.settling = settings.night.on = true;
    settings.hunter_rescue_below = 0;
    settings.movement = evo::Movement::body;
    settings.ground.mode = evo::GroundMode::on;
    settings.climate.seasons = true;
    settings.carcasses.on = settings.growth.on = true;
    settings.body_drift = 0.05f;
    evo::World world(settings, 5, std::vector<evo::Founder>{{evo::testing::chaser(), 0}});
    std::vector<std::pair<std::uint32_t, std::uint64_t>> died;
    std::size_t most = 0;
    for (int tick = 0; tick < 3 * minute + 17; ++tick) {
        const auto now = world.ticks();
        world.tick();
        std::erase_if(died, [&](const auto &one) { return now - one.second >= minute_of_ticks; });
        for (const auto &death : world.deaths())
            if (death.cause != evo::Cause::left)
                died.emplace_back(death.id, now);
        const auto lying = world.carcasses()->lying();
        REQUIRE(std::ranges::equal(lying, died, {},
                                   [](const evo::Carcass &one) { return std::pair{one.id, one.tick}; }));
        REQUIRE(evo::balances(world.carcasses()->state()));
        most = std::max(most, lying.size());
    }
    CHECK(most > 1);
    CHECK(world.carcasses()->account().returned > 0);
    evo::testing::restore_and_compare(world, settings, 2, [](bool holds) { REQUIRE(holds); });
}
