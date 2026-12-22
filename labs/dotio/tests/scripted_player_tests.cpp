#include "dotio/presentation/scripted_player.h"

#include "dotio/presentation/hud_grips.h"
#include "dotio/presentation/presentation.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/theme.h"
#include "dotio/zoom.h"
#include "kinetra_lab/guide.h"

#include <doctest/doctest.h>
#include <kinetra/view/synthetic_input.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace {
constexpr std::uint32_t seed = 42;

struct OpenDotioWorld {
    dotio::Application application{seed};
    kinetra::Camera2D camera;

    OpenDotioWorld() {
        world().grid().fill(0);
        for (auto &enemy : world().get_enemies())
            enemy.is_active = false;
        camera.viewport = {960, 540};
        camera.pixels_per_unit = 25;
        camera.position = dotio::to_world(player().body.position);
    }
    dotio::Simulation &world() { return application.simulation(); }
    dotio::Player &player() { return world().get_player(); }
    dotio::Enemy &place(int slot, kinetra::Vec2 offset, kinetra::Vec2 velocity = {}) {
        auto &enemy = world().get_enemies()[static_cast<std::size_t>(slot)];
        enemy.reset();
        enemy.frozen = false;
        enemy.body.position = player().body.position + offset;
        enemy.body.velocity = velocity;
        return enemy;
    }
    void wall(kinetra::Vec2 offset) {
        const auto point = player().body.position + offset;
        world().grid().set_cell(int(point.y / dotio::Grid::cell_size), int(point.x / dotio::Grid::cell_size),
                                1);
    }
};
}

TEST_CASE("lead_offset aims where a bolt meets a moving target, and at the target when it cannot") {
    constexpr float bolt = 6;
    SUBCASE("a resting target is aimed at directly") {
        const auto aim = dotio::lead_offset({300, -40}, {}, bolt);
        CHECK(aim.x == doctest::Approx(300));
        CHECK(aim.y == doctest::Approx(-40));
    }
    SUBCASE("a crossing target is led to the point both reach at the same time") {
        const kinetra::Vec2 offset{300, 0}, velocity{0, 2};
        const auto aim = dotio::lead_offset(offset, velocity, bolt);
        CHECK(aim.x == doctest::Approx(300));
        CHECK(aim.y > 0);
        const float target_ticks = (aim.y - offset.y) / velocity.y;
        CHECK(kinetra::length(aim) / bolt == doctest::Approx(target_ticks));
    }
    SUBCASE("a target that outruns the bolt is aimed at directly") {
        const auto aim = dotio::lead_offset({300, 0}, {7, 0}, bolt);
        CHECK(aim.x == doctest::Approx(300));
        CHECK(aim.y == doctest::Approx(0));
    }
    SUBCASE("a flight longer than the longest lead is not led") {
        const auto aim = dotio::lead_offset({600, 0}, {1, 0}, bolt);
        CHECK(600 / (bolt - 1) > dotio::longest_lead_ticks);
        CHECK(aim.x == doctest::Approx(600));
    }
    SUBCASE("a target as fast as the bolt is caught only when it comes closer") {
        const auto approaching = dotio::lead_offset({300, 0}, {-bolt, 0}, bolt);
        CHECK(approaching.x == doctest::Approx(150));
        const auto fleeing = dotio::lead_offset({300, 0}, {bolt, 0}, bolt);
        CHECK(fleeing.x == doctest::Approx(300));
    }
}

TEST_CASE("the scripted Dotio player targets the nearest enemy it can see") {
    OpenDotioWorld world;
    CHECK(dotio::scripted_target(world.application, world.camera) == nullptr);
    CHECK_FALSE(dotio::scripted_aim(world.application, world.camera).has_value());

    auto &far = world.place(0, {300, 0});
    CHECK(dotio::scripted_target(world.application, world.camera) == &far);
    auto &hidden = world.place(1, {-200, 0});
    world.wall({-100, 0});
    world.place(2, {0, 120}).frozen = true;
    world.place(3, {0, -120}).is_active = false;
    world.place(4, {0, 280});
    CHECK(dotio::scripted_target(world.application, world.camera) == &far);

    world.world().grid().fill(0);
    CHECK(dotio::scripted_target(world.application, world.camera) == &hidden);
}

TEST_CASE("the scripted Dotio player does not shoot through a crate") {
    OpenDotioWorld world;
    world.camera.pixels_per_unit = 12.5f;
    const auto player = world.player().body.position;
    const dotio::Simulation &read_only = world.world();
    REQUIRE_FALSE(read_only.get_objects().empty());
    kinetra::Vec2 crate{};
    float nearest = 400;
    for (const auto &object : read_only.get_objects())
        if (const auto offset = object.body.position - player; kinetra::length(offset) < nearest) {
            crate = offset;
            nearest = kinetra::length(offset);
        }
    REQUIRE_MESSAGE(nearest < 400, "the seeded world has no crate near the player's start");
    world.place(0, crate * 1.4f);
    auto &open = world.place(1, crate * -1.5f);
    CHECK(dotio::scripted_target(world.application, world.camera) == &open);
}

