#include "evo/configuration.h"
#include "evo/ground.h"
#include "evo/regions.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::run;
using evo::testing::stored;

constexpr kinetra::Vec2 here{4, 4}, there{-4, 4}, beyond{-4, -4};

std::vector<evo::Founder> grazers() {
    return {{evo::testing::chaser(), 0}};
}

std::vector<evo::Founder> still() {
    return {{evo::testing::steady(0, 0), 0}};
}

evo::Ground fresh(const evo::GroundSettings &settings = {}, float food_per_second = 14) {
    return {settings, food_per_second, {32, 20}, 1};
}

evo::WorldSettings with_ground(evo::WorldSettings settings, evo::GroundMode mode) {
    settings.ground.mode = mode;
    return settings;
}

evo::WorldSettings untouched(evo::WorldSettings settings) {
    settings.ground.feet = settings.ground.ash = settings.ground.smoke = 0;
    return settings;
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

std::string with_cells(const std::string &text, const std::vector<std::array<int, 2>> &cells,
                       float richness) {
    std::string lines = "\nground " + std::to_string(cells.size()) + "\n";
    for (const auto &[column, row] : cells)
        lines += "g " + std::to_string(column) + ' ' + std::to_string(row) + ' ' + hex(richness) + '\n';
    return changed(text, "\nground 0\n", lines);
}

struct Site {
    kinetra::Vec2 center;
    bool fire{}, field{}, kiln{};
};

evo::World with_camp(const evo::WorldSettings &settings, const Site &site, float worn = 1) {
    const evo::World world(settings, 3, still());
    std::string camp = "\ncamps 1\nk " + hex(site.center.x) + ' ' + hex(site.center.y) + " 0 12 12 1 " +
                       (site.fire ? "1 " : "0 ") + hex(1000) + " 0 0";
    for (std::size_t hut = 0; hut < evo::hut_limit; ++hut)
        camp += ' ' + hex(0) + ' ' + hex(0);
    camp += " 0 0 0 " + hex(0) + " 0";
    const auto at = ' ' + hex(site.center.x) + ' ' + hex(site.center.y) + ' ';
    camp += site.field ? " 1" + at + "6 " + hex(settings.ripen_seconds) : " 0";
    camp += site.kiln ? " 1" + at + hex(settings.smelt_seconds) + " 0" : " 0";
    auto text = changed(stored(world), "\ncamps 0", camp + " 0");
    if (worn != 1)
        text = with_cells(text, {{0, 0}}, worn);
    return restored(text, settings);
}

evo::WorldSettings camp_ground(evo::GroundMode mode = evo::GroundMode::on) {
    auto settings = untouched(with_ground(bare(1, 0), mode));
    settings.half_extents = {24, 20};
    settings.settling = true;
    settings.material_per_second = 0;
    settings.rest_cost = settings.speed_cost = 0;
    return settings;
}

void check_refused(const std::string &text, const std::string &reason) {
    CAPTURE(reason);
    CHECK_THROWS_WITH_AS(restored(text, {}), doctest::Contains(reason.c_str()), std::runtime_error);
}
}

TEST_CASE("the ground is off, watch or on, and off is what a world has (#632)") {
    for (const auto mode : evo::ground_modes)
        CHECK(evo::ground_mode_named(evo::ground_mode_name(mode)) == mode);
    CHECK_FALSE(evo::ground_mode_named("soil"));
    CHECK(evo::WorldSettings{}.ground.mode == evo::GroundMode::off);
    const evo::World world(bare(1, 0), 1, grazers());
    CHECK(world.ground() == nullptr);
    CHECK(stored(world).find("\nground") == std::string::npos);
}

