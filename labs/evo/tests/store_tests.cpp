#include "evo/configuration.h"
#include "evo/ladder.h"
#include "evo/observatory.h"
#include "evo/open_world.h"
#include "evo/regions.h"
#include "evo/river.h"
#include "evo/roads.h"
#include "evo/stores.h"
#include "evo/world.h"
#include "record_lines.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using evo::EventKind;
using evo::testing::bare;
using evo::testing::chaser;
using evo::testing::run;
using evo::testing::stored;

constexpr std::size_t wood = 0, stone = 1;
constexpr kinetra::Vec2 west{-20, 0}, east{20, 0};
constexpr std::array<kinetra::Vec2, 6> sites{
    {{1, 0}, {.5f, .866f}, {-.5f, .866f}, {-1, 0}, {-.5f, -.866f}, {.5f, -.866f}}};
constexpr std::uint8_t every_craft = 127;

std::string hex(float value) {
    std::ostringstream out;
    evo::record::put_float(out, value);
    return out.str();
}

std::string words(kinetra::Vec2 point) {
    return hex(point.x) + ' ' + hex(point.y);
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

struct Walker {
    kinetra::Vec2 at;
    int wood{}, stone{};
    bool cart{};
    std::optional<evo::Haul> haul{};
    std::uint8_t tribe{}, know_how{every_craft};
    float age{};
};

struct Place {
    kinetra::Vec2 at;
    int wood{}, stone{};
    bool store{};
    int huts{2}, carts{};
    bool hearth{true}, fire{true};
    std::uint8_t tribe{}, shows{every_craft};
    std::optional<evo::Ford> ford{};
};

struct Scene {
    std::vector<Walker> walkers;
    std::vector<Place> camps;
    std::vector<evo::Loose> pieces{};
    std::vector<kinetra::Vec2> rocks{};
    int crafts{1};
    bool stores{true};
    float spacing{200};
};

evo::WorldSettings settings_of(const Scene &scene) {
    auto settings = bare(static_cast<int>(scene.walkers.size()), 0);
    settings.half_extents = {60, 24};
    settings.settling = true;
    settings.crafts = scene.crafts;
    settings.material_per_second = 0;
    settings.fire_wood_seconds = 1e6f;
    settings.camp_spacing = scene.spacing;
    settings.lifespan = 10000;
    settings.population_limit = static_cast<int>(scene.walkers.size());
    settings.bodies = false;
    settings.movement = evo::Movement::body;
    settings.rest_cost = settings.speed_cost = 0;
    settings.stores.on = scene.stores;
    return settings;
}

std::string line_of(const Place &camp, bool river) {
    std::string line = "\nk " + words(camp.at) + ' ' + std::to_string(camp.tribe) + ' ' +
                       std::to_string(camp.wood) + ' ' + std::to_string(camp.stone) + ' ' +
                       (camp.hearth ? "1 " : "0 ") + (camp.fire ? "1 " : "0 ") + hex(1e6f) + ' ' +
                       std::to_string(camp.shows) + ' ' + std::to_string(camp.huts);
    for (std::size_t hut = 0; hut < evo::hut_limit; ++hut)
        line +=
            ' ' + words(static_cast<int>(hut) < camp.huts ? camp.at + sites.at(hut) * 4 : kinetra::Vec2{});
    return line + ' ' + std::to_string(camp.carts) + " 0 0 " + hex(0) + " 0 0 0 0" +
           (!river      ? ""
            : camp.ford ? " 1 " + std::to_string(static_cast<int>(*camp.ford)) + " 0"
                        : " 0");
}

std::vector<evo::Founder> settlers() {
    return {{chaser(), 0, evo::Role::grazer, evo::Handicap::none, every_craft}};
}

evo::World of(const Scene &scene, const evo::WorldSettings &settings) {
    const evo::World empty(settings, 3, settlers());
    std::istringstream in(stored(empty));
    std::string text;
    std::string hauls;
    std::size_t hauling = 0;
    auto walker = scene.walkers.begin();
    for (std::string line; std::getline(in, line);) {
        if (line.starts_with("c ")) {
            std::istringstream row(line);
            std::vector<std::string> word{std::istream_iterator<std::string>(row), {}};
            word[4] = std::to_string(walker->tribe);
            word[7] = std::to_string(walker->know_how);
            word[10] = std::to_string(walker->wood);
            word[11] = std::to_string(walker->stone);
            word[12] = walker->cart ? "1" : "0";
            word[15] = hex(walker->at.x);
            word[16] = hex(walker->at.y);
            word[17] = word[18] = hex(0);
            word[19] = hex(1);
            word[20] = hex(0);
            word[22] = hex(3.9f);
            word[23] = hex(walker->age);
            line.clear();
            for (const auto &part : word)
                line += line.empty() ? part : ' ' + part;
            if (walker->haul) {
                ++hauling;
                hauls += "\nh " + word[1] + ' ' + words(walker->haul->from) + ' ' + words(walker->haul->to);
            }
            ++walker;
        } else if (line == "camps 0") {
            line = "camps " + std::to_string(scene.camps.size());
            for (const auto &camp : scene.camps)
                line += line_of(camp, evo::has_river(settings.habitat));
        } else if (line == "rocks 0") {
            line = "rocks " + std::to_string(scene.rocks.size());
            for (const auto rock : scene.rocks)
                line += "\nr " + words(rock) + ' ' + hex(0.5f);
        } else if (line == "materials 0") {
            line = "materials " + std::to_string(scene.pieces.size());
            for (const auto &piece : scene.pieces)
                line += "\nm " + words(piece.position) + ' ' + std::to_string(static_cast<int>(piece.kind));
        } else if (line == "stores 0") {
            line = "stores " + std::to_string(std::ranges::count(scene.camps, true, &Place::store));
            for (std::size_t camp = 0; camp < scene.camps.size(); ++camp)
                if (scene.camps[camp].store)
                    line += "\nu " + std::to_string(camp) + ' ' + words(scene.camps[camp].at + sites[2] * 4);
        } else if (line == "hauls 0") {
            line = "hauls " + std::to_string(hauling) + hauls;
        }
        text += line + '\n';
    }
    return restored(text, settings);
}

evo::World of(const Scene &scene) {
    return of(scene, settings_of(scene));
}

std::vector<evo::Loose> heap(kinetra::Vec2 at, int count, evo::Material kind) {
    std::vector<evo::Loose> pieces;
    for (int piece = 0; piece < count; ++piece) {
        const int column = piece % 10, row = piece / 10;
        pieces.push_back(
            {at + kinetra::Vec2{0.1f * static_cast<float>(column), 0.1f * static_cast<float>(row)}, kind});
    }
    return pieces;
}

std::size_t told(const evo::World &world, EventKind kind) {
    return static_cast<std::size_t>(std::ranges::count(world.chronicle(), kind, &evo::Event::kind));
}

int lying(const evo::World &world, evo::Material kind) {
    return static_cast<int>(std::ranges::count(world.materials(), kind, &evo::Loose::kind));
}

Scene haul_from(int giver_wood, Place other) {
    return {.walkers = {{.at = west, .cart = true}},
            .camps = {{.at = west, .wood = giver_wood, .store = true}, other}};
}

int first_load(const Scene &scene) {
    auto world = of(scene);
    run(world, 6);
    int most = 0;
    for (const auto &creature : world.creatures())
        if (creature.haul)
            most = std::max(most, creature.carried[wood] + creature.carried[stone]);
    return most;
}

evo::WorldSettings village(evo::Habitat habitat) {
    evo::WorldSettings settings;
    settings.habitat = habitat;
    settings.half_extents = {48, 30};
    settings.settling = true;
    settings.founders = 24;
    settings.rescue_below = 24;
    settings.sense.radii = 32;
    settings.material_per_second = 6;
    settings.material_limit = 60;
    settings.stores.on = true;
    settings.movement = evo::Movement::body;
    return settings;
}

struct StoreLines final : evo::ObservationSink {
    void open(std::string_view file) override { opened.emplace_back(file); }
    void line(std::string_view file, std::string_view text) override {
        if (file == "stores.jsonl")
            lines.emplace_back(text);
        else if (file == "camps.jsonl")
            camps.emplace_back(text);
        else if (file == "events.jsonl")
            events.emplace_back(text);
        else if (file == "run.json")
            about = text;
    }
    void flush() override {}
    void close() override {}

    std::vector<std::string> opened, lines, camps, events;
    std::string about;
};
}

