#include "evo/world.h"

#include "kinetra_lab/testing/test_support.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::chaser;
using evo::testing::run;

constexpr std::size_t wood = 0, stone = 1;
constexpr std::uint8_t fire = static_cast<std::uint8_t>(evo::Craft::fire),
                       building = static_cast<std::uint8_t>(evo::Craft::building),
                       farming = static_cast<std::uint8_t>(evo::Craft::farming),
                       wheel = static_cast<std::uint8_t>(evo::Craft::wheel),
                       smelting = static_cast<std::uint8_t>(evo::Craft::smelting),
                       engine = static_cast<std::uint8_t>(evo::Craft::engine);

/// A bare meadow that settles, where moving and resting cost nothing, nobody dies of age and
/// a creature sees across the whole meadow: a chaser stays fed, finds every piece that lies
/// loose, and works on. One camp fits it, since two would lie nearer than
/// WorldSettings::camp_spacing.
evo::WorldSettings settlers(int grazers) {
    auto settings = bare(grazers, 0);
    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    settings.crafts = 1;
    return settings;
}

/// The crafts of a village: the ladder up to the wheel.
constexpr int village_crafts = 4;
constexpr int industry_crafts = 6;

/// settlers() with the crafts of a village, and a fire that takes no more wood once it is
/// lit: what a camp is given, it holds or builds with.
evo::WorldSettings villagers(int grazers) {
    auto settings = settlers(grazers);
    settings.crafts = village_crafts;
    settings.fire_wood_seconds = 1e6f;
    return settings;
}

/// villagers() with smelting and the engine.
evo::WorldSettings industrials(int grazers) {
    auto settings = villagers(grazers);
    settings.crafts = industry_crafts;
    return settings;
}

/// A grazer founder of `tribe` whose line knows `know_how` from the start.
evo::Founder knowing(const evo::Brain &brain, std::uint8_t tribe, std::uint8_t know_how) {
    return {brain, tribe, evo::Role::grazer, evo::Handicap::none, know_how};
}

/// How many events of `kind` for `craft` the chronicle of `world` holds.
std::size_t chronicled(const evo::World &world, evo::EventKind kind, evo::Craft craft) {
    return static_cast<std::size_t>(std::ranges::count_if(world.chronicle(), [&](const evo::Event &event) {
        return event.kind == kind && event.craft == craft;
    }));
}

/// A chaser that brakes: a third hidden unit feels its speed and pushes back, weaker than
/// the pull of an attractor, so it comes to rest where nothing draws it.
evo::Brain resting_chaser() {
    auto genome = chaser().genome();
    constexpr std::size_t inputs = evo::senses::count + 1, outputs = inputs * evo::hidden_count;
    genome[2 * inputs + evo::senses::speed] = 4;
    genome[outputs + 2] = -2;
    return {evo::BrainKind::reflex, genome};
}

int held(const evo::Creature &creature) {
    return creature.carried[wood] + creature.carried[stone];
}

std::size_t loose(const evo::World &world, evo::Material kind) {
    return static_cast<std::size_t>(std::ranges::count_if(
        world.materials(), [kind](const evo::Loose &piece) { return piece.kind == kind; }));
}

double seconds_of(const evo::World &world, const evo::Event &event) {
    return static_cast<double>(event.tick) * static_cast<double>(world.settings().tick_seconds);
}

/// Runs `world` until `done` holds, for `seconds` at most; whether it came to hold.
template <typename Done> bool run_until(evo::World &world, double seconds, Done done) {
    const double end = world.seconds() + seconds;
    while (!done() && world.seconds() < end)
        world.tick();
    return done();
}

std::uint64_t fingerprint(const evo::World &world) {
    kinetra_lab::testing::Fingerprint hash;
    for (const auto &creature : world.creatures()) {
        hash.add(creature.position);
        hash.add(creature.energy);
        hash.add(std::uint64_t{creature.know_how});
        hash.add(static_cast<std::uint64_t>(held(creature)));
    }
    for (const auto &piece : world.materials()) {
        hash.add(piece.position);
        hash.add(static_cast<std::uint64_t>(piece.kind));
    }
    for (const auto &camp : world.camps()) {
        hash.add(camp.center);
        hash.add(static_cast<std::uint64_t>(camp.stock[wood]));
        hash.add(static_cast<std::uint64_t>(camp.stock[stone]));
        hash.add(std::uint64_t{camp.fire});
    }
    hash.add(world.tally().delivered);
    hash.add(world.tally().tries);
    hash.add(world.tally().found);
    return hash.value();
}

/// fingerprint() and what the crafts after fire add to a world.
std::uint64_t village_fingerprint(const evo::World &world) {
    kinetra_lab::testing::Fingerprint hash;
    hash.add(fingerprint(world));
    for (const auto &creature : world.creatures())
        hash.add(std::uint64_t{creature.cart});
    for (const auto piece : world.food())
        hash.add(piece);
    for (const auto &camp : world.camps()) {
        hash.add(std::uint64_t{camp.shows});
        for (std::size_t hut = 0; hut < camp.hut_count; ++hut)
            hash.add(camp.huts[hut]);
        hash.add(static_cast<std::uint64_t>(camp.field ? camp.field->seeds + 1 : 0));
        hash.add(static_cast<std::uint64_t>(camp.carts));
    }
    for (const auto count : {world.tally().huts, world.tally().fields, world.tally().carts,
                             world.tally().sown, world.tally().ripened})
        hash.add(count);
    return hash.value();
}

/// village_fingerprint() and how much each creature works.
/// village_fingerprint() and what smelting and the engine add to a world.
std::uint64_t industry_fingerprint(const evo::World &world) {
    kinetra_lab::testing::Fingerprint hash;
    hash.add(village_fingerprint(world));
    for (const auto &camp : world.camps()) {
        hash.add(static_cast<std::uint64_t>(camp.metal));
        hash.add(std::uint64_t{camp.engine});
        hash.add(std::uint64_t{camp.kiln.has_value()});
        if (camp.kiln)
            hash.add(camp.kiln->center);
    }
    for (const auto count : {world.tally().kilns, world.tally().smelted, world.tally().engines,
                             world.tally().engine_sown, world.tally().smothered})
        hash.add(count);
    return hash.value();
}

std::uint64_t drifting_fingerprint(const evo::World &world) {
    kinetra_lab::testing::Fingerprint hash;
    hash.add(village_fingerprint(world));
    for (const auto &creature : world.creatures())
        hash.add(creature.temperament.diligence);
    return hash.value();
}
} // namespace

TEST_CASE("wood and stone appear in turn up to their limit, and only in a settling world") {
    auto settings = bare(0, 0);
    settings.settling = true;
    // A tenth of a piece per tick: counted between two pieces, where rounding cannot tip it.
    settings.material_per_second = 6;
    settings.material_limit = 5;
    evo::World world(settings, 3, {});
    CHECK(world.materials().empty());
    run(world, 35);
    REQUIRE(world.materials().size() == 3);
    CHECK(world.materials()[0].kind == evo::Material::wood);
    CHECK(world.materials()[1].kind == evo::Material::wood);
    CHECK(world.materials()[2].kind == evo::Material::stone);

    // Sixty turns: forty for wood and twenty for stone, of which five of each find room.
    run(world, 570);
    CHECK(loose(world, evo::Material::wood) == 5);
    CHECK(loose(world, evo::Material::stone) == 5);
    const auto half = settings.half_extents;
    for (const auto &piece : world.materials()) {
        CHECK(std::abs(piece.position.x) <= half.x - settings.creature_radius);
        CHECK(std::abs(piece.position.y) <= half.y - settings.creature_radius);
    }
    CHECK(world.camps().empty());
    CHECK(world.chronicle().empty());

    settings.settling = false;
    evo::World meadow(settings, 3, {});
    run(meadow, 605);
    CHECK(meadow.materials().empty());
}

TEST_CASE("a fed grazer gathers two pieces, founds a camp where one fits and delivers there") {
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        auto settings = settlers(1);
        // No pile ever holds what a fire takes, so nothing is tried and nothing is used.
        settings.fire_wood = 1000;
        const std::vector<evo::Founder> founders{{chaser(), 2}};
        evo::World world(settings, seed, founders);
        const auto &creature = world.creatures()[0];
        REQUIRE(run_until(world, 60, [&] { return !world.camps().empty(); }));
        REQUIRE(world.camps().size() == 1);
        const auto &camp = world.camps()[0];
        CHECK(camp.tribe == 2);
        // The light of its fire stays inside the walls, and it stands where its founder stood.
        CHECK(std::abs(camp.center.x) <= settings.half_extents.x - settings.fire_glow);
        CHECK(std::abs(camp.center.y) <= settings.half_extents.y - settings.fire_glow);
        CHECK(kinetra::distance(camp.center, creature.position) < 0.2f);
        // Its founder laid down the two pieces it came with, at the same decision.
        CHECK(camp.stock[wood] + camp.stock[stone] == evo::carry_limit);
        CHECK(held(creature) == 0);
        CHECK(world.tally().gathered == 2);
        CHECK(world.tally().delivered == 2);
        REQUIRE(world.chronicle().size() == 1);
        CHECK(world.chronicle()[0].kind == evo::EventKind::camp_founded);
        CHECK(world.chronicle()[0].tribe == 2);
        CHECK(world.chronicle()[0].tick == world.ticks() - 1);

        // It carries on until the camp wants no more: a full pile of wood, and the stones of
        // a hearth. Then nothing draws it.
        const auto full = [&] {
            return camp.stock[wood] >= settings.pile_limit && camp.stock[stone] >= settings.hearth_stones;
        };
        REQUIRE(run_until(world, 240, full));
        CHECK(held(creature) <= evo::carry_limit);
        run(world, 60);
        CHECK(camp.stock[wood] <= settings.pile_limit + 1);
        CHECK(camp.stock[stone] <= settings.hearth_stones + 1);
        CHECK(world.tally().delivered == static_cast<std::uint64_t>(camp.stock[wood] + camp.stock[stone]));
        CHECK(world.tally().tries == 0);
        CHECK_FALSE(world.attractor_of(creature));
        CHECK(world.camps().size() == 1);
    }
}

