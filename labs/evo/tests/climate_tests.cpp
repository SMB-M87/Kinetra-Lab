#include "evo/climate.h"
#include "evo/configuration.h"
#include "evo/ground.h"
#include "evo/observatory.h"
#include "evo/regions.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iterator>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::run;
using evo::testing::stored;

constexpr int per_second = 60;
constexpr kinetra::Vec2 meadow{4, 4}, maze{-44, 116}, rift{-124, 4}, bank{20, 100}, between{-60, 4};

std::vector<evo::Founder> still() {
    return {{evo::testing::steady(0, 0), 0}};
}

evo::ClimateSettings seasons(float year_seconds = 1200, float swing = 0.5f, float half_year_distance = 160) {
    return {true, year_seconds, swing, half_year_distance};
}

std::uint64_t ticks_of(float seconds) {
    return static_cast<std::uint64_t>(seconds) * per_second;
}

evo::World restored(const std::string &text, const evo::WorldSettings &rules) {
    std::istringstream in(text);
    return evo::World::restored(in, rules);
}

std::string changed(std::string text, const std::string &from, const std::string &to) {
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    return text.replace(at, from.size(), to);
}

std::string hex(float value) {
    std::ostringstream out;
    out << std::hex << std::setw(8) << std::setfill('0') << std::bit_cast<std::uint32_t>(value);
    return out.str();
}

evo::WorldSettings tall_meadow() {
    auto settings = bare(0, 0);
    settings.half_extents = {16, 40};
    settings.food_per_second = 60;
    settings.food_limit = 100000;
    return settings;
}

struct Halves {
    double south{}, north{};
};

Halves food_of(const evo::World &world) {
    const auto food = world.food();
    const auto south = std::ranges::count_if(food, [](kinetra::Vec2 piece) { return piece.y < 0; });
    return {static_cast<double>(south), static_cast<double>(std::ssize(food) - south)};
}

Halves food_in(evo::World &world, float seconds) {
    const auto before = food_of(world);
    run(world, static_cast<int>(ticks_of(seconds)));
    const auto after = food_of(world);
    return {after.south - before.south, after.north - before.north};
}

evo::WorldSettings large_world() {
    auto settings = evo::one_line_settings();
    settings.habitat = evo::Habitat::regions;
    return settings;
}

struct Lines final : evo::ObservationSink {
    void open(std::string_view file) override { files[std::string(file)]; }
    void line(std::string_view file, std::string_view text) override {
        files[std::string(file)].emplace_back(text);
    }
    void flush() override {}
    void close() override {}

    std::vector<std::string> of(std::string_view kind) const {
        std::vector<std::string> found;
        for (const auto &line : files.at("ground.jsonl"))
            if (line.find("\"of\":\"" + std::string(kind) + '"') != std::string::npos)
                found.push_back(line);
        return found;
    }

    std::map<std::string, std::vector<std::string>> files;
};

float real_after(const std::string &line, const std::string &key) {
    const auto at = line.find('"' + key + "\":");
    REQUIRE(at != std::string::npos);
    return std::stof(line.substr(at + key.size() + 3));
}
}

TEST_CASE("a season rises and falls in a straight line around 1, and half a year apart from south to north "
          "(#632)") {
    const evo::Climate climate(seasons(), per_second);
    const auto at = [&](float seconds, float y) { return climate.season(ticks_of(seconds), {0, y}); };
    CHECK(at(0, 0) == doctest::Approx(1));
    CHECK(at(150, 0) == doctest::Approx(1.25));
    CHECK(at(300, 0) == doctest::Approx(1.5));
    CHECK(at(450, 0) == doctest::Approx(1.25));
    CHECK(at(600, 0) == doctest::Approx(1));
    CHECK(at(900, 0) == doctest::Approx(0.5));
    CHECK(at(1200, 0) == at(0, 0));
    CHECK(at(300, 80) == doctest::Approx(1));
    CHECK(climate.richest() == doctest::Approx(1.5));
    for (int second = 0; second < 1200; second += 50) {
        const auto now = static_cast<float>(second);
        CAPTURE(second);
        CHECK(at(now, 0) + at(now, 160) == doctest::Approx(2));
        CHECK(at(now, 0) + at(now, -160) == doctest::Approx(2));
        CHECK(at(now, 0) == doctest::Approx(at(now, 320)));
        CHECK(at(now, 0) == climate.season(ticks_of(now), {500, 0}));
    }
    const auto maze_middle = evo::region_place(evo::Region::maze).area.center().y;
    CHECK(at(900, maze_middle) > 1.1f);
    CHECK(at(300, maze_middle) < 0.9f);
}

TEST_CASE("the mean season of a whole year is 1 at every place, whatever the numbers (#632)") {
    for (const auto &settings : {seasons(), seasons(10, 1, 7), seasons(40, 0.25f, 1e6f), seasons(4, 0, 1)})
        for (const float y : {-1e6f, -163.f, -3.f, 0.f, 41.f, 112.f, 9999.f}) {
            CAPTURE(settings.year_seconds);
            CAPTURE(y);
            const evo::Climate climate(settings, per_second);
            const auto year = ticks_of(settings.year_seconds);
            double sum = 0;
            for (std::uint64_t tick = 0; tick < year; ++tick) {
                const float season = climate.season(tick, {0, y});
                if (season < 1 - settings.swing || season > climate.richest())
                    FAIL("a season lies outside its swing");
                sum += static_cast<double>(season);
            }
            CHECK(sum / static_cast<double>(year) == doctest::Approx(1).epsilon(1e-6));
        }
}