TEST_CASE("stores are off unless a world has them, and a world without them says nothing of them (#580)") {
    CHECK_FALSE(evo::WorldSettings{}.stores.on);
    const evo::World world(bare(1, 0), 3, std::vector<evo::Founder>{{chaser(), 0}});
    const auto text = stored(world);
    CHECK(text.find("stores") == std::string::npos);
    CHECK(text.find("hauls") == std::string::npos);
}

TEST_CASE("a camp with a store takes 48 wood and 24 stones, and one without takes 12 wood (#580)") {
    for (const bool store : {false, true}) {
        CAPTURE(store);
        auto pieces = heap({-14, 0}, 70, evo::Material::wood);
        const auto stones = heap({-14, 2}, 40, evo::Material::stone);
        pieces.insert(pieces.end(), stones.begin(), stones.end());
        auto world = of({.walkers = {{{-16, 0}}, {{-16, 1}}, {{-17, -1}}, {{-17, 0}}},
                         .camps = {{.at = west, .store = store, .huts = 0}},
                         .pieces = pieces});
        run(world, 60 * 90);
        CHECK(world.camps()[0].stock[wood] == (store ? 48 : 12));
        CHECK(world.camps()[0].stock[stone] == (store ? 24 : 0));
        CHECK(lying(world, evo::Material::wood) == (store ? 70 - 48 : 70 - 12));
        CHECK(lying(world, evo::Material::stone) == (store ? 40 - 24 : 40));
    }
}

TEST_CASE("every camp gets its pile before the store gets more (#580)") {
    const auto played = [](int other_wood, int seconds) {
        auto world = of({.walkers = {{.at = {-16, 0}, .wood = 2}, {.at = {-19, 1}}},
                         .camps = {{.at = west, .wood = 12, .store = true},
                                   {.at = {4, 0}, .wood = other_wood, .huts = 0}},
                         .pieces = heap({-19, 0}, 6, evo::Material::wood)});
        run(world, 60 * seconds);
        return std::array{world.camps()[0].stock[wood], world.camps()[1].stock[wood],
                          lying(world, evo::Material::wood)};
    };
    CHECK(played(10, 3) == std::array{12, 10, 6});
    CHECK(played(10, 60) == std::array{18, 12, 0});
    CHECK(played(12, 3) == std::array{20, 12, 0});
}

TEST_CASE("a camp with two huts raises a store for four wood where a third hut would stand (#580)") {
    for (const bool stores : {false, true}) {
        CAPTURE(stores);
        auto world = of({.walkers = {{.at = west, .wood = 2}},
                         .camps = {{.at = west, .wood = 8, .stone = 2}},
                         .crafts = 2,
                         .stores = stores});
        run(world, 6);
        const auto &camp = world.camps()[0];
        CHECK(camp.hut_count == (stores ? 2 : 3));
        CHECK(camp.store.has_value() == stores);
        CHECK(camp.stock[wood] == 6);
        CHECK(camp.stock[stone] == (stores ? 2 : 0));
        CHECK(told(world, EventKind::store_built) == (stores ? 1 : 0));
        CHECK(told(world, EventKind::built) == (stores ? 0 : 1));
        CHECK(world.tally().stores == (stores ? 1 : 0));
        if (camp.store) {
            CHECK(kinetra::distance(*camp.store, camp.center) == doctest::Approx(4).epsilon(0.001));
            for (std::size_t hut = 0; hut < camp.hut_count; ++hut)
                CHECK(kinetra::distance(*camp.store, camp.huts.at(hut)) > 2);
        }
    }
}