TEST_CASE("a try at fire uses the wood of a lighting, and catches with its chance") {
    const std::vector<evo::Founder> founders{{chaser(), 0}};
    auto settings = settlers(3);
    settings.discovery_chance = 0;
    evo::World never(settings, 5, founders);
    REQUIRE(run_until(never, 240, [&] { return never.tally().tries >= 10; }));
    REQUIRE(never.camps().size() == 1);
    const auto &dark = never.camps()[0];
    CHECK(never.tally().found == 0);
    CHECK(never.tally().fires_lit == 0);
    CHECK_FALSE(dark.hearth);
    CHECK_FALSE(dark.fire);
    CHECK_FALSE(never.lit(dark.center));
    CHECK(evo::census(never).knowing[0] == 0);
    // Every try cost the pile the wood of a lighting, and nothing else left it.
    CHECK(never.tally().delivered ==
          static_cast<std::uint64_t>(dark.stock[wood] + dark.stock[stone]) +
              never.tally().tries * static_cast<std::uint64_t>(settings.fire_wood));

    settings.discovery_chance = 1;
    evo::World always(settings, 5, founders);
    REQUIRE(run_until(always, 240, [&] { return always.tally().fires_lit > 0; }));
    REQUIRE(always.camps().size() == 1);
    const auto &camp = always.camps()[0];
    CHECK(always.tally().tries == 1);
    CHECK(always.tally().found == 1);
    CHECK(camp.hearth);
    CHECK(camp.fire);
    // It has burned for the tick it was lit in.
    CHECK(camp.burn_left ==
          doctest::Approx(static_cast<float>(settings.fire_wood) * settings.fire_wood_seconds -
                          settings.tick_seconds));
    // The try that caught is the lighting: the hearth took its stones and the fire its wood.
    CHECK(always.tally().delivered ==
          static_cast<std::uint64_t>(camp.stock[wood] + camp.stock[stone] + settings.hearth_stones +
                                     settings.fire_wood));
    CHECK(always.lit(camp.center));
    CHECK(always.lit(camp.center + kinetra::Vec2{settings.fire_glow * 0.99f, 0}));
    CHECK_FALSE(always.lit(camp.center + kinetra::Vec2{settings.fire_glow * 1.01f, 0}));
    CHECK(evo::census(always).knowing[0] >= 1);
    CHECK(evo::census(always).fires == 1);
    CHECK(evo::census(always).camps == 1);
    REQUIRE(always.chronicle().size() == 3);
    CHECK(always.chronicle()[0].kind == evo::EventKind::camp_founded);
    CHECK(always.chronicle()[1].kind == evo::EventKind::craft_found);
    CHECK(always.chronicle()[2].kind == evo::EventKind::fire_lit);
    CHECK(always.chronicle()[1].tick == always.chronicle()[2].tick);
}

TEST_CASE("a fire burns its pile down and goes out, and a camp is left with its tribe") {
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        auto settings = settlers(3);
        settings.fire_wood_seconds = 3;
        // After 36 seconds a grazer is too hungry to work, and after 100 it has starved; the
        // fire does not warm here, so that holds in its light as well.
        settings.rest_cost = 0.02f;
        settings.fire_rest_share = 1;
        const std::vector<evo::Founder> founders{{chaser(), 0, evo::Role::grazer, evo::Handicap::none, fire}};
        evo::World world(settings, seed, founders);
        REQUIRE(run_until(world, 40, [&] { return world.seconds() >= 36.5; }));
        REQUIRE(world.camps().size() == 1);
        const auto &camp = world.camps()[0];
        REQUIRE(camp.fire);
        REQUIRE(camp.hearth);
        for (const auto &creature : world.creatures())
            CHECK_FALSE(world.attractor_of(creature));
        const auto delivered = world.tally().delivered;
        // What is left of the piece that burns, and three seconds for each piece in the pile.
        const double out_at = world.seconds() + static_cast<double>(camp.burn_left) +
                              static_cast<double>(settings.fire_wood_seconds) * camp.stock[wood];
        REQUIRE(out_at < 95);

        REQUIRE(run_until(world, 60, [&] { return !camp.fire; }));
        CHECK(world.seconds() == doctest::Approx(out_at).epsilon(0.01));
        CHECK(camp.stock[wood] == 0);
        CHECK(camp.hearth);
        CHECK_FALSE(world.lit(camp.center));
        CHECK(world.tally().delivered == delivered);
        CHECK(world.chronicle().back().kind == evo::EventKind::fire_out);
        CHECK(seconds_of(world, world.chronicle().back()) == doctest::Approx(out_at).epsilon(0.01));
        CHECK(evo::census(world).fires == 0);

        REQUIRE(run_until(world, 70, [&] { return world.camps().empty(); }));
        CHECK(world.creatures().empty());
        CHECK(world.chronicle().back().kind == evo::EventKind::camp_left);
        CHECK(world.chronicle().back().tribe == 0);
    }
}

TEST_CASE("in the light of a fire a grazer is safe from a hunter and rests at a share of the cost") {
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        // One grazer; a hunter, an exact copy of its founder, walks in after two minutes and
        // smells across the whole meadow.
        auto settings = settlers(1);
        settings.rest_cost = 0.004f;
        settings.smell_ranges = 6;
        settings.pile_limit = settings.fire_wood;
        settings.fire_wood_seconds = 1e6f;
        settings.hunter_rescue_below = 1;
        settings.rescue_seconds = 120;
        settings.mutation_chance = 0;
        const std::vector<evo::Founder> knowing{
            {resting_chaser(), 0, evo::Role::grazer, evo::Handicap::none, fire},
            {chaser(), 1, evo::Role::hunter}};
        evo::World world(settings, seed, knowing);
        run(world, 60 * 119);
        REQUIRE(world.creatures().size() == 1);
        REQUIRE(world.camps().size() == 1);
        const auto &camp = world.camps()[0];
        REQUIRE(camp.fire);
        // The pile is full and the fire takes nothing from it, so the grazer rests in its camp.
        REQUIRE(kinetra::distance(world.creatures()[0].position, camp.center) < settings.camp_radius);
        REQUIRE_FALSE(world.attractor_of(world.creatures()[0]));

        REQUIRE(run_until(world, 2, [&] { return world.creatures().size() == 2; }));
        const auto &grazer = world.creatures()[0], &hunter = world.creatures()[1];
        REQUIRE(hunter.role == evo::Role::hunter);
        const float grazer_energy = grazer.energy, hunter_energy = hunter.energy;
        const bool hunter_lit = world.lit(hunter.position);
        constexpr int ticks = 600;
        for (int tick = 0; tick < ticks; ++tick) {
            REQUIRE(world.lit(grazer.position));
            CHECK_FALSE(world.attractor_of(hunter));
            // With the hunter in sight, the grazer keeps to the middle of its camp.
            CHECK(world.attractor_of(grazer) == camp.center);
            world.tick();
        }
        CHECK(world.tally().caught == 0);
        REQUIRE(world.creatures().size() == 2);
        // Nothing drew the hunter, so it stood where it walked in, in the light or out of it.
        const float rested = settings.rest_cost * settings.tick_seconds * ticks;
        CHECK(grazer_energy - grazer.energy ==
              doctest::Approx(rested * settings.fire_rest_share).epsilon(0.01));
        CHECK(hunter_energy - hunter.energy ==
              doctest::Approx(rested * (hunter_lit ? settings.fire_rest_share : 1)).epsilon(0.01));

        // Without fire the same hunter catches the same grazer.
        settings.discovery_chance = 0;
        const std::vector<evo::Founder> unknowing{{resting_chaser(), 0}, {chaser(), 1, evo::Role::hunter}};
        evo::World dark(settings, seed, unknowing);
        run(dark, 60 * 119);
        REQUIRE(dark.creatures().size() == 1);
        CHECK(run_until(dark, 120, [&] { return dark.tally().caught == 1; }));
    }
}

TEST_CASE("a grazer that knows fire heads for the fire of its camp while a hunter is in sight") {
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        // The fire burns a piece a second, so the camp always wants wood. A hunter that
        // stands still walks in after a minute; in this meadow everything is in sight.
        auto settings = settlers(1);
        settings.fire_wood_seconds = 1;
        settings.hunter_rescue_below = 1;
        settings.rescue_seconds = 60;
        settings.mutation_chance = 0;
        const std::vector<evo::Founder> founders{{chaser(), 0, evo::Role::grazer, evo::Handicap::none, fire},
                                                 {evo::Brain{}, 1, evo::Role::hunter}};
        evo::World world(settings, seed, founders);
        run(world, 60 * 30);
        REQUIRE(world.camps().size() == 1);
        const auto &camp = world.camps()[0];
        // Alone, it goes out for wood whenever it has laid down what it carried.
        int fetching = 0;
        for (int tick = 0; tick < 60 * 29; ++tick) {
            const auto target = world.attractor_of(world.creatures()[0]);
            fetching += target && *target != camp.center;
            world.tick();
        }
        CHECK(fetching > 0);
        REQUIRE(run_until(world, 2, [&] { return world.creatures().size() == 2; }));
        // Now it does so only while no fire burns, or from farther off than camps lie apart.
        const auto &grazer = world.creatures()[0];
        int fled = 0;
        for (int tick = 0; tick < 60 * 60; ++tick) {
            if (camp.fire && kinetra::distance(grazer.position, camp.center) < settings.camp_spacing) {
                REQUIRE(world.attractor_of(grazer) == camp.center);
                ++fled;
            }
            world.tick();
        }
        CHECK(fled > 0);
    }
}