TEST_CASE("a grazed cell gets poorer and returns to its own richness in the stated time, from below and from "
          "above (#632)") {
    auto ground = fresh();
    const auto seconds_back = [&] {
        int seconds = 0;
        for (; !ground.state().cells.empty(); ++seconds)
            ground.recover();
        return seconds;
    };
    ground.graze(here);
    CHECK(ground.richness(here) == doctest::Approx(1 - ground.meal()));
    CHECK(ground.richness({7.9f, 0.1f}) == ground.richness(here));
    CHECK(ground.richness(there) == 1);
    CHECK(ground.state().cells.size() == 1);
    ground.wear(here, 5);
    CHECK(ground.richness(here) == 0);
    CHECK(seconds_back() == doctest::Approx(300).epsilon(0.01));
    CHECK(ground.richness(here) == 1);
    ground.enrich(here, 5);
    CHECK(ground.richness(here) == 1.5f);
    CHECK(seconds_back() == doctest::Approx(150).epsilon(0.01));
    CHECK(ground.richness(here) == 1);
}

TEST_CASE("a change that brings a cell back to its own richness leaves nothing stored (#632)") {
    auto ground = fresh();
    ground.wear(here, 0.25f);
    ground.enrich(here, 0.25f);
    ground.wear(there, 0);
    CHECK(ground.state().cells.empty());
}

TEST_CASE("food that follows the ground holds it at the balance when it is grazed evenly (#632)") {
    for (const float balance : {0.5f, 0.8f}) {
        CAPTURE(balance);
        evo::GroundSettings settings;
        settings.balance = balance;
        constexpr float food = 14, cells = 4 * 32 * 20 / 64.f;
        auto ground = fresh(settings, food);
        for (int second = 0; second < 3000; ++second) {
            ground.wear(here, ground.meal() * food / cells * ground.richness(here));
            ground.recover();
        }
        CHECK(ground.richness(here) == doctest::Approx(balance).epsilon(0.02));
    }
    CHECK(fresh({}, 0).meal() == 0);
}

TEST_CASE("the share of the food that falls on a cell follows its richness, and only poor ground loses food "
          "(#632)") {
    constexpr std::array places{here, there, beyond};
    constexpr int pieces = 30000;
    const auto shares = [&](std::array<float, 3> richness) {
        auto ground = fresh();
        for (std::size_t place = 0; place < places.size(); ++place)
            ground.enrich(places[place], richness[place] - 1);
        std::array<float, 4> fallen{};
        for (int piece = 0; piece < pieces; ++piece)
            ++fallen[ground.choose(places).value_or(3)];
        CHECK(static_cast<float>(ground.state().barren) == fallen[3]);
        for (auto &share : fallen)
            share /= pieces;
        return fallen;
    };
    const auto close = [](float share, float expected) {
        CHECK(share == doctest::Approx(expected).epsilon(0.01).scale(1));
    };
    const auto poor = shares({0.25f, 0.5f, 1});
    close(poor[0], 0.25f / 3);
    close(poor[1], 0.5f / 3);
    close(poor[2], 1.f / 3);
    close(poor[3], 1.25f / 3);
    const auto even = shares({1, 1, 1});
    CHECK(even[3] == 0);
    close(even[0], 1.f / 3);
    const auto fed = shares({1.5f, 0.5f, 1});
    CHECK(fed[3] == 0);
    close(fed[0], 0.5f);
    close(fed[1], 0.5f / 3);
    CHECK(shares({0, 0, 0})[3] == 1);
}

TEST_CASE("food in a world falls on the rich half of the ground, and fresh ground loses none (#632)") {
    auto settings = with_ground(bare(0, 0), evo::GroundMode::on);
    settings.half_extents = {16, 16};
    settings.food_per_second = 60;
    settings.food_limit = 100000;
    settings.ground.recovery_seconds = 1e6f;
    evo::World even(settings, 5, grazers());
    std::vector<std::array<int, 2>> west;
    for (const int column : {-2, -1})
        for (int row = -2; row < 2; ++row)
            west.push_back({column, row});
    auto half = restored(with_cells(stored(even), west, 0), settings);
    run(even, 100 * 60);
    run(half, 100 * 60);
    CHECK(even.ground()->state().barren == 0);
    CHECK(even.food().size() == doctest::Approx(6000).epsilon(0.001));
    const auto in_the_west = [](kinetra::Vec2 piece) { return piece.x < 0; };
    CHECK(std::ranges::count_if(even.food(), in_the_west) == doctest::Approx(3000).epsilon(0.05));
    CHECK(std::ranges::count_if(half.food(), in_the_west) < 5);
    CHECK(half.ground()->state().barren > 2400);
    CHECK(half.food().size() + half.ground()->state().barren == even.food().size());
}