TEST_CASE("no store without two huts, know-how, a burning fire, wood to spare and a free site (#580)") {
    const Scene raises{.walkers = {{.at = west, .wood = 2}}, .camps = {{.at = west, .wood = 8}}};
    const auto built = [](const Scene &scene) {
        auto world = of(scene);
        run(world, 6);
        return world.camps()[0].store.has_value();
    };
    CHECK(built(raises));
    auto scene = raises;
    scene.camps[0].huts = 1;
    CHECK_FALSE(built(scene));
    scene = raises;
    scene.walkers[0].know_how = static_cast<std::uint8_t>(evo::Craft::fire);
    scene.camps[0].shows = 0;
    CHECK_FALSE(built(scene));
    scene = raises;
    scene.camps[0].fire = scene.camps[0].hearth = false;
    CHECK_FALSE(built(scene));
    scene = raises;
    scene.camps[0].wood = 7;
    CHECK_FALSE(built(scene));
    scene = raises;
    for (std::size_t site = 2; site < sites.size(); ++site)
        scene.rocks.push_back(west + sites.at(site) * 4);
    CHECK_FALSE(built(scene));
    scene.rocks.pop_back();
    CHECK(built(scene));
}

TEST_CASE("the fire goes before the store: it is lit first, and the store leaves it half a pile (#580)") {
    auto world = of({.walkers = {{.at = west, .wood = 2}},
                     .camps = {{.at = west, .wood = 9, .fire = false}},
                     .pieces = heap({-18, 0}, 4, evo::Material::wood)});
    run(world, 6);
    CHECK(world.camps()[0].fire);
    CHECK_FALSE(world.camps()[0].store);
    run(world, 60 * 10);
    REQUIRE(world.camps()[0].store);
    CHECK(world.camps()[0].stock[wood] >= 6);
    REQUIRE(world.chronicle().size() == 2);
    CHECK(world.chronicle()[0].kind == EventKind::fire_lit);
    CHECK(world.chronicle()[1].kind == EventKind::store_built);
}

TEST_CASE("a cart takes six pieces from a full store to a camp with little (#580)") {
    auto world = of(haul_from(40, {.at = east, .wood = 1}));
    run(world, 6);
    CHECK(world.camps()[0].stock[wood] == 34);
    REQUIRE(world.creatures()[0].haul);
    CHECK(*world.creatures()[0].haul == evo::Haul{west, east});
    CHECK(world.creatures()[0].carried[wood] == 6);
    run(world, 60 * 20);
    CHECK(world.camps()[0].stock[wood] == 34);
    CHECK(world.camps()[1].stock[wood] == 7);
    CHECK_FALSE(world.creatures()[0].haul);
    CHECK(world.tally().hauls == 1);
    CHECK(world.tally().hauled == 6);
    CHECK(world.tally().delivered == 0);
}

TEST_CASE(
    "a cart brings nothing to a camp under water: its load waits, and arrives when the water falls (#694)") {
    auto world = of(haul_from(40, {.at = east, .wood = 1}));
    run(world, 6);
    REQUIRE(world.creatures()[0].haul);
    REQUIRE(world.start_flood(east + kinetra::Vec2{5.5f, 0}));
    REQUIRE(world.flooded(east));
    run(world, 60 * 20);
    REQUIRE(world.flood());
    CHECK(world.camps()[1].stock[wood] == 1);
    CHECK(world.creatures()[0].carried[wood] == 6);
    CHECK(world.creatures()[0].haul == evo::Haul{west, east});
    CHECK(kinetra::distance(world.creatures()[0].position, east) < world.settings().camp_radius);
    run(world, 60 * 44);
    REQUIRE_FALSE(world.flood());
    CHECK(world.camps()[0].stock[wood] == 34);
    CHECK(world.tally().hauled == 6);
    CHECK(world.creatures()[0].carried[wood] == 0);
    CHECK_FALSE(world.creatures()[0].haul);
    CHECK_MESSAGE(world.camps()[1].fire, "the load lights the fire that the water put out");
}

TEST_CASE(
    "a cart sets out for half a load or more, to a camp with room and little, near and of its tribe (#580)") {
    CHECK(first_load(haul_from(12, {.at = east})) == 6);
    CHECK(first_load(haul_from(9, {.at = east})) == 3);
    CHECK(first_load(haul_from(8, {.at = east})) == 0);
    CHECK(first_load(haul_from(12, {.at = east, .wood = 5})) == 6);
    CHECK(first_load(haul_from(12, {.at = east, .wood = 6})) == 0);
    CHECK(first_load(haul_from(40, {.at = east, .wood = 9})) == 3);
    CHECK(first_load(haul_from(40, {.at = east, .wood = 12})) == 0);
    CHECK(first_load(haul_from(26, {.at = east, .wood = 12, .store = true})) == 6);
    CHECK(first_load(haul_from(26, {.at = east, .wood = 13, .store = true})) == 0);
    CHECK(first_load(haul_from(40, {.at = {27.9f, 0}})) == 6);
    CHECK(first_load(haul_from(40, {.at = {28.1f, 0}})) == 0);
    CHECK(first_load(haul_from(40, {.at = east, .tribe = 1})) == 0);
    auto stones = haul_from(0, {.at = east, .hearth = false, .fire = false});
    stones.camps[0].stone = 6;
    CHECK(first_load(stones) == 3);
    stones.camps[0].stone = 2;
    CHECK(first_load(stones) == 0);
    stones.camps[0].stone = 5;
    CHECK(first_load(stones) == 3);
    stones.camps[0].hearth = stones.camps[0].fire = false;
    CHECK(first_load(stones) == 0);
    auto without = haul_from(40, {.at = east});
    without.camps[0].store = false;
    CHECK(first_load(without) == 0);
}

TEST_CASE("a grazer takes a parked cart for a haul only if it knows the wheel (#580)") {
    auto scene = haul_from(40, {.at = east});
    scene.walkers[0].cart = false;
    CHECK(first_load(scene) == 0);
    scene.camps[0].carts = 1;
    CHECK(first_load(scene) == 6);
    scene.walkers[0].at = west + kinetra::Vec2{0, 8};
    scene.spacing = 30;
    auto world = of(scene);
    run(world, 60 * 5);
    CHECK(world.tally().hauls == 1);
    CHECK(world.camps()[0].carts == 0);
    scene.walkers[0].know_how = static_cast<std::uint8_t>(evo::Craft::fire);
    scene.camps[0].shows = 0;
    auto unknowing = of(scene);
    run(unknowing, 60 * 5);
    CHECK(unknowing.tally().hauls == 0);
}