TEST_CASE("a grazer by a burning fire is safe from the hand's pack, which catches it in the dark (#694)") {
    for (unsigned seed = 1; seed <= 3; ++seed) {
        CAPTURE(seed);
        // One grazer that rests in its lit camp, as above; no hunter founder, so only the hand
        // brings hunters, and they smell across the whole meadow.
        auto settings = settlers(1);
        settings.rest_cost = 0.004f;
        settings.smell_ranges = 6;
        settings.pile_limit = settings.fire_wood;
        settings.fire_wood_seconds = 1e6f;
        settings.mutation_chance = 0;
        const evo::Founder pack{chaser(), 1, evo::Role::hunter};
        const std::vector<evo::Founder> knowing_fire{
            {resting_chaser(), 0, evo::Role::grazer, evo::Handicap::none, fire}};
        evo::World world(settings, seed, knowing_fire);
        run(world, 60 * 119);
        REQUIRE(world.creatures().size() == 1);
        REQUIRE(world.camps().size() == 1);
        REQUIRE(world.camps()[0].fire);
        const auto camp = world.camps()[0].center;
        // The pack lands beside the camp, out of its light.
        const kinetra::Vec2 beside = camp + kinetra::Vec2{settings.camp_radius + 2 * settings.hand_radius, 0};
        REQUIRE(world.release_hunters(beside, pack) == settings.hand_hunters);
        for (int tick = 0; tick < 600; ++tick) {
            REQUIRE(world.lit(world.creatures()[0].position));
            world.tick();
        }
        CHECK(world.tally().caught == 0);

        // Without fire the same pack catches the same grazer.
        settings.discovery_chance = 0;
        const std::vector<evo::Founder> unknowing{{resting_chaser(), 0}};
        evo::World dark(settings, seed, unknowing);
        run(dark, 60 * 119);
        REQUIRE(dark.creatures().size() == 1);
        REQUIRE(dark.release_hunters(
                    dark.creatures()[0].position + kinetra::Vec2{2 * settings.hand_radius, 0}, pack) > 0);
        CHECK(run_until(dark, 120, [&] { return dark.tally().caught == 1; }));
    }
}

TEST_CASE("a grazer learns fire in the light of a fire of its tribe, and no other tribe does") {
    // Tribe 0 holds a line that knows fire and one that does not; tribe 1 stands still.
    int strangers_in_light = 0;
    for (unsigned seed = 1; seed <= 8; ++seed) {
        CAPTURE(seed);
        auto settings = settlers(8);
        settings.half_extents = {9, 9};
        settings.discovery_chance = 0;
        const std::vector<evo::Founder> founders{{chaser(), 0, evo::Role::grazer, evo::Handicap::none, fire},
                                                 {chaser(), 0},
                                                 {evo::Brain{}, 1},
                                                 {evo::Brain{}, 1}};
        evo::World world(settings, seed, founders);
        CHECK(evo::census(world).knowing[0] == 2);
        const auto all_know = [&] { return evo::census(world).knowing[0] == 4; };
        REQUIRE(run_until(world, 240, all_know));
        REQUIRE(world.camps().size() == 1);
        REQUIRE(world.camps()[0].tribe == 0);
        REQUIRE(world.camps()[0].fire);
        CHECK(world.tally().found == 0);
        run(world, 600);
        for (const auto &creature : world.creatures()) {
            CHECK((creature.know_how == fire) == (creature.tribe == 0));
            strangers_in_light += creature.tribe == 1 && world.lit(creature.position);
        }
    }
    // The check on tribe 1 means something: some of it stood in that light.
    CHECK(strangers_in_light > 0);
}

TEST_CASE("a child is taught what its parent knows") {
    auto settings = bare(6, 0);
    settings.food_per_second = 10;
    settings.food_at_start = 60;
    const std::vector<evo::Founder> founders{{chaser(), 0, evo::Role::grazer, evo::Handicap::none, fire}};
    evo::World world(settings, 9, founders);
    REQUIRE(run_until(world, 120, [&] { return world.tally().births >= 20; }));
    CHECK(std::ranges::all_of(world.creatures(), [](const evo::Creature &c) { return c.know_how == fire; }));
    CHECK(evo::census(world).knowing[0] == world.creatures().size());

    const std::vector<evo::Founder> unknowing{{chaser(), 0}};
    evo::World plain(settings, 9, unknowing);
    REQUIRE(run_until(plain, 120, [&] { return plain.tally().births >= 20; }));
    CHECK(evo::census(plain).knowing[0] == 0);
}

TEST_CASE("a creature that dies leaves the pieces it carried where it died") {
    auto settings = settlers(4);
    settings.material_per_second = 1;
    // No camp fits a meadow this small with a light this wide, so pieces are only carried.
    settings.fire_glow = 50;
    settings.camp_spacing = 100;
    settings.lifespan = 8;
    const std::vector<evo::Founder> founders{{chaser(), 0}};
    evo::World world(settings, 8, founders);
    // Ten and a half seconds: ten pieces had their turn, and every creature died of age.
    run(world, 630);
    REQUIRE(world.creatures().empty());
    REQUIRE(world.tally().gathered > 0);
    CHECK(world.camps().empty());
    CHECK(world.tally().delivered == 0);
    CHECK(world.materials().size() == 10);
    CHECK(loose(world, evo::Material::stone) == 3);
}

TEST_CASE("by its fire a camp raises huts on sites of their own, from the wood beyond half a pile") {
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        auto settings = villagers(3);
        settings.crafts = 2;
        const std::vector<evo::Founder> founders{knowing(chaser(), 0, fire | building)};
        evo::World world(settings, seed, founders);
        REQUIRE(run_until(world, 60, [&] { return !world.camps().empty(); }));
        const auto &camp = world.camps()[0];
        std::size_t huts = 0;
        const double end = world.seconds() + 240;
        while (camp.hut_count < evo::hut_limit && world.seconds() < end) {
            world.tick();
            if (camp.hut_count > huts) {
                CHECK(camp.fire);
                CHECK(camp.stock[wood] >= settings.pile_limit / 2);
                huts = camp.hut_count;
            }
        }
        REQUIRE(camp.hut_count == evo::hut_limit);
        REQUIRE(world.camps().size() == 1);
        for (std::size_t hut = 0; hut < camp.hut_count; ++hut) {
            CHECK(kinetra::distance(camp.huts[hut], camp.center) ==
                  doctest::Approx(settings.site_distance).epsilon(0.001));
            CHECK(world.sheltered(camp.huts[hut] + kinetra::Vec2{0, settings.hut_shelter * 0.99f}));
            for (std::size_t other = 0; other < hut; ++other)
                CHECK(kinetra::distance(camp.huts[hut], camp.huts[other]) > settings.site_distance * 0.99f);
        }
        CHECK(camp.shows == building);
        CHECK(world.tally().huts == evo::hut_limit);
        CHECK(world.tally().tries == 0);
        CHECK(evo::census(world).huts == evo::hut_limit);
        CHECK(chronicled(world, evo::EventKind::built, evo::Craft::building) == evo::hut_limit);
        // The hearth, the lighting and the huts took their material, and nothing else did.
        const auto used = settings.hearth_stones + settings.fire_wood +
                          static_cast<int>(evo::hut_limit) * (settings.hut_wood + settings.hut_stone);
        CHECK(world.tally().delivered ==
              static_cast<std::uint64_t>(camp.stock[wood] + camp.stock[stone] + used));
        // A camp with all its huts wants no more stone.
        run(world, 60 * 30);
        CHECK(camp.stock[stone] <= settings.hut_stone + evo::carry_limit);
        CHECK(camp.hut_count == evo::hut_limit);

        // Without a fire nothing is raised, by a line that knows building but not fire.
        settings.discovery_chance = 0;
        const std::vector<evo::Founder> dark{knowing(chaser(), 0, building)};
        evo::World unlit(settings, seed, dark);
        REQUIRE(run_until(unlit, 120, [&] { return unlit.tally().tries >= 5; }));
        CHECK(unlit.tally().huts == 0);
        CHECK(unlit.camps()[0].hut_count == 0);

        // With fire as the only craft, a line that knows building raises nothing either.
        settings = villagers(3);
        settings.crafts = 1;
        evo::World plain(settings, seed, founders);
        run(plain, 60 * 60);
        REQUIRE(plain.camps().size() == 1);
        CHECK(plain.camps()[0].fire);
        CHECK(plain.tally().huts == 0);
        CHECK(plain.camps()[0].stock[stone] <= evo::carry_limit);
    }
}

