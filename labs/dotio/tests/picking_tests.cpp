#include "dotio/application.h"
#include "dotio/picking.h"
#include "dotio/testing/worlds.h"
#include "kinetra_lab/testing/scene_views.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/math3.h>
#include <kinetra/simulation/random.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <random>
#include <vector>

using kinetra::Camera2D;
using kinetra::SceneCamera;
using kinetra::Vec2;
using kinetra_lab::testing::in_window;
using kinetra_lab::testing::pixel_at;
using kinetra_lab::testing::scene_views;
using kinetra_lab::testing::tilted_views;

namespace {
constexpr Vec2 desktop{1280, 800}, phone{390, 844};
constexpr std::array beside{Vec2{1, 0}, Vec2{-1, 0}, Vec2{0, 1}, Vec2{0, -1}};

struct Crowded {
    dotio::Application application{42, dotio::Difficulty::legendary};
    Camera2D camera;

    explicit Crowded(Vec2 window, float zoom = dotio::initial_zoom) {
        camera.viewport = window;
        camera.pixels_per_unit = zoom;
        for (int frame = 0; frame < 60; ++frame)
            application.advance(dotio::Application::tick_seconds, {}, camera);
        auto &world = application.simulation();
        std::mt19937 random(5);
        for (std::size_t slot = 0; slot < 60; ++slot) {
            for (int attempt = 0; attempt < 1000; ++attempt) {
                const float x = kinetra::uniform_signed_unit(random);
                const float y = kinetra::uniform_signed_unit(random);
                const Vec2 at = world.get_player().body.position + Vec2{x * 500, y * 500};
                const auto cell = dotio::Grid::cell_of(at);
                if (world.grid().cell(cell.row, cell.column))
                    continue;
                dotio::testing::wake(world, slot, at);
                break;
            }
            dotio::testing::enter(world.get_enemies()[slot], static_cast<dotio::testing::AiState>(slot % 5));
        }
    }
    dotio::Simulation &world() { return application.simulation(); }
};

struct Seen {
    bool solid{};
    std::optional<std::size_t> enemy;
    Vec2 at;
};

Seen walked_along_the_sight(dotio::Simulation &world, const SceneCamera &eye, Vec2 pixel) {
    constexpr int steps = 1000;
    const auto sight = eye.ray(pixel);
    const Vec2 floor = eye.ground(pixel);
    std::vector<std::size_t> near;
    for (std::size_t slot = 0; slot < world.get_enemies().get_size(); ++slot)
        if (const auto &enemy = world.get_enemies()[slot];
            enemy.is_active && kinetra::distance(enemy.body.position, dotio::from_world(floor)) < 200)
            near.push_back(slot);
    for (int step = 0; step <= steps; ++step) {
        const float height =
            dotio::solid_height::player * (1 - static_cast<float>(step) / static_cast<float>(steps));
        const auto point = sight.at((height - sight.origin.z) / sight.direction.z);
        const Vec2 at{point.x, point.y}, local = dotio::from_world(at);
        const auto within = [&](const kinetra::Body &body, float top) {
            return height <= top && kinetra::distance(local, body.position) < body.radius;
        };
        const auto cell = kinetra::grid_cell(local, dotio::Grid::cell_size);
        if (height <= dotio::solid_height::wall && world.terrain_cell(cell.row, cell.column))
            return {true, std::nullopt, at};
        if (within(world.get_player().body, dotio::solid_height::player))
            return {true, std::nullopt, at};
        for (const auto &crate : world.get_objects())
            if (within(crate.body, dotio::solid_height::crate))
                return {true, std::nullopt, at};
        for (const std::size_t slot : near)
            if (const auto &enemy = world.get_enemies()[slot];
                within(enemy.body, dotio::standing_height(enemy)))
                return {true, slot, at};
    }
    return {false, std::nullopt, floor};
}
}

TEST_CASE("Dotio points at the first body the sight meets, and beside or behind every body at the floor" *
          doctest::test_suite("long")) {
    for (const Vec2 window : {desktop, phone})
        for (const auto &[name, view] : tilted_views) {
            CAPTURE(window.x);
            CAPTURE(name);
            Crowded crowded(window);
            const SceneCamera eye{crowded.camera, view};
            int enemies = 0, others = 0, floors = 0, wrong = 0, compared = 0;
            for (float y = 3.5f; y < window.y; y += 23)
                for (float x = 3.5f; x < window.x; x += 23) {
                    const Vec2 pixel{x, y};
                    const auto pointed = dotio::pointed_at(crowded.world(), eye, pixel);
                    const auto seen = walked_along_the_sight(crowded.world(), eye, pixel);
                    ++compared;
                    enemies += seen.enemy.has_value();
                    others += seen.solid && !seen.enemy;
                    floors += !seen.solid;
                    const auto same = [&](const Seen &other) {
                        return pointed.enemy == other.enemy && kinetra::distance(pointed.at, other.at) < 0.1f;
                    };
                    const auto same_beside = [&](Vec2 step) {
                        return same(walked_along_the_sight(crowded.world(), eye, pixel + step));
                    };
                    if (!same(seen) && !std::ranges::any_of(beside, same_beside))
                        ++wrong;
                }
            CHECK(enemies > 30);
            CHECK(others > 100);
            CHECK(floors > 100);
            CHECK_MESSAGE(wrong == 0, wrong, " of ", compared, " pixels point elsewhere");
        }
}