TEST_CASE("loads under way count for the camp they go to (#580)") {
    auto scene = haul_from(40, {.at = east, .wood = 2});
    scene.walkers.push_back(
        {.at = {0, 0}, .wood = 6, .cart = true, .haul = evo::Haul{.from = west, .to = east}});
    auto world = of(scene);
    run(world, 6);
    REQUIRE(world.creatures()[0].haul);
    CHECK(world.creatures()[0].carried[wood] == 4);
    scene.camps[1].wood = 6;
    auto enough = of(scene);
    run(enough, 6);
    CHECK_FALSE(enough.creatures()[0].haul);
}

TEST_CASE("a load whose camp is full or gone goes to another, and back to the giver only when no other has "
          "room (#580)") {
    constexpr kinetra::Vec2 third{20, 18};
    const auto laid = [&](std::vector<Place> camps) {
        auto world =
            of({.walkers =
                    {{.at = {-10, 0}, .wood = 6, .cart = true, .haul = evo::Haul{.from = west, .to = east}}},
                .camps = std::move(camps)});
        run(world, 60 * 25);
        CHECK_FALSE(world.creatures()[0].haul);
        std::vector<int> stock;
        for (const auto &camp : world.camps())
            stock.push_back(camp.stock[wood]);
        stock.push_back(static_cast<int>(world.tally().hauled));
        return stock;
    };
    const Place giver{.at = west, .wood = 20, .store = true};
    CHECK(laid({giver, {.at = east}, {.at = third}}) == std::vector{20, 6, 0, 6});
    CHECK(laid({giver, {.at = east, .wood = 12}, {.at = third}}) == std::vector{20, 12, 6, 6});
    CHECK(laid({giver, {.at = third}}) == std::vector{20, 6, 6});
    CHECK(laid({giver, {.at = east, .wood = 9, .huts = 0}, {.at = third}}) == std::vector{20, 12, 3, 6});
    CHECK(laid({giver, {.at = east, .wood = 12}, {.at = third, .wood = 12}}) == std::vector{26, 12, 12, 0});
}

TEST_CASE("a grazer that hauls picks nothing up and founds no camp on its way (#580)") {
    Scene scene{.walkers = {{.at = {-10, 0},
                             .wood = 3,
                             .cart = true,
                             .haul = evo::Haul{.from = west, .to = {50, 0}}}},
                .camps = {{.at = west, .wood = 20, .store = true}, {.at = {50, 0}}},
                .pieces = heap({0, 0}, 3, evo::Material::wood),
                .spacing = 16};
    auto world = of(scene);
    for (int tick = 0; tick < 60 * 25 && world.creatures()[0].haul; ++tick) {
        world.tick();
        REQUIRE(world.camps().size() == 2);
        REQUIRE(world.materials().size() == 3);
    }
    CHECK(world.camps()[1].stock[wood] == 3);
    scene.walkers[0].haul.reset();
    auto gathers = of(scene);
    run(gathers, 60 * 25);
    CHECK(gathers.materials().size() < 3);
    CHECK(gathers.camps().size() > 2);
}

TEST_CASE("every piece is accounted for while carts haul and haulers die (#580)") {
    Scene scene{.walkers = {}, .camps = {}, .crafts = 4, .spacing = 16};
    for (int at = 0; at < 30; ++at)
        scene.walkers.push_back({.at = {-24.f + static_cast<float>(at), static_cast<float>(at % 5) - 2.f},
                                 .age = static_cast<float>(at) * 0.6f});
    scene.camps = {{.at = west, .wood = 48, .stone = 24, .store = true, .carts = 3},
                   {.at = {0, 0}, .carts = 1},
                   {.at = east, .wood = 48, .stone = 24, .store = true, .carts = 3},
                   {.at = {4, 18}, .hearth = false, .fire = false}};
    for (const float x : {-50.f, -30.f, -8.f, 10.f, 32.f, 50.f}) {
        const auto wooden = heap({x, 12}, 20, evo::Material::wood),
                   stones = heap({x, -12}, 10, evo::Material::stone);
        scene.pieces.insert(scene.pieces.end(), wooden.begin(), wooden.end());
        scene.pieces.insert(scene.pieces.end(), stones.begin(), stones.end());
    }
    auto rules = settings_of(scene);
    rules.fire_wood_seconds = 4;
    rules.lifespan = 20;
    rules.rescue_below = 30;
    rules.rescue_seconds = 0.2f;
    auto text = stored(of(scene));
    for (std::size_t at = text.find(hex(1e6f)); at != std::string::npos; at = text.find(hex(1e6f), at))
        text.replace(at, 8, hex(3));
    auto world = restored(text, rules);
    const auto held = [&] {
        std::array<int, 2> sum{};
        for (const auto &piece : world.materials())
            ++sum.at(static_cast<std::size_t>(piece.kind));
        for (const auto &creature : world.creatures()) {
            for (const auto kind : {wood, stone})
                sum.at(kind) += creature.carried.at(kind);
            sum[wood] += creature.cart ? rules.cart_wood : 0;
        }
        for (const auto &camp : world.camps()) {
            for (const auto kind : {wood, stone})
                sum.at(kind) += camp.stock.at(kind);
            sum[wood] += rules.cart_wood * camp.carts + rules.hut_wood * static_cast<int>(camp.hut_count) +
                         (camp.field ? rules.field_wood : 0) + (camp.store ? rules.stores.cost_wood : 0);
            sum[stone] +=
                rules.hut_stone * static_cast<int>(camp.hut_count) + (camp.hearth ? rules.hearth_stones : 0);
        }
        return sum;
    };
    const auto begun = held();
    int burned = 0, haulers_died = 0;
    std::set<std::uint32_t> haulers;
    for (int tick = 0; tick < 60 * 120; ++tick) {
        std::map<float, float> left;
        for (const auto &camp : world.camps())
            left[camp.center.x] = camp.fire ? camp.burn_left : 0;
        haulers.clear();
        for (const auto &creature : world.creatures())
            if (creature.haul)
                haulers.insert(creature.id);
        const auto lit = world.tally().fires_lit;
        world.tick();
        burned += rules.fire_wood * static_cast<int>(world.tally().fires_lit - lit);
        for (const auto &camp : world.camps())
            if (const float before = left[camp.center.x]; before > 0 && camp.fire && camp.burn_left > before)
                ++burned;
        for (const auto &death : world.deaths())
            haulers_died += haulers.contains(death.id) ? 1 : 0;
        const auto now = held();
        REQUIRE(now[wood] + burned == begun[wood]);
        REQUIRE(now[stone] == begun[stone]);
    }
    CAPTURE(world.tally().hauls);
    CHECK(world.tally().hauled > 30);
    CHECK(haulers_died > 0);
    CHECK(world.tally().tries == 0);
    CHECK(burned > 30);
    CHECK(world.tally().stores > 0);
}