TEST_CASE("a try at the craft after the last it knows uses its material, and catches with its chance") {
    const std::vector<evo::Founder> founders{knowing(chaser(), 0, fire)};
    auto settings = villagers(3);
    settings.craft_chance = 0;
    // No births, so the food of a field feeds the three and no child muddles the count.
    settings.population_limit = 3;
    evo::World never(settings, 5, founders);
    REQUIRE(run_until(never, 240, [&] { return never.tally().tries >= 6; }));
    REQUIRE(never.camps().size() == 1);
    const auto &bare_camp = never.camps()[0];
    CHECK(never.tally().found == 0);
    CHECK(bare_camp.hut_count == 0);
    CHECK_FALSE(bare_camp.field);
    CHECK(bare_camp.carts == 0);
    CHECK(bare_camp.shows == 0);
    CHECK(evo::census(never).knowing[1] == 0);
    // Every try was at building, the craft after fire, and cost what a hut takes.
    const auto lighting = settings.hearth_stones + settings.fire_wood;
    CHECK(never.tally().delivered ==
          static_cast<std::uint64_t>(bare_camp.stock[wood] + bare_camp.stock[stone] + lighting) +
              never.tally().tries * static_cast<std::uint64_t>(settings.hut_wood + settings.hut_stone));

    // Where every try catches, three tries climb the ladder: each craft is found once, and
    // the others of the tribe learn it in the light of the camp before they deliver.
    settings.craft_chance = 1;
    evo::World always(settings, 5, founders);
    REQUIRE(run_until(always, 240, [&] { return always.tally().carts > 0; }));
    CHECK(always.tally().tries == 3);
    CHECK(always.tally().found == 3);
    const auto &camp = always.camps()[0];
    CHECK(camp.hut_count == evo::hut_limit);
    CHECK(camp.field);
    CHECK(camp.shows == (building | farming | wheel));
    std::vector<evo::Craft> found;
    for (const auto &event : always.chronicle())
        if (event.kind == evo::EventKind::craft_found)
            found.push_back(event.craft);
    CHECK(found == std::vector{evo::Craft::building, evo::Craft::farming, evo::Craft::wheel});
    // The try that found building raised the first hut, and the one for farming laid the field.
    for (std::size_t index = 0; index + 1 < always.chronicle().size(); ++index) {
        const auto &event = always.chronicle()[index], &next = always.chronicle()[index + 1];
        if (event.kind != evo::EventKind::craft_found || event.craft == evo::Craft::wheel)
            continue;
        CHECK(next.kind == evo::EventKind::built);
        CHECK(next.craft == event.craft);
        CHECK(next.tick == event.tick);
    }
    const auto delivered = always.tally().delivered;
    run(always, 60 * 20);
    CHECK(always.tally().delivered > delivered);
    CHECK(always.tally().tries == 3);
    CHECK(always.tally().found == 3);
}

TEST_CASE("with a hunter in sight and no fire, a grazer that knows building goes to a hut, where no hunter "
          "smells it") {
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        // A small pile and cheap huts, so the huts stand before the hunter walks in after a
        // minute. It stands still and smells across the meadow. The grazer then keeps to its
        // fire and fetches nothing, so the fire burns down within half a minute.
        auto settings = villagers(1);
        settings.crafts = 2;
        settings.pile_limit = 4;
        settings.hut_wood = settings.field_wood = settings.cart_wood = 1;
        settings.hut_stone = 0;
        // As wide as the light allows: a chaser that brakes creeps the last of the way.
        settings.hut_shelter = settings.fire_glow - settings.site_distance;
        settings.fire_wood_seconds = 3;
        settings.smell_ranges = 6;
        settings.hunter_rescue_below = 1;
        settings.rescue_seconds = 60;
        settings.mutation_chance = 0;
        const std::vector<evo::Founder> founders{knowing(resting_chaser(), 0, fire | building),
                                                 {evo::Brain{}, 1, evo::Role::hunter}};
        evo::World world(settings, seed, founders);
        run(world, 60 * 59);
        REQUIRE(world.camps().size() == 1);
        const auto &camp = world.camps()[0];
        REQUIRE(camp.hut_count == evo::hut_limit);
        REQUIRE(run_until(world, 2, [&] { return world.creatures().size() == 2; }));
        REQUIRE(run_until(world, 120, [&] { return !camp.fire; }));
        // It walks from the dead fire to the nearest hut, and stays.
        run(world, 60 * 30);
        const auto &grazer = world.creatures()[0], &hunter = world.creatures()[1];
        REQUIRE(hunter.role == evo::Role::hunter);
        for (int tick = 0; tick < 300; ++tick) {
            REQUIRE_FALSE(camp.fire);
            const auto target = world.attractor_of(grazer);
            REQUIRE(target);
            CHECK(std::ranges::any_of(camp.huts, [&](kinetra::Vec2 hut) { return hut == *target; }));
            CHECK(kinetra::distance(grazer.position, *target) < settings.hut_shelter);
            CHECK(world.sheltered(grazer.position));
            CHECK_FALSE(world.lit(grazer.position));
            CHECK_FALSE(world.attractor_of(hunter));
            world.tick();
        }
        CHECK(world.tally().caught == 0);
        // Outside the shelter of a hut, the same hunter would smell it.
        CHECK_FALSE(world.sheltered(camp.center));
    }
}

TEST_CASE("a farmer sows its field for energy, and the seeds ripen into food there") {
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        auto settings = villagers(1);
        settings.crafts = 3;
        const std::vector<evo::Founder> founders{knowing(chaser(), 0, fire | building | farming)};
        evo::World world(settings, seed, founders);
        const auto &farmer = world.creatures()[0];
        REQUIRE(run_until(world, 240, [&] { return !world.camps().empty() && world.camps()[0].field; }));
        const auto &camp = world.camps()[0];
        const auto &field = *camp.field;
        CHECK(kinetra::distance(field.center, camp.center) ==
              doctest::Approx(settings.site_distance).epsilon(0.001));
        for (std::size_t hut = 0; hut < camp.hut_count; ++hut)
            CHECK(kinetra::distance(camp.huts[hut], field.center) > settings.site_distance * 0.99f);
        CHECK(world.tally().fields == 1);
        CHECK(chronicled(world, evo::EventKind::built, evo::Craft::farming) == 1);
        CHECK((camp.shows & farming) != 0);
        CHECK(world.food().empty());

        // The first sowing: on the field, for the price of sowing and nothing else.
        float energy = farmer.energy;
        REQUIRE(run_until(world, 60, [&] {
            if (world.tally().sown == 0)
                energy = farmer.energy;
            return world.tally().sown == 1;
        }));
        CHECK(energy - farmer.energy == doctest::Approx(settings.sow_cost));
        CHECK(field.seeds == settings.sow_seeds);
        CHECK(kinetra::distance(farmer.position, field.center) < settings.field_radius);

        // Two minutes of it: the seeds ripen at their rate, lie on the field until eaten, and
        // the field never holds more seeds or food than it has room for.
        const double start = world.seconds();
        for (int tick = 0; tick < 60 * 120; ++tick) {
            world.tick();
            REQUIRE(field.seeds <= settings.field_seeds);
            REQUIRE(world.food().size() <= static_cast<std::size_t>(settings.field_pieces));
        }
        const auto &tally = world.tally();
        CHECK(tally.sown > 5);
        CHECK(tally.ripened > 5);
        CHECK(static_cast<std::uint64_t>(field.seeds) ==
              tally.sown * static_cast<std::uint64_t>(settings.sow_seeds) - tally.ripened);
        CHECK(static_cast<double>(tally.ripened) <=
              (world.seconds() - start) / static_cast<double>(settings.ripen_seconds) + 2);
        CHECK(world.food().size() == tally.ripened - tally.eaten);
        for (const auto piece : world.food())
            CHECK(kinetra::distance(piece, field.center) <= settings.field_radius);

        // A line that knows building but not farming, where no try catches, sows nothing.
        settings.craft_chance = 0;
        const std::vector<evo::Founder> builders{knowing(chaser(), 0, fire | building)};
        evo::World unsown(settings, seed, builders);
        run(unsown, 60 * 120);
        CHECK(unsown.tally().fields == 0);
        CHECK(unsown.tally().sown == 0);
        CHECK(unsown.food().empty());
    }
}

TEST_CASE("a grazer takes a cart out at its camp, carries more with it and leaves it there when idle") {
    int out_at_death = 0;
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        // The fire takes a piece every two seconds, so the camp keeps asking for wood. Three
        // grazers and no births: every cart that was made waits at the camp or is out.
        auto settings = villagers(3);
        settings.fire_wood_seconds = 2;
        settings.population_limit = 3;
        settings.lifespan = 150;
        const std::vector<evo::Founder> founders{knowing(chaser(), 0, fire | building | farming | wheel)};
        evo::World world(settings, seed, founders);
        REQUIRE(run_until(world, 120, [&] { return world.tally().carts > 0; }));
        REQUIRE(world.camps().size() == 1);
        const auto &camp = world.camps()[0];
        CHECK((camp.shows & wheel) != 0);
        int most = 0, taken = 0, returned = 0;
        std::array<bool, 3> had{};
        while (world.seconds() < 149) {
            world.tick();
            REQUIRE(world.creatures().size() == 3);
            int out = 0;
            for (std::size_t index = 0; index < 3; ++index) {
                const auto &creature = world.creatures()[index];
                out += creature.cart;
                REQUIRE(held(creature) <= (creature.cart ? settings.cart_load : evo::carry_limit));
                most = std::max(most, held(creature));
                if (creature.cart != had[index]) {
                    // A cart changes hands in the camp only, with empty hands: taken out for a
                    // piece that lies within its reach, and left when none does. The creature
                    // has since moved for a tick and may have been pushed by a neighbor's body.
                    CHECK(kinetra::distance(creature.position, camp.center) <
                          settings.camp_radius + settings.creature_radius);
                    CHECK(held(creature) == 0);
                    ++(creature.cart ? taken : returned);
                    had[index] = creature.cart;
                }
            }
            REQUIRE(static_cast<std::uint64_t>(camp.carts + out) == world.tally().carts);
        }
        CHECK(taken > 1);
        CHECK(returned > 0);
        CHECK(most > evo::carry_limit);
        CHECK(evo::census(world).carts == static_cast<std::size_t>(taken - returned));

        // All three die of age in the same tick. A cart that was out falls apart into its wood,
        // beside what its puller carried; a piece may appear in that tick as well.
        int carried = 0, out = 0;
        std::size_t lying = 0;
        while (!world.creatures().empty()) {
            carried = out = 0;
            for (const auto &creature : world.creatures()) {
                carried += held(creature);
                out += creature.cart;
            }
            lying = world.materials().size();
            world.tick();
        }
        const auto left = lying + static_cast<std::size_t>(carried + out * settings.cart_wood);
        CHECK(world.materials().size() >= left);
        CHECK(world.materials().size() <= left + 1);
        out_at_death += out;
    }
    // The check on a cart's wood means something: a cart was out when its puller died.
    CHECK(out_at_death > 0);
}

