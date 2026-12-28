#include "evo/application.h"
#include "evo/open_world.h"
#include "evo/territories.h"
#include "evo/zoom_levels.h"
#include "test_worlds.h"

#include <kinetra/view/camera.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

using namespace evo::testing;

namespace {
using kinetra::Vec2;

constexpr std::array<Vec2, 4> viewports{{{360, 800}, {844, 390}, {1280, 800}, {1920, 1080}}};

evo::World two_tribes(Vec2 one, Vec2 other) {
    const std::vector<evo::Founder> founders{{steady(0, 0), 0}, {steady(0, 0), 1}};
    return with_creature_at(with_creature_at(evo::World{bare(2, 0), 3, founders}, 0, one), 1, other);
}

struct Watched {
    explicit Watched(evo::World world, Vec2 viewport = {1280, 800}) : application(std::move(world)) {
        camera.viewport = viewport;
        application.time().set_paused(true);
        application.advance(0, {}, camera);
    }
    void ask(evo::ZoomLevel level) {
        evo::Commands commands;
        commands.level = level;
        application.advance(0, commands, camera);
    }
    void pass(double seconds) {
        for (double passed = 0; passed < seconds; passed += 1.0 / 60)
            application.advance(1.0 / 60, {}, camera);
    }
    evo::ZoomLevel level() const { return evo::zoom_level_at(camera.pixels_per_unit); }

    evo::Application application;
    kinetra::Camera2D camera;
};

std::size_t explored_tiles(const evo::World &world) {
    const auto cells = world.open_terrain()->revealed();
    return static_cast<std::size_t>(std::ranges::count_if(cells, [&](const auto cell) {
        const auto *tile =
            world.open_terrain()->at(kinetra::grid_cell_center(cell, evo::OpenTerrain::tile_size));
        return tile && tile->explored;
    }));
}
}

TEST_CASE("coming closer the land gives way to the creatures and they to what one of them senses (#630)") {
    const auto far = evo::zoom_shares(1), close = evo::zoom_shares(400);
    CHECK(far.territory == 1);
    CHECK(far.creatures == 0);
    CHECK(far.rays == 0);
    CHECK(close.territory == 0);
    CHECK(close.creatures == 1);
    CHECK(close.rays == 1);
    auto before = far;
    auto level = evo::ZoomLevel::world;
    for (float zoom = 1; zoom < 400; zoom *= 1.05f) {
        CAPTURE(zoom);
        const auto shares = evo::zoom_shares(zoom);
        CHECK(shares.territory <= before.territory);
        CHECK(shares.creatures >= before.creatures);
        CHECK(shares.rays >= before.rays);
        CHECK(before.territory - shares.territory < 0.15f);
        CHECK(shares.creatures - before.creatures < 0.15f);
        CHECK(shares.rays - before.rays < 0.15f);
        CHECK(shares.territory + shares.creatures >= 0.9f);
        CHECK(evo::zoom_level_at(zoom) >= level);
        level = evo::zoom_level_at(zoom);
        before = shares;
    }
    CHECK(level == evo::ZoomLevel::creature);
    CHECK(evo::zoom_level_label(evo::ZoomLevel::world) == "WORLD");
    CHECK(evo::zoom_level_label(evo::ZoomLevel::camp) == "CAMP");
    CHECK(evo::zoom_level_label(evo::ZoomLevel::creature) == "CREATURE");
}

TEST_CASE("each level's own zoom reads as that level in every window (#630)") {
    const evo::WorldSettings rules;
    evo::Creature creature;
    for (const auto viewport : viewports)
        for (const float size : {evo::size_range[0], 1.f, evo::size_range[1]}) {
            CAPTURE(viewport.x);
            CAPTURE(size);
            creature.body.size = size;
            CHECK(evo::zoom_level_at(evo::camp_zoom(rules, viewport)) == evo::ZoomLevel::camp);
            const float near = evo::creature_zoom(rules, creature, viewport);
            CHECK(evo::zoom_level_at(near) == evo::ZoomLevel::creature);
            CHECK(near <= evo::closest_zoom(rules, viewport));
        }
}

