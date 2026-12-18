#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <kinetra/simulation/clock.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {

/// The settings of Ada's line, which has night and day (#1048), sheltered or not.
evo::WorldSettings night_settings(bool shelter = true) {
    auto settings = evo::one_line_settings();
    settings.night.shelter = shelter;
    return settings;
}

/// Ada's line without the night, as it was before #1048.
evo::WorldSettings without_night() {
    auto settings = evo::one_line_settings();
    settings.night.on = false;
    return settings;
}

evo::World world_of(const evo::WorldSettings &settings, std::uint32_t seed) {
    return {settings, seed, evo::graduate_founders(evo::stored_schools())};
}

std::uint64_t ticks_of(const evo::WorldSettings &settings, float seconds) {
    return kinetra::ticks_in(seconds, 1.0 / static_cast<double>(settings.tick_seconds));
}

void run_to(evo::World &world, std::uint64_t tick) {
    while (world.ticks() < tick)
        world.tick();
}

/// Ada's line with a short day and night, of 4 s and 2 s, so a test sees several in a few seconds.
evo::WorldSettings short_nights() {
    auto settings = night_settings();
    settings.night.day_seconds = 4;
    settings.night.night_seconds = 2;
    return settings;
}

std::size_t hunters_in(const evo::World &world) {
    return static_cast<std::size_t>(
        std::ranges::count(world.creatures(), evo::Role::hunter, &evo::Creature::role));
}

} // namespace

TEST_CASE("night falls after the day's seconds and lasts the night's, again each day") {
    const auto settings = night_settings();
    auto world = world_of(settings, 1);
    const auto day = ticks_of(settings, settings.night.day_seconds);
    const auto whole = day + ticks_of(settings, settings.night.night_seconds);
    CHECK_FALSE(world.night());
    run_to(world, day - 1);
    CHECK_FALSE(world.night());
    run_to(world, day);
    CHECK(world.night());
    run_to(world, whole - 1);
    CHECK(world.night());
    run_to(world, whole);
    CHECK_FALSE(world.night());
    run_to(world, whole + day);
    CHECK(world.night());
    CHECK(world.tally().nights == 2);
    const auto clock = world.night_clock();
    REQUIRE(clock);
    CHECK(clock->night);
    CHECK(clock->count == 2);
    CHECK(clock->seconds_left == static_cast<int>(settings.night.night_seconds));
}

TEST_CASE("the clock counts the day and the seconds to nightfall from the start") {
    const auto settings = night_settings();
    const auto world = world_of(settings, 1);
    const auto clock = world.night_clock();
    REQUIRE(clock);
    CHECK_FALSE(clock->night);
    CHECK(clock->count == 1);
    CHECK(clock->seconds_left == static_cast<int>(settings.night.day_seconds));
}

TEST_CASE("the chronicle tells each nightfall whether a fire burned, and a line the night took") {
    const auto settings = night_settings();
    auto lit = world_of(settings, 1);
    run_to(lit, ticks_of(settings, settings.night.day_seconds));
    REQUIRE_FALSE(lit.chronicle().empty());
    CHECK(lit.chronicle().back().kind == evo::EventKind::night_lit);
    CHECK(lit.chronicle().back().tick == lit.ticks());
    // Seed 5's family is three at nightfall; unsheltered, a pack of three takes it before dawn.
    auto unsheltered = night_settings(false);
    unsheltered.night.pack = 3;
    auto taken = world_of(unsheltered, 5);
    run_to(taken, ticks_of(settings, settings.night.day_seconds + settings.night.night_seconds));
    const auto chronicle = taken.chronicle();
    const auto died = std::ranges::find(chronicle, evo::EventKind::died_in_night, &evo::Event::kind);
    REQUIRE(died != chronicle.end());
    CHECK(std::ranges::count(chronicle, evo::EventKind::died_in_night, &evo::Event::kind) == 1);
    CHECK(std::ranges::none_of(
        taken.creatures(), [](const evo::Creature &creature) { return creature.role == evo::Role::grazer; }));
}

TEST_CASE("a world without nights has no night and no hunters by night") {
    auto world = world_of(without_night(), 1);
    run_to(world, ticks_of(world.settings(), 260));
    CHECK_FALSE(world.night());
    CHECK_FALSE(world.night_clock());
    CHECK(hunters_in(world) == 0);
    CHECK(world.tally().nights == 0);
}

