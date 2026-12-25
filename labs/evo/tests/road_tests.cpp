#include "evo/observatory.h"
#include "evo/open_world.h"
#include "evo/roads.h"
#include "evo/world.h"
#include "record_lines.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::chaser;
using evo::testing::run;
using evo::testing::steady;
using evo::testing::stored;

constexpr float step = 0.0625f;
constexpr kinetra::Vec2 east{31, 1};

bool open_ground(kinetra::Vec2, kinetra::Vec2) {
    return false;
}

std::string hex(float value) {
    std::ostringstream out;
    evo::record::put_float(out, value);
    return out.str();
}

std::string changed(std::string text, const std::string &from, const std::string &to) {
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    return text.replace(at, from.size(), to);
}

evo::World restored(const std::string &text, const evo::WorldSettings &rules) {
    std::istringstream in(text);
    return evo::World::restored(in, rules);
}

void check_refused(const std::string &text, const std::string &reason) {
    CAPTURE(reason);
    std::istringstream in(text);
    CHECK_THROWS_WITH_AS(evo::World::restored(in, {}), doctest::Contains(reason.c_str()), std::runtime_error);
}

void carry(evo::Roads &roads, kinetra::Vec2 from, kinetra::Vec2 to, float weight = 1) {
    const auto way = to - from;
    const int steps = static_cast<int>(kinetra::length(way) / step);
    for (int at = 0; at < steps; ++at)
        roads.wear(from + way * (static_cast<float>(at) / static_cast<float>(steps)),
                   from + way * (static_cast<float>(at + 1) / static_cast<float>(steps)), weight);
}

evo::RoadSettings with_roads(evo::RoadMode mode) {
    evo::RoadSettings settings;
    settings.mode = mode;
    return settings;
}

evo::Roads strip(int low, int high, int row, float wear = 6, evo::RoadMode mode = evo::RoadMode::on) {
    evo::RoadState state;
    for (int column = low; column <= high; ++column)
        state.squares.push_back({column, row, wear});
    return evo::Roads(with_roads(mode), state);
}

struct Walker {
    kinetra::Vec2 at;
    int wood{2};
    bool cart{};
    std::uint8_t tribe{};
    evo::Role role{evo::Role::grazer};
    kinetra::Vec2 facing{1, 0};
};

struct Scene {
    std::vector<Walker> walkers;
    std::vector<kinetra::Vec2> camps{east};
    std::string squares{};
    std::string pieces{};
    evo::Brain brain{chaser()};
    evo::Movement movement{evo::Movement::body};
    bool tireless{};
};

evo::World of(const Scene &scene, evo::RoadMode mode) {
    auto settings = bare(static_cast<int>(scene.walkers.size()), 0);
    settings.half_extents = {48, 24};
    settings.settling = true;
    settings.material_per_second = 0;
    settings.camp_spacing = 200;
    settings.lifespan = 10000;
    settings.population_limit = static_cast<int>(scene.walkers.size());
    settings.movement = scene.movement;
    settings.bodies = false;
    if (scene.tireless)
        settings.rest_cost = settings.speed_cost = 0;
    settings.roads.mode = mode;
    const evo::World empty(settings, 3, std::vector<evo::Founder>{{scene.brain, 0}});
    std::istringstream in(stored(empty));
    std::string text;
    auto walker = scene.walkers.begin();
    for (std::string line; std::getline(in, line);) {
        if (line.starts_with("c ")) {
            std::istringstream words(line);
            std::vector<std::string> word{std::istream_iterator<std::string>(words), {}};
            word[4] = std::to_string(walker->tribe);
            word[5] = walker->role == evo::Role::hunter ? "1" : "0";
            word[10] = std::to_string(walker->wood);
            word[12] = walker->cart ? "1" : "0";
            word[15] = hex(walker->at.x);
            word[16] = hex(walker->at.y);
            word[17] = word[18] = hex(0);
            word[19] = hex(walker->facing.x);
            word[20] = hex(walker->facing.y);
            word[scene.movement == evo::Movement::body ? 22 : 21] = hex(3.9f);
            line.clear();
            for (const auto &part : word)
                line += line.empty() ? part : ' ' + part;
            ++walker;
        } else if (line == "camps 0") {
            line = "camps " + std::to_string(scene.camps.size());
            for (const auto camp : scene.camps) {
                line += "\nk " + hex(camp.x) + ' ' + hex(camp.y) + " 0 0 0 0 0 " + hex(0) + " 0 0";
                for (std::size_t hut = 0; hut < evo::hut_limit; ++hut)
                    line += ' ' + hex(0) + ' ' + hex(0);
                line += " 0 0 0 " + hex(0) + " 0 0 0 0";
            }
        } else if (line == "roads 0" && !scene.squares.empty()) {
            line = scene.squares;
        } else if (line == "materials 0" && !scene.pieces.empty()) {
            line = scene.pieces;
        }
        text += line + '\n';
    }
    return restored(text, settings);
}

