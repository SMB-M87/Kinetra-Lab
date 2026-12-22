#include "evo/application.h"
#include "evo/picking.h"
#include "evo/regions.h"

#include "kinetra_lab/testing/scene_views.h"
#include "test_worlds.h"

#include <kinetra/simulation/math3.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <set>
#include <string>
#include <tuple>
#include <vector>

using kinetra::Aabb;
using kinetra::Camera2D;
using kinetra::SceneCamera;
using kinetra::Vec2;
using kinetra_lab::testing::in_window;
using kinetra_lab::testing::scene_views;
using kinetra_lab::testing::tilted_views;

namespace {
constexpr std::array windows{Vec2{1280, 800}, Vec2{390, 844}};

struct Place {
    std::string name;
    evo::World world;
    Vec2 middle;
};

evo::WorldSettings with_everything(evo::Habitat habitat) {
    evo::WorldSettings settings;
    settings.habitat = habitat;
    settings.tools = habitat == evo::Habitat::rift;
    settings.settling = !settings.tools;
    settings.material_per_second = 8;
    return settings;
}

std::vector<Place> places() {
    const std::vector<evo::Founder> founders{{evo::testing::chaser(), 0}};
    std::vector<Place> all;
    const auto add = [&](const std::string &name, const evo::WorldSettings &settings, Vec2 middle) {
        evo::World world(settings, 7, founders);
        evo::testing::run(world, 120);
        all.push_back({name, std::move(world), middle});
    };
    for (const auto habitat : {evo::Habitat::meadow, evo::Habitat::maze, evo::Habitat::rift,
                               evo::Habitat::open, evo::Habitat::river})
        add(std::string(evo::habitat_name(habitat)), with_everything(habitat), {});
    const auto large = with_everything(evo::Habitat::regions);
    add("start of the large world", large, {});
    add("maze of the large world", large, evo::region_place(evo::Region::maze).area.center());
    add("rift of the large world", large, evo::region_rift_gate().center());
    return all;
}

std::tuple<int, float, float> name_of(const evo::GroundSolid &solid) {
    return {static_cast<int>(solid.kind), solid.center.x, solid.center.y};
}

Camera2D camera_at(Vec2 middle, Vec2 window, float zoom) {
    Camera2D camera;
    camera.position = middle;
    camera.viewport = window;
    camera.pixels_per_unit = zoom;
    return camera;
}
}

TEST_CASE("the floor that a view shows is today's rectangle from above, and holds every corner when tilted") {
    for (const Vec2 window : windows)
        for (const float zoom : {2.7f, 8.5f, 44.f, 120.f})
            for (const auto &[name, view] : scene_views) {
                CAPTURE(name);
                CAPTURE(zoom);
                const SceneCamera eye{camera_at({30, -12}, window, zoom), view};
                const auto floor = evo::visible_floor(eye, 1), plain = evo::camera_view(eye.camera());
                if (view.mode == kinetra::ViewMode::flat) {
                    CHECK(floor.min == plain.min);
                    CHECK(floor.max == plain.max);
                    continue;
                }
                for (const Vec2 corner : {Vec2{}, Vec2{window.x, 0}, window, Vec2{0, window.y}})
                    for (const float height : {0.f, 1.f}) {
                        const Vec2 point = eye.ground(corner, height);
                        CHECK(floor.overlaps({point, point}));
                    }
            }
}

TEST_CASE("a tilted view of the whole world still ends at the farthest floor") {
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        const SceneCamera eye{camera_at({500, 700}, {1280, 800}, 0.05f), view};
        const auto floor = evo::visible_floor(eye);
        const Vec2 reach{evo::farthest_floor, evo::farthest_floor};
        CHECK(floor.min.x >= 500 - reach.x);
        CHECK(floor.min.y >= 700 - reach.y);
        CHECK(floor.max.x <= 500 + reach.x);
        CHECK(floor.max.y <= 700 + reach.y);
    }
}

TEST_CASE("a creature is a low wide rim with higher, narrower layers and its eye on top") {
    const evo::WorldSettings settings;
    for (const float size : {evo::size_range[0], 1.f, evo::size_range[1]})
        for (const float elongation : {evo::elongation_range[0], evo::elongation_range[1]})
            for (std::uint32_t id = 0; id < 40; ++id) {
                evo::Creature creature;
                creature.id = id;
                creature.body.size = size;
                creature.body.elongation = elongation;
                const auto rise = evo::creature_rise(creature, settings);
                const std::array layers{rise.limb, rise.rim, rise.body, rise.hollow, rise.mark, rise.eye};
                for (std::size_t layer = 1; layer < layers.size(); ++layer)
                    CHECK(layers[layer].top() > layers[layer - 1].top());
                for (const auto &layer : layers)
                    CHECK(layer.base == 0);
                CHECK(rise.top() == rise.eye.top());
                CHECK(rise.spark.top() < rise.body.top());
                CHECK(rise.carried.base > rise.top());
                CHECK(rise.carried.top() <= evo::tallest_solid(settings));
                const float radius = settings.creature_radius * size * evo::scale_of(creature.body).width;
                CHECK(rise.body.top() > 0.8f * radius);
                CHECK(rise.top() < 1.2f * radius + evo::solid_height::between_creatures *
                                                       evo::solid_height::creature_steps);
            }
}