TEST_CASE("scripted_aim points at the target on screen, ahead of one that moves, inside the window") {
    OpenDotioWorld world;
    auto &enemy = world.place(0, {300, 0});
    auto aim = dotio::scripted_aim(world.application, world.camera);
    REQUIRE(aim.has_value());
    CHECK(aim->x == doctest::Approx(480 + 300));
    CHECK(aim->y == doctest::Approx(270));

    enemy.body.velocity = {0, 2};
    aim = dotio::scripted_aim(world.application, world.camera);
    REQUIRE(aim.has_value());
    CHECK(aim->x == doctest::Approx(480 + 300));
    CHECK(aim->y > 270 + 50);

    enemy.body.position = world.player().body.position + kinetra::Vec2{460, 0};
    enemy.body.velocity = {0.5f, 0};
    aim = dotio::scripted_aim(world.application, world.camera);
    REQUIRE(aim.has_value());
    CHECK(aim->x == doctest::Approx(960));
}

TEST_CASE("recovery_in_view finds a recovering enemy on screen, inside the margin") {
    OpenDotioWorld world;
    auto &enemy = world.place(0, {300, 0});
    CHECK_FALSE(dotio::recovery_in_view(world.application, world.camera, 0));
    enemy.enter<dotio::Recover>();
    CHECK(dotio::recovery_in_view(world.application, world.camera, 0));
    CHECK(dotio::recovery_in_view(world.application, world.camera, 170));
    CHECK_FALSE(dotio::recovery_in_view(world.application, world.camera, 190));
    enemy.body.position = world.player().body.position + kinetra::Vec2{0, 400};
    CHECK_FALSE(dotio::recovery_in_view(world.application, world.camera, 0));
}

TEST_CASE("the scripted player walks a square and fires by time, whatever the frame rate") {
    using kinetra::Key;
    CHECK(dotio::scripted_walk(0) == Key::d);
    CHECK(dotio::scripted_walk(0.99) == Key::d);
    CHECK(dotio::scripted_walk(1) == Key::s);
    CHECK(dotio::scripted_walk(2) == Key::a);
    CHECK(dotio::scripted_walk(3) == Key::w);
    CHECK(dotio::scripted_walk(4) == Key::d);
    CHECK(dotio::scripted_walk(-1) == Key::d);
    CHECK(dotio::scripted_fire(0));
    CHECK(dotio::scripted_fire(0.4));
    CHECK_FALSE(dotio::scripted_fire(0.5));
    CHECK_FALSE(dotio::scripted_fire(0.99));
    CHECK(dotio::scripted_fire(7.25));

    OpenDotioWorld world;
    world.place(0, {300, 0});
    for (const int rate : {15, 60, 144}) {
        CAPTURE(rate);
        dotio::ScriptedPlayer player;
        kinetra::Input input = player.next(0, world.application, world.camera);
        for (int frame = 0; frame < rate * 9 / 4; ++frame)
            input = player.next(1.0 / rate, world.application, world.camera);
        CHECK(input.down(Key::a));
        CHECK_FALSE(input.down(Key::d));
        CHECK(input.mouse_down);
    }
}

TEST_CASE("the scripted player only holds the button, at a target it sees, and keeps its last aim") {
    OpenDotioWorld world;
    dotio::ScriptedPlayer player;
    auto input = player.next(0, world.application, world.camera);
    CHECK(input.mouse == world.camera.viewport / 2);
    CHECK_FALSE_MESSAGE(input.mouse_down, "nothing to shoot at");

    auto &enemy = world.place(0, {300, 0});
    input = player.next(0.1, world.application, world.camera);
    const auto aim = dotio::scripted_aim(world.application, world.camera);
    REQUIRE(aim.has_value());
    CHECK(input.mouse == *aim);
    CHECK(input.mouse_down);
    CHECK_FALSE_MESSAGE(input.clicked, "a click presses what lies under it");

    enemy.is_active = false;
    input = player.next(0.1, world.application, world.camera);
    CHECK(input.mouse == *aim);
    CHECK_FALSE(input.mouse_down);
}

