#include "evo/world.h"

#include "kinetra_lab/testing/test_support.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::chaser;
using evo::testing::run;

constexpr std::size_t wood = 0, stone = 1;
constexpr std::uint8_t fire = static_cast<std::uint8_t>(evo::Craft::fire);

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
    return settings;
}

/// A chaser that brakes: a third hidden unit feels its speed and pushes back, weaker than
/// the pull of an attractor, so it comes to rest where nothing draws it.
evo::Brain resting_chaser() {
    auto genome = chaser().genome();
    constexpr std::size_t inputs = evo::senses::count + 1, outputs = inputs * evo::hidden_count;
    genome[2 * inputs + evo::senses::speed] = 4;
    genome[outputs + 2] = -2;
    return evo::Brain(genome);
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
    CHECK(evo::census(never).knowing_fire == 0);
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
    CHECK(evo::census(always).knowing_fire >= 1);
    CHECK(evo::census(always).fires == 1);
    CHECK(evo::census(always).camps == 1);
    REQUIRE(always.chronicle().size() == 3);
    CHECK(always.chronicle()[0].kind == evo::EventKind::camp_founded);
    CHECK(always.chronicle()[1].kind == evo::EventKind::fire_found);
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

TEST_CASE("a grazer learns fire in the light of a fire of its tribe, and no other tribe does") {
    // Tribe 0 holds a line that knows fire and one that does not; tribe 1 stands still.
    int strangers_in_light = 0;
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        auto settings = settlers(8);
        settings.half_extents = {9, 9};
        settings.discovery_chance = 0;
        const std::vector<evo::Founder> founders{{chaser(), 0, evo::Role::grazer, evo::Handicap::none, fire},
                                                 {chaser(), 0},
                                                 {evo::Brain{}, 1},
                                                 {evo::Brain{}, 1}};
        evo::World world(settings, seed, founders);
        CHECK(evo::census(world).knowing_fire == 2);
        const auto all_know = [&] { return evo::census(world).knowing_fire == 4; };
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
    CHECK(evo::census(world).knowing_fire == world.creatures().size());

    const std::vector<evo::Founder> unknowing{{chaser(), 0}};
    evo::World plain(settings, 9, unknowing);
    REQUIRE(run_until(plain, 120, [&] { return plain.tally().births >= 20; }));
    CHECK(evo::census(plain).knowing_fire == 0);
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

TEST_CASE("a settling world is the same from the same seed, and the recorded one on every platform") {
    evo::WorldSettings settings;
    settings.settling = true;
    settings.discovery_chance = 0.2f;
    const std::vector<evo::Founder> founders{{chaser(), 0}};
    evo::World first(settings, 11, founders), second(settings, 11, founders), other(settings, 12, founders);
    run(first, 1800);
    run(second, 1800);
    run(other, 1800);
    CHECK(fingerprint(first) == fingerprint(second));
    CHECK(fingerprint(first) != fingerprint(other));
    CHECK(first.tally().delivered > 0);
    CHECK(first.camps().size() > 1);
    // Recorded on Linux with GCC; the same on every platform CI builds.
    CHECK(fingerprint(first) == 2869347569799346590u);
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