TEST_CASE("a world stored at any moment of a haul goes on as the world that ran on (#580)") {
    const auto scene = haul_from(40, {.at = east, .wood = 9, .huts = 0});
    auto world = of(scene);
    const auto rules = settings_of(scene);
    bool on_its_way = false, arrived = false;
    for (int stretch = 0; stretch < 60; ++stretch) {
        run(world, 17);
        on_its_way = on_its_way || world.creatures()[0].haul;
        arrived = arrived || world.tally().hauled > 0;
        auto again = restored(stored(world), rules);
        REQUIRE(stored(again) == stored(world));
        auto on = restored(stored(world), rules);
        run(again, 60);
        run(on, 60);
        REQUIRE(stored(again) == stored(on));
    }
    CHECK(on_its_way);
    CHECK(arrived);
    auto whole = of(scene);
    run(whole, 60 * 17);
    CHECK(stored(whole) == stored(world));
}

TEST_CASE("a world stored while a load goes back to its giver goes on as the world that ran on (#580)") {
    const Scene scene{
        .walkers = {{.at = {0, 0}, .wood = 6, .cart = true, .haul = evo::Haul{.from = west, .to = east}}},
        .camps = {{.at = west, .wood = 20, .store = true}, {.at = east, .wood = 12}}};
    auto world = of(scene);
    const auto rules = settings_of(scene);
    int going_back = 0;
    for (int stretch = 0; stretch < 60; ++stretch) {
        run(world, 17);
        const auto &haul = world.creatures()[0].haul;
        going_back += haul && haul->to == haul->from ? 1 : 0;
        auto again = restored(stored(world), rules);
        REQUIRE(stored(again) == stored(world));
        run(again, 17);
        auto on = world;
        run(on, 17);
        REQUIRE(stored(again) == stored(on));
    }
    CHECK(going_back > 10);
    CHECK_FALSE(world.creatures()[0].haul);
    CHECK(world.camps()[0].stock[wood] == 26);
}

TEST_CASE("a hauler on the far bank goes home over the ford (#580)") {
    auto settings = evo::river_settings();
    const auto river = evo::river_of(settings);
    const auto near = river.near_bank().center(), far = river.stone_ground.center();
    const Scene scene{.walkers = {{.at = far,
                                   .wood = 6,
                                   .cart = true,
                                   .haul = evo::Haul{.from = near, .to = near + kinetra::Vec2{0, 8}},
                                   .know_how = every_craft | evo::across_know_how}},
                      .camps = {{.at = near, .wood = 20, .store = true, .ford = evo::Ford::narrow},
                                {.at = near + kinetra::Vec2{0, 8}}}};
    settings = settings_of(scene);
    settings.habitat = evo::Habitat::river;
    settings.half_extents = evo::river_settings().half_extents;
    settings.across = true;
    const auto world = of(scene, settings);
    const auto goal = world.attractor_of(world.creatures()[0]);
    REQUIRE(goal);
    CHECK(*goal == river.ford_beyond(evo::Ford::narrow, true));
}

TEST_CASE("a grazer fetches no cart at a camp under water and brings none back there: it goes to a dry camp "
          "or looks for food (#694)") {
    const kinetra::Vec2 at{-12, 0}, second{0, 16};
    const auto goal = [](const evo::World &world) { return world.goal_of(world.creatures()[0]); };
    const auto with_food = [](evo::World world) {
        REQUIRE(world.scatter_food({-10, -9}) > 0);
        return world;
    };
    for (const bool cart : {false, true}) {
        CAPTURE(cart);
        Scene scene{.walkers = {{.at = at, .cart = cart}}, .camps = {{.at = west, .carts = 1}}};
        if (!cart)
            scene.pieces = heap({5, 0}, 3, evo::Material::wood);
        auto world = with_food(of(scene));
        REQUIRE(goal(world) == west);
        REQUIRE(world.start_flood(west));
        const auto food = goal(world);
        REQUIRE(food);
        CHECK(std::ranges::find(world.food(), *food) != world.food().end());
        auto fed = world;
        run(fed, 60 * 20);
        REQUIRE(fed.flood());
        CHECK(fed.tally().eaten > 0);

        scene.camps.push_back({.at = second, .carts = 1});
        auto two = with_food(of(scene));
        REQUIRE(goal(two) == west);
        REQUIRE(two.start_flood(west));
        CHECK(goal(two) == second);
        run(two, 60 * 10);
        CHECK_MESSAGE(two.camps()[1].carts == (cart ? 2 : 0), "the dry camp gives and takes the cart");
        CHECK(two.camps()[0].carts == 1);
    }
}

TEST_CASE("a new load leaves for a dry camp, and for none when the others are under water (#694)") {
    constexpr kinetra::Vec2 third{0, 16};
    const auto set_out = [&](std::vector<Place> others) {
        auto scene = haul_from(40, others[0]);
        for (std::size_t other = 1; other < others.size(); ++other)
            scene.camps.push_back(others[other]);
        auto world = of(scene);
        REQUIRE(world.start_flood(east));
        run(world, 6);
        const auto &haul = world.creatures()[0].haul;
        return haul ? std::optional(haul->to) : std::nullopt;
    };
    CHECK_FALSE(set_out({{.at = east}}));
    CHECK(set_out({{.at = east}, {.at = third, .wood = 3}}) == third);
}