TEST_CASE("with a cart a grazer goes for pieces as far as it smells food, and on foot for what it sees") {
    int far = 0, on_foot = 0;
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        // The usual senses: sight reaches 6 units and smell 18. The fire keeps asking for wood.
        auto settings = villagers(3);
        settings.sense = evo::WorldSettings{}.sense;
        settings.fire_wood_seconds = 2;
        settings.population_limit = 3;
        const float sight = settings.sense.radii * settings.creature_radius;
        const std::vector<evo::Founder> founders{knowing(chaser(), 0, fire | building | farming | wheel)};
        evo::World world(settings, seed, founders);
        for (int tick = 0; tick < 60 * 240; ++tick) {
            world.tick();
            for (const auto &creature : world.creatures()) {
                const auto target = world.attractor_of(creature);
                const bool piece =
                    target && std::ranges::any_of(world.materials(), [&](const evo::Loose &loose) {
                        return loose.position == *target;
                    });
                if (!piece)
                    continue;
                const float away = kinetra::distance(*target, creature.position);
                REQUIRE(away < sight * settings.smell_ranges);
                if (away >= sight) {
                    REQUIRE(creature.cart);
                    ++far;
                } else if (!creature.cart) {
                    ++on_foot;
                }
            }
        }
    }
    CHECK(far > 0);
    CHECK(on_foot > 0);
}

TEST_CASE("in the light of its tribe's fire a grazer learns the crafts that made something at that camp") {
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        // Tribe 0 holds a line that knows every craft and one that knows none; tribe 1 stands
        // still. No try catches, so what the second line knows it has seen.
        auto settings = villagers(8);
        settings.half_extents = {9, 9};
        settings.discovery_chance = settings.craft_chance = 0;
        settings.population_limit = 8;
        const std::uint8_t all = fire | building | farming | wheel;
        const std::vector<evo::Founder> founders{
            knowing(chaser(), 0, all), {chaser(), 0}, {evo::Brain{}, 1}, {evo::Brain{}, 1}};
        evo::World world(settings, seed, founders);
        const auto learners = [&] { return std::array{&world.creatures()[1], &world.creatures()[5]}; };
        REQUIRE(learners()[0]->know_how == 0);
        REQUIRE(learners()[1]->know_how == 0);
        const auto all_know = [&] {
            return std::ranges::all_of(learners(),
                                       [&](const evo::Creature *c) { return c->know_how == all; });
        };
        while (!all_know() && world.seconds() < 300) {
            world.tick();
            // Never more than fire and what the camp shows by then.
            const std::uint8_t shown = world.camps().empty() ? std::uint8_t{0} : world.camps()[0].shows;
            for (const auto *learner : learners())
                REQUIRE((learner->know_how & ~(fire | shown)) == 0);
        }
        REQUIRE(all_know());
        REQUIRE(world.camps().size() == 1);
        CHECK(world.camps()[0].shows == (building | farming | wheel));
        CHECK(world.tally().found == 0);
        for (const auto &creature : world.creatures())
            CHECK((creature.know_how == all) == (creature.tribe == 0));
    }
}

/// What `world`, with one camp, no try and a fire that takes no wood after its lighting, used
/// of what was delivered: the lighting, and what each thing that was made takes.
std::uint64_t used(const evo::World &world) {
    const auto &settings = world.settings();
    const auto &tally = world.tally();
    const auto times = [](std::uint64_t count, int pieces) {
        return count * static_cast<std::uint64_t>(pieces);
    };
    return static_cast<std::uint64_t>(settings.hearth_stones + settings.fire_wood) +
           times(tally.huts, settings.hut_wood + settings.hut_stone) +
           times(tally.fields, settings.field_wood) + times(tally.carts, settings.cart_wood) +
           times(tally.kilns, settings.kiln_wood + settings.kiln_stone) + times(tally.smelted, 2) +
           times(tally.engines, settings.engine_wood);
}

TEST_CASE("by its fire a camp builds a kiln on a site of its own, which makes metal from stone and wood") {
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        auto settings = industrials(1);
        settings.crafts = 5;
        // No births, so nobody dies with pieces in its hands and the count of them stays whole.
        settings.population_limit = 1;
        const std::vector<evo::Founder> founders{
            knowing(chaser(), 0, fire | building | farming | wheel | smelting)};
        evo::World world(settings, seed, founders);
        REQUIRE(run_until(world, 600, [&] { return !world.camps().empty() && world.camps()[0].kiln; }));
        const auto &camp = world.camps()[0];
        const auto &kiln = *camp.kiln;
        CHECK(kinetra::distance(kiln.center, camp.center) ==
              doctest::Approx(settings.site_distance).epsilon(0.001));
        for (std::size_t hut = 0; hut < camp.hut_count; ++hut)
            CHECK(kinetra::distance(camp.huts[hut], kiln.center) > settings.site_distance * 0.99f);
        if (camp.field)
            CHECK(kinetra::distance(camp.field->center, kiln.center) > settings.site_distance * 0.99f);
        CHECK(world.tally().kilns == 1);
        CHECK(chronicled(world, evo::EventKind::built, evo::Craft::smelting) == 1);
        CHECK((camp.shows & smelting) != 0);
        CHECK(camp.metal == 0);

        // It works while the fire burns and the camp holds a stone and wood beyond the fire's
        // reserve, a piece of metal for every `smelt_seconds` of work, until the store is full.
        const int reserve = settings.pile_limit / 2;
        std::uint64_t worked = 0;
        const double start = world.seconds();
        while (camp.metal < settings.metal_limit && world.seconds() < start + 600) {
            world.tick();
            worked += kiln.working ? 1u : 0u;
            REQUIRE((!kiln.working || (camp.fire && camp.stock[wood] >= reserve)));
            REQUIRE(camp.metal <= settings.metal_limit);
        }
        REQUIRE(camp.metal == settings.metal_limit);
        CHECK(world.tally().smelted == static_cast<std::uint64_t>(settings.metal_limit));
        CHECK(static_cast<double>(worked) * static_cast<double>(settings.tick_seconds) ==
              doctest::Approx(static_cast<double>(settings.metal_limit) *
                              static_cast<double>(settings.smelt_seconds))
                  .epsilon(0.01));
        // Each piece took one stone and one piece of wood: nothing delivered is unaccounted for.
        CHECK(world.tally().delivered ==
              static_cast<std::uint64_t>(camp.stock[wood] + camp.stock[stone]) + used(world));

        // With a full store the kiln stands still, and takes nothing more.
        run(world, 60 * 20);
        CHECK_FALSE(kiln.working);
        CHECK(world.tally().smelted == static_cast<std::uint64_t>(settings.metal_limit));
        CHECK(world.tally().delivered ==
              static_cast<std::uint64_t>(camp.stock[wood] + camp.stock[stone]) + used(world));

        // A line that knows the wheel but not smelting, where no try catches, builds none.
        settings.craft_chance = 0;
        const std::vector<evo::Founder> carters{knowing(chaser(), 0, fire | building | farming | wheel)};
        evo::World plain(settings, seed, carters);
        run(plain, 60 * 240);
        CHECK(plain.tally().tries > 0);
        CHECK(plain.tally().kilns == 0);
        CHECK(plain.tally().smelted == 0);
        CHECK_FALSE(plain.camps()[0].kiln);
    }
}

TEST_CASE("in the smoke of a kiln that works no food grows, except on a field") {
    for (unsigned seed = 1; seed <= 3; ++seed) {
        CAPTURE(seed);
        auto settings = industrials(1);
        settings.crafts = 5;
        settings.population_limit = 1;
        // Food grows fast all over the meadow, and nobody is hungry enough to clear it.
        settings.food_per_second = 10;
        settings.food_limit = 100000;
        // A kiln that never fills its store smokes for as long as it has stone and wood.
        settings.metal_limit = 1000;
        const std::vector<evo::Founder> founders{
            knowing(chaser(), 0, fire | building | farming | wheel | smelting)};
        evo::World world(settings, seed, founders);
        REQUIRE(run_until(world, 900, [&] { return world.tally().smelted >= 3; }));
        const auto &camp = world.camps()[0];
        const auto &kiln = *camp.kiln;
        // Over two minutes: every piece that appears while the kiln smokes lies outside its
        // smoke or on the field. Eating moves the last piece into the eaten one's place, so
        // the pieces of this tick are the last of the list.
        const auto grown_in_reach = [&](evo::World &meadow, const evo::Kiln &stack, int ticks, bool allowed) {
            std::uint64_t smoky_ticks = 0, in_reach = 0;
            for (int tick = 0; tick < ticks; ++tick) {
                const bool smoking = stack.working;
                const auto pieces = meadow.food().size();
                const auto eaten = meadow.tally().eaten;
                meadow.tick();
                smoky_ticks += smoking ? 1u : 0u;
                const auto kept = pieces - static_cast<std::size_t>(meadow.tally().eaten - eaten);
                for (const auto piece : meadow.food().subspan(kept)) {
                    const auto &field = meadow.camps()[0].field;
                    if (field && kinetra::distance(piece, field->center) <= settings.field_radius)
                        continue;
                    const bool near = kinetra::distance(piece, stack.center) <= settings.smoke_reach;
                    REQUIRE((allowed || !smoking || !near));
                    in_reach += near ? 1u : 0u;
                }
            }
            return std::pair{smoky_ticks, in_reach};
        };
        const auto smothered = world.tally().smothered;
        const auto [smoky_ticks, in_reach] = grown_in_reach(world, kiln, 60 * 120, false);
        CHECK(smoky_ticks > 60 * 30);
        CHECK(world.tally().smothered > smothered + 50);
        CHECK(world.smoky(kiln.center) == kiln.working);
        CHECK_FALSE(world.smoky(kiln.center + kinetra::Vec2{settings.smoke_reach + 0.1f, 0}));

        // The smoke is the kiln's work and not its place: with its store full after one
        // piece, it stands still, and food grows around it again.
        settings.metal_limit = settings.engine_metal = 1;
        evo::World idle(settings, seed, founders);
        REQUIRE(run_until(idle, 900, [&] { return idle.tally().smelted == 1; }));
        idle.tick();
        const auto lost = idle.tally().smothered;
        const auto [idle_smoky, idle_reach] = grown_in_reach(idle, *idle.camps()[0].kiln, 60 * 60, true);
        CHECK(idle_smoky == 0);
        CHECK(idle_reach > 50);
        CHECK(idle.tally().smothered == lost);

        // Without a kiln, the same meadow loses nothing.
        settings.crafts = village_crafts;
        evo::World clean(settings, seed, founders);
        run(clean, 60 * 300);
        CHECK(clean.tally().smothered == 0);
    }
}

