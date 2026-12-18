#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/ladder.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace {

/// A world of one line, as the launcher's ADA'S LINE founds it, on `seed`.
evo::World one_line(std::uint32_t seed) {
    return {evo::one_line_settings(), seed, evo::graduate_founders(evo::stored_schools())};
}

} // namespace

TEST_CASE("each rung has its name and its event, and no other craft is a rung") {
    CHECK(evo::rung_name(evo::Rung::child) == "CHILD");
    CHECK(evo::rung_name(evo::Rung::field) == "FIELD");
    using evo::Craft;
    using evo::EventKind;
    CHECK(evo::rung_of({0, EventKind::camp_founded}) == evo::Rung::camp);
    CHECK(evo::rung_of({0, EventKind::fire_lit}) == evo::Rung::fire);
    CHECK(evo::rung_of({0, EventKind::built, 0, Craft::building}) == evo::Rung::hut);
    CHECK(evo::rung_of({0, EventKind::built, 0, Craft::farming}) == evo::Rung::field);
    // A cart, a kiln, an engine or a mine is never HUT (#1007).
    for (const auto craft : {Craft::wheel, Craft::smelting, Craft::engine, Craft::mining, Craft::fire})
        CHECK_FALSE(evo::rung_of({0, EventKind::built, 0, craft}));
    for (const auto kind : {EventKind::craft_found, EventKind::fire_out, EventKind::camp_left})
        CHECK_FALSE(evo::rung_of({0, kind, 0, Craft::building}));
}

TEST_CASE("each built craft is told by its own words, a cart as a cart") {
    CHECK(evo::built_words(evo::Craft::building).thing == "hut");
    CHECK(evo::built_words(evo::Craft::wheel).thing == "cart");
    CHECK(evo::built_words(evo::Craft::engine).article == "an");
    for (const auto craft : evo::ladder)
        if (craft != evo::Craft::building)
            CHECK(evo::built_words(craft).thing != "hut");
}

TEST_CASE("a line's ladder marks each rung at the tick of its first sign, as pace.py reads it") {
    auto world = one_line(1);
    evo::Ladder ladder;
    CHECK(ladder.next() == evo::Rung::child);
    // Kept apart from the ladder: the first birth's tick, and each rung's first event.
    std::optional<std::uint64_t> first_birth;
    std::array<std::optional<std::uint64_t>, evo::rung_count> first{};
    const auto ticks = static_cast<std::uint64_t>(120 / world.settings().tick_seconds);
    while (world.ticks() < ticks) {
        world.tick();
        ladder.observe(world);
        if (!first_birth && world.tally().births > 0)
            first_birth = world.ticks();
    }
    for (const auto &event : world.chronicle())
        if (const auto rung = evo::rung_of(event); rung && !first[static_cast<std::size_t>(*rung)])
            first[static_cast<std::size_t>(*rung)] = event.tick;
    first[static_cast<std::size_t>(evo::Rung::child)] = first_birth;
    // Seed 1 reaches CHILD, CAMP and FIRE within two minutes (findings.md, the sparse meadow).
    for (const auto rung : {evo::Rung::child, evo::Rung::camp, evo::Rung::fire})
        CHECK(ladder.reached(rung).has_value());
    std::uint32_t generation = 0;
    for (const auto rung : evo::rungs) {
        const auto &reached = ladder.reached(rung);
        CHECK(reached.has_value() == first[static_cast<std::size_t>(rung)].has_value());
        if (!reached)
            continue;
        CHECK(reached->tick == *first[static_cast<std::size_t>(rung)]);
        // The first child is generation 1; the front never goes back.
        if (rung == evo::Rung::child)
            CHECK(reached->generation == 1);
        CHECK(reached->generation >= generation);
        generation = reached->generation;
    }
    if (ladder.next())
        CHECK_FALSE(ladder.reached(*ladder.next()));
}

TEST_CASE("a ladder keeps a rung once reached, and starts over with a world that starts over") {
    auto world = one_line(2);
    const auto began = world;
    evo::Ladder ladder;
    while (!ladder.reached(evo::Rung::child)) {
        world.tick();
        ladder.observe(world);
    }
    const auto child = *ladder.reached(evo::Rung::child);
    for (int tick = 0; tick < 60; ++tick) {
        world.tick();
        ladder.observe(world);
    }
    CHECK(ladder.reached(evo::Rung::child) == child);
    world = began;
    world.tick();
    ladder.observe(world);
    CHECK_FALSE(ladder.reached(evo::Rung::child));
    CHECK(ladder.next() == evo::Rung::child);
}

TEST_CASE("a settling meadow of one founder without rescue or hunters is ADA'S LINE") {
    auto settings = evo::one_line_settings();
    CHECK(evo::configuration_of(settings) == evo::Configuration::one_line);
    CHECK(evo::configuration_label(evo::Configuration::one_line) == "ADA'S LINE");
    CHECK(settings.founders == 1);
    CHECK(settings.rescue_below == 0);
    CHECK(settings.food_at_start == evo::one_line_food_at_start);
    auto rescued = settings;
    rescued.rescue_below = 6;
    CHECK(evo::configuration_of(rescued) == evo::Configuration::settlers);
    auto two = settings;
    two.founders = 2;
    CHECK(evo::configuration_of(two) == evo::Configuration::settlers);
    auto hunted = settings;
    hunted.hunters = 2;
    CHECK(evo::configuration_of(hunted) == evo::Configuration::meadow_with_camps);
    auto unsettled = settings;
    unsettled.settling = false;
    CHECK(evo::configuration_of(unsettled) == evo::Configuration::meadow);
}