TEST_CASE("wood in hand goes to a dry camp, and stays in hand when every camp is under water (#694)") {
    constexpr kinetra::Vec2 near{8, 0};
    Scene scene{.walkers = {{.at = near, .wood = 2}}, .camps = {{.at = east}, {.at = west}}};
    const auto goal = [](const evo::World &world) { return world.goal_of(world.creatures()[0]); };
    auto world = of(scene);
    REQUIRE(goal(world) == east);
    REQUIRE(world.start_flood(east));
    CHECK(goal(world) == west);
    run(world, 60 * 30);
    REQUIRE(world.flood());
    CHECK(world.tally().delivered == 2);
    scene.camps.pop_back();
    auto alone = of(scene);
    REQUIRE(alone.start_flood(east));
    CHECK_FALSE(goal(alone));
    run(alone, 60);
    CHECK(alone.creatures()[0].carried[wood] == 2);
    CHECK(alone.camps().size() == 1);
    scene.camps.clear();
    auto homeless = of(scene);
    REQUIRE(goal(homeless) == kinetra::Vec2{});
    REQUIRE(homeless.start_flood({0, 0}));
    CHECK_FALSE(goal(homeless));
}

TEST_CASE("a haul whose camp has no room left takes no camp under water in its place, and does not turn back "
          "into the water (#694)") {
    constexpr kinetra::Vec2 at{4, 0}, nearer{8, 18}, farther{-10, 18};
    const Scene scene{
        .walkers = {{.at = at, .wood = 6, .cart = true, .haul = evo::Haul{.from = west, .to = east}}},
        .camps = {{.at = west, .wood = 20, .store = true},
                  {.at = east, .wood = 12},
                  {.at = nearer},
                  {.at = farther}}};
    const auto goal = [](const evo::World &world) { return world.goal_of(world.creatures()[0]); };
    auto world = of(scene);
    REQUIRE(goal(world) == nearer);
    REQUIRE(world.start_flood(nearer));
    CHECK(goal(world) == farther);
    auto back = scene;
    back.camps.resize(2);
    auto giver = of(back);
    REQUIRE(goal(giver) == west);
    auto returning = giver;
    REQUIRE(giver.start_flood(west));
    CHECK(goal(giver) != west);
    run(returning, 1);
    REQUIRE(returning.creatures()[0].haul == evo::Haul{west, west});
    REQUIRE(returning.start_flood(west));
    CHECK_MESSAGE(goal(returning) == west, "a way back that is under way goes on");
}

namespace {
struct Banks {
    evo::World world;
    evo::River river;
    evo::Creature near, far, bearer;
};

Banks two_banks() {
    auto settings = evo::river_settings();
    const auto river = evo::river_of(settings);
    const auto home = river.near_bank().center();
    const auto know_how = static_cast<std::uint8_t>(every_craft | evo::across_know_how);
    const Scene scene{
        .walkers = {{.at = home, .know_how = know_how}},
        .camps = {{.at = home, .huts = 0, .hearth = false, .fire = false, .ford = evo::Ford::narrow}}};
    settings = settings_of(scene);
    settings.habitat = evo::Habitat::river;
    settings.half_extents = evo::river_settings().half_extents;
    settings.across = true;
    auto world = of(scene, settings);
    std::string lying = "\nmaterials " + std::to_string(world.materials().size());
    for (const auto &piece : world.materials())
        lying += "\nm " + words(piece.position) + ' ' + std::to_string(static_cast<int>(piece.kind));
    world = restored(changed(stored(world), lying + '\n', "\nmaterials 0\n"), settings);
    auto near = world.creatures()[0], far = near;
    far.position = {river.far_x + 6, 0};
    auto bearer = far;
    bearer.carried[stone] = 2;
    return {world, river, near, far, bearer};
}
}

TEST_CASE("with one ford under water a grazer takes the other, both ways, and with both it takes neither "
          "(#694)") {
    const auto [dry, river, near, far, bearer] = two_banks();
    const auto entry = [&](evo::Ford ford) { return river.ford_beyond(ford, false); };
    const auto exit = [&](evo::Ford ford) { return river.ford_beyond(ford, true); };
    using enum evo::Ford;
    const auto on_the_way = [&](evo::Ford ford) {
        auto creature = near;
        creature.position = kinetra::lerp(near.position, entry(ford), 0.5f);
        return creature;
    };
    REQUIRE(dry.goal_of(near) == entry(narrow));
    REQUIRE(dry.goal_of(on_the_way(narrow)) == entry(narrow));
    REQUIRE(dry.goal_of(on_the_way(wide)) == std::nullopt);
    REQUIRE(dry.goal_of(bearer) == exit(narrow));

    auto closed = dry;
    REQUIRE(closed.start_flood(river.ford_center(narrow)));
    CHECK(closed.goal_of(near) == entry(wide));
    CHECK(closed.goal_of(on_the_way(wide)) == entry(wide));
    CHECK(closed.goal_of(bearer) == exit(wide));
    auto between = near;
    between.position = river.ford_center(narrow);
    REQUIRE(dry.goal_of(between) == exit(narrow));
    CHECK_MESSAGE(closed.goal_of(between) == entry(wide), "out of the water first, then to the other ford");

    auto other = dry;
    REQUIRE(other.start_flood(river.ford_center(wide)));
    CHECK(other.goal_of(near) == entry(narrow));
    CHECK(other.goal_of(bearer) == exit(narrow));

    auto settings = dry.settings();
    settings.flood_radius = 15;
    auto both = restored(stored(dry), settings);
    const auto middle = kinetra::lerp(river.ford_center(narrow), river.ford_center(wide), 0.5f);
    REQUIRE(both.start_flood(middle));
    CHECK_FALSE(both.goal_of(near));
    CHECK_FALSE(both.goal_of(bearer));
}

TEST_CASE("nobody sets out over the river for stone ground under water (#694)") {
    const auto [dry, river, near, far, bearer] = two_banks();
    REQUIRE(dry.goal_of(far) == river.stone_ground.center());
    REQUIRE(dry.goal_of(near) == river.ford_beyond(evo::Ford::narrow, false));
    auto world = dry;
    REQUIRE(world.start_flood(river.stone_ground.center()));
    CHECK_FALSE(world.goal_of(far));
    CHECK_FALSE(world.goal_of(near));
}