TEST_CASE(
    "over whole years food falls as without seasons, in the north and in the south, only at other times "
    "(#632)") {
    constexpr float year = 40;
    const auto plain = tall_meadow();
    auto turning = plain;
    turning.climate = seasons(year, 0.5f, 40);
    for (const auto mode : {evo::GroundMode::off, evo::GroundMode::watch, evo::GroundMode::on}) {
        CAPTURE(evo::ground_mode_name(mode));
        turning.ground.mode = mode;
        evo::World even(plain, 5, {}), world(turning, 5, {});
        food_in(even, 5 * year);
        food_in(world, 5 * year);
        const auto without = food_of(even), with = food_of(world);
        CHECK(with.south == doctest::Approx(without.south).epsilon(0.03));
        CHECK(with.north == doctest::Approx(without.north).epsilon(0.03));
        CHECK((world.ground() == nullptr || world.ground()->state().barren == 0));
        food_in(world, year / 4);
        const auto southern_summer = food_in(world, year / 2), northern_summer = food_in(world, year / 2);
        CHECK(southern_summer.north < 0.85 * southern_summer.south);
        CHECK(northern_summer.south < 0.85 * northern_summer.north);
    }
}

TEST_CASE("a world gives the season at a point, and none without seasons (#632)") {
    auto settings = tall_meadow();
    CHECK_FALSE(evo::WorldSettings{}.climate.seasons);
    CHECK_FALSE(evo::World(settings, 1, {}).season({}).has_value());
    settings.climate = seasons(40, 0.5f, 40);
    evo::World world(settings, 1, {});
    run(world, 10 * per_second);
    CHECK(world.season({0, 0}).value_or(0) == doctest::Approx(1.5));
    CHECK(world.season({0, 40}).value_or(0) == doctest::Approx(0.5));
}

TEST_CASE("the numbers of a season that is off change nothing (#632)") {
    auto settings = tall_meadow();
    settings.food_at_start = 50;
    auto other = settings;
    other.climate = {false, 7, 1, 3};
    evo::World world(settings, 4, {}), same(other, 4, {});
    run(world, 600);
    run(same, 600);
    CHECK(stored(world) == stored(same));
    CHECK(stored(world).find("\nlayers") == std::string::npos);
}

TEST_CASE("the food at the start is that of a world without seasons (#632)") {
    auto settings = tall_meadow();
    settings.food_at_start = 300;
    const evo::World plain(settings, 9, {});
    settings.climate = seasons(40, 1, 10);
    const evo::World turning(settings, 9, {});
    CHECK(turning.food().size() == 300);
    CHECK(std::ranges::equal(plain.food(), turning.food()));
}

TEST_CASE("a season refuses a piece before the ground does, so poor ground counts no piece twice (#632)") {
    auto settings = tall_meadow();
    settings.ground.mode = evo::GroundMode::on;
    settings.habitat = evo::Habitat::regions;
    settings.start = evo::Region::meadow;
    settings.half_extents = evo::WorldSettings{}.half_extents;
    for (auto &place : settings.ground.places)
        place.richness = 0.5f;
    constexpr float year = 40;
    evo::World plain(settings, 6, {});
    run(plain, static_cast<int>(ticks_of(4 * year)));
    settings.climate = seasons(year);
    evo::World turning(settings, 6, {});
    run(turning, static_cast<int>(ticks_of(4 * year)));
    const auto refused = [](const evo::World &world) {
        return static_cast<double>(world.ground()->state().barren);
    };
    REQUIRE(refused(plain) == doctest::Approx(4 * year * 60 / 2).epsilon(0.05));
    CHECK(refused(turning) == doctest::Approx(refused(plain)).epsilon(0.05));
    CHECK(static_cast<double>(turning.food().size()) ==
          doctest::Approx(static_cast<double>(plain.food().size())).epsilon(0.05));
}

TEST_CASE("a full open world gives up no food for a piece that the season refuses (#632)") {
    auto settings = bare(4, 0);
    settings.habitat = evo::Habitat::open;
    settings.half_extents = {32, 20};
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1e6f;
    settings.food_at_start = settings.food_limit = 80;
    settings.food_per_second = 1;
    settings.climate = seasons(40, 1, 1e6f);
    evo::World world(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(1, 0), 0}});
    REQUIRE(world.food().size() == 80);
    int left_behind_in_winter = 0, lost = 0;
    for (int tick = 0; tick < 40 * per_second; ++tick) {
        const auto before = world.food().size();
        const auto eaten = world.tally().eaten;
        const bool winter = world.season({}).value_or(1) < 0.5f;
        const auto left_behind = [&](kinetra::Vec2 piece) {
            return std::ranges::all_of(world.creatures(), [&](const evo::Creature &creature) {
                return kinetra::distance(creature.position, piece) > 70;
            });
        };
        if (winter && before == 80 && std::ranges::any_of(world.food(), left_behind))
            ++left_behind_in_winter;
        world.tick();
        lost += world.food().size() + (world.tally().eaten - eaten) < before ? 1 : 0;
    }
    CHECK(left_behind_in_winter > 30);
    CHECK(lost == 0);
}