TEST_CASE("patches choose within the patch, and the large world never lays food in a wall (#632)") {
    auto patched = with_ground(evo::with_patches(bare(6, 0)), evo::GroundMode::on);
    patched.half_extents = {24, 20};
    patched.food_per_second = 30;
    evo::World patches(patched, 4, grazers());
    for (int second = 0; second < 30; ++second) {
        const auto centers = std::vector(patches.patches().begin(), patches.patches().end());
        const auto before = patches.food().size();
        patches.tick();
        const auto food = patches.food();
        for (auto piece = before; piece < food.size(); ++piece)
            CHECK(std::ranges::any_of(centers, [&](const evo::Patch &patch) {
                return kinetra::distance(patch.center, food[piece]) <= patched.patch_radius;
            }));
        run(patches, 59);
    }

    auto large = with_ground(evo::one_line_settings(), evo::GroundMode::on);
    large.habitat = evo::Habitat::regions;
    large.start = evo::Region::maze;
    large.food_per_second = 60;
    large.food_limit = 5000;
    evo::World maze(large, 4, still());
    run(maze, 60 * 60);
    REQUIRE(maze.food().size() > 2000);
    const auto walls = evo::region_walls({{-1000, -1000}, {1000, 1000}});
    REQUIRE_FALSE(walls.empty());
    CHECK(std::ranges::none_of(maze.food(), [&](kinetra::Vec2 piece) {
        const auto touched = kinetra::Aabb{piece, piece}.expanded({0.1f, 0.1f});
        return std::ranges::any_of(walls, [&](const auto &wall) { return wall.overlaps(touched); });
    }));
}

TEST_CASE("a watched ground wears, and the world is the one without it (#632)") {
    auto settings = bare(12, 0);
    settings.half_extents = {24, 20};
    settings.food_at_start = 60;
    settings.food_per_second = 8;
    settings.settling = true;
    settings.rescue_below = 6;
    const auto same = [](std::string text) {
        const auto cut = [&](std::string_view from, std::string_view to) {
            const auto first = text.find(from);
            REQUIRE(first != std::string::npos);
            text.erase(first, text.find(to, first) - first);
        };
        cut("evo-world", "\n");
        if (text.find("\nlayers ") != std::string::npos) {
            cut("\nlayers ", "\nsquares ");
            cut("\nground ", "\nstream ");
            text.erase(text.rfind("\nstream "));
            text += "\nend\n";
        }
        return text;
    };
    evo::World off(settings, 8, grazers()),
        watched(with_ground(settings, evo::GroundMode::watch), 8, grazers());
    auto rules = off.rules();
    rules.mutation_chance = 0.2f;
    off.set_rules(rules);
    watched.set_rules(rules);
    std::size_t worn = 0;
    for (int minute = 0; minute < 10; ++minute) {
        run(off, 3600);
        run(watched, 3600);
        worn = std::max(worn, watched.ground()->survey().worn);
        REQUIRE(same(stored(watched)) == same(stored(off)));
    }
    CHECK(off.tally().eaten > 500);
    CHECK(worn > 0);
    CHECK(watched.ground()->state().barren == 0);
}

TEST_CASE("a meal wears the ground it grew on, and food from the hand does not (#632)") {
    auto settings = untouched(with_ground(bare(1, 0), evo::GroundMode::watch));
    settings.food_per_second = 1e-6f;
    settings.ground.balance = 100;
    settings.energy_limit = 1000;
    evo::World hand(settings, 2, still());
    REQUIRE(hand.scatter_food(hand.creatures()[0].position) > 0);
    auto text = stored(hand);
    std::string grown;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        if (line.starts_with("p "))
            line.back() = '0';
        grown += line + '\n';
    }
    auto meadow = restored(grown, settings);
    run(hand, 6);
    run(meadow, 6);
    REQUIRE(hand.tally().eaten > 0);
    CHECK(meadow.tally().eaten == hand.tally().eaten);
    CHECK(hand.ground()->state().cells.empty());
    CHECK(meadow.ground()->survey().worn > 0);
}