TEST_CASE("an engine is made of metal and sows the field without a grazer, wearing metal out") {
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        auto settings = industrials(1);
        settings.population_limit = 1;
        // A fire that burns its wood: a camp works at a delivery, and a pile that nothing
        // takes from would leave no room for one.
        settings.fire_wood_seconds = evo::WorldSettings{}.fire_wood_seconds;
        // Nobody here is hungry, so the field takes more food than it would hold: its seeds
        // always ripen, and the engine always finds room to sow.
        settings.field_pieces = 100000;
        std::uint8_t all = 0;
        for (const auto craft : evo::ladder)
            all |= static_cast<std::uint8_t>(craft);
        const std::vector<evo::Founder> founders{knowing(chaser(), 0, all)};
        evo::World world(settings, seed, founders);
        REQUIRE(run_until(world, 900, [&] { return !world.camps().empty() && world.camps()[0].engine; }));
        const auto &camp = world.camps()[0];
        const auto &tally = world.tally();
        REQUIRE(camp.field);
        REQUIRE(camp.kiln);
        CHECK(tally.engines == 1);
        CHECK(chronicled(world, evo::EventKind::built, evo::Craft::engine) == 1);
        CHECK((camp.shows & engine) != 0);
        // It took its metal from the camp's store.
        const auto metal_used = [&] {
            return static_cast<std::uint64_t>(camp.metal + settings.engine_metal) +
                   tally.engine_sown / static_cast<std::uint64_t>(settings.engine_wear);
        };
        CHECK(tally.smelted == metal_used());

        // Four minutes of it: sowings at its pace at most, each of `sow_seeds` seeds, a piece
        // of metal for every `engine_wear` of them, and a field that never holds more than
        // it has room for. Some of its sowings happen with no grazer on the field.
        const double start = world.seconds();
        const auto sown_before = tally.engine_sown, ripened_before = tally.ripened;
        std::uint64_t alone = 0, running = 0;
        for (int tick = 0; tick < 60 * 240; ++tick) {
            const auto sowings = tally.engine_sown;
            world.tick();
            REQUIRE(camp.field->seeds <= settings.field_seeds);
            REQUIRE(camp.metal >= 0);
            REQUIRE(camp.metal <= settings.metal_limit);
            const bool off_field =
                std::ranges::none_of(world.creatures(), [&](const evo::Creature &creature) {
                    return kinetra::distance(creature.position, camp.field->center) < settings.field_radius;
                });
            alone += tally.engine_sown > sowings && off_field ? 1u : 0u;
            running += camp.fire && camp.metal > 0 ? 1u : 0u;
        }
        // While it ran, the field ripened faster than a field without one can, and no
        // faster than the engine brings a seed on.
        const double elapsed = world.seconds() - start,
                     ran = static_cast<double>(running) * static_cast<double>(settings.tick_seconds),
                     plain = static_cast<double>(settings.ripen_seconds),
                     ripened = static_cast<double>(tally.ripened - ripened_before);
        CHECK(ran > 60);
        CHECK(ripened > 1.5 * ran / plain);
        CHECK(ripened <=
              ran / (plain * static_cast<double>(settings.engine_ripen)) + (elapsed - ran) / plain + 3);
        CHECK(tally.engine_sown > sown_before + 10);
        CHECK(alone > 0);
        CHECK(static_cast<double>(tally.engine_sown - sown_before) <=
              elapsed / static_cast<double>(settings.engine_seconds) + 2);
        CHECK(static_cast<std::uint64_t>(camp.field->seeds) ==
              (tally.sown + tally.engine_sown) * static_cast<std::uint64_t>(settings.sow_seeds) -
                  tally.ripened);
        CHECK(tally.ripened > 10);
        CHECK(tally.smelted == metal_used());
        CHECK(tally.engines == 1);

        // A kiln that makes nothing leaves the camp without metal: no engine is made.
        settings.smelt_seconds = 1e6f;
        evo::World starved(settings, seed, founders);
        run(starved, 60 * 300);
        CHECK(starved.tally().kilns == 1);
        CHECK(starved.tally().engines == 0);
        CHECK(starved.tally().engine_sown == 0);
    }
}

TEST_CASE("a camp opens a finite mine and its grazers carry stone from it") {
    constexpr auto mining = static_cast<std::uint8_t>(evo::Craft::mining);
    for (unsigned seed : {1u, 2u, 3u}) {
        CAPTURE(seed);
        auto settings = industrials(3);
        settings.crafts = static_cast<int>(evo::craft_count);
        settings.population_limit = settings.founders;
        settings.fire_wood_seconds = evo::WorldSettings{}.fire_wood_seconds;
        settings.field_pieces = 100000;
        settings.diligence = 1;
        settings.craft_chance = 1;
        const std::vector<evo::Founder> founders{
            knowing(chaser(), 0, fire | building | farming | wheel | smelting | engine)};
        evo::World world(settings, seed, founders);
        REQUIRE(run_until(world, 500, [&] { return world.tally().mines == 1; }));
        REQUIRE(world.camps().size() == 1);
        const auto &camp = world.camps()[0];
        REQUIRE(camp.mine);
        REQUIRE(camp.engine);
        CHECK(std::ranges::any_of(world.creatures(),
                                  [](const auto &creature) { return (creature.know_how & mining) != 0; }));
        CHECK(chronicled(world, evo::EventKind::built, evo::Craft::mining) == 1);
        const auto vein = static_cast<std::uint64_t>(camp.mine->remaining);
        REQUIRE(run_until(world, 100, [&] { return world.tally().mined > 0; }));
        CHECK(std::ranges::any_of(world.creatures(), [](const auto &creature) {
            return creature.carried[static_cast<std::size_t>(evo::Material::stone)] > 0;
        }));
        const auto delivered = world.tally().delivered;
        REQUIRE(run_until(world, 100, [&] { return world.tally().delivered > delivered; }));
        CHECK(static_cast<std::uint64_t>(camp.mine->remaining) + world.tally().mined == vein);
        // Three bodies take turns at the mine's mouth: on 2026-12-09 the vein was empty after
        // 332, 564 and 480 simulated seconds of the run on seeds 1 to 3.
        REQUIRE(run_until(world, 600, [&] { return camp.mine->remaining == 0; }));
        run(world, 600);
        CHECK(world.tally().mined == vein);
        CHECK(evo::census(world).mines == 1);
    }
}

TEST_CASE("a camp opens a mine with the metal it costs and keeps none for its engine") {
    // A camp that holds at most the two pieces a mine costs opens one all the same: the mine
    // keeps no piece back for the engine (#806), whose camp's kiln smelts more.
    constexpr auto mining = static_cast<std::uint8_t>(evo::Craft::mining);
    auto settings = industrials(3);
    settings.crafts = static_cast<int>(evo::craft_count);
    settings.population_limit = settings.founders;
    settings.fire_wood_seconds = evo::WorldSettings{}.fire_wood_seconds;
    settings.field_pieces = 100000;
    settings.diligence = 1;
    settings.craft_chance = 1;
    settings.metal_limit = settings.engine_metal;
    const std::vector<evo::Founder> founders{
        knowing(chaser(), 0, fire | building | farming | wheel | smelting | engine)};
    evo::World world(settings, 1, founders);
    REQUIRE(run_until(world, 500, [&] { return world.tally().mines == 1; }));
    CHECK(std::ranges::any_of(world.creatures(),
                              [](const auto &creature) { return (creature.know_how & mining) != 0; }));
}

TEST_CASE("a grazer works from the energy its diligence sets") {
    // A grazer of this meadow holds its two units of energy: it works when its diligence
    // puts the energy to work from at or below them, which is from a diligence of one half.
    for (const float diligence : {0.f, 0.45f, 0.5f, 0.9f}) {
        CAPTURE(diligence);
        auto settings = settlers(1);
        settings.diligence = diligence;
        const std::vector<evo::Founder> founders{{chaser(), 0}};
        evo::World world(settings, 3, founders);
        run(world, 1200);
        REQUIRE(world.creatures().size() == 1);
        CHECK(world.creatures()[0].temperament.diligence == diligence);
        CHECK(world.creatures()[0].energy == settings.birth_energy);
        CHECK((world.tally().gathered > 0) == (diligence >= 0.5f));
    }
}

