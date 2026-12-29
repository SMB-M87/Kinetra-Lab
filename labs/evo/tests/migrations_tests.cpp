#include "evo/application.h"
#include "evo/migrations.h"
#include "evo/open_world.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

using namespace evo::testing;

namespace {
using evo::Migration;
using evo::Migrations;
using kinetra::Vec2;

struct Family {
    explicit Family(int members, Vec2 home = {0, 0}, evo::Habitat habitat = evo::Habitat::open,
                    bool born = true)
        : world(settled(members, home, habitat)) {
        migrations.observe(world);
        REQUIRE(world.creatures().size() == 1);
        if (born)
            grow(home);
    }

    static evo::World settled(int members, Vec2 home, evo::Habitat habitat) {
        auto settings = calm(1, members);
        settings.habitat = habitat;
        settings.half_extents = {64, 16};
        settings.lifespan = 100000;
        return with_creature_at(evo::World{settings, 3, std::vector<evo::Founder>{{steady(0, 0), 1}}}, 0,
                                home);
    }
    void grow(Vec2 place) {
        world = with_energy(world, 0, world.settings().breed_energy * 40);
        pass(4);
        REQUIRE(world.creatures().size() == std::size_t(world.settings().population_limit));
        gather(place);
    }
    void move(std::size_t member, Vec2 place) { world = with_creature_at(world, member, place); }
    void gather(Vec2 place) {
        for (std::size_t member = 0; member < world.creatures().size(); ++member)
            move(member, place + Vec2{0, 2 * float(member)});
    }
    void pass(int seconds) {
        for (int second = 0; second < seconds; ++second) {
            run(world, evo::ticks_per_second(world.settings()));
            migrations.observe(world);
        }
    }
    std::span<const Migration> shown() const { return migrations.shown(); }

    evo::World world;
    Migrations migrations;
};
}

TEST_CASE("a family of four that went the same way is one migration, from its ancestor's place (#630)") {
    Family family(4);
    family.pass(1);
    CHECK(family.shown().empty());
    family.gather({45, 0});
    family.pass(1);
    REQUIRE(family.shown().size() == 1);
    const auto &migration = family.shown()[0];
    CHECK(migration.tribe == 1);
    CHECK(migration.grazers == 4);
    CHECK(kinetra::length(migration.from) < 1);
    CHECK(kinetra::length(migration.to - Vec2{45, 3}) < 1);
    CHECK(migration.began == family.world.seconds());
    CHECK_FALSE(migration.ended);
}

TEST_CASE("too few, too near or each its own way is no migration (#630)") {
    Family few(3);
    few.gather({60, 0});
    few.pass(1);
    CHECK(few.shown().empty());

    Family near(4);
    near.gather({30, 0});
    near.pass(1);
    CHECK(near.shown().empty());

    Family apart(4);
    const std::vector<Vec2> places{{60, 60}, {60, -60}, {60, 60}, {60, -60}};
    for (std::size_t member = 0; member < places.size(); ++member)
        apart.move(member, places[member]);
    apart.pass(1);
    CHECK(apart.shown().empty());

    Family bounded(4, {-50, 0}, evo::Habitat::meadow);
    bounded.gather({10, 0});
    bounded.pass(1);
    CHECK(bounded.shown().empty());
}

