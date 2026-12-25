#include "evo/carcass.h"
#include "evo/observatory.h"
#include "evo/tick_systems.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::run;
using evo::testing::stored;

constexpr int per_second = 60, minute = 60 * per_second;

std::vector<evo::Founder> still(evo::Role role = evo::Role::grazer) {
    return {{evo::testing::steady(0, 0), 0, role}};
}

std::vector<evo::Founder> both_still() {
    auto founders = still();
    founders.push_back(still(evo::Role::hunter)[0]);
    return founders;
}

evo::WorldSettings with_carcasses(evo::WorldSettings settings) {
    settings.carcasses.on = true;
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

template <class Bits, class Number> std::string hex(Number value) {
    std::ostringstream out;
    out << std::hex << std::setw(2 * sizeof(Bits)) << std::setfill('0') << std::bit_cast<Bits>(value);
    return out.str();
}

std::string hex(float value) {
    return hex<std::uint32_t>(value);
}

std::string line_of(kinetra::Vec2 at, float energy, std::uint64_t tick) {
    return "d 1 0 0 0 " + hex(at.x) + ' ' + hex(at.y) + ' ' + hex(1.f) + ' ' + hex(0.f) + ' ' + hex(1.f) +
           hex(1.f) + hex(0.f) + hex(0.f) + ' ' + hex(1.f) + ' ' + std::to_string(tick) + ' ' + hex(energy) +
           ' ' + hex(energy);
}

std::string text_with(const evo::World &world, const std::vector<kinetra::Vec2> &places, float energy) {
    std::string lines = "\ncarcasses " + std::to_string(places.size());
    for (const auto at : places)
        lines += '\n' + line_of(at, energy, world.ticks() - 1);
    auto text = changed(stored(world), "\ncarcasses 0", lines);
    return changed(text, " laid " + hex<std::uint64_t>(0.0),
                   " laid " +
                       hex<std::uint64_t>(static_cast<double>(places.size()) * static_cast<double>(energy)));
}

evo::World with_bodies(const evo::World &world, const std::vector<kinetra::Vec2> &places, float energy) {
    return restored(text_with(world, places, energy), world.settings());
}

evo::WorldSettings resting(int grazers, int hunters) {
    auto settings = with_carcasses(bare(grazers, hunters));
    settings.rest_cost = settings.speed_cost = settings.call_cost = 0;
    settings.lifespan = 1e6f;
    settings.breed_energy = settings.energy_limit = 5;
    return settings;
}

double lying_energy(const evo::World &world) {
    double sum = 0;
    for (const auto &carcass : world.carcasses()->lying())
        sum += static_cast<double>(carcass.left);
    return sum;
}

float after_a_second(evo::World world) {
    const float before = world.creatures()[0].energy;
    run(world, per_second);
    return world.creatures()[0].energy - before;
}

evo::WorldSettings busy() {
    auto settings = with_carcasses({});
    settings.hunters = 8;
    settings.growth.on = true;
    settings.ground.mode = evo::GroundMode::on;
    settings.body_drift = 0.05f;
    return settings;
}

struct Sink final : evo::ObservationSink {
    void open(std::string_view file) override { opened.emplace_back(file); }
    void line(std::string_view file, std::string_view text) override {
        if (file == "carcasses.jsonl")
            lines.emplace_back(text);
        if (file == "run.json")
            about = text;
    }
    void flush() override {}
    void close() override {}

    std::vector<std::string> opened, lines;
    std::string about;
};
}

TEST_CASE("without carcasses the dead leave nothing, and nothing of them is stored (#637)") {
    CHECK_FALSE(evo::WorldSettings{}.carcasses.on);
    auto settings = bare(3, 0);
    settings.lifespan = 1;
    evo::World world(settings, 3, still());
    const auto text = stored(world);
    run(world, 2 * per_second);
    CHECK(world.tally().aged == 3);
    CHECK(world.carcasses() == nullptr);
    CHECK(text.find("layers") == std::string::npos);
    CHECK(text.find("carcasses") == std::string::npos);
}