TEST_CASE("a village stored halfway through a haul goes on as the one that ran on (#580)") {
    struct Village {
        evo::Habitat habitat;
        evo::RoadMode roads;
    };
    for (const auto &[habitat, mode] : {Village{evo::Habitat::rift, evo::RoadMode::off},
                                        {evo::Habitat::rift, evo::RoadMode::on},
                                        {evo::Habitat::regions, evo::RoadMode::on}}) {
        CAPTURE(evo::road_mode_name(mode));
        CAPTURE(evo::habitat_name(habitat));
        auto settings = village(habitat);
        settings.roads.mode = mode;
        evo::World world(settings, 3, settlers());
        const auto halfway = [&] {
            return world.ticks() % 6 == 3 && std::ranges::any_of(world.creatures(), [](const auto &creature) {
                       return creature.haul.has_value();
                   });
        };
        for (int tick = 0; tick < 60 * 300 && !halfway(); ++tick)
            world.tick();
        REQUIRE(halfway());
        const auto text = stored(world);
        CHECK(text.starts_with("evo-world 12\n"));
        auto rules = settings;
        rules.stores = {};
        rules.roads = {};
        auto again = restored(text, rules);
        CHECK(again.settings().stores == settings.stores);
        CHECK(again.tally().hauls == world.tally().hauls);
        CHECK(stored(again) == text);
        run(world, 600);
        run(again, 600);
        CHECK(stored(again) == stored(world));
    }
}

TEST_CASE("a stored world takes stores, and one that has them keeps them (#580)") {
    evo::WorldSettings rules;
    rules.stores.on = true;
    const auto text = stored(evo::stored_open_world());
    CHECK(text.find("\nlayers") == std::string::npos);
    const auto world = restored(text, rules);
    CHECK(world.settings().stores.on);
    CHECK(stored(world).starts_with("evo-world 12\n"));
    CHECK(restored(stored(world), {}).settings().stores.on);
}

TEST_CASE("stored stores and hauls that are unknown or out of range are refused (#580)") {
    const auto text = stored(
        of({.walkers = {{.at = {0, 0}, .wood = 6, .cart = true, .haul = evo::Haul{.from = west, .to = east}},
                        {.at = {1, 1}}},
            .camps = {{.at = west, .wood = 20, .store = true}, {.at = east}}}));
    CHECK(stored(restored(text, {})) == text);
    const auto place = words(west + sites[2] * 4);
    const auto store = "stores 1\nu 0 " + place;
    const auto haul = "h 1 " + words(west) + ' ' + words(east);
    check_refused(changed(text, "u 0 ", "u 2 "), "is a store of no camp");
    check_refused(changed(text, store, "stores 2\nu 0 " + place + "\nu 0 " + place), "is a store of no camp");
    check_refused(changed(text, "u 0 " + place, "u 0 " + words(west)), "is a store on no site of its camp");
    check_refused(changed(text, "u 0 ", "u 1 "), "is a store on no site of its camp");
    check_refused(changed(text, haul, "h 9 " + words(west) + ' ' + words(east)),
                  "names no grazer with a load");
    check_refused(changed(text, haul, "h 2 " + words(west) + ' ' + words(east)),
                  "names no grazer with a load");
    check_refused(changed(text, "hauls 1\n" + haul, "hauls 2\n" + haul + '\n' + haul),
                  "names no grazer with a load");
    check_refused(changed(text, " stores on", " stores off"), "has stores that are not on");
    check_refused(changed(text, " haul_reach ", " haul_far "), "names no number of a layer");
    check_refused(changed(text, " store_wood 48", ""), "names no 'store_wood'");
    check_refused(changed(text, " stores on", ""), "names no layer");
    check_refused(changed(text, " store_huts 2", " store_huts 9"), "Invalid settings of the stores");
    check_refused(changed(text, "chronicle 0", "chronicle 1\ne 0 10 0 1"), "reaches a place");
    CHECK(told(restored(changed(text, "chronicle 0", "chronicle 1\ne 0 11 0 1"), {}),
               EventKind::store_built) == 1);
}

TEST_CASE("a world refuses stores it cannot have (#580)") {
    const auto refused = [](auto change) {
        evo::WorldSettings settings;
        settings.settling = true;
        settings.stores.on = true;
        change(settings);
        CHECK_THROWS_AS(evo::validate(settings), std::invalid_argument);
    };
    refused([](auto &settings) { settings.stores.wood = settings.pile_limit - 1; });
    refused([](auto &settings) { settings.stores.stone = 0; });
    refused([](auto &settings) { settings.stores.cost_wood = settings.pile_limit; });
    refused([](auto &settings) { settings.stores.cost_wood = -1; });
    refused([](auto &settings) { settings.stores.huts = 4; });
    refused([](auto &settings) { settings.stores.haul_reach = -1; });
    refused([](auto &settings) { settings.ecology = evo::Ecology::flow; });
    evo::WorldSettings plain;
    plain.stores.on = true;
    CHECK_NOTHROW(evo::validate(plain));
}

TEST_CASE("an observatory writes the stores and their hauls, only of a world that has them (#580)") {
    for (const bool stores : {false, true}) {
        CAPTURE(stores);
        auto settings = village(evo::Habitat::rift);
        settings.stores.on = stores;
        evo::World world(settings, 6, settlers());
        StoreLines sink;
        constexpr std::array<std::string_view, 1> schools{"settlers"};
        evo::Observatory observatory(sink, world, schools);
        for (int tick = 0; tick < 60 * (stores ? 240 : 30) && world.tally().hauled < 12; ++tick) {
            world.tick();
            observatory.observe(world);
        }
        observatory.close(world);
        CHECK((std::ranges::find(sink.opened, "stores.jsonl") != sink.opened.end()) == stores);
        CHECK((sink.about.find("\"stores\":{\"wood\":48,\"stone\":24") != std::string::npos) == stores);
        REQUIRE_FALSE(sink.camps.empty());
        CHECK((sink.camps.back().find("\"store\":") != std::string::npos) == stores);
        const auto raised = std::ranges::count_if(sink.events, [](const std::string &line) {
            return line.find("\"kind\":\"store_built\"") != std::string::npos;
        });
        CHECK(static_cast<std::uint64_t>(raised) == world.tally().stores);
        if (!stores) {
            CHECK(sink.lines.empty());
            continue;
        }
        CHECK(world.tally().hauls > 0);
        std::uint64_t hauls = 0, hauled = 0;
        for (const auto &line : sink.lines) {
            const auto number = [&](const std::string &key) {
                const auto at = line.find('"' + key + "\":");
                REQUIRE(at != std::string::npos);
                return std::stoull(line.substr(at + key.size() + 3));
            };
            hauls += number("hauls");
            hauled += number("hauled");
        }
        CHECK(hauls == world.tally().hauls);
        CHECK(hauled == world.tally().hauled);
    }
}