std::string squares(int low, int high, const std::vector<int> &rows, float wear) {
    std::string lines = "roads " + std::to_string(static_cast<std::size_t>(high - low + 1) * rows.size());
    for (int column = low; column <= high; ++column)
        for (const int row : rows)
            lines += "\no " + std::to_string(column) + ' ' + std::to_string(row) + ' ' + hex(wear);
    return lines;
}

std::string without_roads(std::string text) {
    const auto cut = [&](std::string_view from, std::string_view to) {
        const auto first = text.find(from);
        REQUIRE(first != std::string::npos);
        text.erase(first, text.find(to, first) - first);
    };
    if (text.find("\nroads ") == std::string::npos)
        return text;
    cut(" roads ", "\n");
    cut("\nroads ", "\nstream ");
    return text;
}

evo::WorldSettings village(evo::Habitat habitat, evo::RoadMode mode) {
    evo::WorldSettings settings;
    settings.habitat = habitat;
    settings.settling = true;
    settings.founders = 16;
    settings.sense.radii = 32;
    settings.material_per_second = 3;
    settings.ground.mode = evo::GroundMode::watch;
    settings.roads.mode = mode;
    settings.roads.road_from = 1;
    settings.roads.most_counted = 2;
    settings.movement = evo::Movement::body;
    return settings;
}

struct RoadLines final : evo::ObservationSink {
    void open(std::string_view file) override { opened.emplace_back(file); }
    void line(std::string_view file, std::string_view text) override {
        if (file == "roads.jsonl")
            lines.emplace_back(text);
        else if (file == "run.json")
            about = text;
    }
    void flush() override {}
    void close() override {}

    std::vector<std::string> opened, lines;
    std::string about;
};
}

TEST_CASE("roads are off, watch or on, and off is what a world has (#580)") {
    for (const auto mode : evo::road_modes)
        CHECK(evo::road_mode_named(evo::road_mode_name(mode)) == mode);
    CHECK_FALSE(evo::road_mode_named("path"));
    CHECK(evo::WorldSettings{}.roads.mode == evo::RoadMode::off);
    const evo::World world(bare(1, 0), 3, std::vector<evo::Founder>{{steady(0, 0), 0}});
    CHECK_FALSE(world.roads());
    CHECK(stored(world).find("road") == std::string::npos);
}

TEST_CASE("three crossings make a road, a cart's crossing counts for three, and nothing beside it wears "
          "(#580)") {
    evo::Roads roads(with_roads(evo::RoadMode::on));
    for (int crossing = 0; crossing < 2; ++crossing) {
        carry(roads, {0, 1}, {12, 1});
        CHECK_FALSE(roads.is_road({5, 1}));
    }
    carry(roads, {12, 1}, {0, 1});
    REQUIRE(roads.state().squares.size() == 6);
    for (const auto &[column, row, wear] : roads.state().squares) {
        CHECK(row == 0);
        CHECK(wear == doctest::Approx(3));
        CHECK(wear >= 3);
    }
    CHECK(roads.is_road({5, 1}));
    CHECK_FALSE(roads.is_road({5, 3}));
    CHECK(roads.carries({5, 1}));
    CHECK_FALSE(roads.carries({5, 3}));
    CHECK(roads.state().walked == doctest::Approx(36));
    CHECK(roads.state().walked_on_road == 0);
    carry(roads, {0, 1}, {12, 1});
    CHECK(roads.state().walked_on_road == doctest::Approx(12));

    evo::Roads carts(with_roads(evo::RoadMode::watch));
    carry(carts, {0, 1}, {12, 1}, 3);
    CHECK(carts.is_road({5, 1}));
    CHECK_FALSE(carts.carries({5, 1}));

    evo::Roads one_stride(with_roads(evo::RoadMode::on));
    one_stride.wear({0, 1}, {40, 1}, 1);
    CHECK(one_stride.state().squares.size() == 20);
    CHECK(one_stride.state().walked == doctest::Approx(40));
}