TEST_CASE(
    "the visible top of a Dotio enemy selects that enemy, also in a crowd that overlaps on the screen") {
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        Crowded crowded(desktop, dotio::zoom_limits.maximum);
        const SceneCamera eye{crowded.camera, view};
        int picked = 0;
        auto &enemies = crowded.world().get_enemies();
        for (std::size_t slot = 0; slot < enemies.get_size(); ++slot) {
            const auto &enemy = enemies[slot];
            if (!enemy.is_active)
                continue;
            const Vec2 pixel = pixel_at(crowded.camera, view, dotio::to_world(enemy.body.position),
                                        dotio::standing_height(enemy));
            if (!in_window(crowded.camera, pixel) ||
                walked_along_the_sight(crowded.world(), eye, pixel).enemy != slot)
                continue;
            CAPTURE(slot);
            const auto pointed = dotio::pointed_at(crowded.world(), eye, pixel);
            CHECK(pointed.enemy == slot);
            CHECK(kinetra::distance(pointed.at, dotio::to_world(enemy.body.position)) < 0.05f);
            ++picked;
        }
        CHECK(picked >= 5);
    }
}

TEST_CASE("in 2D Dotio points at the floor under the pointer, whatever stands there") {
    Crowded crowded(desktop);
    for (const Vec2 pixel : {Vec2{640, 400}, Vec2{12, 700}, Vec2{900, 33}}) {
        const auto pointed = dotio::pointed_at(crowded.world(), SceneCamera{crowded.camera}, pixel);
        CHECK_FALSE(pointed.enemy);
        CHECK(pointed.at == crowded.camera.screen_to_world(pixel));
    }
}

TEST_CASE("the visible floor holds every floor point of the window, and a far horizon ends it") {
    for (const Vec2 window : {desktop, phone})
        for (const auto &[name, view] : scene_views) {
            CAPTURE(name);
            Camera2D camera;
            camera.viewport = window;
            camera.position = {40, -70};
            for (const float zoom :
                 {dotio::debug_zoom_limits.minimum, dotio::zoom_limits.minimum, dotio::zoom_limits.maximum}) {
                camera.pixels_per_unit = zoom;
                const SceneCamera eye{camera, view};
                const auto floor = dotio::visible_floor(eye).expanded({0.01f, 0.01f});
                for (float y = 0; y <= window.y; y += window.y / 8)
                    for (float x = 0; x <= window.x; x += window.x / 8) {
                        const Vec2 point = eye.ground({x, y});
                        CHECK(floor.overlaps({point, point}));
                    }
            }
            camera.pixels_per_unit = 0.01f;
            const auto capped = dotio::visible_floor(SceneCamera{camera, view});
            CHECK(capped.max.x - capped.min.x <= 2 * dotio::farthest_floor);
            CHECK(capped.max.y - capped.min.y <= 2 * dotio::farthest_floor);
        }
}

TEST_CASE("Dotio points at the walls and enemies it shows after the maze moved along with the player") {
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        Crowded crowded(desktop);
        auto &world = crowded.world();
        const auto before = world.world_offset();
        int column = 120;
        while (world.terrain_cell(120, column))
            ++column;
        world.get_player().body.position = dotio::Grid::center_of({120, column});
        world.get_player().body.velocity = {};
        crowded.application.advance(dotio::Application::tick_seconds, {}, crowded.camera);
        REQUIRE(kinetra::distance(world.world_offset(), before) > 1000);
        for (std::size_t slot = 0; slot < world.get_enemies().get_size(); ++slot)
            world.get_enemies()[slot].is_active = false;
        const SceneCamera eye{crowded.camera, view};
        const auto home = dotio::Grid::cell_of(world.get_player().body.position);
        int walls = 0, enemies = 0, outside = 0;
        for (int row = home.row - 3; row <= home.row + 3; ++row)
            for (int beside = home.column - 5; beside <= home.column + 5; ++beside) {
                const Vec2 center = dotio::Grid::center_of({row, beside});
                const bool wall = world.terrain_cell(row, beside) != 0;
                const bool crate = std::ranges::any_of(world.get_objects(), [&](const auto &object) {
                    return kinetra::distance(object.body.position, center) < 120;
                });
                if (crate || kinetra::distance(center, world.get_player().body.position) < 120)
                    continue;
                CAPTURE(row);
                CAPTURE(beside);
                auto &enemy = dotio::testing::wake(world, 0, center);
                enemy.is_active = !wall;
                const float top = wall ? dotio::solid_height::wall : dotio::standing_height(enemy);
                const Vec2 pixel = pixel_at(crowded.camera, view, dotio::to_world(center), top);
                const auto pointed = dotio::pointed_at(world, eye, pixel);
                if (!in_window(crowded.camera, pixel)) {
                    CHECK(!pointed.enemy);
                    CHECK(kinetra::distance(pointed.at, eye.ground(pixel)) == 0);
                    ++outside;
                    continue;
                }
                CHECK(pointed.enemy.has_value() == !wall);
                CHECK(kinetra::distance(pointed.at, dotio::to_world(center)) < 0.05f);
                walls += wall;
                enemies += !wall;
            }
        CHECK(walls > 5);
        CHECK(enemies > 5);
        CHECK(outside <= 2);
    }
}