TEST_CASE("a migration goes on a little below what it began with, and then fades out (#630)") {
    Family family(4);
    family.gather({45, 0});
    family.pass(1);
    REQUIRE(family.shown().size() == 1);
    const double began = family.shown()[0].began;
    CHECK(Migrations::strength(family.shown()[0], began) == 0);
    CHECK(Migrations::strength(family.shown()[0], began + 1) == doctest::Approx(0.5));
    CHECK(Migrations::strength(family.shown()[0], began + 60) == 1);

    family.gather({32, 0});
    family.pass(3);
    REQUIRE(family.shown().size() == 1);
    CHECK(family.shown()[0].began == began);
    CHECK_FALSE(family.shown()[0].ended);
    CHECK(family.shown()[0].to.x == doctest::Approx(32).epsilon(0.05));

    family.gather({20, 0});
    family.pass(1);
    REQUIRE(family.shown().size() == 1);
    const auto ending = family.shown()[0];
    REQUIRE(ending.ended);
    CHECK(ending.to.x == doctest::Approx(32).epsilon(0.05));
    CHECK(Migrations::strength(ending, *ending.ended) == 1);
    CHECK(Migrations::strength(ending, *ending.ended + 1) == doctest::Approx(0.5));
    CHECK(Migrations::strength(ending, *ending.ended + 2) == 0);
    family.pass(2);
    CHECK(family.shown().empty());
}

TEST_CASE("a family on its way keeps its one arrow while the two minutes slide along (#630)") {
    Family family(4, {0, 0}, evo::Habitat::open, false);
    const auto place = [](int step) { return Vec2{float(8 * step), 0}; };
    int step = 1;
    for (; step <= 13; ++step) {
        family.gather(place(step));
        family.pass(10);
        CHECK(family.shown().empty());
    }
    family.grow(place(step));
    family.pass(1);
    REQUIRE(family.shown().size() == 1);
    const auto first = family.shown()[0];
    for (; step <= 24; ++step) {
        family.gather(place(step));
        family.pass(10);
        REQUIRE(family.shown().size() == 1);
        const auto &migration = family.shown()[0];
        CHECK(migration.began == first.began);
        CHECK_FALSE(migration.ended);
        CHECK(migration.to.x - migration.from.x <= 8 * 13);
    }
    CHECK(family.shown()[0].from.x > first.from.x + 50);
}

TEST_CASE("two minutes after a family arrived its arrow is gone (#630)") {
    Family family(4);
    family.gather({45, 0});
    family.pass(100);
    CHECK(family.shown().size() == 1);
    family.pass(25);
    CHECK(family.shown().empty());
}

TEST_CASE("the stored open world's migrations repeat and leave the world as it was (#630)") {
    auto world = evo::stored_open_world(), alone = evo::stored_open_world();
    Migrations one, other;
    std::size_t most = 0;
    for (int second = 0; second < 32; ++second) {
        run(world, evo::ticks_per_second(world.settings()));
        run(alone, evo::ticks_per_second(alone.settings()));
        one.observe(world);
        other.observe(alone);
        most = std::max(most, one.shown().size());
        REQUIRE(one.shown().size() == other.shown().size());
        for (std::size_t index = 0; index < one.shown().size(); ++index) {
            CHECK(one.shown()[index].from == other.shown()[index].from);
            CHECK(one.shown()[index].to == other.shown()[index].to);
        }
    }
    CHECK(most > 0);
    CHECK(most < 20);
    CHECK(world.fingerprint() == alone.fingerprint());
}

TEST_CASE("an application watches the migrations and forgets them when its world begins again (#630)") {
    evo::Application application(evo::stored_open_world());
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    for (int step = 0; step < 240 && application.migrations().shown().empty(); ++step)
        application.advance(0.25, {}, camera);
    REQUIRE_FALSE(application.migrations().shown().empty());
    application.restart();
    CHECK(application.migrations().shown().empty());
}

TEST_CASE("a family's migration begins past 40 units, and goes on past 28 but not under it (#630)") {
    Family family(4);
    family.gather({39, 0});
    family.pass(1);
    CHECK(family.shown().empty());
    family.gather({41, 0});
    family.pass(1);
    REQUIRE(family.shown().size() == 1);
    CHECK_FALSE(family.shown()[0].ended);
    family.gather({29, 0});
    family.pass(1);
    REQUIRE(family.shown().size() == 1);
    CHECK_FALSE(family.shown()[0].ended);
    family.gather({27, 0});
    family.pass(1);
    REQUIRE(family.shown().size() == 1);
    CHECK(family.shown()[0].ended);
}