TEST_CASE("no cart sets out with less than half a load, however much its store holds (#580)") {
    CHECK(first_load(haul_from(48, {.at = east, .wood = 9})) == 3);
    for (const int other_wood : {10, 11}) {
        CAPTURE(other_wood);
        CHECK(first_load(haul_from(48, {.at = east, .wood = other_wood})) == 0);
    }
    auto under_way = haul_from(48, {.at = east, .wood = 4});
    under_way.walkers.push_back(
        {.at = {0, 0}, .wood = 6, .cart = true, .haul = evo::Haul{.from = west, .to = east}});
    auto world = of(under_way);
    run(world, 6);
    CHECK_FALSE(world.creatures()[0].haul);
}

TEST_CASE("a haul goes to the camp with the least, loads under way counted, not to the nearest (#580)") {
    constexpr kinetra::Vec2 near{0, 0};
    const auto end = [&](int near_wood, int far_wood, bool far_first, bool load_to_near) {
        const Place nearer{.at = near, .wood = near_wood}, farther{.at = east, .wood = far_wood};
        Scene scene{.walkers = {{.at = west, .cart = true}},
                    .camps = {{.at = west, .wood = 40, .store = true},
                              far_first ? farther : nearer,
                              far_first ? nearer : farther}};
        if (load_to_near)
            scene.walkers.push_back(
                {.at = {-10, 6}, .wood = 6, .cart = true, .haul = evo::Haul{.from = west, .to = near}});
        auto world = of(scene);
        run(world, 6);
        REQUIRE(world.creatures()[0].haul);
        return world.creatures()[0].haul->to;
    };
    for (const bool far_first : {false, true}) {
        CAPTURE(far_first);
        CHECK(end(3, 1, far_first, false) == east);
        CHECK(end(1, 3, far_first, false) == near);
        CHECK(end(1, 3, far_first, true) == east);
    }
}

TEST_CASE("carts that set out together bring a camp no more than it has room for (#580)") {
    auto scene = haul_from(40, {.at = east, .huts = 0});
    scene.walkers.assign(3, {.at = west, .cart = true});
    auto world = of(scene);
    run(world, 6);
    CHECK(world.tally().hauls == 2);
    CHECK(world.camps()[0].stock[wood] == 28);
    run(world, 60 * 25);
    CHECK(world.tally().hauls == 2);
    CHECK(world.tally().hauled == 12);
    CHECK(world.camps()[1].stock[wood] == 12);
}

TEST_CASE("two stores do not send one load back and forth (#580)") {
    auto world = of(haul_from(26, {.at = east, .wood = 12, .store = true}));
    run(world, 60 * 120);
    CHECK(world.tally().hauls == 1);
    CHECK(world.camps()[0].stock[wood] == 20);
    CHECK(world.camps()[1].stock[wood] == 18);
}

TEST_CASE("a load whose camp is full goes to a camp in reach, not to a nearer one behind a wall (#580)") {
    constexpr kinetra::Vec2 cart{-58.5f, 110}, behind{-49, 110}, full{-60, 94}, giver{-62, 92}, open{-60, 90};
    REQUIRE(evo::region_wall_between(cart, behind));
    REQUIRE_FALSE(evo::region_wall_between(cart, open));
    REQUIRE_FALSE(evo::region_wall_between(cart, giver));
    REQUIRE(kinetra::distance(cart, behind) < kinetra::distance(cart, open));
    Scene scene{
        .walkers = {{.at = cart, .wood = 6, .cart = true, .haul = evo::Haul{.from = giver, .to = full}}},
        .camps = {{.at = giver, .wood = 20, .store = true}, {.at = full, .wood = 12}, {.at = open}}};
    auto settings = settings_of(scene);
    settings.habitat = evo::Habitat::regions;
    const auto without = of(scene, settings);
    REQUIRE(without.attractor_of(without.creatures()[0]) == std::optional(open));
    scene.camps.push_back({.at = behind});
    const auto world = of(scene, settings);
    CHECK(world.attractor_of(world.creatures()[0]) == std::optional(open));
    scene.camps[2].wood = 12;
    const auto walled = of(scene, settings);
    CHECK(walled.attractor_of(walled.creatures()[0]) == std::optional(giver));
}

TEST_CASE("a haul wears a road between its two camps, and a cart that stays wears none (#580)") {
    for (const int giver_wood : {40, 8}) {
        CAPTURE(giver_wood);
        const auto scene = haul_from(giver_wood, {.at = east, .wood = 6});
        auto settings = settings_of(scene);
        settings.roads.mode = evo::RoadMode::watch;
        auto world = of(scene, settings);
        run(world, 60 * 20);
        const bool hauls = giver_wood == 40;
        REQUIRE(world.tally().hauled == (hauls ? 6 : 0));
        REQUIRE(world.roads());
        CHECK(world.roads()->survey(std::array{west, east}).linked == (hauls ? 2 : 0));
    }
}

TEST_CASE("a store is no rung of the ladder (#580)") {
    CHECK_FALSE(evo::rung_of({0, EventKind::store_built, 0, evo::Craft::building}));
}

TEST_CASE("an observatory of a restored world counts only the hauls it saw (#580)") {
    const auto scene = haul_from(40, {.at = east, .wood = 6, .huts = 0});
    auto before = of(scene);
    run(before, 60 * 20);
    REQUIRE(before.tally().hauls == 1);
    REQUIRE(before.tally().hauled == 6);
    auto world = restored(stored(before), settings_of(scene));
    REQUIRE(world.tally().hauled == 6);
    StoreLines sink;
    constexpr std::array<std::string_view, 1> schools{"settlers"};
    evo::Observatory observatory(sink, world, schools);
    for (int tick = 0; tick < 60 * 61; ++tick) {
        world.tick();
        observatory.observe(world);
    }
    observatory.close(world);
    REQUIRE_FALSE(sink.lines.empty());
    CHECK(sink.lines[0].find("\"stores\":1,") != std::string::npos);
    CHECK(sink.lines[0].find("\"hauls\":0,\"hauled\":0}") != std::string::npos);
}