TEST_CASE(
    "food that falls around creatures keeps its yearly amount wherever they gather, and most of it falls "
    "where it is summer (#632)") {
    constexpr float half_year = 160;
    auto settings = bare(5, 0);
    settings.habitat = evo::Habitat::open;
    settings.population_limit = settings.founders;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1e6f;
    settings.food_per_second = 120;
    settings.food_limit = 100000;
    settings.food_energy = 0.001f;
    const std::vector<evo::Founder> walkers{{evo::testing::steady(1, 0), 0}};
    const auto south_from = [&](const evo::WorldSettings &rules, const std::array<kinetra::Vec2, 5> &places) {
        const evo::World world(rules, 3, walkers);
        auto text = stored(world);
        const auto row = [](kinetra::Vec2 position, kinetra::Vec2 facing) {
            std::string words;
            for (const float value : {position.x, position.y, 0.f, 0.f, facing.x, facing.y})
                words += ' ' + hex(value);
            return words + ' ';
        };
        for (std::size_t index = 0; index < places.size(); ++index) {
            const auto &creature = world.creatures()[index];
            text = changed(text, row(creature.position, creature.facing), row(places.at(index), {0, -1}));
        }
        return restored(text, rules);
    };
    const std::array<kinetra::Vec2, 5> summer{{{0, 60}, {0, 70}, {0, 80}, {0, 90}, {0, 100}}},
        winter{{{0, 80}, {200, -60}, {200, -70}, {200, -90}, {200, -100}}};

    auto pacing = south_from(settings, summer);
    run(pacing, 5 * per_second);
    const float from = pacing.creatures()[0].position.y;
    run(pacing, 5 * per_second);
    const float pace = (from - pacing.creatures()[0].position.y) / 5;
    REQUIRE(pace > 1);
    const float year = std::round(2 * half_year / pace);
    settings.climate = seasons(year, 0.5f, half_year);

    for (const auto mode : {evo::GroundMode::off, evo::GroundMode::on})
        for (const auto *places : {&summer, &winter}) {
            CAPTURE(evo::ground_mode_name(mode));
            CAPTURE((places == &summer));
            settings.ground.mode = mode;
            auto world = south_from(settings, *places);
            const auto season = [&] {
                double sum = 0;
                for (const auto &creature : world.creatures())
                    sum += static_cast<double>(world.season(creature.position).value_or(0));
                return sum / static_cast<double>(world.creatures().size());
            };
            const auto usual = season();
            REQUIRE(usual == doctest::Approx(places == &summer ? 1.425 : 0.775));
            run(world, static_cast<int>(ticks_of(year)));
            REQUIRE(world.creatures().size() == places->size());
            CHECK(season() == doctest::Approx(usual).epsilon(0.1));
            const auto barren = world.ground() ? world.ground()->state().barren : 0;
            const auto fallen = static_cast<double>(world.food().size() + world.tally().eaten + barren);
            CHECK(fallen == doctest::Approx(120 * static_cast<double>(year)).epsilon(0.03));
            if (places == &winter) {
                const auto by_summer =
                    std::ranges::count_if(world.food(), [](auto at) { return at.x < 100; });
                CHECK(static_cast<double>(by_summer) / static_cast<double>(world.food().size()) ==
                      doctest::Approx(1.5 / (5 * usual)).epsilon(0.05));
            }
        }
}

TEST_CASE(
    "in the large world food around a home keeps its winter, and only that around creatures is evened out "
    "(#632)") {
    constexpr float year = 80, rate = 30;
    auto settings = bare(1, 0);
    settings.habitat = evo::Habitat::regions;
    settings.half_extents = evo::WorldSettings{}.half_extents;
    settings.settling = true;
    settings.material_per_second = 0;
    settings.rest_cost = 0;
    settings.lifespan = 1e6f;
    settings.food_per_second = rate;
    settings.food_limit = 100000;
    settings.climate = seasons(year, 1, 1e6f);
    const auto text = stored(evo::World(settings, 4, still()));
    const std::string before_fires = "\ntally 0 0 0 0 0 0 0 0 0 0 0 0 0 0 ";
    const auto in_winter = [&](const std::string &fires) {
        auto world = restored(changed(text, before_fires + '0', before_fires + fires), settings);
        food_in(world, year / 2);
        const auto eaten = world.tally().eaten;
        const auto fallen = food_in(world, year / 2);
        return (fallen.south + fallen.north + static_cast<double>(world.tally().eaten - eaten)) /
               static_cast<double>(rate * year / 2);
    };
    CHECK(in_winter("0") == doctest::Approx(0.5).epsilon(0.08));
    CHECK(in_winter("1") == doctest::Approx(0.7 * 0.5 + 0.3).epsilon(0.08));
}

TEST_CASE("a patch lives as many pieces with seasons as without, and stands still while the world is full "
          "(#632)") {
    auto settings = evo::with_patches(bare(0, 0));
    settings.half_extents = {24, 20};
    settings.food_per_second = 60;
    settings.food_limit = 1000000;
    settings.patch_pieces = 20;
    const auto moves = [](const evo::WorldSettings &rules, int run_seconds) {
        evo::World world(rules, 4, {});
        int moved = 0;
        auto before = std::vector(world.patches().begin(), world.patches().end());
        for (int tick = 0; tick < run_seconds * per_second; ++tick) {
            world.tick();
            for (std::size_t patch = 0; patch < before.size(); ++patch)
                moved += world.patches()[patch].center == before[patch].center ? 0 : 1;
            before.assign(world.patches().begin(), world.patches().end());
        }
        return moved;
    };
    auto turning = settings;
    turning.climate = seasons(40);
    const auto usual = moves(settings, 160);
    REQUIRE(usual > 400);
    CHECK(moves(turning, 160) == doctest::Approx(usual).epsilon(0.05));
    settings.food_limit = turning.food_limit = 100;
    CHECK(moves(settings, 40) == moves(turning, 40));
}