TEST_CASE("the night changes nothing in a world of one line before it falls") {
    for (const std::uint32_t seed : {1u, 2u, 3u}) {
        CAPTURE(seed);
        const auto settings = night_settings();
        auto with = world_of(settings, seed);
        auto without = world_of(without_night(), seed);
        const auto before = ticks_of(settings, settings.night.day_seconds) - 1;
        run_to(with, before);
        run_to(without, before);
        REQUIRE(with.creatures().size() == without.creatures().size());
        for (std::size_t index = 0; index < with.creatures().size(); ++index) {
            CHECK(with.creatures()[index].position == without.creatures()[index].position);
            CHECK(with.creatures()[index].energy == without.creatures()[index].energy);
        }
        CHECK(std::ranges::equal(with.food(), without.food()));
        CHECK(with.camps().size() == without.camps().size());
        CHECK(with.tally().fires_lit == without.tally().fires_lit);
    }
}

TEST_CASE("a pack walks in at nightfall at the world's edge and every hunter leaves at dawn") {
    const auto settings = night_settings();
    auto world = world_of(settings, 1);
    const auto day = ticks_of(settings, settings.night.day_seconds);
    run_to(world, day);
    const auto pack = hunters_in(world);
    REQUIRE(pack >= 1);
    REQUIRE(pack <= static_cast<std::size_t>(settings.night.pack_limit));
    CHECK(world.tally().night_hunters == pack);
    const auto bounds = world.bounds();
    for (const auto &creature : world.creatures()) {
        if (creature.role != evo::Role::hunter)
            continue;
        const float inside =
            std::min({creature.position.x - bounds.min.x, bounds.max.x - creature.position.x,
                      creature.position.y - bounds.min.y, bounds.max.y - creature.position.y});
        CHECK(inside <= settings.night.edge + 1e-4f);
    }
    std::size_t left = 0;
    const auto dawn = day + ticks_of(settings, settings.night.night_seconds);
    while (world.ticks() < dawn) {
        world.tick();
        left += static_cast<std::size_t>(
            std::ranges::count(world.deaths(), evo::Cause::left, &evo::Death::cause));
    }
    CHECK(hunters_in(world) == 0);
    CHECK(left == pack);
}

TEST_CASE("the pack is set, or drawn for each grazer, at least one and at most the limit") {
    auto fixed = night_settings();
    fixed.night.pack = 3;
    auto set = world_of(fixed, 1);
    run_to(set, ticks_of(fixed, fixed.night.day_seconds));
    CHECK(hunters_in(set) == 3);
    // Every grazer draws: with a share of one the pack is the family, up to the limit.
    auto all = night_settings();
    all.night.pack_share = 1;
    all.night.pack_limit = 64;
    auto drawn = world_of(all, 1);
    run_to(drawn, ticks_of(all, all.night.day_seconds));
    const auto family = drawn.creatures().size() - hunters_in(drawn);
    CHECK(hunters_in(drawn) == std::min<std::size_t>(family, 64));
    auto capped = all;
    capped.night.pack_limit = 2;
    auto few = world_of(capped, 1);
    run_to(few, ticks_of(capped, capped.night.day_seconds));
    CHECK(hunters_in(few) == 2);
    // The same seed draws the same pack.
    auto again = world_of(night_settings(), 4), other = world_of(night_settings(), 4);
    run_to(again, ticks_of(all, all.night.day_seconds));
    run_to(other, ticks_of(all, all.night.day_seconds));
    CHECK(hunters_in(again) == hunters_in(other));
}

TEST_CASE("a seed's nights alternate between moonlit and dark, and the day has no moon") {
    const auto settings = night_settings();
    const auto day = ticks_of(settings, settings.night.day_seconds);
    const auto whole = day + ticks_of(settings, settings.night.night_seconds);
    for (const std::uint32_t seed : {1u, 2u}) {
        CAPTURE(seed);
        auto world = world_of(settings, seed);
        CHECK_FALSE(world.night_clock()->moonlit);
        run_to(world, day);
        const bool first = world.night_clock()->moonlit;
        CHECK(first == (seed % 2 == 1));
        run_to(world, whole + day);
        CHECK(world.night_clock()->moonlit != first);
    }
}