TEST_CASE("children arrive from where their ancestor stood, also when it died on the way (#630)") {
    Family family(5);
    const auto ancestor = family.world.creatures()[0].id;
    family.world = with_last_days(family.world, {{0, evo::Cause::aged}});
    family.pass(1);
    REQUIRE(std::ranges::none_of(family.world.creatures(),
                                 [&](const auto &creature) { return creature.id == ancestor; }));
    family.gather({45, 0});
    family.pass(1);
    REQUIRE(family.shown().size() == 1);
    CHECK(kinetra::length(family.shown()[0].from) < 1);
    CHECK(family.shown()[0].grazers == family.world.creatures().size());
}

TEST_CASE("an arrow goes on for the last two of a family and ends with one (#630)") {
    Family family(4);
    for (std::size_t member = 0; member < 4; ++member)
        family.world = with_energy(family.world, member, family.world.settings().breed_energy / 2);
    family.gather({45, 0});
    family.pass(1);
    REQUIRE(family.shown().size() == 1);
    family.world = with_last_days(family.world, {{0, evo::Cause::aged}, {1, evo::Cause::aged}});
    family.pass(1);
    REQUIRE(family.world.creatures().size() == 2);
    REQUIRE(family.shown().size() == 1);
    CHECK_FALSE(family.shown()[0].ended);
    CHECK(family.shown()[0].grazers == 2);
    family.world = with_last_days(family.world, {{0, evo::Cause::aged}});
    family.pass(1);
    REQUIRE(family.world.creatures().size() == 1);
    REQUIRE(family.shown().size() == 1);
    CHECK(family.shown()[0].ended);
}

namespace {
evo::WorldSettings open_and_calm(int grazers, int most) {
    auto settings = calm(grazers, most);
    settings.habitat = evo::Habitat::open;
    settings.lifespan = 100000;
    return settings;
}
}

TEST_CASE("two families that end at one place have an arrow each, from their own home and tribe (#630)") {
    const auto settings = open_and_calm(2, 10);
    evo::World world{settings, 3, std::vector<evo::Founder>{{steady(0, 0), 1}, {steady(0, 0), 2}}};
    const std::vector<Vec2> homes{{-50, 0}, {50, 0}};
    std::vector<std::uint8_t> tribes;
    for (std::size_t family = 0; family < homes.size(); ++family) {
        world = with_creature_at(world, family, homes[family]);
        world = with_energy(world, family, settings.breed_energy * 40);
        tribes.push_back(world.creatures()[family].tribe);
    }
    REQUIRE(tribes[0] != tribes[1]);
    Migrations migrations;
    migrations.observe(world);
    for (int second = 0; second < 4; ++second) {
        run(world, evo::ticks_per_second(settings));
        migrations.observe(world);
    }
    CHECK(migrations.shown().empty());
    for (std::size_t member = 0; member < world.creatures().size(); ++member)
        world = with_creature_at(world, member, {0, 2 * float(member)});
    run(world, evo::ticks_per_second(settings));
    migrations.observe(world);
    REQUIRE(migrations.shown().size() == 2);
    for (std::size_t family = 0; family < homes.size(); ++family) {
        CAPTURE(family);
        const auto arrow = std::ranges::find(migrations.shown(), tribes[family], &Migration::tribe);
        REQUIRE(arrow != migrations.shown().end());
        CHECK(kinetra::distance(arrow->from, homes[family]) < 1);
        CHECK(arrow->grazers ==
              std::size_t(std::ranges::count(world.creatures(), tribes[family], &evo::Creature::tribe)));
    }
}