TEST_CASE("each place of the large world has its own ground (#632)") {
    const evo::GroundSettings settings;
    CHECK(evo::ground_place(settings, meadow) == evo::ordinary_ground);
    CHECK(evo::ground_place(settings, between) == evo::ordinary_ground);
    CHECK(evo::ground_place(settings, maze) == evo::GroundPlace{0.6f, 1});
    CHECK(evo::ground_place(settings, rift) == evo::GroundPlace{1.5f, 0.25f});
    CHECK(evo::ground_place(settings, bank) == evo::GroundPlace{1, 2});
    const auto river = evo::region_river();
    CHECK(evo::ground_place(settings, {river.near_x - 15, 0}).recovery == 2);
    CHECK(evo::ground_place(settings, {river.near_x - 17, 0}).recovery == 1);
    CHECK(evo::ground_place(settings, {river.far_x + 15, -500}).recovery == 2);
    CHECK(evo::ground_place(settings, {river.far_x + 17, -500}).recovery == 1);

    auto other = settings;
    other.places = {{{1.1f, 1.2f}, {0.3f, 0.4f}, {0.5f, 0.6f}, {0.7f, 0.8f}}};
    other.river_reach = 1;
    CHECK(evo::ground_place(other, meadow) == other.places[0]);
    CHECK(evo::ground_place(other, maze) == other.places[1]);
    CHECK(evo::ground_place(other, rift) == other.places[2]);
    CHECK(evo::ground_place(other, bank) == evo::ordinary_ground);
    CHECK(evo::ground_place(other, {river.near_x, 0}) == other.places[3]);
}

TEST_CASE("the ground of a place returns to the place's own richness at the place's own pace, and a small "
          "world has no places (#632)") {
    auto settings = large_world();
    settings.ground.mode = evo::GroundMode::watch;
    settings.ground.feet = 0;
    const evo::World large(settings, 3, still());
    CHECK(large.ground()->richness(meadow) == 1);
    CHECK(large.ground()->richness(maze) == 0.6f);
    CHECK(large.ground()->richness(rift) == 1.5f);
    CHECK(restored(stored(large), {}).ground()->richness(maze) == 0.6f);
    settings.habitat = evo::Habitat::open;
    const evo::World open(settings, 3, still());
    for (const auto point : {meadow, maze, rift})
        CHECK(open.ground()->richness(point) == 1);

    evo::Ground ground({}, 14, {32, 20}, 1, true);
    CHECK(ground.survey().poorest_changed == 1);
    for (const auto point : {meadow, maze, rift, bank}) {
        ground.wear(point, 9);
        REQUIRE(ground.richness(point) == 0);
    }
    CHECK(ground.survey().worn == 4);
    const auto rest = [&](int seconds) {
        for (int second = 0; second < seconds; ++second)
            ground.recover();
    };
    rest(150);
    CHECK(ground.richness(meadow) == doctest::Approx(0.5).epsilon(1e-3));
    CHECK(ground.richness(maze) == doctest::Approx(0.5).epsilon(1e-3));
    CHECK(ground.richness(rift) == doctest::Approx(0.125).epsilon(1e-3));
    CHECK(ground.richness(bank) == doctest::Approx(1).epsilon(1e-3));
    rest(1700);
    CHECK(ground.state().cells.empty());
    CHECK(ground.richness(maze) == 0.6f);
    CHECK(ground.richness(rift) == 1.5f);
}

TEST_CASE("the maze grows less food than the meadow, and the bank as much (#632)") {
    auto settings = large_world();
    settings.settling = false;
    settings.food_per_second = 60;
    settings.food_limit = 100000;
    settings.food_at_start = 0;
    settings.founders = settings.rescue_below = 0;
    settings.ground.mode = evo::GroundMode::on;
    const auto refused = [&](evo::Region start) {
        settings.start = start;
        evo::World world(settings, 3, {});
        run(world, 60 * per_second);
        return static_cast<double>(world.ground()->state().barren) / 3600;
    };
    CHECK(refused(evo::Region::meadow) == 0);
    CHECK(refused(evo::Region::river) == 0);
    CHECK(refused(evo::Region::maze) == doctest::Approx(0.4).epsilon(0.1));
}

TEST_CASE("a stored world with seasons goes on as the world that ran on, with and without a ground (#632)") {
    for (const auto mode : evo::ground_modes)
        for (const auto habitat : evo::all_habitats) {
            CAPTURE(evo::ground_mode_name(mode));
            CAPTURE(evo::habitat_name(habitat));
            evo::WorldSettings settings;
            settings.habitat = habitat;
            settings.settling = true;
            settings.founders = 16;
            settings.climate = seasons(35, 0.75f, 90);
            settings.ground.mode = mode;
            settings.ground.places[1] = {0.7f, 3};
            settings.ground.river_reach = 9;
            evo::World world(settings, 6, std::vector<evo::Founder>{{evo::testing::chaser(), 0}});
            run(world, 15 * per_second + 17);
            const auto text = stored(world);
            CHECK(text.starts_with("evo-world 12\n"));
            CHECK((text.find("\nground ") != std::string::npos) == (mode != evo::GroundMode::off));
            auto rules = settings;
            rules.climate = {};
            rules.ground = {};
            auto again = restored(text, rules);
            CHECK(again.settings().climate == settings.climate);
            if (mode != evo::GroundMode::off)
                CHECK(again.settings().ground == settings.ground);
            CHECK(stored(again) == text);
            run(world, 10 * per_second);
            run(again, 10 * per_second);
            CHECK(stored(again) == stored(world));
        }
}