TEST_CASE("a carcass lies for a minute, gives the ground an equal part each second, and is gone (#637)") {
    auto settings = with_carcasses(bare(1, 0));
    settings.lifespan = 1;
    settings.rest_cost = settings.speed_cost = 0;
    evo::World world(settings, 3, still());
    while (world.carcasses()->lying().empty())
        world.tick();
    const auto laid = world.carcasses()->lying()[0];
    CHECK(world.creatures().empty());
    CHECK(laid.id == 1);
    CHECK(laid.cause == evo::Cause::aged);
    CHECK(laid.laid == doctest::Approx(settings.prey_energy + settings.birth_energy));
    CHECK(laid.left == laid.laid);
    CHECK(laid.tick == world.ticks() - 1);
    for (int second = 1; second < 60; ++second) {
        run(world, per_second - 1);
        CHECK(world.carcasses()->lying()[0].left ==
              doctest::Approx(laid.laid * static_cast<float>(61 - second) / 60));
        world.tick();
        CHECK(world.carcasses()->lying()[0].left ==
              doctest::Approx(laid.laid * static_cast<float>(60 - second) / 60));
    }
    auto again = restored(stored(world), settings);
    for (auto *one : {&world, &again}) {
        run(*one, per_second - 1);
        CHECK(one->carcasses()->lying().size() == 1);
        one->tick();
        CHECK(one->carcasses()->lying().empty());
        CHECK(one->carcasses()->account().returned == doctest::Approx(one->carcasses()->account().laid));
    }
}

TEST_CASE("each cause leaves its carcass with what the body still held (#637)") {
    auto starving = with_carcasses(bare(1, 0));
    starving.rest_cost = 1;
    evo::World starved(starving, 3, still());
    run(starved, 3 * per_second);
    REQUIRE(starved.carcasses()->lying().size() == 1);
    CHECK(starved.carcasses()->lying()[0].cause == evo::Cause::starved);
    CHECK(starved.carcasses()->lying()[0].laid == doctest::Approx(starving.prey_energy));

    const auto caught = [](float hunter_energy) {
        auto settings = resting(1, 1);
        settings.half_extents = {7.1f, 7.1f};
        settings.creature_radius = 0.25f;
        settings.population_limit = 2;
        auto founders = std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0},
                                                  {evo::testing::chaser(), 1, evo::Role::hunter}};
        settings.sense.radii = 64;
        evo::World world(settings, 3, founders);
        auto text = stored(world);
        const auto at = text.rfind("\nc ");
        const auto energy = text.find(' ' + hex(settings.birth_energy) + ' ', at);
        REQUIRE(energy != std::string::npos);
        text.replace(energy + 1, 8, hex(hunter_energy));
        auto hunting = restored(text, settings);
        for (int tick = 0; tick < minute && hunting.tally().caught == 0; ++tick)
            hunting.tick();
        REQUIRE(hunting.tally().caught == 1);
        REQUIRE(hunting.carcasses()->lying().size() == 1);
        return hunting.carcasses()->lying()[0];
    };
    const auto whole = caught(2), part = caught(4.75f);
    CHECK(whole.cause == evo::Cause::caught);
    CHECK(whole.laid == doctest::Approx(2));
    CHECK(part.laid == doctest::Approx(2 + 0.6f - 0.25f));
}

TEST_CASE("a hunter of the night that leaves the world leaves no carcass (#637)") {
    auto settings = with_carcasses(bare(4, 0));
    settings.half_extents = {16, 14};
    settings.night.on = true;
    settings.night.day_seconds = settings.night.night_seconds = 1;
    settings.night.pack = 2;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    evo::World world(settings, 3, still());
    std::size_t left = 0;
    for (int tick = 0; tick < 3 * per_second; ++tick) {
        world.tick();
        left += static_cast<std::size_t>(
            std::ranges::count(world.deaths(), evo::Cause::left, &evo::Death::cause));
    }
    CHECK(left == 2);
    CHECK(std::ranges::none_of(world.carcasses()->lying(),
                               [](const evo::Carcass &one) { return one.role == evo::Role::hunter; }));
}

TEST_CASE("a hungry grazer and a hunter with room take one meal a second from what they touch (#637)") {
    auto settings = resting(1, 0);
    evo::World grazer(settings, 3, still());
    grazer.tick();
    const auto place = grazer.creatures()[0].position;
    CHECK(after_a_second(with_bodies(grazer, {place}, 3)) == 0);

    settings.rest_cost = 0.5f;
    evo::World hungry(settings, 3, still());
    hungry.tick();
    const auto alone = after_a_second(hungry);
    const auto gain = [&](kinetra::Vec2 at, float energy) {
        return after_a_second(with_bodies(hungry, {at}, energy)) - alone;
    };
    CHECK(gain(place, 3) == doctest::Approx(1));
    CHECK(gain(place, 0.5f) == doctest::Approx(0.5f));
    CHECK(gain(place + kinetra::Vec2{0.99f, 0}, 3) == doctest::Approx(1));
    CHECK(gain(place + kinetra::Vec2{1.01f, 0}, 3) == doctest::Approx(0));
    CHECK(after_a_second(with_bodies(hungry, {place, place}, 3)) - alone == doctest::Approx(1));

    auto alone_there = resting(0, 1);
    alone_there.population_limit = 1;
    evo::World hunter(alone_there, 3, both_still());
    hunter.tick();
    const auto at = hunter.creatures()[0].position;
    auto fed = with_bodies(hunter, {at}, 5);
    CHECK(after_a_second(fed) == doctest::Approx(1));
    run(fed, 5 * per_second);
    CHECK(fed.creatures()[0].energy == 5);
    CHECK(fed.creatures()[0].eaten == 0);
    CHECK(fed.tally().caught == 0);
    CHECK(fed.carcasses()->account().eaten_by_hunters == doctest::Approx(3));
    CHECK(fed.carcasses()->account().eaten_by_grazers == 0);
}