TEST_CASE("in 3D Dotio aims at the floor ahead with the pointer at the horizon, above it and beside it") {
    for (const Vec2 window : {desktop, phone}) {
        CAPTURE(window.x);
        Crowded crowded(window);
        const SceneCamera eye{crowded.camera, kinetra::perspective_view};
        const Vec2 player = dotio::to_world(crowded.world().get_player().body.position);
        int behind = 0, away = 0, compared = 0;
        for (const float x : {-300.f, 0.f, window.x / 2, window.x - 1, window.x + 300})
            for (float y = 0; y > -3 * window.y; y -= 1) {
                const Vec2 floor = eye.ground({x, y});
                const Vec2 at = dotio::pointed_at(crowded.world(), eye, {x, y}).at;
                behind += at.y < player.y + 10;
                away += kinetra::distance(at, floor) > 40;
                ++compared;
            }
        CHECK_MESSAGE(behind == 0, behind, " of ", compared, " pointers aim backwards");
        CHECK_MESSAGE(away == 0, away, " of ", compared, " pointers aim far from their floor point");
    }
}

TEST_CASE("one pointer costs Dotio little work, however close to the horizon or far beside the window") {
    using Clock = std::chrono::steady_clock;
    for (const Vec2 window : {desktop, phone})
        for (const auto &[name, view] : tilted_views) {
            CAPTURE(window.x);
            CAPTURE(name);
            Crowded crowded(window);
            const SceneCamera eye{crowded.camera, view};
            std::vector<Vec2> pointers{{-300, -433}, {-1e6f, 100}, {1e6f, -1e6f}, {1e6f, 1e6f}, {200, 1e6f}};
            for (float y = -380; y > -440; y -= 4)
                for (const float x : {-300.f, window.x - 1})
                    pointers.push_back({x, y});
            for (const Vec2 pixel : pointers) {
                CAPTURE(pixel.x);
                CAPTURE(pixel.y);
                auto fastest = Clock::duration::max();
                for (int attempt = 0; attempt < 3; ++attempt) {
                    const auto start = Clock::now();
                    const auto pointed = dotio::pointed_at(crowded.world(), eye, pixel);
                    fastest = std::min(fastest, Clock::now() - start);
                    CHECK(kinetra::finite(pointed.at));
                }
                CHECK(std::chrono::duration<double, std::milli>(fastest).count() < 20);
            }
        }
}

TEST_CASE("while the view tips over Dotio points at the first body the sight meets, and at the floor beside" *
          doctest::test_suite("long")) {
    Crowded crowded(desktop);
    int enemies = 0;
    for (const auto view : kinetra_lab::testing::views_on_the_way()) {
        CAPTURE(int(view.mode));
        CAPTURE(view.tilt);
        CAPTURE(view.field_of_view);
        const SceneCamera eye{crowded.camera, view};
        int others = 0, floors = 0, wrong = 0;
        for (float y = 5.5f; y < desktop.y; y += 41)
            for (float x = 5.5f; x < desktop.x; x += 41) {
                const Vec2 pixel{x, y};
                const auto pointed = dotio::pointed_at(crowded.world(), eye, pixel);
                const auto seen = walked_along_the_sight(crowded.world(), eye, pixel);
                enemies += seen.enemy.has_value();
                others += seen.solid && !seen.enemy;
                floors += !seen.solid;
                const auto same = [&](const Seen &other) {
                    return pointed.enemy == other.enemy && kinetra::distance(pointed.at, other.at) < 0.1f;
                };
                wrong += !same(seen) && !std::ranges::any_of(beside, [&](Vec2 step) {
                    return same(walked_along_the_sight(crowded.world(), eye, pixel + step));
                });
            }
        CHECK(others > 20);
        CHECK(floors > 20);
        CHECK(wrong == 0);
    }
    CHECK(enemies > 100);
}