TEST_CASE("a child has its parent's diligence changed by a step, and with no drift every line keeps it") {
    evo::WorldSettings settings;
    settings.settling = true;
    const std::vector<evo::Founder> founders{{chaser(), 0}};
    const auto parent_of = [](const evo::World &world, const evo::Creature &child) {
        return std::ranges::find_if(world.creatures(),
                                    [&](const evo::Creature &other) { return other.id == child.parent; });
    };
    for (const float drift : {0.f, 0.05f, 0.6f}) {
        CAPTURE(drift);
        settings.diligence_drift = drift;
        evo::World world(settings, 5, founders);
        run(world, 3600);
        REQUIRE(world.tally().births > 0);
        std::size_t children = 0, changed = 0, at_bound = 0;
        double sum = 0;
        float least = 1, most = 0;
        for (const auto &creature : world.creatures()) {
            CHECK(creature.temperament.diligence >= 0);
            CHECK(creature.temperament.diligence <= 1);
            sum += creature.temperament.diligence;
            least = std::min(least, creature.temperament.diligence);
            most = std::max(most, creature.temperament.diligence);
            at_bound += creature.temperament.diligence == 0 || creature.temperament.diligence == 1 ? 1u : 0u;
            const auto parent = parent_of(world, creature);
            if (creature.generation == 0 || parent == world.creatures().end())
                continue;
            ++children;
            changed += creature.temperament.diligence != parent->temperament.diligence ? 1u : 0u;
            // A step is a normal value: beyond six standard deviations it is not one.
            CHECK(std::abs(creature.temperament.diligence - parent->temperament.diligence) <= 6 * drift);
        }
        REQUIRE(children > 0);
        // With no drift nobody differs; with one, nearly every child does, and a wide one
        // leaves some at a bound.
        CHECK((changed == 0) == (drift == 0));
        CHECK((changed > children / 2) == (drift > 0));
        CHECK((at_bound > 0) == (drift > 0.5f));
        const auto count = evo::census(world);
        CHECK(count.diligence == doctest::Approx(sum / static_cast<double>(world.creatures().size())));
        CHECK(count.least_diligence == least);
        CHECK(count.most_diligence == most);
    }
}

TEST_CASE("a settling world is the same from the same seed, and the recorded one on every platform") {
    evo::WorldSettings settings;
    settings.settling = true;
    settings.crafts = 1;
    settings.discovery_chance = 0.2f;
    // Without drift, lines work as much as each other: the worlds recorded before lines differed.
    settings.diligence_drift = 0;
    const std::vector<evo::Founder> founders{{chaser(), 0}};
    evo::World first(settings, 11, founders), second(settings, 11, founders), other(settings, 12, founders);
    run(first, 5400);
    run(second, 5400);
    run(other, 5400);
    CHECK(fingerprint(first) == fingerprint(second));
    CHECK(fingerprint(first) != fingerprint(other));
    CHECK(first.tally().delivered > 0);
    CHECK_FALSE(first.camps().empty());
    CHECK(first.tally().fires_lit > 0);
    // Recorded on Linux with GCC; the same on every platform CI builds.
    CHECK(fingerprint(first) == 11097120170584809417u);

    // The ladder up to the wheel, with tries that catch often enough to climb it in three minutes.
    settings.crafts = village_crafts;
    settings.craft_chance = 0.5f;
    // The worlds below run once each: a world that came out differently from the same seed
    // would not keep its recorded fingerprint, and a second run of each costs the suite a minute.
    // Seed 12: of seeds 10 to 20, 7 make a cart in three minutes since creatures have bodies;
    // seed 11, recorded before, no longer does.
    evo::World village(settings, 12, founders);
    run(village, 10800);
    CHECK(village.tally().huts > 0);
    CHECK(village.tally().ripened > 0);
    CHECK(village.tally().carts > 0);
    CHECK(village_fingerprint(village) == 8081766126286243069u);

    // The whole ladder, in the world of seed 12, where a camp has room for a kiln: its
    // metal, an engine and smoke.
    settings.crafts = industry_crafts;
    evo::World industry(settings, 12, founders);
    run(industry, 21600);
    CHECK(industry.tally().smelted > 0);
    CHECK(industry.tally().engine_sown > 0);
    CHECK(industry.tally().smothered > 0);
    // Recorded on Linux with GCC; the same on every platform CI builds.
    CHECK(industry_fingerprint(industry) == 17720167984072613433u);
    settings.crafts = village_crafts;

    // And with lines that come to differ in how much they work.
    settings.diligence_drift = 0.05f;
    evo::World drifting(settings, 12, founders);
    run(drifting, 10800);
    CHECK(village_fingerprint(drifting) != village_fingerprint(village));
    const auto count = evo::census(drifting);
    CHECK(count.least_diligence < count.most_diligence);
    // Recorded on Linux with GCC; the same on every platform CI builds.
    CHECK(drifting_fingerprint(drifting) == 2487457704009452263u);
}

TEST_CASE("invalid settling settings are refused") {
    const auto refused = [](auto change) {
        evo::WorldSettings settings;
        settings.settling = true;
        change(settings);
        CHECK_THROWS_AS(evo::validate(settings), std::invalid_argument);
    };
    evo::WorldSettings valid;
    valid.settling = true;
    CHECK_NOTHROW(evo::validate(valid));
    refused([](evo::WorldSettings &s) { s.material_per_second = -1; });
    refused([](evo::WorldSettings &s) { s.material_limit = 0; });
    refused([](evo::WorldSettings &s) { s.camp_radius = 0; });
    refused([](evo::WorldSettings &s) { s.fire_glow = s.camp_radius; });
    refused([](evo::WorldSettings &s) { s.camp_spacing = 2 * s.fire_glow - 0.1f; });
    refused([](evo::WorldSettings &s) { s.pile_limit = 0; });
    refused([](evo::WorldSettings &s) { s.hearth_stones = 0; });
    refused([](evo::WorldSettings &s) { s.fire_wood = 0; });
    refused([](evo::WorldSettings &s) { s.fire_wood_seconds = 0; });
    refused([](evo::WorldSettings &s) { s.fire_rest_share = 1.1f; });
    refused([](evo::WorldSettings &s) { s.discovery_chance = -0.1f; });
    refused([](evo::WorldSettings &s) { s.crafts = 0; });
    refused([](evo::WorldSettings &s) { s.crafts = static_cast<int>(evo::craft_count) + 1; });
    refused([](evo::WorldSettings &s) { s.craft_chance = 1.5f; });
    refused([](evo::WorldSettings &s) { s.site_distance = 0; });
    // A hut's shelter and a field lie in the light of the camp's fire.
    refused([](evo::WorldSettings &s) { s.hut_shelter = s.fire_glow - s.site_distance + 0.1f; });
    refused([](evo::WorldSettings &s) { s.field_radius = s.fire_glow - s.site_distance + 0.1f; });
    refused([](evo::WorldSettings &s) { s.field_radius = s.food_radius; });
    refused([](evo::WorldSettings &s) { s.hut_wood = 0; });
    refused([](evo::WorldSettings &s) { s.hut_stone = -1; });
    refused([](evo::WorldSettings &s) { s.sow_cost = -0.1f; });
    refused([](evo::WorldSettings &s) { s.sow_seeds = 0; });
    refused([](evo::WorldSettings &s) { s.field_seeds = s.sow_seeds - 1; });
    refused([](evo::WorldSettings &s) { s.field_pieces = 0; });
    refused([](evo::WorldSettings &s) { s.ripen_seconds = 0; });
    refused([](evo::WorldSettings &s) { s.cart_limit = 0; });
    refused([](evo::WorldSettings &s) { s.cart_load = evo::carry_limit - 1; });
    refused([](evo::WorldSettings &s) { s.kiln_wood = 0; });
    refused([](evo::WorldSettings &s) { s.kiln_stone = 0; });
    refused([](evo::WorldSettings &s) { s.metal_limit = 0; });
    refused([](evo::WorldSettings &s) { s.smelt_stones = 0; });
    refused([](evo::WorldSettings &s) { s.smelt_seconds = 0; });
    refused([](evo::WorldSettings &s) { s.smoke_reach = -1; });
    refused([](evo::WorldSettings &s) { s.engine_metal = 0; });
    // An engine is made from what a camp can hold.
    refused([](evo::WorldSettings &s) { s.engine_metal = s.metal_limit + 1; });
    refused([](evo::WorldSettings &s) { s.engine_wood = -1; });
    refused([](evo::WorldSettings &s) { s.engine_wear = 0; });
    refused([](evo::WorldSettings &s) { s.engine_seconds = 0; });
    refused([](evo::WorldSettings &s) { s.engine_ripen = 0; });
    refused([](evo::WorldSettings &s) { s.engine_ripen = 1.1f; });
    refused([](evo::WorldSettings &s) { s.kiln_wood = s.pile_limit - s.pile_limit / 2 + 1; });
    evo::WorldSettings village = valid;
    village.crafts = village_crafts;
    village.kiln_wood = village.pile_limit;
    CHECK_NOTHROW(evo::validate(village));
    refused([](evo::WorldSettings &s) { s.diligence = -0.1f; });
    refused([](evo::WorldSettings &s) { s.diligence = 1.1f; });
    refused([](evo::WorldSettings &s) { s.diligence_drift = -0.01f; });
    refused([](evo::WorldSettings &s) { s.diligence_drift = std::nanf(""); });
    // What a later craft makes must fit the half of a pile it may spend, unless fire is all.
    refused([](evo::WorldSettings &s) { s.cart_wood = s.pile_limit - s.pile_limit / 2 + 1; });
    evo::WorldSettings fire_only = valid;
    fire_only.crafts = 1;
    fire_only.cart_wood = fire_only.pile_limit;
    CHECK_NOTHROW(evo::validate(fire_only));
    // Tools carry stones of their own; the two do not share a creature's hands yet.
    evo::WorldSettings both;
    both.habitat = evo::Habitat::rift;
    both.tools = both.settling = true;
    CHECK_THROWS_WITH_AS(evo::validate(both), "--settle and --tools do not go together yet",
                         std::invalid_argument);
    // Settings that are wrong for settling pass while it is off.
    evo::WorldSettings off;
    off.pile_limit = 0;
    CHECK_NOTHROW(evo::validate(off));
}