TEST_CASE("wear halves in a half-life, so an unused road is gone after the time that follows from it "
          "(#580)") {
    auto roads = strip(0, 4, 0, 6);
    for (int second = 0; second < 890; ++second)
        roads.fade();
    CHECK(roads.is_road({5, 1}));
    for (int second = 0; second < 20; ++second)
        roads.fade();
    CHECK_FALSE(roads.is_road({5, 1}));
    CHECK(roads.worn({5, 1}) == doctest::Approx(6 * std::pow(0.5, 910.0 / 900)).epsilon(1e-3));
    for (int second = 0; second < 900 * 10; ++second)
        roads.fade();
    CHECK(roads.state().squares.empty());
}

TEST_CASE("a walker takes a road beside it when the detour is small, and leaves it when it is large (#580)") {
    const kinetra::Vec2 from{0, 1}, camp{40, 1};
    const auto straight = strip(0, 0, 40).aim(from, camp, open_ground);
    CHECK(straight == camp);

    const auto beside = strip(0, 20, 1).aim(from, camp, open_ground);
    CHECK(beside.y > from.y + 1);
    CHECK(kinetra::distance(beside, from) == doctest::Approx(kinetra::distance(camp, from)));
    const auto below = strip(0, 20, -1).aim(from, camp, open_ground);
    CHECK(below.y < from.y - 1);
    CHECK(strip(0, 20, 3).aim(from, camp, open_ground) == camp);
    CHECK(strip(0, 20, 1, 0.5f).aim(from, camp, open_ground) == camp);

    evo::RoadState across;
    for (int row = 0; row < 20; ++row)
        across.squares.push_back({0, row, 6});
    CHECK(evo::Roads(with_roads(evo::RoadMode::on), across).aim(from, camp, open_ground) == camp);
}

TEST_CASE("a walker keeps straight on a road as good as another, near its camp and where a wall stands "
          "(#580)") {
    const kinetra::Vec2 from{0, 1}, camp{40, 1};
    evo::RoadState meadow;
    for (int column = -4; column < 24; ++column)
        for (int row = -8; row < 8; ++row)
            meadow.squares.push_back({column, row, 6});
    const evo::Roads trodden(with_roads(evo::RoadMode::on), meadow);
    CHECK(trodden.aim(from, camp, open_ground) == camp);

    const auto beside = strip(0, 20, 1);
    CHECK(beside.aim({36.5f, 1}, camp, open_ground) == camp);
    int asked = 0;
    const auto behind_a_wall = beside.aim(from, camp, [&](kinetra::Vec2 at, kinetra::Vec2 to) {
        CHECK(at == from);
        ++asked;
        return to.y > from.y;
    });
    CHECK(asked > 0);
    CHECK(behind_a_wall == camp);

    evo::RoadState twins;
    for (int column = 0; column < 20; ++column)
        twins.squares.insert(twins.squares.end(), {{column, -1, 6}, {column, 1, 6}});
    const evo::Roads two(with_roads(evo::RoadMode::on), twins);
    const auto first = two.aim(from, camp, open_ground);
    CHECK(first == two.aim(from, camp, open_ground));
    CHECK(first != camp);
}

TEST_CASE(
    "only a load on its way home wears the ground, not one who waits, walks empty, looks for more or is "
    "at a camp (#580)") {
    const auto worn = [](const Scene &scene, int ticks) {
        auto world = of(scene, evo::RoadMode::watch);
        run(world, ticks);
        return world.roads()->state();
    };
    const auto loaded = worn({.walkers = {{{-9, 1}}}}, 300);
    CHECK(loaded.squares.size() > 4);
    CHECK(loaded.walked > 10);
    const auto pulled = worn({.walkers = {{{-9, 1}, 6, true}}}, 300);
    CHECK(pulled.walked == loaded.walked);
    const auto wear = [](const evo::RoadState &state) {
        return evo::Roads(with_roads(evo::RoadMode::watch), state).worn({-5, 1});
    };
    CHECK(wear(loaded) == doctest::Approx(1).epsilon(0.05));
    CHECK(wear(pulled) == doctest::Approx(3 * wear(loaded)).epsilon(0.001));

    CHECK(worn({.walkers = {{{-9, 1}, 0}}, .brain = steady(1, 0)}, 300).squares.empty());
    CHECK(worn({.walkers = {{{-9, 1}}}, .brain = steady(0, 0)}, 300).squares.empty());
    CHECK(worn({.walkers = {{{28, 1}}}}, 300).squares.empty());
    CHECK(worn({.walkers = {{{-9, 1}, 1}}, .pieces = "materials 1\nm " + hex(-6) + ' ' + hex(1) + " 0"}, 30)
              .squares.empty());
    CHECK(worn({.walkers = {{{-9, 1}, 2, false, 0, evo::Role::hunter}}}, 300).squares.empty());
    CHECK(worn({.walkers = {{{-9, 1}}}, .camps = {}}, 300).squares.empty());
}