TEST_CASE("creatures that stand against each other differ in height in every layer") {
    const evo::WorldSettings settings;
    for (std::uint32_t id = 1; id < 40; ++id) {
        evo::Creature one, next;
        one.id = id;
        next.id = id + 1;
        const auto rise = evo::creature_rise(one, settings), other = evo::creature_rise(next, settings);
        CHECK(std::abs(rise.rim.top() - other.rim.top()) > 0.003f);
        CHECK(std::abs(rise.body.top() - other.body.top()) > 0.003f);
        CHECK(std::abs(rise.eye.top() - other.eye.top()) > 0.003f);
    }
}

TEST_CASE("every kind of thing on the ground has its own height, below the tallest solid") {
    std::set<evo::GroundKind> kinds;
    std::set<float> tops;
    for (auto &[name, world, middle] : places()) {
        CAPTURE(name);
        evo::TerrainLook look;
        const float tallest = evo::tallest_solid(world.settings());
        const Aabb wide = Aabb{middle, middle}.expanded({200, 200});
        for (const auto &solid : evo::ground_solids(world, look, wide)) {
            CHECK(solid.rise.base == 0);
            CHECK(solid.rise.height > 0);
            CHECK(solid.rise.top() <= tallest);
            kinds.insert(solid.kind);
            if (solid.kind != evo::GroundKind::rock)
                tops.insert(solid.rise.top());
        }
    }
    CHECK(kinds.size() == 7);
    CHECK(tops.size() == 6);
}

TEST_CASE("water is no solid, and the walls that stand are") {
    for (auto &[name, world, middle] : places()) {
        CAPTURE(name);
        evo::TerrainLook look;
        const Aabb wide = Aabb{middle, middle}.expanded({200, 200});
        const auto solids = evo::ground_solids(world, look, wide);
        std::size_t walls = 0;
        for (const auto &solid : solids)
            if (solid.kind == evo::GroundKind::wall) {
                ++walls;
                if (const auto *river = world.river())
                    CHECK((solid.center.x < river->near_x || solid.center.x > river->far_x));
            }
        const auto stone = world.has_regions() ? evo::region_stone_walls(wide).size()
                           : world.river()     ? 0
                                               : world.walls().size();
        CHECK(walls == stone);
    }
}

TEST_CASE("every solid whose picture reaches into the window is found, also on ground nobody revealed") {
    for (auto &[name, world, middle] : places()) {
        const auto before = evo::testing::stored(world);
        evo::TerrainLook look;
        const auto far_around = evo::ground_solids(world, look, Aabb{middle, middle}.expanded({400, 400}));
        for (const Vec2 window : windows)
            for (const auto &[view_name, view] : tilted_views)
                for (const float zoom : {8.5f, 44.f}) {
                    CAPTURE(name);
                    CAPTURE(view_name);
                    CAPTURE(zoom);
                    CAPTURE(window.x);
                    const SceneCamera eye{camera_at(middle, window, zoom), view};
                    std::set<std::tuple<int, float, float>> found;
                    for (const auto &solid : evo::ground_solids(
                             world, look, evo::visible_floor(eye, evo::tallest_solid(world.settings()))))
                        found.insert(name_of(solid));
                    std::size_t seen = 0, unrevealed = 0;
                    for (const auto &solid : far_around) {
                        const Vec2 half = solid.half_extents;
                        const auto drawn = screen_bounds(eye, {solid.center - half, solid.center + half},
                                                         solid.rise.base, solid.rise.height);
                        if (!drawn || drawn->right() <= 0 || drawn->bottom() <= 0 ||
                            drawn->left() >= window.x || drawn->top() >= window.y)
                            continue;
                        ++seen;
                        if (world.open_terrain() && !world.open_terrain()->at(solid.center))
                            ++unrevealed;
                        CHECK(found.contains(name_of(solid)));
                    }
                    if (zoom > 10)
                        continue;
                    CHECK(seen > 0);
                    if (world.open_terrain())
                        CHECK(unrevealed > 0);
                }
        CHECK(evo::testing::stored(world) == before);
    }
}

TEST_CASE("the pixel on a solid's top finds that solid, or one that stands before it") {
    for (auto &[name, world, middle] : places())
        for (const auto &[view_name, view] : tilted_views) {
            CAPTURE(name);
            CAPTURE(view_name);
            evo::TerrainLook look;
            const SceneCamera eye{camera_at(middle, {1280, 800}, 14), view};
            const auto solids = evo::ground_solids(world, look, evo::visible_floor(eye, 2));
            kinetra::SolidPicker picker;
            for (const auto &solid : solids)
                evo::stand(picker, solid);
            REQUIRE(picker.size() == solids.size());
            std::size_t itself = 0, asked = 0;
            for (std::size_t i = 0; i < solids.size(); ++i) {
                const auto &solid = solids[i];
                const auto top = kinetra::at_height(solid.center, solid.rise.top() - 1e-4f);
                const auto pixel = eye.screen(top);
                if (!pixel || !in_window(eye.camera(), *pixel))
                    continue;
                ++asked;
                const auto picked = picker.nearest(eye, *pixel);
                REQUIRE(picked);
                itself += *picked == i;
                if (*picked != i)
                    CHECK(solids[*picked].rise.top() >= solid.rise.top());
            }
            CHECK(asked > 0);
            CHECK(10 * itself >= 8 * asked);
        }
}