TEST_CASE("a hunter of the night pays no energy and has no children") {
    const auto settings = night_settings();
    auto world = world_of(settings, 3);
    const auto day = ticks_of(settings, settings.night.day_seconds);
    run_to(world, day);
    const auto dawn = day + ticks_of(settings, settings.night.night_seconds);
    std::vector<float> least;
    for (const auto &creature : world.creatures())
        if (creature.role == evo::Role::hunter)
            least.push_back(creature.energy);
    while (world.ticks() + 1 < dawn) {
        world.tick();
        std::size_t at = 0;
        for (const auto &creature : world.creatures()) {
            if (creature.role != evo::Role::hunter)
                continue;
            REQUIRE(at < least.size());
            CHECK(creature.energy >= least[at]);
            CHECK(creature.children == 0);
            least[at++] = creature.energy;
        }
        CHECK(at == least.size());
    }
}

TEST_CASE("a fire's light keeps the night's hunters off, unless the night is unsheltered") {
    for (const bool shelter : {true, false}) {
        CAPTURE(shelter);
        const auto settings = night_settings(shelter);
        auto world = world_of(settings, 1);
        run_to(world, ticks_of(settings, settings.night.day_seconds));
        const auto burning =
            std::ranges::find_if(world.camps(), [](const evo::Camp &camp) { return camp.fire; });
        REQUIRE(burning != world.camps().end());
        CHECK(world.lit(burning->center));
        CHECK(world.sheltered(burning->center) == shelter);
    }
}

TEST_CASE("a night needs no hunters of the world's own and food in pieces") {
    auto settings = night_settings();
    CHECK_NOTHROW(evo::validate(settings));
    auto own = settings;
    own.hunters = 2;
    CHECK_THROWS_AS(evo::validate(own), std::invalid_argument);
    auto rescued = settings;
    rescued.hunter_rescue_below = 2;
    CHECK_THROWS_AS(evo::validate(rescued), std::invalid_argument);
    auto negative = settings;
    negative.night.pack = -1;
    CHECK_THROWS_AS(evo::validate(negative), std::invalid_argument);
    auto none = settings;
    none.night.pack_share = 0;
    CHECK_THROWS_AS(evo::validate(none), std::invalid_argument);
    auto unlimited = settings;
    unlimited.night.pack_limit = 0;
    CHECK_THROWS_AS(evo::validate(unlimited), std::invalid_argument);
    auto wide = settings;
    wide.night.edge = settings.half_extents.y;
    CHECK_THROWS_AS(evo::validate(wide), std::invalid_argument);
}

// Tests from the tester session (#1048): the clock's rounding, a world stored by night, and the
// hand's hunters in a world with nights.

TEST_CASE("the clock rounds the seconds left up and counts the second day and night as the second") {
    const auto settings = short_nights();
    auto world = world_of(settings, 1);
    const auto day = ticks_of(settings, 4), whole = ticks_of(settings, 6);
    const auto clock = [&] {
        const auto now = world.night_clock();
        REQUIRE(now);
        return *now;
    };
    run_to(world, 1);
    CHECK_FALSE(clock().night);
    CHECK(clock().seconds_left == 4);
    run_to(world, day - 1);
    CHECK_FALSE(clock().night);
    CHECK(clock().seconds_left == 1);
    run_to(world, day);
    CHECK(clock().night);
    CHECK(clock().count == 1);
    CHECK(clock().seconds_left == 2);
    run_to(world, day + 1);
    CHECK(clock().seconds_left == 2);
    run_to(world, whole - 1);
    CHECK(clock().night);
    CHECK(clock().seconds_left == 1);
    run_to(world, whole);
    CHECK_FALSE(clock().night);
    CHECK(clock().count == 2);
    CHECK(clock().seconds_left == 4);
    CHECK(world.tally().nights == 1);
    run_to(world, whole + day);
    CHECK(clock().night);
    CHECK(clock().count == 2);
    CHECK(world.tally().nights == 2);
}