TEST_CASE("a stored world takes the layer it lacks and keeps the one it has (#632)") {
    auto rules = bare(1, 0);
    const auto plain = stored(evo::World(rules, 3, still()));
    auto grounded = rules, turning = rules, both = rules;
    grounded.ground.mode = both.ground.mode = evo::GroundMode::on;
    turning.climate = both.climate = seasons(100);
    CHECK(restored(plain, turning).settings().climate == turning.climate);
    CHECK(stored(restored(plain, turning)) == stored(evo::World(turning, 3, still())));
    const auto with_ground = restored(stored(evo::World(grounded, 3, still())), turning);
    const auto with_seasons = restored(stored(evo::World(turning, 3, still())), grounded);
    for (const auto *world : {&with_ground, &with_seasons}) {
        CHECK(world->settings().climate == both.climate);
        CHECK(world->settings().ground == both.ground);
        CHECK(world->ground() != nullptr);
        CHECK(world->season({}).has_value());
        CHECK(stored(*world) == stored(evo::World(both, 3, still())));
    }
    const auto large = large_world();
    auto large_grounded = large;
    large_grounded.ground.mode = evo::GroundMode::on;
    const auto given = restored(stored(evo::World(large, 3, still())), large_grounded);
    CHECK(given.ground()->richness(maze) == 0.6f);
}

TEST_CASE("stored seasons that name something unknown or out of range are refused (#632)") {
    auto settings = bare(1, 0);
    settings.climate = seasons();
    const auto text = stored(evo::World(settings, 3, still()));
    const auto year = "year " + hex(1200), swing = " swing " + hex(0.5f);
    REQUIRE(text.find("\nlayers seasons on " + year + swing + " half_year_distance " + hex(160) + '\n') !=
            std::string::npos);
    const auto refused = [&](const std::string &from, const std::string &to, const char *reason) {
        CAPTURE(to);
        CHECK_THROWS_WITH_AS(restored(changed(text, from, to), {}), doctest::Contains(reason),
                             std::runtime_error);
    };
    refused("seasons on", "seasons off", "has seasons that are not on");
    refused("layers seasons on", "layers", "names neither a ground nor seasons");
    refused(swing, "", "names no 'swing'");
    refused(swing, swing + swing, "names 'swing' twice");
    refused(swing, swing + " cell " + hex(8), "names 'cell' without 'ground'");
    refused(swing, swing + " barren 0", "names 'barren' without 'ground'");
    refused(swing, " swing " + hex(1.5f), "Invalid settings of the seasons");
    refused(year, "year " + hex(0), "Invalid settings of the seasons");
    refused(" glide pieces", " glide flow", "ecology flow");

    settings.climate.seasons = false;
    settings.ground.mode = evo::GroundMode::on;
    const auto ground = stored(evo::World(settings, 3, still()));
    CHECK_THROWS_WITH_AS(restored(changed(ground, " barren", swing + " barren"), {}),
                         doctest::Contains("names 'swing' without 'seasons'"), std::runtime_error);
    CHECK_THROWS_WITH_AS(
        restored(changed(ground, "maze_richness " + hex(0.6f), "maze_richness " + hex(1.6f)), {}),
        doctest::Contains("Invalid settings of the ground"), std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(changed(ground, " richest " + hex(1.5f), " richest " + hex(1)), {}),
                         doctest::Contains("'richest' is lower than 'rift_richness'"), std::runtime_error);
}

TEST_CASE("a world refuses seasons and places it cannot have (#632)") {
    const auto refused = [](const evo::WorldSettings &settings, const char *reason) {
        CHECK_THROWS_WITH_AS(evo::validate(settings), doctest::Contains(reason), std::invalid_argument);
    };
    evo::WorldSettings on;
    on.climate = seasons();
    CHECK_NOTHROW(evo::validate(on));
    auto flow = on;
    flow.ecology = evo::Ecology::flow;
    refused(flow, "leave --seasons out");
    auto odd = on;
    odd.tick_seconds = 0.03f;
    refused(odd, "whole number of ticks");
    for (float evo::ClimateSettings::*number :
         {&evo::ClimateSettings::year_seconds, &evo::ClimateSettings::swing,
          &evo::ClimateSettings::half_year_distance})
        for (const float wrong : {-1.f, 1e9f, std::nanf("")}) {
            auto settings = on;
            settings.climate.*number = wrong;
            refused(settings, "Invalid settings of the seasons");
            settings.climate.seasons = false;
            CHECK_NOTHROW(evo::validate(settings));
        }
    on.climate.seasons = false;
    on.ground.mode = evo::GroundMode::on;
    CHECK_NOTHROW(evo::validate(on));
    for (std::size_t place = 0; place < evo::region_count; ++place)
        for (const auto wrong : {evo::GroundPlace{1.6f, 1}, evo::GroundPlace{-1, 1}, evo::GroundPlace{1, -1},
                                 evo::GroundPlace{1, std::nanf("")}}) {
            auto settings = on;
            settings.ground.places[place] = wrong;
            refused(settings, "Invalid settings of the ground");
        }
    for (const auto region : evo::all_regions) {
        auto settings = on;
        settings.ground.places[static_cast<std::size_t>(region)].richness = 1.6f;
        const auto reason =
            "'richest' is lower than '" + std::string(evo::region_name(region)) + "_richness'";
        refused(settings, reason.c_str());
    }
    on.ground.river_reach = -1;
    refused(on, "Invalid settings of the ground");
}