TEST_CASE("two at one carcass share it, and never take more than it holds (#637)") {
    auto settings = resting(2, 0);
    settings.bodies = false;
    settings.rest_cost = 0.5f;
    evo::World world(settings, 3, still());
    world.tick();
    const auto first = world.creatures()[0].position, second = world.creatures()[1].position;
    const auto text =
        changed(stored(world), hex(second.x) + ' ' + hex(second.y), hex(first.x) + ' ' + hex(first.y));
    const auto together = restored(text, settings);
    const auto eaten = [&](float energy) {
        auto fed = with_bodies(together, {first}, energy);
        run(fed, per_second - 1);
        CHECK(evo::balances(fed.carcasses()->state()));
        return fed.carcasses()->account().eaten_by_grazers;
    };
    CHECK(eaten(3) == doctest::Approx(2));
    CHECK(eaten(1.5f) == doctest::Approx(1.5));
}

TEST_CASE("a hunter of the night does not eat from a carcass (#637)") {
    auto settings = with_carcasses(bare(1, 0));
    settings.half_extents = {16, 14};
    settings.night.on = true;
    settings.night.day_seconds = 1;
    settings.night.pack = 1;
    settings.lifespan = 1000;
    evo::World world(settings, 3, still());
    while (world.creatures().size() < 2)
        world.tick();
    world.tick();
    const auto hunter = world.creatures()[1];
    REQUIRE(world.night_hunter(hunter));
    REQUIRE(hunter.energy < evo::most_energy(hunter, settings));
    std::vector<kinetra::Vec2> round;
    for (int x = -6; x <= 6; ++x)
        for (int y = -6; y <= 6; ++y)
            round.push_back(hunter.position + kinetra::Vec2{static_cast<float>(x), static_cast<float>(y)});
    auto fed = with_bodies(world, round, 3);
    run(fed, per_second);
    REQUIRE(fed.creatures().size() == 2);
    REQUIRE(fed.night_hunter(fed.creatures()[1]));
    CHECK(fed.tally().caught == 0);
    CHECK(fed.creatures()[1].energy == hunter.energy);
    CHECK(fed.carcasses()->account().eaten_by_hunters == 0);
}

TEST_CASE("a catch in the night gives a hunter the same with carcasses as without (#637)") {
    auto settings = resting(40, 0);
    settings.half_extents = {16, 14};
    settings.night.on = true;
    settings.night.day_seconds = 1;
    settings.night.night_seconds = 60;
    settings.night.pack = 4;
    settings.population_limit = 44;
    auto plain = settings;
    plain.carcasses.on = false;
    evo::World world(settings, 3, still()), twin(plain, 3, still());
    for (int tick = 0; tick < 40 * per_second; ++tick) {
        world.tick();
        twin.tick();
        REQUIRE(evo::testing::pulse(world) == evo::testing::pulse(twin));
    }
    REQUIRE(world.night());
    const auto caught = world.tally().caught;
    REQUIRE(caught >= 4);
    CHECK(caught == twin.tally().caught);
    double gained = 0;
    for (const auto &creature : world.creatures())
        if (world.night_hunter(creature))
            gained += static_cast<double>(creature.energy) - static_cast<double>(settings.birth_energy);
    CHECK(gained > 0);
    const auto &account = world.carcasses()->account();
    CHECK(account.eaten_by_hunters == 0);
    CHECK(account.eaten_by_grazers == 0);
    CHECK(account.laid + gained ==
          doctest::Approx(static_cast<double>(caught) *
                          static_cast<double>(settings.birth_energy + settings.prey_energy)));
    CHECK(account.laid == doctest::Approx(account.returned + lying_energy(world)));
}

