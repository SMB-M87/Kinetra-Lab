#include "evo/application.h"
#include "evo/migrations.h"
#include "evo/open_world.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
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