namespace {
/// One grazer of `temperament` that knows fire, with the camp's fire asking for a piece of
/// wood a second, and a hunter that stands still and walks in after a minute, as in "a grazer
/// that knows fire heads for the fire of its camp while a hunter is in sight". Calls
/// `look(world, grazer, hunter, camp)` at each tick of the hour after the hunter came while
/// its fire burns.
template <typename Look>
void beside_a_hunter(unsigned seed, const evo::Temperament &temperament, float radii, Look look) {
    auto settings = settlers(1);
    settings.sense.radii = radii;
    settings.fire_wood_seconds = 1;
    settings.hunter_rescue_below = 1;
    settings.rescue_seconds = 60;
    settings.mutation_chance = 0;
    evo::Founder grazer = knowing(chaser(), 0, fire);
    grazer.temperament = temperament;
    const std::vector<evo::Founder> founders{grazer, {evo::Brain{}, 1, evo::Role::hunter}};
    evo::World world(settings, seed, founders);
    REQUIRE(run_until(world, 120, [&] { return world.creatures().size() == 2; }));
    REQUIRE(world.camps().size() == 1);
    // A hunter that catches the grazer ends the look.
    for (int tick = 0; tick < 60 * 60 && world.creatures().size() == 2; ++tick) {
        const auto &camp = world.camps()[0];
        if (camp.fire)
            look(world, world.creatures()[0], world.creatures()[1], camp);
        world.tick();
    }
}
} // namespace

TEST_CASE("a bold grazer works on with a hunter in sight where a shy one with its brain walks to the fire "
          "(#650)") {
    // Sight of a threat is two body radii beyond the senses, 9 units here, scaled by
    // (2 - boldness): 13.5 units for the shy, 4.5 for the bold.
    constexpr float radii = 16;
    const auto sight = [&](const evo::World &world, float boldness) {
        return (radii + 2) * world.settings().creature_radius * (2 - boldness);
    };
    int shy_fled = 0, bold_worked = 0;
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        beside_a_hunter(seed, {.boldness = 0.5f}, radii,
                        [&](const evo::World &world, const evo::Creature &grazer, const evo::Creature &hunter,
                            const evo::Camp &camp) {
                            const float away = kinetra::distance(grazer.position, hunter.position);
                            if (away < sight(world, 0.5f) && away >= sight(world, 1.5f) &&
                                kinetra::distance(grazer.position, camp.center) <
                                    world.settings().camp_spacing) {
                                REQUIRE(world.attractor_of(grazer) == camp.center);
                                ++shy_fled;
                            }
                        });
        beside_a_hunter(seed, {.boldness = 1.5f}, radii,
                        [&](const evo::World &world, const evo::Creature &grazer, const evo::Creature &hunter,
                            const evo::Camp &camp) {
                            const float away = kinetra::distance(grazer.position, hunter.position);
                            const auto target = world.attractor_of(grazer);
                            if (away < sight(world, 1.5f) && kinetra::distance(grazer.position, camp.center) <
                                                                 world.settings().camp_spacing)
                                REQUIRE(target == camp.center);
                            else if (away < sight(world, 0.5f) && target && *target != camp.center)
                                ++bold_worked;
                        });
    }
    // Where the shy one walks to its fire, the bold one fetches wood.
    CHECK(shy_fled > 0);
    CHECK(bold_worked > 0);
}

TEST_CASE("a sociable grazer walks to its fire from farther than a solitary one with its brain (#650)") {
    // A hunter in sight (within 9 units here) sends a grazer to its fire from within its home
    // range: camp_spacing (16) times its sociability, 32 for the sociable and 8 for the solitary.
    constexpr float radii = 16;
    const auto in_sight = [&](const evo::World &world, const evo::Creature &grazer,
                              const evo::Creature &hunter) {
        return kinetra::distance(grazer.position, hunter.position) <
               (radii + 2) * world.settings().creature_radius;
    };
    int sociable_fled = 0, solitary_worked = 0;
    for (unsigned seed = 1; seed <= 8; ++seed) {
        CAPTURE(seed);
        beside_a_hunter(seed, {.sociability = 2}, radii,
                        [&](const evo::World &world, const evo::Creature &grazer, const evo::Creature &hunter,
                            const evo::Camp &camp) {
                            if (!in_sight(world, grazer, hunter))
                                return;
                            REQUIRE(world.attractor_of(grazer) == camp.center);
                            sociable_fled += kinetra::distance(grazer.position, camp.center) >=
                                             world.settings().camp_spacing / 2;
                        });
        beside_a_hunter(seed, {.sociability = 0.5f}, radii,
                        [&](const evo::World &world, const evo::Creature &grazer, const evo::Creature &hunter,
                            const evo::Camp &camp) {
                            if (!in_sight(world, grazer, hunter))
                                return;
                            const float away = kinetra::distance(grazer.position, camp.center);
                            const auto target = world.attractor_of(grazer);
                            if (away < world.settings().camp_spacing / 2)
                                REQUIRE(target == camp.center);
                            else if (target && *target != camp.center)
                                ++solitary_worked;
                        });
    }
    // Where the sociable one walks home, the solitary one works on.
    CHECK(sociable_fled > 0);
    CHECK(solitary_worked > 0);
}

TEST_CASE("under flow a working kiln's smoke pales the soil around a camp and thins its plants") {
    auto settings = industrials(1);
    settings.crafts = 5;
    settings.population_limit = 1;
    // A kiln that never fills its store smokes for as long as it has stone and wood.
    settings.metal_limit = 1000;
    settings.ecology = evo::Ecology::flow;
    settings.habitat = evo::Habitat::open;
    const std::vector<evo::Founder> founders{
        knowing(chaser(), 0, fire | building | farming | wheel | smelting)};
    evo::World world(settings, 1, founders);
    REQUIRE(run_until(world, 900, [&] { return world.tally().smelted >= 3; }));
    run(world, 60 * 300);
    const auto &camp = world.camps()[0];
    REQUIRE(camp.kiln);
    const auto center = camp.kiln->center;
    double smoke_soil = 0, smoke_plants = 0, clear_soil = 0, clear_plants = 0;
    int smoked = 0, clear = 0;
    for (const auto &block : world.plants()->blocks()) {
        if (!block.awake)
            continue;
        for (std::size_t index = 0; index < block.plants.size(); ++index) {
            const auto cell = block.plants.cell(index);
            const auto at = block.plants.center(cell);
            const float away = kinetra::distance(at, center);
            const bool on_field =
                camp.field && kinetra::distance(at, camp.field->center) <= settings.field_radius;
            if (block.ground.at(cell) == 0 || on_field)
                continue;
            if (away <= settings.smoke_reach) {
                smoke_soil += block.soil.at(cell);
                smoke_plants += static_cast<double>(block.plants.at(cell));
                ++smoked;
            } else if (away > settings.smoke_reach + 4) {
                clear_soil += block.soil.at(cell);
                clear_plants += static_cast<double>(block.plants.at(cell));
                ++clear;
            }
        }
    }
    REQUIRE(smoked > 0);
    REQUIRE(clear > 0);
    CHECK(smoke_soil / smoked < 0.5 * clear_soil / clear);
    CHECK(smoke_plants / smoked < clear_plants / clear);
    CHECK(world.plants()->ledger().lost_grains > 0);
}

TEST_CASE("a settling world of flow stored with a working kiln marks its smoke again at its first tick") {
    auto settings = industrials(1);
    settings.crafts = 5;
    settings.population_limit = 1;
    settings.metal_limit = 1000;
    settings.ecology = evo::Ecology::flow;
    settings.habitat = evo::Habitat::open;
    const std::vector<evo::Founder> founders{
        knowing(chaser(), 0, fire | building | farming | wheel | smelting)};
    evo::World world(settings, 1, founders);
    REQUIRE(run_until(world, 900, [&] { return world.tally().smelted >= 1; }));
    REQUIRE(world.camps()[0].kiln);
    REQUIRE(world.camps()[0].kiln->working);
    const auto text = evo::testing::stored(world);
    std::istringstream in(text);
    auto restored = evo::World::restored(in, settings);
    // The marks are not stored: the restored layer has none until its first tick sets them.
    const auto smoked = [](const evo::World &of) {
        std::size_t cells = 0;
        for (const auto &block : of.plants()->blocks())
            cells +=
                static_cast<std::size_t>(std::ranges::count_if(block.marks.values(), [](std::uint8_t marks) {
                    return (marks & evo::PlantMark::smoke) != 0;
                }));
        return cells;
    };
    CHECK(smoked(restored) == 0);
    REQUIRE(smoked(world) > 0);
    world.tick();
    restored.tick();
    CHECK(smoked(restored) == smoked(world));
    for (std::size_t block = 0; block < world.plants()->blocks().size(); ++block) {
        const auto marks = world.plants()->blocks()[block].marks.values(),
                   again = restored.plants()->blocks()[block].marks.values();
        CHECK(std::ranges::equal(marks, again));
    }
    evo::testing::restore_and_compare(world, settings, 30, [](bool same) { REQUIRE(same); });
}