TEST_CASE("the closest zoom lets one creature fill more than half of the view (#630)") {
    const evo::WorldSettings rules;
    for (const auto viewport : viewports) {
        const float across = 2 * rules.creature_radius * evo::closest_zoom(rules, viewport);
        CHECK(across > 0.5f * std::min(viewport.x, viewport.y));
        CHECK(across < std::min(viewport.x, viewport.y));
    }
}

TEST_CASE("each tribe holds the land around its own, with a border halfway between equals (#630)") {
    const Vec2 west{-6, 0}, east{6, 0};
    const auto world = two_tribes(west, east);
    const auto lands = evo::territories(world);
    REQUIRE(lands.tribes.size() == 2);
    CHECK(lands.holder(west) == std::uint8_t{0});
    CHECK(lands.holder(east) == std::uint8_t{1});
    CHECK_FALSE(lands.holder(west + Vec2{0, 1.1f * evo::grazer_influence_reach}));
    CHECK_FALSE(lands.holder({5000, 0}));
    for (const auto &land : lands.tribes) {
        CHECK_FALSE(land.whole.empty());
        CHECK_FALSE(land.border.empty());
        CHECK(kinetra::distance(land.heart, land.tribe == 0 ? west : east) <= evo::overlay_cell);
        int between = 0;
        for (const auto &[from, to] : land.border)
            for (const auto point : {from, to})
                if (std::abs(point.x) < 2 && std::abs(point.y) < 4) {
                    ++between;
                    CHECK(std::abs(point.x) < 0.05f);
                }
        CHECK(between > 0);
        for (const auto &area : land.whole)
            CHECK(lands.holder(area.center()) == land.tribe);
    }
}

TEST_CASE("two tribes on one spot leave its land to one of them (#630)") {
    const auto world = two_tribes({0, 0}, {0, 0});
    const auto lands = evo::territories(world);
    REQUIRE(lands.tribes.size() == 1);
    CHECK(lands.holder({0, 0}) == lands.tribes[0].tribe);
}

TEST_CASE("a camp holds the land around it when its tribe is away, and an empty world has no land (#630)") {
    const auto world = industry();
    REQUIRE_FALSE(world.camps().empty());
    const auto &camp = world.camps()[0];
    const auto lands = evo::territories(world);
    const float beyond_grazers = 0.6f * evo::camp_influence_reach;
    CHECK(lands.holder(camp.center) == camp.tribe);
    CHECK(lands.holder(camp.center + Vec2{0, beyond_grazers}) == camp.tribe);

    const auto empty = evo::territories(
        evo::World{bare(0, 1), 3, std::vector<evo::Founder>{{chaser(), 0, evo::Role::hunter}}});
    CHECK(empty.influence.empty());
    CHECK(empty.tribes.empty());
    CHECK_FALSE(empty.holder({0, 0}));
}

TEST_CASE("the land of the stored open world's tribes lies apart, repeats and changes nothing (#630)") {
    const auto world = evo::stored_open_world();
    const auto before = pulse(world);
    const auto lands = evo::territories(world), again = evo::territories(world);
    CHECK(pulse(world) == before);
    CHECK(lands.tribes.size() >= 3);
    REQUIRE(lands.tribes.size() == again.tribes.size());
    for (std::size_t tribe = 0; tribe < lands.tribes.size(); ++tribe) {
        const auto &land = lands.tribes[tribe], &same = again.tribes[tribe];
        CHECK(land.tribe == same.tribe);
        CHECK(land.border == same.border);
        bool own = true;
        for (const auto &area : land.whole)
            own = own && lands.holder(area.min + Vec2{0.01f, 0.01f}) == land.tribe &&
                  lands.holder(area.max - Vec2{0.01f, 0.01f}) == land.tribe;
        CHECK(own);
    }
    CHECK(lands.influence[0].strength.size() <= evo::overlay_cell_limit);
}