TEST_CASE("an observatory writes the season at each tribe's middle and the ground of each place (#632)") {
    constexpr std::array<std::string_view, 1> schools{"meadow"};
    for (const auto mode : {evo::GroundMode::off, evo::GroundMode::on}) {
        CAPTURE(evo::ground_mode_name(mode));
        auto settings = large_world();
        settings.start = evo::Region::maze;
        settings.founders = 6;
        settings.rest_cost = 0;
        settings.climate = seasons(100);
        settings.ground.mode = mode;
        evo::World world(settings, 7, still());
        auto unobserved = world;
        Lines sink;
        evo::Observatory observatory(sink, world, schools);
        for (int tick = 0; tick < 70 * per_second; ++tick) {
            world.tick();
            unobserved.tick();
            observatory.observe(world);
        }
        observatory.close(world);
        CHECK(stored(world) == stored(unobserved));

        const bool with_ground = mode != evo::GroundMode::off;
        const auto &about = sink.files.at("run.json").front();
        CHECK(about.find("\"seasons\":{\"year_seconds\":100,\"swing\":0.5,\"half_year_distance\":160}") !=
              std::string::npos);
        CHECK((about.find("\"rift\":{\"richness\":1.5,\"recovery\":0.25}") != std::string::npos) ==
              with_ground);
        CHECK(sink.of("world").size() == (with_ground ? 2 : 0));

        const auto tribes = sink.of("tribe");
        REQUIRE(tribes.size() == 2);
        kinetra::Vec2 sum{};
        float living = 0;
        for (const auto &creature : world.creatures())
            if (creature.role == evo::Role::grazer) {
                sum = sum + creature.position;
                ++living;
            }
        REQUIRE(living > 0);
        CHECK(real_after(tribes.back(), "season") ==
              doctest::Approx(world.season(sum / living).value_or(0)).epsilon(1e-4));
        CHECK((tribes.back().find("\"grazers\":") != std::string::npos) == with_ground);

        const auto places = sink.of("place");
        REQUIRE(places.size() == 2 * evo::region_count);
        for (std::size_t place = 0; place < evo::region_count; ++place) {
            const auto &line = places[evo::region_count + place];
            const auto region = evo::all_regions.at(place);
            CHECK(line.find("\"place\":\"" + std::string(evo::region_name(region)) + '"') !=
                  std::string::npos);
            const auto middle = evo::region_place(region).area.center();
            CHECK(real_after(line, "season") == doctest::Approx(world.season(middle).value_or(0)));
            CHECK((line.find("\"richness\":") != std::string::npos) == with_ground);
        }
        if (with_ground) {
            CHECK(real_after(places[evo::region_count + 1], "richness") == doctest::Approx(0.6));
            CHECK(real_after(places[evo::region_count + 2], "richness") == doctest::Approx(1.5));
        }
    }
}

TEST_CASE("the mean richness of an area counts each of its cells once (#632)") {
    evo::Ground ground({}, 14, {32, 20}, 1);
    const kinetra::Aabb area{{0, 0}, {16, 16}};
    CHECK(ground.mean_richness(area) == 1);
    ground.wear({4, 4}, 0.5f);
    ground.wear({12, 20}, 1);
    ground.enrich({12, 12}, 0.25f);
    CHECK(ground.mean_richness(area) == doctest::Approx(1 - 0.25f / 4));
    CHECK(ground.mean_richness({{1, 1}, {2, 2}}) == 0.5f);
}

TEST_CASE("the line of a place counts the cells that belong to it, the near bank in the river's (#632)") {
    constexpr std::array<std::string_view, 1> schools{"meadow"};
    constexpr kinetra::Vec2 near_bank{12, 4}, far_bank{28, 4}, inland{4, 4}, up_the_bank{12, 100};
    auto settings = large_world();
    settings.ground.mode = evo::GroundMode::watch;
    settings.ground.feet = 0;
    settings.ground.places[static_cast<std::size_t>(evo::Region::river)].richness = 1.3f;
    const auto text = stored(evo::World(settings, 3, still()));
    const auto line_of = [&](const std::string &world, std::string_view place) {
        const auto one = restored(world, {});
        Lines sink;
        evo::Observatory observatory(sink, one, schools);
        observatory.close(one);
        const auto lines = sink.of("place");
        const auto found = std::ranges::find_if(lines, [&](const std::string &line) {
            return line.find("\"place\":\"" + std::string(place) + '"') != std::string::npos;
        });
        REQUIRE(found != lines.end());
        return *found;
    };
    const auto richness = [&](const std::string &world, std::string_view place) {
        return real_after(line_of(world, place), "richness");
    };
    CHECK(richness(text, "meadow") == doctest::Approx(1));
    CHECK(richness(text, "maze") == doctest::Approx(0.6));
    CHECK(richness(text, "rift") == doctest::Approx(1.5));
    CHECK(richness(text, "river") == doctest::Approx(1.3));

    constexpr int rows = 6, river_columns = 4, meadow_columns = 5;
    const auto with_worn = [&](kinetra::Vec2 point) {
        const auto cell = std::to_string(static_cast<int>(std::floor(point.x / 8))) + ' ' +
                          std::to_string(static_cast<int>(std::floor(point.y / 8)));
        return changed(text, "\nground 0\n", "\nground 1\ng " + cell + ' ' + hex(0) + '\n');
    };
    for (const auto shore : {near_bank, far_bank}) {
        const auto worn = with_worn(shore);
        CAPTURE(shore.x);
        CHECK(richness(worn, "meadow") == doctest::Approx(1));
        CHECK(richness(worn, "river") == doctest::Approx(1.3 - 1.3 / (rows * river_columns)));
    }
    CHECK(richness(with_worn(inland), "meadow") == doctest::Approx(1 - 1. / (rows * meadow_columns)));
    CHECK(richness(with_worn(inland), "river") == doctest::Approx(1.3));
    CHECK(richness(with_worn(up_the_bank), "river") == doctest::Approx(1.3));

    const auto all_river = changed(text, "reach " + hex(16), "reach " + hex(1000));
    CHECK(line_of(all_river, "meadow").find("\"richness\":null") != std::string::npos);
    CHECK(richness(all_river, "river") == doctest::Approx(1.3));
}