TEST_CASE("a loaded grazer walks over to a road and follows it home, and a watched road leaves it alone "
          "(#580)") {
    const Scene scene{.walkers = {{{-31, 1}}}, .squares = squares(-20, 14, {1}, 100)};
    const auto on_road = [&](evo::RoadMode mode) {
        auto world = of(scene, mode);
        int ticks = 0, on = 0;
        while (world.camps()[0].stock[0] == 0 && ticks < 60 * 60) {
            world.tick();
            ++ticks;
            on += world.roads()->is_road(world.creatures()[0].position);
        }
        CHECK(world.camps()[0].stock[0] == 2);
        return std::pair{ticks, static_cast<double>(on) / ticks};
    };
    const auto followed = on_road(evo::RoadMode::on), watched = on_road(evo::RoadMode::watch);
    CHECK(followed.second > 0.7);
    CHECK(watched.second < 0.2);
    CHECK(followed.first < watched.first);
}

TEST_CASE("a road carries everyone one and a half times as fast, another tribe and a hunter too, for no more "
          "energy a unit (#580)") {
    for (const auto movement : {evo::Movement::glide, evo::Movement::body}) {
        CAPTURE(evo::movement_name(movement));
        const Scene scene{.walkers = {{{-31, 5}, 0},
                                      {{-31, 1}, 0},
                                      {{-31, 1}, 0, false, 1},
                                      {{-31, 17}, 0, false, 0, evo::Role::hunter}},
                          .camps = {},
                          .squares = squares(-20, 20, {0, 8}, 100),
                          .brain = steady(1, 0),
                          .movement = movement};
        auto world = of(scene, evo::RoadMode::on);
        run(world, 120);
        const auto before = world;
        run(world, 300);
        const auto walked = [&](std::size_t index) {
            return world.creatures()[index].position.x - before.creatures()[index].position.x;
        };
        const auto spent = [&](std::size_t index) {
            return (before.creatures()[index].energy - world.creatures()[index].energy) / walked(index);
        };
        CHECK(walked(0) > 15);
        for (const std::size_t index : {1u, 2u, 3u}) {
            CAPTURE(index);
            CHECK(walked(index) == doctest::Approx(1.5f * walked(0)).epsilon(0.02));
            CHECK(spent(index) < spent(0));
        }
    }
}

TEST_CASE("who leaves a road at its speed spends no more a unit than beside it (#580)") {
    const Scene scene{.walkers = {{{-31, 1}, 0}, {{-31, 5}, 0}},
                      .camps = {},
                      .squares = squares(-20, -8, {0}, 100),
                      .brain = steady(1, 0)};
    auto world = of(scene, evo::RoadMode::on);
    while (world.roads()->is_road(world.creatures()[0].position))
        world.tick();
    CHECK(kinetra::length(world.creatures()[0].velocity) > 1.3f * world.settings().max_speed);
    for (int tick = 0; tick < 60; ++tick) {
        const auto before = world;
        world.tick();
        const auto a_unit = [&](std::size_t index) {
            return (before.creatures()[index].energy - world.creatures()[index].energy) /
                   (world.creatures()[index].position.x - before.creatures()[index].position.x);
        };
        REQUIRE(a_unit(0) <= a_unit(1) * 1.001f);
    }
}

TEST_CASE(
    "in every habitat watched roads wear, and the world is the one without them, tick for tick (#580)") {
    for (const auto habitat : evo::all_habitats) {
        CAPTURE(evo::habitat_name(habitat));
        const std::vector<evo::Founder> founders{{chaser(), 0}, {chaser(), 1}};
        evo::World off(village(habitat, evo::RoadMode::off), 8, founders),
            watched(village(habitat, evo::RoadMode::watch), 8, founders);
        for (int stretch = 0; stretch < 4; ++stretch) {
            for (int tick = 0; tick < 12 * 60; ++tick) {
                off.tick();
                watched.tick();
                REQUIRE(evo::testing::pulse(watched) == evo::testing::pulse(off));
            }
            REQUIRE(without_roads(stored(watched)) == stored(off));
        }
        CHECK(watched.roads()->state().walked > 0);
    }
}