TEST_CASE(
    "the ground under a carcass gets richer by the meals it holds, and food falls there more often (#637)") {
    auto settings = resting(1, 0);
    settings.population_limit = 1;
    settings.half_extents = {16, 16};
    settings.food_per_second = 60;
    settings.food_limit = 100000;
    settings.ground.mode = evo::GroundMode::on;
    settings.ground.recovery_seconds = 1e5f;
    settings.ground.richest = 100;
    settings.ground.balance = 0.01f;
    evo::World world(settings, 3, still());
    world.tick();
    constexpr kinetra::Vec2 here{4, 4};
    constexpr float energy = 5000;
    auto fed = with_bodies(world, {here}, energy);
    CHECK(fed.ground()->richness(here) == 1);
    const float meal = fed.ground()->meal(1);
    run(fed, minute);
    CHECK(fed.carcasses()->lying().empty());
    CHECK(fed.ground()->richness(here) == doctest::Approx(1 + energy * meal).epsilon(0.01));
    CHECK(fed.ground()->richness({-4, 4}) == 1);
    run(world, minute);
    const auto grown = [&](const evo::World &one) {
        return std::ranges::count_if(one.food(), [](kinetra::Vec2 piece) {
            return piece.x >= 0 && piece.x < 8 && piece.y >= 0 && piece.y < 8;
        });
    };
    const auto before = grown(fed), twin_before = grown(world);
    run(fed, minute);
    run(world, minute);
    CHECK(static_cast<double>(grown(fed) - before) > 1.3 * static_cast<double>(grown(world) - twin_before));
}

TEST_CASE("what is laid down equals what is eaten, returned and still there, after ten minutes with hunters "
          "(#637)") {
    auto founders = std::vector<evo::Founder>{{evo::testing::chaser(), 0},
                                              {evo::testing::chaser(), 1, evo::Role::hunter}};
    evo::World hunted(busy(), 5, founders);
    run(hunted, 10 * minute);
    const auto &account = hunted.carcasses()->account();
    CHECK(account.eaten_by_hunters > 0);
    CHECK(account.eaten_by_grazers > 0);
    CHECK(account.returned > 0);
    CHECK(account.laid == doctest::Approx(account.eaten_by_hunters + account.eaten_by_grazers +
                                          account.returned + lying_energy(hunted))
                              .epsilon(1e-9));
    const auto &tally = hunted.tally();
    CHECK(tally.starved + tally.aged + tally.caught > hunted.carcasses()->lying().size());
}

TEST_CASE("a stored world with carcasses and growth goes on as the world that ran on (#637)") {
    auto founders = std::vector<evo::Founder>{{evo::testing::chaser(), 0},
                                              {evo::testing::chaser(), 1, evo::Role::hunter}};
    evo::World world(busy(), 5, founders);
    run(world, 2 * minute + 17);
    REQUIRE_FALSE(world.carcasses()->lying().empty());
    evo::testing::restore_and_compare(world, busy(), 5, [](bool holds) { REQUIRE(holds); });
}

TEST_CASE("a stored world takes carcasses and growth when it lacks them, and keeps its own (#637)") {
    evo::World plain(bare(2, 0), 3, still());
    auto rules = with_carcasses(bare(2, 0));
    rules.growth.on = true;
    const auto given = restored(stored(plain), rules);
    REQUIRE(given.carcasses() != nullptr);
    CHECK(given.settings().growth.on);
    auto own = rules;
    own.carcasses.seconds = 30;
    own.carcasses.fertility = 2;
    own.growth.youth = 0.5f;
    const auto kept = restored(stored(evo::World(own, 3, still())), rules);
    CHECK(kept.settings().carcasses == own.carcasses);
    CHECK(kept.settings().growth == own.growth);
}