TEST_CASE("the maze stands at 1.2 when the meadow is leanest, and a season repeats every 320 units and every "
          "year, however far (#632)") {
    const evo::Climate climate(seasons(), per_second);
    const auto middle_of = [](evo::Region region) { return evo::region_place(region).area.center(); };
    CHECK(climate.season(ticks_of(900), middle_of(evo::Region::meadow)) == doctest::Approx(0.5));
    CHECK(climate.season(ticks_of(900), middle_of(evo::Region::maze)) == doctest::Approx(1.2).epsilon(1e-4));
    CHECK(climate.season(ticks_of(300), middle_of(evo::Region::maze)) == doctest::Approx(0.8).epsilon(1e-4));
    const auto year = ticks_of(1200);
    for (const std::uint64_t tick : {0u, 1u, 17999u, 18000u, 40000u, 71999u})
        for (const float y : {-160.f, 0.f, 80.f}) {
            CAPTURE(tick);
            CAPTURE(y);
            const float near = climate.season(tick, {0, y});
            CHECK(climate.season(tick + year * 1'000'000'000, {0, y}) == near);
            CHECK(climate.season(tick, {0, y + 320 * 3000}) == near);
            CHECK(climate.season(tick, {0, y - 320 * 3000}) == near);
        }
}

TEST_CASE("a year without a swing gives piece for piece as much food as no seasons (#632)") {
    const auto plain = tall_meadow();
    auto level = plain;
    level.climate = seasons(7, 0, 13);
    evo::World without(plain, 5, {}), with(level, 5, {});
    for (int tick = 0; tick < 20 * per_second; ++tick) {
        without.tick();
        with.tick();
        REQUIRE(with.food().size() == without.food().size());
    }
    CHECK(with.food().size() >= 1199);
}

TEST_CASE("food follows the season on top of a drought and of the live share of the food (#632)") {
    constexpr float year = 8;
    constexpr std::array<std::uint32_t, 5> seeds{1, 2, 3, 4, 5};
    auto settings = tall_meadow();
    settings.food_per_second = 240;
    settings.climate = seasons(year, 1, 1e6f);
    for (const bool drought : {false, true})
        for (const float share : {1.f, 2.f}) {
            CAPTURE(drought);
            CAPTURE(share);
            std::array<double, 4> fallen{};
            for (const auto seed : seeds) {
                evo::World world(settings, seed, {});
                auto rules = world.rules();
                rules.food_share = share;
                world.set_rules(rules);
                if (drought)
                    REQUIRE(world.start_drought());
                for (auto &quarter : fallen) {
                    const auto food = food_in(world, year / 4);
                    quarter += food.south + food.north;
                }
            }
            const double usual = 240. * static_cast<double>(year) / 4 * seeds.size() *
                                 static_cast<double>(share) *
                                 (drought ? static_cast<double>(settings.drought_factor) : 1);
            CHECK(fallen[0] == doctest::Approx(1.5 * usual).epsilon(0.1));
            CHECK(fallen[1] == doctest::Approx(1.5 * usual).epsilon(0.1));
            CHECK(fallen[2] == doctest::Approx(0.5 * usual).epsilon(0.1));
            CHECK(fallen[3] == doctest::Approx(0.5 * usual).epsilon(0.1));
        }
}

TEST_CASE("a patch in a wall waits for its season as one in the open does (#632)") {
    auto settings = evo::with_patches(bare(1, 0));
    settings.habitat = evo::Habitat::regions;
    settings.start = evo::Region::maze;
    settings.half_extents = {32, 32};
    settings.food_patches = 1;
    settings.patch_radius = 1;
    settings.patch_pieces = 1000;
    settings.food_per_second = 60;
    const auto text = stored(evo::World(settings, 4, still()));
    const auto open = evo::World(settings, 4, still()).patches()[0].center;
    const auto at = evo::region_place(evo::Region::maze).start;
    const auto walls = evo::region_stone_walls(kinetra::Aabb{at, at}.expanded({32, 32}));
    const auto wide = std::ranges::find_if(walls, [&](const kinetra::Aabb &wall) {
        return std::min(wall.half_extents().x, wall.half_extents().y) > settings.patch_radius;
    });
    REQUIRE(wide != walls.end());
    const auto line = [](kinetra::Vec2 center) {
        return "\npatches 1\na " + hex(center.x) + ' ' + hex(center.y);
    };
    const auto grown = [&](kinetra::Vec2 center, const evo::ClimateSettings &climate) {
        auto rules = settings;
        rules.climate = climate;
        auto world = restored(changed(text, line(open), line(center)), rules);
        run(world, per_second);
        REQUIRE(world.patches()[0].center == center);
        return world.patches()[0].grown;
    };
    for (const auto center : {open, wide->center()}) {
        CAPTURE(center.x);
        CAPTURE(center.y);
        const auto winter = seasons(1e6f, 1, center.y / 1.5f);
        REQUIRE(evo::Climate(winter, per_second).season(0, center) < 0.001f);
        CHECK(grown(center, {}) >= 59);
        CHECK(grown(center, winter) <= 4);
    }
}

TEST_CASE("in every habitat a world with seasons is the same with a watched ground as without one (#632)") {
    for (const auto habitat : evo::all_habitats) {
        CAPTURE(evo::habitat_name(habitat));
        evo::WorldSettings settings;
        settings.habitat = habitat;
        settings.settling = true;
        settings.founders = 16;
        settings.climate = seasons(12, 0.8f, 50);
        auto watching = settings;
        watching.ground.mode = evo::GroundMode::watch;
        const std::vector<evo::Founder> founders{{evo::testing::chaser(), 0}};
        evo::World alone(settings, 6, founders), watched(watching, 6, founders);
        for (int second = 0; second < 15; ++second) {
            run(alone, per_second);
            run(watched, per_second);
            REQUIRE(evo::testing::pulse(alone) == evo::testing::pulse(watched));
        }
        CHECK(alone.tally().eaten > 0);
        CHECK(watched.ground()->survey().worn > 0);
        CHECK(watched.ground()->state().barren == 0);
    }
}

TEST_CASE(
    "a stored cell of the large world goes on toward its own place's richness, from ordinary ground too "
    "(#632)") {
    auto settings = large_world();
    settings.founders = 1;
    settings.settling = false;
    settings.food_at_start = 0;
    settings.food_per_second = 0;
    settings.ground.mode = evo::GroundMode::on;
    settings.ground.feet = 0;
    const auto cell = [](kinetra::Vec2 point) {
        return "g " + std::to_string(static_cast<int>(std::floor(point.x / 8))) + ' ' +
               std::to_string(static_cast<int>(std::floor(point.y / 8))) + ' ' + hex(1) + '\n';
    };
    const auto text = changed(stored(evo::World(settings, 3, still())), "\nground 0\n",
                              "\nground 2\n" + cell(rift) + cell(maze));
    auto world = restored(text, {});
    CHECK(stored(world) == text);
    CHECK(world.ground()->richness(maze) == 1);
    CHECK(world.ground()->richness(rift) == 1);
    CHECK(world.ground()->survey().worn == 1);
    CHECK(world.ground()->survey().fed == 1);
    run(world, 60 * per_second);
    CHECK(world.ground()->richness(maze) == doctest::Approx(0.8).epsilon(1e-4));
    CHECK(world.ground()->richness(rift) == doctest::Approx(1.05).epsilon(1e-4));
    run(world, 61 * per_second);
    CHECK(world.ground()->richness(maze) == 0.6f);
    CHECK(world.ground()->state().cells.size() == 1);
}

TEST_CASE("a stored world keeps its own numbers of both layers, whatever the rules it is read with (#632)") {
    auto settings = bare(1, 0);
    settings.climate = seasons(35, 0.75f, 90);
    settings.ground.mode = evo::GroundMode::watch;
    settings.ground.places[2] = {1.25f, 0.5f};
    settings.ground.river_reach = 9;
    auto rules = bare(1, 0);
    rules.climate = seasons(70, 0.25f, 45);
    rules.ground.mode = evo::GroundMode::on;
    rules.ground.recovery_seconds = 77;
    const auto text = stored(evo::World(settings, 3, still()));
    const auto world = restored(text, rules);
    CHECK(world.settings().climate == settings.climate);
    CHECK(world.settings().ground == settings.ground);
    CHECK(stored(world) == text);
}

TEST_CASE("an observatory gives no season to a tribe that died out, and no places to a small world (#632)") {
    constexpr std::array<std::string_view, 1> schools{"meadow"};
    for (const auto mode : evo::ground_modes) {
        CAPTURE(evo::ground_mode_name(mode));
        auto settings = bare(3, 0);
        settings.lifespan = 5;
        settings.climate = seasons(100);
        settings.ground.mode = mode;
        evo::World world(settings, 7, still());
        Lines sink;
        evo::Observatory observatory(sink, world, schools);
        for (int tick = 0; tick < 61 * per_second; ++tick) {
            world.tick();
            observatory.observe(world);
        }
        observatory.close(world);
        REQUIRE(world.creatures().empty());
        const auto tribes = sink.of("tribe");
        REQUIRE_FALSE(tribes.empty());
        CHECK(tribes.front().find("\"season\":null") != std::string::npos);
        CHECK(sink.of("place").empty());
        CHECK(sink.of("world").empty() == (mode == evo::GroundMode::off));
        const auto &about = sink.files.at("run.json").front();
        CHECK(about.find("\"seasons\":{") != std::string::npos);
        CHECK(about.find("\"places\"") == std::string::npos);
        CHECK(about.find("river_reach") == std::string::npos);
    }
}