TEST_CASE("roads that are on change a world that has worn ground (#580)") {
    const std::vector<evo::Founder> founders{{chaser(), 0}, {chaser(), 1}};
    evo::World watched(village(evo::Habitat::meadow, evo::RoadMode::watch), 8, founders),
        on(village(evo::Habitat::meadow, evo::RoadMode::on), 8, founders);
    run(watched, 40 * 60);
    run(on, 40 * 60);
    CHECK(on.roads()->survey({}).road > 0);
    CHECK(evo::testing::pulse(watched) != evo::testing::pulse(on));
}

TEST_CASE("a stored world with roads goes on as the world that ran on, also between two decisions (#580)") {
    for (const auto mode : {evo::RoadMode::watch, evo::RoadMode::on})
        for (const auto habitat : evo::all_habitats) {
            CAPTURE(evo::road_mode_name(mode));
            CAPTURE(evo::habitat_name(habitat));
            const auto settings = village(habitat, mode);
            evo::World world(settings, 6, std::vector<evo::Founder>{{chaser(), 0}});
            run(world, 15 * 60);
            const auto homing = [&] {
                return std::ranges::any_of(world.creatures(), &evo::Creature::wears_road) &&
                       world.ticks() % 6 == 3;
            };
            for (int tick = 0; tick < 60 * 60 && !homing(); ++tick)
                world.tick();
            REQUIRE(homing());
            const auto text = stored(world);
            auto rules = settings;
            rules.roads = {};
            auto again = restored(text, rules);
            CHECK(again.settings().roads == settings.roads);
            CHECK(stored(again) == text);
            for (int tick = 0; tick < 300; ++tick) {
                world.tick();
                again.tick();
            }
            CHECK(stored(again) == stored(world));
        }
}

TEST_CASE("a world stored without roads begins them fresh when it is restored with them (#580)") {
    auto rules = evo::WorldSettings{};
    const auto text = stored(evo::stored_open_world());
    CHECK(text.find("\nlayers") == std::string::npos);
    rules.roads.mode = evo::RoadMode::on;
    const auto again = restored(text, rules);
    REQUIRE(again.roads());
    CHECK(again.roads()->state().squares.empty());
    CHECK(stored(again).starts_with("evo-world 12\n"));
}

TEST_CASE("stored roads that name something unknown or out of range are refused (#580)") {
    const Scene scene{.walkers = {{{-9, 1}}}};
    auto world = of(scene, evo::RoadMode::on);
    const auto fresh = stored(world);
    const auto one = hex(3), from = "road_from " + one;
    check_refused(changed(fresh, from, "way_from " + one), "names no number of a layer: 'way_from'");
    check_refused(changed(fresh, ' ' + from, ""), "names no 'road_from'");
    check_refused(changed(fresh, from, from + ' ' + from), "names 'road_from' twice");
    check_refused(changed(fresh, from, "road_from " + hex(0)), "Invalid settings of the roads");
    check_refused(changed(fresh, "roads on", "roads off"), "neither watch nor on");
    check_refused(changed(fresh, "layers roads on", "layers"), "names no layer of the world");
    check_refused(changed(fresh, "walked_on_road 0", "walked_on_road 3"), "more walked on roads");
    for (const auto *square : {"1000001 0 ", "0 -1000001 "})
        check_refused(changed(fresh, "\nroads 0", "\nroads 1\no " + std::string(square) + one),
                      "out of range");
    for (const float wear : {0.f, -1.f, 2e6f})
        check_refused(changed(fresh, "\nroads 0", "\nroads 1\no 0 0 " + hex(wear)), "is no wear of a square");
    check_refused(changed(fresh, "\nroads 0", "\nroads 2\no 0 0 " + one + "\no 0 0 " + one),
                  "after the one before it");
    check_refused(changed(fresh, "\nroads 0", "\nroads 1"), "expected 'o'");
    check_refused(changed(fresh, " body pieces", " body flow"), "ecology flow");
    check_refused(changed(fresh, "\nwearing 0", "\nwearing 1"), "missing or out of range");
    check_refused(changed(fresh, "\nwearing 0", "\nwearing 1 99"), "names no grazer on its way home");
    check_refused(changed(fresh, "\nwearing 0", "\nwearing 2 1 1"), "names no grazer on its way home");
    check_refused(changed(fresh, "\non_road 0", "\non_road 2 1 1"), "names no creature that a road carries");
    world.tick();
    const auto wearing = stored(world);
    CHECK(wearing.find("\nwearing 1 1\n") != std::string::npos);
    check_refused(changed(changed(wearing, "roads on", "roads watch"), "\non_road 0", "\non_road 1 1"),
                  "names no creature that a road carries");
}