TEST_CASE("a ray in each direction ends at the nearest thing its sense feels (#630)") {
    const std::vector<evo::Founder> founders{
        {steady(0, 0), 0}, {steady(0, 0), 0}, {chaser(), 1, evo::Role::hunter}};
    auto world = evo::World{bare(2, 1), 3, founders};
    world = with_creature_at(world, 0, {0, 0});
    world = with_creature_at(world, 1, {2, 0.6f});
    world = with_creature_at(world, 2, {-2, 0.6f});
    const auto &creature = world.creatures()[0];
    const auto rays = evo::sense_rays(world, creature, {0, 0}, creature.facing);
    REQUIRE(rays.size() >= 8);
    const float reach = world.settings().creature_radius * (1 + world.settings().sense.radii);
    int neighbors = 0, hunters = 0, still = 0;
    for (std::size_t sector = 0; sector < 8; ++sector) {
        const auto &ray = rays[sector];
        const float length = kinetra::length(ray.to);
        CHECK(length <= reach * 1.3f);
        neighbors += ray.kind == evo::SenseRayKind::neighbor && ray.to.x > 0 && length < 3;
        hunters += ray.kind == evo::SenseRayKind::hunter && ray.to.x < 0 && length < 3;
        still += ray.kind == evo::SenseRayKind::nothing;
    }
    CHECK(neighbors == 1);
    CHECK(hunters == 1);
    CHECK(still == 6);
}

TEST_CASE("one tap on WORLD glides out until the whole explored land lies in the window (#630)") {
    for (const auto viewport : viewports) {
        CAPTURE(viewport.x);
        Watched watched(evo::stored_open_world(), viewport);
        const auto land = evo::explored_land(watched.application.world());
        const auto tiles = explored_tiles(watched.application.world());
        const float start = watched.camera.pixels_per_unit;
        watched.ask(evo::ZoomLevel::world);
        CHECK(watched.application.gliding());
        watched.pass(0.3);
        CHECK(watched.camera.pixels_per_unit < start);
        CHECK(watched.application.gliding());
        watched.pass(3);
        CHECK_FALSE(watched.application.gliding());
        CHECK(watched.level() == evo::ZoomLevel::world);
        CHECK(evo::camera_view(watched.camera).overlaps({land.min, land.min}));
        CHECK(evo::camera_view(watched.camera).overlaps({land.max, land.max}));
        CHECK_FALSE(watched.application.tribe_lands().tribes.empty());
        const auto after = explored_tiles(watched.application.world());
        watched.pass(0.5);
        CHECK(explored_tiles(watched.application.world()) == after);
        CHECK(after >= tiles);
        CHECK(after < tiles + 200);
    }
}

TEST_CASE("CAMP glides to the camp nearest to the view, and keeps who is chosen (#630)") {
    Watched watched(evo::stored_open_world());
    auto &application = watched.application;
    const auto chosen = application.world().creatures()[0].id;
    application.follow(chosen);
    const auto &camps = application.world().camps();
    REQUIRE(camps.size() > 1);
    const auto &there = camps[camps.size() / 2];
    evo::Commands look;
    look.look_at = there.center + Vec2{0.5f, 0};
    application.advance(0, look, watched.camera);
    watched.ask(evo::ZoomLevel::camp);
    watched.pass(3);
    CHECK(watched.level() == evo::ZoomLevel::camp);
    CHECK(kinetra::distance(watched.camera.position, there.center) < 0.01f);
    CHECK_FALSE(application.camera_locked());
    REQUIRE(application.selected());
    CHECK(application.selected()->id == chosen);
}