TEST_CASE("a held button without a click fires in Dotio and presses neither its map nor its HUD") {
    auto memory = std::make_shared<kinetra_lab::GuideMemory>();
    const auto session = dotio::create_session(seed, dotio::default_difficulty, memory);
    auto &application = session->application();
    application.simulation().set_after_death(dotio::AfterDeath::restart);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    camera.pixels_per_unit = dotio::initial_zoom;
    session->advance(0, {}, camera);
    const auto layout = dotio::map_layout(application, dotio::theme(), camera.viewport, false);
    REQUIRE(layout.corner.has_value());

    kinetra::SyntheticInput input;
    input.press_button(kinetra::MouseButton::left);
    REQUIRE(input.next_frame().clicked);
    std::vector<kinetra::Vec2> points{layout.corner->center(), layout.minimize.center(),
                                      layout.opacity.center()};
    for (float y = 5; y < camera.viewport.y; y += 45)
        for (float x = 5; x < camera.viewport.x; x += 45)
            points.push_back({x, y});
    std::size_t shots = 0;
    for (const auto point : points) {
        CAPTURE(point.x);
        CAPTURE(point.y);
        const auto held = input.move_to(point).next_frame();
        REQUIRE(held.mouse_down);
        REQUIRE_FALSE(held.clicked);
        auto &player = application.simulation().get_player();
        player.cooldown = 0;
        player.mana = player.max_mana;
        for (auto &bolt : application.simulation().get_bolts())
            bolt.is_active = false;
        session->advance(1.0 / 60, held, camera);
        bool fired = false;
        for (auto &bolt : application.simulation().get_bolts())
            fired = fired || bolt.is_active;
        shots += fired;
        CHECK_FALSE(application.large_map);
        CHECK_FALSE(session->explaining());
        CHECK(session->request() == kinetra::SessionRequest::none);
    }
    CHECK_MESSAGE(memory->store->entries().empty(), "a press on the map or a grip saves the HUD's places");
    CHECK_MESSAGE(shots == points.size(), "a shot at every point, the map and the bars included");
}

TEST_CASE("the scripted player keeps a round of Dotio going: it moves, it hits, and nothing opens") {
    auto memory = std::make_shared<kinetra_lab::GuideMemory>();
    const auto session = dotio::create_session(seed, dotio::default_difficulty, memory);
    auto &application = session->application();
    application.simulation().set_after_death(dotio::AfterDeath::restart);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    camera.pixels_per_unit = dotio::initial_zoom;
    dotio::ScriptedPlayer player;
    int kills = 0;
    for (int frame = 0; frame < 20 * 60; ++frame) {
        const double elapsed = frame == 0 ? 0 : 1.0 / 60;
        session->advance(elapsed, player.next(elapsed, application, camera), camera);
        kills = std::max(kills, application.simulation().get_player().kills);
    }
    CHECK(kills > 0);
    CHECK_FALSE(session->end_screen());
    CHECK_FALSE(application.large_map);
    CHECK(session->request() == kinetra::SessionRequest::none);
    CHECK(memory->store->entries().empty());
}

TEST_CASE("the clips keep their rhythm: at 15 frames a second, 7 frames of fire in each leg of 15") {
    using kinetra::Key;
    constexpr int clip_fps = 15;
    constexpr Key route[]{Key::d, Key::s, Key::a, Key::w};
    for (int frame = 0; frame < 60 * clip_fps; ++frame) {
        CAPTURE(frame);
        const double seconds = double(frame) / clip_fps;
        CHECK(dotio::scripted_walk(seconds) == route[(frame / clip_fps) % 4]);
        CHECK(dotio::scripted_fire(seconds) == (frame % clip_fps < 7));
    }
}

TEST_CASE("the player's aim leads by the speed its bolts really have, however many it has killed") {
    OpenDotioWorld world;
    world.camera.pixels_per_unit = 10;
    for (const int kills : {0, 100}) {
        CAPTURE(kills);
        auto &player = world.player();
        player.kills = kills;
        player.cooldown = 0;
        for (auto &bolt : world.world().get_bolts())
            bolt.is_active = false;
        const kinetra::Vec2 offset{200, 0}, velocity{0, 1.5f};
        player.shoot(player.body.position + offset, true);
        float bolt_speed = 0;
        for (auto &bolt : world.world().get_bolts())
            if (bolt.is_active)
                bolt_speed = kinetra::length(bolt.body.velocity);
        REQUIRE(bolt_speed > 0);
        const auto &enemy = world.place(0, offset, velocity);
        const auto aim = dotio::scripted_aim(world.application, world.camera);
        REQUIRE(aim.has_value());
        const auto point = world.camera.screen_to_world(*aim);
        const float led = kinetra::length(point - dotio::to_world(enemy.body.position));
        const float flown = kinetra::length(point - dotio::to_world(player.body.position));
        CHECK(led / flown == doctest::Approx(kinetra::length(velocity) / bolt_speed).epsilon(0.02));
    }
}