TEST_CASE("a world refuses roads it cannot have (#580)") {
    const auto refused = [](const evo::WorldSettings &settings, const char *reason) {
        CHECK_THROWS_WITH_AS(evo::validate(settings), doctest::Contains(reason), std::invalid_argument);
    };
    evo::WorldSettings on;
    on.roads.mode = evo::RoadMode::on;
    CHECK_NOTHROW(evo::validate(on));
    auto flow = on;
    flow.ecology = evo::Ecology::flow;
    refused(flow, "leave --roads out");
    auto odd = on;
    odd.tick_seconds = 0.03f;
    refused(odd, "whole number of ticks");
    for (float evo::RoadSettings::*number :
         {&evo::RoadSettings::square, &evo::RoadSettings::half_life_seconds, &evo::RoadSettings::road_from,
          &evo::RoadSettings::most_counted, &evo::RoadSettings::faster, &evo::RoadSettings::cart_weight,
          &evo::RoadSettings::camp_edge})
        for (const float wrong : {-1.f, 1e9f, std::nanf("")}) {
            auto settings = on;
            settings.roads.*number = wrong;
            refused(settings, "Invalid settings of the roads");
            settings.roads.mode = evo::RoadMode::off;
            CHECK_NOTHROW(evo::validate(settings));
        }
}

TEST_CASE("a camp is linked when a road reaches from it to another camp, and the largest group is counted "
          "(#580)") {
    evo::RoadState state;
    for (int column = 2; column < 12; ++column)
        state.squares.push_back({column, 0, 3});
    for (int column = 20; column < 23; ++column)
        state.squares.push_back({column, column - 20, 4});
    state.squares.push_back({30, 30, 2});
    const evo::Roads roads(with_roads(evo::RoadMode::watch), state);
    const std::vector<kinetra::Vec2> camps{{0, 0}, {28, 0}, {36, 0}, {60, 60}};
    const auto survey = roads.survey(camps);
    CHECK(survey.worn == 14);
    CHECK(survey.road == 13);
    CHECK(survey.largest == 10);
    CHECK(survey.linked == 2);
    CHECK(roads.survey({}).linked == 0);
}

TEST_CASE("an observatory writes the roads once a minute, only of a world that has them (#580)") {
    constexpr std::array<std::string_view, 1> schools{"meadow"};
    auto world = of({.walkers = {{{-31, 1}}}, .squares = squares(-20, 14, {0}, 100), .tireless = true},
                    evo::RoadMode::on);
    const auto unobserved = stored(world);
    RoadLines sink;
    evo::Observatory observatory(sink, world, schools);
    CHECK(stored(world) == unobserved);
    CHECK(std::ranges::count(sink.opened, "roads.jsonl") == 1);
    CHECK(sink.about.find("\"roads\":{\"mode\":\"on\",\"square\":2,\"half_life_seconds\":900,") !=
          std::string::npos);
    for (int tick = 0; tick < 61 * 60; ++tick) {
        world.tick();
        observatory.observe(world);
    }
    observatory.close(world);
    REQUIRE(sink.lines.size() == 2);
    CAPTURE(sink.lines[0]);
    CAPTURE(sink.lines[1]);
    CHECK(sink.lines[0].find("\"road\":35,\"largest\":35,\"camps\":1,\"linked\":0,\"linked_share\":0,") !=
          std::string::npos);
    CHECK(sink.lines[0].find("\"on_road_share\":1") != std::string::npos);
    CHECK(sink.lines[1].find("\"loaded_distance\":0,\"on_road_share\":null") != std::string::npos);

    RoadLines plain;
    const evo::Observatory without(plain, evo::stored_open_world(), schools);
    CHECK(std::ranges::count(plain.opened, "roads.jsonl") == 0);
    CHECK(plain.about.find("road") == std::string::npos);
}