TEST_CASE("a world stored by night keeps its pack and its clock, and goes on through dawn and nightfall") {
    const auto settings = short_nights();
    auto world = world_of(settings, 2);
    run_to(world, ticks_of(settings, 4.5f));
    REQUIRE(world.night());
    REQUIRE(hunters_in(world) >= 1);
    {
        std::istringstream in(evo::testing::stored(world));
        const auto back = evo::World::restored(in, settings);
        CHECK(back.night());
        CHECK(hunters_in(back) == hunters_in(world));
        CHECK(back.night_clock()->moonlit == world.night_clock()->moonlit);
    }
    // Through dawn, a day, the next nightfall and its pack: the same world, tick for tick.
    evo::testing::restore_and_compare(world, settings, 8, [](bool same) { REQUIRE(same); });
    CHECK(world.tally().nights == 2);
}

TEST_CASE("a hunter the hand releases by day in a world with nights pays energy as it moves") {
    // Only a hunter of the night pays nothing (NightSettings); the hand's pack lives or dies by
    // itself (World::release_hunters).
    const auto settings = night_settings();
    auto world = world_of(settings, 1);
    REQUIRE_FALSE(world.night());
    // In a corner, far from the family, so no catch feeds the pack in the second it is watched.
    const auto corner = world.bounds().min + kinetra::Vec2{4, 4};
    REQUIRE(world.release_hunters(corner, evo::stored_open_world_hunter()) >= 1);
    std::vector<float> start;
    for (const auto &creature : world.creatures())
        if (creature.role == evo::Role::hunter)
            start.push_back(creature.energy);
    run_to(world, world.ticks() + ticks_of(settings, 1));
    REQUIRE_FALSE(world.night());
    REQUIRE(world.tally().caught == 0);
    std::size_t at = 0;
    for (const auto &creature : world.creatures()) {
        if (creature.role != evo::Role::hunter)
            continue;
        REQUIRE(at < start.size());
        CHECK(creature.energy < start[at++]);
    }
    CHECK(at == start.size());
}

TEST_CASE(
    "a hunter the hand releases by night stays at dawn, and a world stored with both goes on the same") {
    const auto settings = short_nights();
    auto world = world_of(settings, 2);
    run_to(world, ticks_of(settings, 4.5f));
    REQUIRE(world.night());
    const auto hunter_ids = [&] {
        std::vector<std::uint32_t> ids;
        for (const auto &creature : world.creatures())
            if (creature.role == evo::Role::hunter)
                ids.push_back(creature.id);
        return ids;
    };
    const auto pack = hunter_ids();
    REQUIRE_FALSE(pack.empty());
    const auto corner = world.bounds().min + kinetra::Vec2{4, 4};
    REQUIRE(world.release_hunters(corner, evo::stored_open_world_hunter()) >= 1);
    std::vector<std::uint32_t> hand;
    for (const auto id : hunter_ids())
        if (std::ranges::find(pack, id) == pack.end())
            hand.push_back(id);
    REQUIRE_FALSE(hand.empty());
    // The line `hand` names the pack, so the restored world tells it from the hand's hunters
    // and goes on the same through dawn.
    evo::testing::restore_and_compare(world, settings, 2, [](bool same) { REQUIRE(same); });
    REQUIRE_FALSE(world.night());
    const auto out = hunter_ids();
    for (const auto id : pack)
        CHECK(std::ranges::find(out, id) == out.end());
    for (const auto id : hand)
        CHECK(std::ranges::find(out, id) != out.end());
}

TEST_CASE("a world full when night falls has an empty pack, and stored by night keeps the hand's hunters") {
    // Room for the family and the hand's hunters only, so no hunter of the night comes in.
    auto settings = short_nights();
    settings.population_limit = 4;
    auto world = world_of(settings, 1);
    run_to(world, 1);
    const auto corner = world.bounds().min + kinetra::Vec2{4, 4};
    REQUIRE(world.release_hunters(corner, evo::stored_open_world_hunter()) >= 1);
    REQUIRE(world.creatures().size() == 4);
    run_to(world, ticks_of(settings, 4.5f));
    REQUIRE(world.night());
    REQUIRE(world.tally().night_hunters == 0);
    const auto hunters = hunters_in(world);
    REQUIRE(hunters >= 1);
    // Restored, the hand's hunters are no pack: they pay energy and stay at dawn alike.
    evo::testing::restore_and_compare(world, settings, 2, [](bool same) { REQUIRE(same); });
    REQUIRE_FALSE(world.night());
    CHECK(hunters_in(world) == hunters);
}