TEST_CASE("CREATURE glides to the one that is chosen, else to the nearest, and follows it (#630)") {
    for (const bool choose : {false, true}) {
        CAPTURE(choose);
        Watched watched(evo::stored_open_world());
        auto &application = watched.application;
        const auto &creatures = application.world().creatures();
        const auto nearest = std::ranges::min_element(creatures, {}, [&](const evo::Creature &creature) {
            return kinetra::distance(creature.position, watched.camera.position);
        });
        const auto expected = choose ? creatures.back().id : nearest->id;
        if (choose)
            application.follow(expected);
        watched.ask(evo::ZoomLevel::creature);
        watched.pass(3);
        CHECK(watched.level() == evo::ZoomLevel::creature);
        REQUIRE(application.selected());
        CHECK(application.selected()->id == expected);
        CHECK(application.camera_locked());
        CHECK(kinetra::distance(watched.camera.position,
                                application.drawn(*application.selected()).position) < 0.01f);
        const auto *close = application.creature_up_close(watched.camera);
        REQUIRE(close);
        CHECK(close->id == expected);
        const float fills = 2 * application.world().settings().creature_radius * close->body.size *
                            watched.camera.pixels_per_unit / watched.camera.viewport.y;
        CHECK(fills > 0.3f);
    }
}

TEST_CASE("CREATURE keeps up with one that walks while the view glides (#630)") {
    Watched watched(evo::stored_open_world());
    watched.application.time().set_paused(false);
    watched.ask(evo::ZoomLevel::creature);
    REQUIRE(watched.application.selected());
    const auto id = watched.application.selected()->id;
    watched.pass(2.5);
    REQUIRE(watched.application.selected());
    CHECK(watched.application.selected()->id == id);
    CHECK_FALSE(watched.application.gliding());
    CHECK(kinetra::distance(watched.camera.position,
                            watched.application.drawn(*watched.application.selected()).position) < 0.5f);
}

TEST_CASE("the player's own zoom, pan or choice ends a glide where it is (#630)") {
    Watched watched(evo::stored_open_world());
    std::vector<evo::Commands> own(4);
    own[0].zoom_steps = 1;
    own[1].pan = {1, 0};
    own[2].drag = {5, 0};
    own[3].look_at = Vec2{3, 3};
    for (std::size_t which = 0; which < own.size(); ++which) {
        CAPTURE(which);
        watched.ask(evo::ZoomLevel::camp);
        watched.pass(3);
        watched.ask(evo::ZoomLevel::world);
        watched.pass(0.4);
        REQUIRE(watched.application.gliding());
        const float zoom = watched.camera.pixels_per_unit;
        watched.application.advance(1.0 / 60, own[which], watched.camera);
        CHECK_FALSE(watched.application.gliding());
        CHECK(watched.camera.pixels_per_unit == doctest::Approx(zoom).epsilon(0.25));
        const float left = watched.camera.pixels_per_unit;
        watched.pass(0.5);
        CHECK(watched.camera.pixels_per_unit == left);
    }
}

TEST_CASE("with calm motion a level is there at once (#630)") {
    Watched watched(evo::stored_open_world());
    watched.application.calm = true;
    for (const auto level : evo::zoom_levels) {
        watched.ask(level);
        watched.pass(0.01);
        CHECK_FALSE(watched.application.gliding());
        CHECK(watched.level() == level);
    }
}

TEST_CASE("a bounded habitat keeps its farthest zoom and lets a creature come as close (#630)") {
    const std::vector<evo::Founder> founders{{steady(0, 0), 0}};
    evo::Application application(evo::World{bare(1, 0), 3, founders});
    for (const auto viewport : viewports) {
        const auto limits = application.zoom_limits(viewport);
        const float fit = application.fit_zoom(viewport);
        CHECK(limits.minimum == doctest::Approx(fit / 2));
        CHECK(limits.maximum ==
              doctest::Approx(std::max(fit, evo::closest_zoom(application.world().settings(), viewport))));
    }
}