TEST_CASE("feet wear the ground, and more feet than it can bear make it poor (#632)") {
    auto settings = untouched(with_ground(bare(1, 0), evo::GroundMode::on));
    settings.rest_cost = 0;
    evo::World alone(settings, 2, still());
    settings.ground.feet = 0.5f;
    evo::World light(settings, 2, still());
    settings.ground.feet = 3;
    evo::World heavy(settings, 2, still());
    for (auto *world : {&alone, &light, &heavy})
        run(*world, 30 * 60);
    const auto under = [](const evo::World &world) {
        return world.ground()->richness(world.creatures()[0].position);
    };
    CHECK(under(alone) == 1);
    CHECK(under(light) == 1);
    CHECK(under(heavy) == doctest::Approx(1 - 30 * (3 - 1) / 300.f).epsilon(0.02));
}

TEST_CASE("the ash of a burning fire feeds the camp's cell (#632)") {
    auto settings = camp_ground();
    auto plain = with_camp(settings, {here, true});
    settings.ground.ash = 2.5f;
    auto burning = with_camp(settings, {here, true}), cold = with_camp(settings, {here, false});
    for (auto *world : {&plain, &burning, &cold})
        run(*world, 20 * 60);
    REQUIRE(burning.camps().size() == 1);
    REQUIRE(burning.camps()[0].fire);
    REQUIRE_FALSE(cold.camps()[0].fire);
    CHECK(burning.ground()->richness(here) == doctest::Approx(1 + 20 * (2.5f - 1) / 300).epsilon(0.01));
    CHECK(burning.ground()->richness(there) == 1);
    CHECK(plain.ground()->richness(here) == 1);
    CHECK(cold.ground()->richness(here) == 1);
}

TEST_CASE("the smoke of a working kiln wears the cells it reaches (#632)") {
    auto settings = camp_ground();
    auto plain = with_camp(settings, {here, true, false, true});
    settings.ground.smoke = 3;
    auto smoking = with_camp(settings, {here, true, false, true});
    run(plain, 10 * 60);
    run(smoking, 10 * 60);
    REQUIRE(smoking.camps()[0].kiln->working);
    const auto &ground = *smoking.ground();
    CHECK(ground.richness(here) == doctest::Approx(1 - 10 * (3 - 1) / 300.f).epsilon(0.01));
    CHECK(ground.richness(there) == ground.richness(here));
    CHECK(ground.richness(beyond) == 1);
    CHECK(ground.survey().worn == 5);
    CHECK(plain.ground()->state().cells.empty());
}

TEST_CASE("a field on worn ground ripens more slowly, and a watched one as ever (#632)") {
    const Site field{here, false, true};
    auto fresh_field = with_camp(camp_ground(), field), worn = with_camp(camp_ground(), field, 0.25f),
         watched = with_camp(camp_ground(evo::GroundMode::watch), field, 0.25f);
    for (auto *world : {&fresh_field, &worn, &watched})
        run(*world, 13 * 60);
    CHECK(fresh_field.tally().ripened == 4);
    CHECK(worn.tally().ripened == 1);
    CHECK(watched.tally().ripened == 4);
}

TEST_CASE("a stored world with a ground goes on as the world that ran on (#632)") {
    for (const auto mode : {evo::GroundMode::watch, evo::GroundMode::on})
        for (const auto habitat : {evo::Habitat::meadow, evo::Habitat::open, evo::Habitat::regions}) {
            CAPTURE(evo::ground_mode_name(mode));
            CAPTURE(evo::habitat_name(habitat));
            evo::WorldSettings settings;
            settings.habitat = habitat;
            settings.settling = true;
            settings.founders = 16;
            settings.ground.mode = mode;
            settings.ground.recovery_seconds = 200;
            settings.ground.feet = 1.5f;
            evo::World world(settings, 6, grazers());
            run(world, 15 * 60 + 17);
            const auto text = stored(world);
            CHECK(text.starts_with("evo-world 12\n"));
            REQUIRE(world.ground()->survey().worn > 0);
            auto rules = settings;
            rules.ground = {};
            auto again = restored(text, rules);
            CHECK(again.settings().ground == settings.ground);
            CHECK(stored(again) == text);
            run(world, 10 * 60);
            run(again, 10 * 60);
            CHECK(stored(again) == stored(world));
        }
}