TEST_CASE("hunters that moved together are no migration (#630)") {
    auto settings = open_and_calm(0, 5);
    settings.hunters = 1;
    Family family(5);
    family.world = evo::World{
        settings, 3, std::vector<evo::Founder>{{steady(0, 0), 1}, {steady(0, 0), 2, evo::Role::hunter}}};
    REQUIRE(family.world.creatures().size() == 1);
    family.move(0, {0, 0});
    family.migrations.clear();
    family.migrations.observe(family.world);
    family.world = with_energy(family.world, 0, settings.breed_energy * 40);
    family.pass(4);
    REQUIRE(family.world.creatures().size() >= 4);
    REQUIRE(std::ranges::all_of(family.world.creatures(),
                                [](const auto &creature) { return creature.role == evo::Role::hunter; }));
    family.gather({45, 0});
    family.pass(1);
    CHECK(family.shown().empty());
}

TEST_CASE("a family the hand carried away did not migrate, nor did the children of one it carried (#630, "
          "#694)") {
    const auto settings = open_and_calm(1, 4);
    const auto begun = with_energy(
        with_creature_at(evo::World{settings, 3, std::vector<evo::Founder>{{steady(0, 0), 1}}}, 0, {0, 0}), 0,
        settings.breed_energy * 40);
    for (const bool born : {false, true}) {
        CAPTURE(born);
        evo::Application application(begun);
        application.set_view(evo::View::lab);
        application.time().set_paused(false);
        kinetra::Camera2D camera;
        camera.viewport = {1280, 800};
        const auto pass = [&](int seconds) {
            for (int step = 0; step < 4 * seconds; ++step)
                application.advance(0.25, {}, camera);
        };
        const auto carry = [&](std::uint32_t id) {
            for (int step = 0; step < 40; ++step) {
                const Vec2 place{50, 3 * float(step)};
                if (!application.touch_refusal(evo::HandTool::move, place, id).empty())
                    continue;
                application.touch(evo::HandTool::move, place, id);
                return true;
            }
            return false;
        };
        if (born)
            pass(4);
        std::vector<std::uint32_t> carried;
        for (const auto &creature : application.world().creatures())
            carried.push_back(creature.id);
        REQUIRE(carried.size() == (born ? 4 : 1));
        for (const auto id : carried)
            REQUIRE(carry(id));
        pass(4);
        REQUIRE(application.world().creatures().size() == 4);
        REQUIRE(std::ranges::all_of(application.world().creatures(),
                                    [](const auto &creature) { return creature.position.x > 45; }));
        CHECK(application.migrations().shown().empty());
    }
}

TEST_CASE("a parent carried away between a birth and the next second leaves its child where it was born "
          "(#630, #694)") {
    Family family(5, {0, 0}, evo::Habitat::open, false);
    const auto rich = family.world.settings().breed_energy * 40;
    const auto second = std::uint64_t(evo::ticks_per_second(family.world.settings()));
    family.world = with_energy(family.world, 0, rich);
    for (std::uint64_t tick = 0; tick < 10 * second && family.world.creatures().size() == 1; ++tick) {
        run(family.world, 1);
        family.migrations.observe(family.world);
    }
    REQUIRE(family.world.creatures().size() == 2);
    REQUIRE(family.world.ticks() % second != 0);
    const auto parent = family.world.creatures()[0].id;
    REQUIRE(family.world.creatures()[1].parent == parent);
    REQUIRE(family.world.move_creature(parent, {60, 0}));
    family.migrations.carried(family.world, parent);
    family.world = with_energy(family.world, 0, family.world.settings().breed_energy / 2);
    family.world = with_energy(family.world, 1, family.world.settings().breed_energy / 2);
    run(family.world, int(second - family.world.ticks() % second));
    family.migrations.observe(family.world);
    REQUIRE(family.world.creatures().size() == 2);
    family.world = with_energy(family.world, 1, rich);
    for (std::uint64_t tick = 0; tick < 5 * second; ++tick) {
        run(family.world, 1);
        family.migrations.observe(family.world);
        CHECK(family.shown().empty());
    }
    REQUIRE(family.world.creatures().size() == 5);
    REQUIRE(std::ranges::count_if(family.world.creatures(), [](const auto &creature) {
                return kinetra::length(creature.position) < 10;
            }) == 4);
}