TEST_CASE("stored carcasses and growth that name something unknown or out of range are refused (#637)") {
    auto settings = with_carcasses(bare(1, 0));
    settings.growth.on = true;
    evo::World world(settings, 3, still());
    world.tick();
    const auto text = text_with(world, {{1, 1}}, 3);
    CHECK_NOTHROW(restored(text, {}));
    const auto refused = [&](const std::string &from, const std::string &to, const char *reason) {
        CAPTURE(to);
        CHECK_THROWS_WITH_AS(restored(changed(text, from, to), {}), doctest::Contains(reason),
                             std::runtime_error);
    };
    refused("carcasses on", "carcasses off", "has carcasses that are not on");
    refused("growth on", "growth off", "has growth that is not on");
    refused(" fertility " + hex(1.f), "", "names no 'fertility'");
    refused("carcass_seconds " + hex(60.f), "carcass_seconds " + hex(0.f),
            "Invalid settings of the carcasses");
    refused("carcass_seconds " + hex(60.f), "carcass_seconds " + hex(1.5f),
            "Invalid settings of the carcasses");
    refused("youth " + hex(0.2f), "youth " + hex(0.f), "Invalid settings of the growth");
    refused("youth " + hex(0.2f), "grave " + hex(0.2f), "names no number of a layer: 'grave'");
    refused(" laid " + hex<std::uint64_t>(3.0), " laid " + hex<std::uint64_t>(4.0), "do not hold what");
    refused(" laid " + hex<std::uint64_t>(3.0), " laid " + hex<std::uint64_t>(-3.0), "less than nothing");
    refused("d 1 0 0 0 ", "d 1 0 0 3 ", "out of range");
    refused("d 1 0 0 0 ", "d 1 0 2 0 ", "out of range");
    refused("d 1 0 0 0 ", "d 9 0 0 0 ", "no creature that died in its time");
    refused(" 0 " + hex(3.f) + ' ' + hex(3.f), " 1 " + hex(3.f) + ' ' + hex(3.f),
            "no creature that died in its time");
    refused(' ' + hex(3.f) + ' ' + hex(3.f), ' ' + hex(3.f) + ' ' + hex(4.f), "is not from 0 to");
    refused(hex(1.f) + ' ' + hex(1.f) + ' ' + hex(1.f) + ' ' + hex(0.f),
            hex(1.f) + ' ' + hex(1.f) + ' ' + hex(0.f) + ' ' + hex(0.f), "is a facing of zero");
    refused(' ' + hex(1.f) + " 0 " + hex(3.f), ' ' + hex(0.f) + " 0 " + hex(3.f), "share of a full size");
}

TEST_CASE("a world refuses carcasses and growth it cannot have (#637)") {
    const auto refused = [](auto change, const char *reason) {
        auto settings = with_carcasses(bare(1, 0));
        settings.growth.on = true;
        change(settings);
        CHECK_THROWS_WITH_AS(evo::validate(settings), doctest::Contains(reason), std::invalid_argument);
    };
    refused([](evo::WorldSettings &s) { s.ecology = evo::Ecology::flow; }, "leave --carcasses out");
    refused(
        [](evo::WorldSettings &s) {
            s.ecology = evo::Ecology::flow;
            s.carcasses.on = false;
        },
        "leave --growth out");
    refused([](evo::WorldSettings &s) { s.tick_seconds = 0.0123f; }, "whole number of ticks");
    refused([](evo::WorldSettings &s) { s.carcasses.fertility = -1; }, "Invalid settings of the carcasses");
    refused([](evo::WorldSettings &s) { s.growth.smallest = 0; }, "Invalid settings of the growth");
    refused([](evo::WorldSettings &s) { s.growth.slowest = 1.5f; }, "Invalid settings of the growth");
}

TEST_CASE("an observatory writes where the energy of the dead went, and changes nothing (#637)") {
    constexpr std::array<std::string_view, 1> schools{"meadow"};
    auto founders = std::vector<evo::Founder>{{evo::testing::chaser(), 0},
                                              {evo::testing::chaser(), 1, evo::Role::hunter}};
    evo::World world(busy(), 5, founders), twin(busy(), 5, founders);
    Sink sink;
    evo::Observatory observatory(sink, world, schools);
    for (int tick = 0; tick < 2 * minute; ++tick) {
        world.tick();
        observatory.observe(world);
        twin.tick();
    }
    CHECK(stored(world) == stored(twin));
    CHECK(sink.lines.size() == 2);
    CHECK(sink.about.find("\"carcasses\":{\"seconds\":60,\"fertility\":1}") != std::string::npos);
    CHECK(sink.about.find("\"growth\":{\"youth\":0.2") != std::string::npos);
    CHECK(sink.lines[1].find("\"lying\":" + std::to_string(world.carcasses()->lying().size()) + ',') !=
          std::string::npos);
    for (const auto *key :
         {"starved", "aged", "caught", "held", "laid", "eaten_by_hunters", "eaten_by_grazers", "returned"})
        CHECK(sink.lines[1].find('"' + std::string(key) + "\":") != std::string::npos);

    Sink without;
    const evo::Observatory plain(without, evo::World(bare(1, 0), 3, still()), schools);
    CHECK(std::ranges::find(without.opened, "carcasses.jsonl") == without.opened.end());
}