TEST_CASE("a world without a ground keeps its version, and one restored with a ground begins fresh (#632)") {
    auto settings = evo::one_line_settings();
    settings.habitat = evo::Habitat::regions;
    const evo::World large(settings, 3, still());
    const auto text = stored(large);
    CHECK(text.starts_with("evo-world 11\n"));
    CHECK(text.find("\nlayers") == std::string::npos);
    const auto again = restored(text, with_ground(settings, evo::GroundMode::on));
    REQUIRE(again.ground());
    CHECK(again.ground()->state().cells.empty());
    CHECK(stored(again).starts_with("evo-world 12\n"));
}

TEST_CASE("a stored ground that names something unknown or out of range is refused (#632)") {
    const evo::World world(with_ground(bare(1, 0), evo::GroundMode::on), 3, still());
    const auto text = stored(world);
    const auto one = hex(1), ordinary = "balance " + one;
    REQUIRE(text.find("\nlayers ground on cell " + hex(8) + ' ' + ordinary + " recovery ") !=
            std::string::npos);
    check_refused(changed(text, ordinary, "weather " + one), "names no number of a layer: 'weather'");
    check_refused(changed(text, ' ' + ordinary, ""), "names no 'balance'");
    check_refused(changed(text, ordinary, ordinary + ' ' + ordinary), "names 'balance' twice");
    check_refused(changed(text, ordinary, "balance " + hex(0)), "Invalid settings of the ground");
    check_refused(changed(text, "cell " + hex(8), "cell " + hex(0.5f)), "Invalid settings of the ground");
    check_refused(changed(text, "ground on", "ground off"), "is neither watch nor on");
    check_refused(changed(text, "layers ground on", "layers"), "names no 'ground'");
    check_refused(changed(text, "\nground 0", "\nground 1\ng 0 0 " + hex(2)), "is no richness");
    check_refused(changed(text, "\nground 0", "\nground 1\ng 0 0 " + hex(-1)), "is no richness");
    check_refused(changed(text, "\nground 0", "\nground 2\ng 0 0 " + hex(0) + "\ng 0 0 " + hex(0)),
                  "names twice");
    check_refused(changed(text, "\nground 0", "\nground 1"), "expected 'g'");
    check_refused(changed(text, " glide pieces", " glide flow"), "ecology flow");
    check_refused(changed(text, "evo-world 12", "evo-world 13"), "versions 2 to 12");
}

TEST_CASE("a world refuses a ground it cannot have (#632)") {
    const auto refused = [](const evo::WorldSettings &settings, const char *reason) {
        CHECK_THROWS_WITH_AS(evo::validate(settings), doctest::Contains(reason), std::invalid_argument);
    };
    const auto on = with_ground({}, evo::GroundMode::on);
    CHECK_NOTHROW(evo::validate(on));
    auto flow = on;
    flow.ecology = evo::Ecology::flow;
    refused(flow, "leave --ground out");
    auto odd = on;
    odd.tick_seconds = 0.03f;
    refused(odd, "whole number of ticks");
    for (float evo::GroundSettings::*number :
         {&evo::GroundSettings::cell, &evo::GroundSettings::balance, &evo::GroundSettings::recovery_seconds,
          &evo::GroundSettings::richest, &evo::GroundSettings::feet, &evo::GroundSettings::ash,
          &evo::GroundSettings::smoke})
        for (const float wrong : {-1.f, 1e9f, std::nanf("")}) {
            auto settings = on;
            settings.ground.*number = wrong;
            refused(settings, "Invalid settings of the ground");
            settings.ground.mode = evo::GroundMode::off;
            CHECK_NOTHROW(evo::validate(settings));
        }
}
