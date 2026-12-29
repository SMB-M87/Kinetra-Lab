#include "evo/application.h"
#include "evo/destination.h"
#include "evo/newcomer.h"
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
#include <map>
#include <span>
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
    std::vector<evo::Commands> own(6);
    own[0].zoom_steps = 1;
    own[1].pan = {1, 0};
    own[2].drag = {5, 0};
    own[3].look_at = Vec2{3, 3};
    own[4].choose.emplace(watched.application.world().creatures().front().id);
    own[5].select = watched.application.world().creatures().back().position;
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

TEST_CASE("following a creature ends a glide to WORLD, so a newcomer stays in view (#630)") {
    Watched watched(evo::stored_open_world());
    auto &application = watched.application;
    watched.ask(evo::ZoomLevel::world);
    watched.pass(0.2);
    REQUIRE(application.gliding());
    const auto &creatures = application.world().creatures();
    const auto grazer = std::ranges::find(creatures, evo::Role::grazer, &evo::Creature::role);
    REQUIRE(grazer != creatures.end());
    REQUIRE(evo::let_in(application, evo::newcomer_text("Yara", *grazer)).empty());
    CHECK_FALSE(application.gliding());
    watched.camera.pixels_per_unit = evo::Application::line_zoom;
    application.zoom.observe(watched.camera);
    watched.pass(2);
    CHECK(watched.camera.pixels_per_unit == evo::Application::line_zoom);
    CHECK(application.camera_locked());
    CHECK(application.selected_name() == "Yara");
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

namespace {
struct Outside {
    std::vector<std::pair<int, int>> revealed;
    std::uint64_t life{};
    bool operator==(const Outside &) const = default;
};

Outside outside_of(const evo::World &world) {
    Outside found{.revealed = {}, .life = pulse(world)};
    for (const auto cell : world.open_terrain()->revealed())
        found.revealed.emplace_back(cell.row, cell.column);
    return found;
}

evo::World far_apart(Vec2 one, Vec2 other) {
    auto settings = bare(2, 0);
    settings.habitat = evo::Habitat::open;
    const std::vector<evo::Founder> founders{{steady(0, 0), 0}, {steady(0, 0), 1}};
    return with_creature_at(with_creature_at(evo::World{settings, 3, founders}, 0, one), 1, other);
}

bool inside(std::span<const Vec2> outline, Vec2 point) {
    bool left = false, right = false;
    for (std::size_t corner = 0; corner < outline.size(); ++corner) {
        const auto from = outline[corner], to = outline[(corner + 1) % outline.size()];
        const float side = kinetra::cross(to - from, point - from);
        left = left || side > -0.01f;
        right = right || side < 0.01f;
    }
    return left != right;
}

bool drawn_at(const evo::TribeTerritory &land, Vec2 point) {
    return std::ranges::any_of(land.whole, [&](const auto &area) { return area.overlaps({point, point}); }) ||
           std::ranges::any_of(land.pieces,
                               [&](const auto &piece) { return inside(piece.outline(), point); });
}
}

TEST_CASE("one tap on WORLD changes nothing in a paused world, with and without motion (#630)") {
    evo::WorldSettings growing;
    growing.habitat = evo::Habitat::open;
    growing.ecology = evo::Ecology::flow;
    growing.founders = 12;
    const std::vector<evo::Founder> founders{{chaser(), 0}};
    for (const bool plants : {false, true})
        for (const bool calm : {true, false}) {
            CAPTURE(plants);
            CAPTURE(calm);
            Watched watched(plants ? evo::World(growing, 7, founders) : evo::stored_open_world());
            watched.application.calm = calm;
            REQUIRE((watched.application.world().plants() != nullptr) == plants);
            const auto before = outside_of(watched.application.world());
            watched.ask(evo::ZoomLevel::world);
            watched.pass(3);
            REQUIRE(watched.level() == evo::ZoomLevel::world);
            const auto after = outside_of(watched.application.world());
            CHECK(after.revealed.size() == before.revealed.size());
            CHECK(after.life == before.life);
        }
}

TEST_CASE("looking around at CAMP explores the ground, and at WORLD it does not (#630)") {
    for (const auto level : {evo::ZoomLevel::camp, evo::ZoomLevel::world}) {
        CAPTURE(evo::zoom_level_label(level));
        Watched watched(evo::stored_open_world());
        watched.ask(level);
        watched.pass(3);
        const auto before = outside_of(watched.application.world());
        evo::Commands look;
        look.look_at = evo::explored_land(watched.application.world()).max + Vec2{900, 900};
        watched.application.advance(1.0 / 60, look, watched.camera);
        watched.pass(3);
        CHECK((outside_of(watched.application.world()) == before) == (level == evo::ZoomLevel::world));
    }
}

TEST_CASE("each tribe keeps its land however far apart the tribes live (#630)") {
    for (const float away : {40.f, 300.f, 700.f, 3000.f}) {
        CAPTURE(away);
        const Vec2 near{1, 2}, far{away, away};
        const auto lands = evo::territories(far_apart(near, far));
        CHECK(lands.tribes.size() == 2);
        CHECK(lands.holder(near) == std::uint8_t{0});
        CHECK(lands.holder(far) == std::uint8_t{1});
        for (const auto &land : lands.tribes) {
            std::map<std::pair<long, long>, int> ends;
            for (const auto &[from, to] : land.border)
                for (const auto end : {from, to})
                    ++ends[{std::lround(end.x * 100), std::lround(end.y * 100)}];
            CHECK_FALSE(ends.empty());
            CHECK(std::ranges::none_of(ends, [](const auto &end) { return end.second % 2 != 0; }));
        }
    }
}

TEST_CASE("the border of each tribe's land closes around its heart (#630)") {
    const auto lands = evo::territories(evo::stored_open_world());
    REQUIRE(lands.tribes.size() >= 2);
    for (const auto &land : lands.tribes) {
        CAPTURE(int{land.tribe});
        std::map<std::pair<long, long>, int> ends;
        for (const auto &[from, to] : land.border)
            for (const auto end : {from, to})
                ++ends[{std::lround(end.x * 100), std::lround(end.y * 100)}];
        CHECK_FALSE(ends.empty());
        CHECK(std::ranges::none_of(ends, [](const auto &end) { return end.second % 2 != 0; }));
        CHECK(lands.holder(land.heart) == land.tribe);
        CHECK(drawn_at(land, land.heart + Vec2{0.05f, 0.03f}));
    }
}

TEST_CASE("no spot is drawn as the land of two tribes (#630)") {
    const auto lands = evo::territories(evo::stored_open_world());
    REQUIRE(lands.tribes.size() >= 2);
    const float cell = lands.influence.front().strength.cell_size();
    int shared = 0;
    for (std::size_t one = 0; one < lands.tribes.size(); ++one)
        for (std::size_t other = one + 1; other < lands.tribes.size(); ++other)
            for (const auto &piece : lands.tribes[one].pieces)
                for (const auto &rival : lands.tribes[other].pieces) {
                    if (kinetra::distance(piece.corners[0], rival.corners[0]) > 1.5f * cell)
                        continue;
                    auto box = kinetra::Aabb{piece.corners[0], piece.corners[0]};
                    for (const auto corner : piece.outline())
                        box = box.merged({corner, corner});
                    const auto step = (box.max - box.min) / 16;
                    for (int row = 0; row < 16; ++row)
                        for (int column = 0; column < 16; ++column) {
                            const auto at = box.min + Vec2{(static_cast<float>(column) + 0.5f) * step.x,
                                                           (static_cast<float>(row) + 0.5f) * step.y};
                            if (!inside(piece.outline(), at) || !inside(rival.outline(), at))
                                continue;
                            if (shared++ == 0)
                                MESSAGE("tribes " << int{lands.tribes[one].tribe} << " and "
                                                  << int{lands.tribes[other].tribe} << " both at " << at.x
                                                  << ", " << at.y);
                        }
                }
    CHECK(shared == 0);
}

TEST_CASE("the line to a neighbor points at it, whichever way the creature faces it (#630)") {
    const std::vector<evo::Founder> founders{{steady(0, 0), 0}, {steady(0, 0), 0}};
    const auto alone = with_creature_at(evo::World{bare(2, 0), 3, founders}, 0, {0, 0});
    constexpr float sector = kinetra::radians(360.f / static_cast<float>(evo::senses::sectors));
    for (std::size_t turn = 0; turn < evo::senses::sectors; ++turn) {
        CAPTURE(turn);
        const auto facing = alone.creatures()[0].facing;
        const auto there = kinetra::rotated(facing, sector * (static_cast<float>(turn) + 0.3f)) * 2.f;
        const auto world = with_creature_at(alone, 1, there);
        const auto &creature = world.creatures()[0];
        const auto rays = evo::sense_rays(world, creature, creature.position, creature.facing);
        int lines = 0;
        for (const auto &ray : rays) {
            if (ray.kind != evo::SenseRayKind::neighbor)
                continue;
            ++lines;
            const auto along = kinetra::normalized(ray.to - ray.from);
            CHECK(kinetra::dot(along, kinetra::normalized(there)) > 0.9f);
            CHECK(kinetra::distance(ray.to, there) < 2 * world.settings().creature_radius);
        }
        CHECK(lines == 1);
    }
}

TEST_CASE("WORLD lets go of the followed creature for as long as it lasts, and CREATURE leads back (#630)") {
    Watched watched(evo::stored_open_world());
    auto &application = watched.application;
    const auto chosen = application.world().creatures().back().id;
    application.follow(chosen);
    watched.ask(evo::ZoomLevel::creature);
    watched.pass(3);
    watched.ask(evo::ZoomLevel::world);
    watched.pass(3);
    const auto place = watched.camera.position;
    application.time().set_paused(false);
    watched.pass(0.5);
    CHECK(watched.camera.position == place);
    CHECK(watched.level() == evo::ZoomLevel::world);
    application.time().set_paused(true);
    REQUIRE(application.selected());
    CHECK(application.selected()->id == chosen);
    watched.ask(evo::ZoomLevel::creature);
    watched.pass(3);
    REQUIRE(application.selected());
    CHECK(application.selected()->id == chosen);
    CHECK(kinetra::distance(watched.camera.position, application.drawn(*application.selected()).position) <
          0.01f);
}

TEST_CASE("a second tap on WORLD brings a view that was moved away back to the land (#630)") {
    Watched watched(evo::stored_open_world());
    watched.ask(evo::ZoomLevel::world);
    watched.pass(3);
    const auto place = watched.camera.position;
    const float zoom = watched.camera.pixels_per_unit;
    evo::Commands look;
    look.look_at = place + Vec2{400, -300};
    watched.application.advance(1.0 / 60, look, watched.camera);
    REQUIRE(kinetra::distance(watched.camera.position, place) > 100);
    watched.ask(evo::ZoomLevel::world);
    watched.pass(3);
    CHECK_FALSE(watched.application.gliding());
    CHECK(kinetra::distance(watched.camera.position, place) < 0.01f);
    CHECK(watched.camera.pixels_per_unit == zoom);
}

TEST_CASE("a glide ends at the same view at every frame rate (#630)") {
    for (const auto level : evo::zoom_levels) {
        CAPTURE(evo::zoom_level_label(level));
        Watched smooth(evo::stored_open_world()), slow(evo::stored_open_world());
        smooth.ask(level);
        smooth.pass(3);
        slow.ask(level);
        for (int frame = 0; frame < 6; ++frame)
            slow.application.advance(0.5, {}, slow.camera);
        CHECK_FALSE(slow.application.gliding());
        CHECK(slow.camera.pixels_per_unit == smooth.camera.pixels_per_unit);
        CHECK(kinetra::distance(slow.camera.position, smooth.camera.position) < 0.001f);
    }
}

TEST_CASE("each level is reached in the smallest and the largest window (#630)") {
    for (const auto viewport : {Vec2{240, 240}, Vec2{320, 568}, Vec2{3840, 2160}, Vec2{7680, 1000}}) {
        CAPTURE(viewport.x);
        Watched watched(evo::stored_open_world(), viewport);
        watched.application.calm = true;
        const auto limits = watched.application.zoom_limits(viewport);
        for (const auto level : evo::zoom_levels) {
            CAPTURE(evo::zoom_level_label(level));
            watched.ask(level);
            watched.pass(0.05);
            CHECK(watched.level() == level);
            CHECK(watched.camera.pixels_per_unit >= limits.minimum);
            CHECK(watched.camera.pixels_per_unit <= limits.maximum);
        }
    }
}

TEST_CASE("zooming out by hand explores no further than a view of twice the start area (#630)") {
    Watched halfway(evo::stored_open_world()), farthest(evo::stored_open_world());
    evo::Commands out;
    out.zoom_steps = -1;
    const float least = halfway.application.fit_zoom(halfway.camera.viewport) / 2;
    while (halfway.camera.pixels_per_unit > 1.2f * least) {
        halfway.application.advance(0, out, halfway.camera);
        farthest.application.advance(0, out, farthest.camera);
    }
    const auto known = outside_of(halfway.application.world()).revealed.size();
    for (int step = 0; step < 60; ++step)
        farthest.application.advance(0, out, farthest.camera);
    REQUIRE(farthest.level() == evo::ZoomLevel::world);
    CHECK(outside_of(farthest.application.world()).revealed.size() <= known + 8);
}

TEST_CASE("between the land and the bodies lies a region of dots, and the two give way smoothly (#630)") {
    const auto world = evo::stored_open_world();
    REQUIRE(evo::zoom_levels.size() == 4);
    CHECK(evo::zoom_level_label(evo::ZoomLevel::region) == "REGION");
    CHECK(evo::zoom_level_at(evo::region_zoom) == evo::ZoomLevel::region);
    CHECK(evo::zoom_shares(evo::region_zoom).territory == 0);
    const auto there = evo::creature_shares(world, evo::region_zoom);
    CHECK(there.dot == 1);
    CHECK(there.body == 0);
    auto before = evo::creature_shares(world, 1);
    CHECK(before.dot == 0);
    CHECK(before.body == 0);
    for (float zoom = 1; zoom < 60; zoom *= 1.05f) {
        CAPTURE(zoom);
        const auto shares = evo::creature_shares(world, zoom);
        CHECK(shares.body >= before.body);
        CHECK(std::abs(shares.dot - before.dot) < 0.2f);
        CHECK(shares.body - before.body < 0.2f);
        CHECK(shares.dot + shares.body == doctest::Approx(evo::zoom_shares(zoom).creatures));
        before = shares;
    }
    CHECK(before.dot == 0);
    CHECK(before.body == 1);
}

TEST_CASE(
    "a camp's light keeps its strength from WORLD to REGION, fades with the dots, and a bounded habitat "
    "has none (#630)") {
    const auto world = evo::stored_open_world();
    for (float zoom = 1; zoom <= evo::region_zoom; zoom += 0.25f) {
        CAPTURE(zoom);
        CHECK(evo::camp_light_share(world, zoom) == 1);
    }
    float before = 1;
    for (float zoom = evo::region_zoom; zoom < 12; zoom += 0.25f) {
        CAPTURE(zoom);
        const float share = evo::camp_light_share(world, zoom);
        CHECK(share <= before);
        CHECK(share == doctest::Approx(evo::creature_shares(world, zoom).dot));
        before = share;
    }
    CHECK(before == 0);
    auto settings = bare(1, 0);
    settings.half_extents = {32, 32};
    const std::vector<evo::Founder> founders{{steady(0, 0), 0}};
    CHECK(evo::camp_light_share(evo::World{settings, 3, founders}, evo::region_zoom) == 0);
}

TEST_CASE("a larger creature keeps its body from further away, and one in a bounded habitat always (#630)") {
    auto settings = bare(1, 0);
    const std::vector<evo::Founder> founders{{steady(0, 0), 0}};
    for (const float zoom : {0.5f, 2.f, evo::region_zoom, 30.f}) {
        CAPTURE(zoom);
        const auto shares = evo::creature_shares(evo::World{settings, 3, founders}, zoom);
        CHECK(shares.dot == 0);
        CHECK(shares.body == 1);
    }
    settings.habitat = evo::Habitat::open;
    settings.half_extents = {32, 32};
    settings.creature_radius = 2;
    const auto large = evo::creature_shares(evo::World{settings, 3, founders}, evo::region_zoom);
    CHECK(large.dot == 0);
    CHECK(large.body == 1);
}

TEST_CASE("REGION glides to the camp nearest to the view, from further out and from closer in, and keeps who "
          "is chosen (#630)") {
    for (const auto viewport : {Vec2{390, 844}, Vec2{1280, 800}})
        for (const auto from : {evo::ZoomLevel::world, evo::ZoomLevel::camp, evo::ZoomLevel::creature}) {
            CAPTURE(viewport.x);
            CAPTURE(evo::zoom_level_label(from));
            Watched watched(evo::stored_open_world(), viewport);
            watched.application.calm = true;
            auto &application = watched.application;
            const auto chosen = application.world().creatures().front().id;
            application.follow(chosen);
            watched.ask(from);
            watched.pass(0.05);
            const auto middle = watched.camera.position;
            const auto &camps = application.world().camps();
            const auto nearest = std::ranges::min_element(
                camps, {}, [&](const evo::Camp &camp) { return kinetra::distance(camp.center, middle); });
            REQUIRE(nearest != camps.end());
            watched.ask(evo::ZoomLevel::region);
            watched.pass(0.05);
            CHECK(watched.level() == evo::ZoomLevel::region);
            CHECK(watched.camera.pixels_per_unit == evo::region_zoom);
            CHECK(kinetra::distance(watched.camera.position, nearest->center) < 0.01f);
            CHECK_FALSE(application.camera_locked());
            REQUIRE(application.selected());
            CHECK(application.selected()->id == chosen);
        }
}

TEST_CASE("the bar names the four levels in one order as the view comes closer, WORLD until the land is at "
          "half and REGION until 7.5 pixels a unit (#630)") {
    CHECK(evo::zoom_level_at(4.2f) == evo::ZoomLevel::world);
    CHECK(evo::zoom_level_at(4.3f) == evo::ZoomLevel::region);
    CHECK(evo::zoom_level_at(7.4f) == evo::ZoomLevel::region);
    CHECK(evo::zoom_level_at(7.5f) == evo::ZoomLevel::camp);
    std::vector<evo::ZoomLevel> passed;
    for (float zoom = 0.2f; zoom < 400; zoom *= 1.02f)
        if (const auto level = evo::zoom_level_at(zoom); passed.empty() || passed.back() != level)
            passed.push_back(level);
    CHECK(std::ranges::equal(passed, evo::zoom_levels));
}

TEST_CASE("the stored world opens on REGION in an upright phone and on CAMP with whole bodies on a desktop "
          "(#630)") {
    const Watched phone(evo::stored_open_world(), {390, 844}), desktop(evo::stored_open_world());
    CHECK(phone.level() == evo::ZoomLevel::region);
    CHECK(desktop.level() == evo::ZoomLevel::camp);
    const auto shares = evo::creature_shares(desktop.application.world(), desktop.camera.pixels_per_unit);
    CHECK(shares.dot == 0);
    CHECK(shares.body == 1);
}

TEST_CASE("without a camp REGION glides to the creature nearest to the view, and lets go of the followed one "
          "(#630)") {
    auto settings = bare(2, 0);
    settings.habitat = evo::Habitat::open;
    settings.half_extents = {32, 32};
    const std::vector<evo::Founder> founders{{steady(0, 0), 0}, {steady(0, 0), 1}};
    const Vec2 near{12, 4}, far{-20, -10};
    Watched watched(with_creature_at(with_creature_at(evo::World{settings, 3, founders}, 0, far), 1, near));
    REQUIRE(watched.application.world().camps().empty());
    const auto followed = watched.application.world().creatures()[0].id;
    watched.application.follow(followed);
    watched.application.calm = true;
    watched.pass(0.05);
    REQUIRE(kinetra::distance(watched.camera.position, far) < 0.01f);
    watched.ask(evo::ZoomLevel::world);
    watched.pass(0.05);
    watched.camera.position = {9, 3};
    watched.ask(evo::ZoomLevel::region);
    watched.pass(0.05);
    CHECK(watched.camera.pixels_per_unit == evo::region_zoom);
    CHECK(kinetra::distance(watched.camera.position, near) < 0.01f);
    CHECK_FALSE(watched.application.camera_locked());
    REQUIRE(watched.application.selected());
    CHECK(watched.application.selected()->id == followed);
}

TEST_CASE("a brain shows with the lines of the senses, and only on a body large enough to read it (#630)") {
    CHECK(evo::brain_share(evo::rays_gone_zoom, 500) == 0);
    CHECK(evo::brain_share(evo::rays_whole_zoom, evo::brain_gone_pixels) == 0);
    CHECK(evo::brain_share(evo::rays_whole_zoom, evo::brain_whole_pixels) == 1);
    for (const float size : {0.25f, 0.5f, 1.f}) {
        CAPTURE(size);
        float before = 0;
        for (float zoom = evo::rays_gone_zoom; zoom < 500; zoom *= 1.02f) {
            CAPTURE(zoom);
            const float share = evo::brain_share(zoom, size * zoom);
            CHECK(share >= before);
            CHECK(share - before < 0.15f);
            CHECK(share <= evo::zoom_shares(zoom).rays);
            before = share;
        }
        CHECK(before == 1);
    }
}
