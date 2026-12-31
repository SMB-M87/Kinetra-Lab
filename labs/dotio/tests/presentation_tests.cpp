#include "dotio/ghost.h"
#include "dotio/moments.h"
#include "dotio/presentation/end_screen.h"
#include "dotio/presentation/feedback.h"
#include "dotio/presentation/ghost_view.h"
#include "dotio/presentation/hud_file.h"
#include "dotio/presentation/hud_grips.h"
#include "dotio/presentation/hunter_view.h"
#include "dotio/presentation/plan_layer.h"
#include "dotio/presentation/presentation.h"
#include "dotio/presentation/record_file.h"
#include "dotio/presentation/replay_file.h"
#include "dotio/presentation/replay_studio.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/sound.h"
#include "dotio/presentation/theme.h"
#include "dotio/replay.h"
#include "dotio/testing/worlds.h"
#include "dotio/zoom.h"

#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"
#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/scene_views.h"
#include "kinetra_lab/testing/temporary_path.h"
#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/effects.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/font.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/view/debug_arrow.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>

#include <doctest/doctest.h>
#include <glad/glad.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <numbers>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

namespace {
kinetra::SettingsOverlay settings_for(dotio::Application &application) {
    static kinetra::Accessibility accessibility;
    static kinetra::SoundSettings sound;
    static kinetra::ViewSettings view;
    return kinetra::SettingsOverlay(
        kinetra_lab::settings_rows(application.statistics, application.debug, application.frame_times,
                                   accessibility, sound, {}, {}, {kinetra::ActionRow{"RESET HUD", [] {}}},
                                   kinetra::view_row(view)),
        &application.debug);
}
}

using namespace kinetra;
using dotio::testing::AiState;
using dotio::testing::enter;
using dotio::testing::state_of;

namespace {
Vec2 share_arrow(Vec2 value, float limit) {
    return dotio::to_world(value) * (25 * dotio::arrow_reference / limit);
}

void select_paths(dotio::Application &application) {
    for (const auto layer :
         {dotio::Layer::paths, dotio::Layer::wander_paths, dotio::Layer::pursue_paths,
          dotio::Layer::kamikaze_paths, dotio::Layer::recover_paths, dotio::Layer::hiding_hits})
        application.layers.select(layer);
}

void select_force_parts(dotio::Application &application, std::initializer_list<dotio::Layer> parts) {
    for (const auto part : {dotio::Layer::state_force, dotio::Layer::passing_force,
                            dotio::Layer::separation_force, dotio::Layer::result_force})
        application.layers.deselect(part);
    for (const auto part : parts)
        application.layers.select(part);
}
}

TEST_CASE("Shift and right-click select a Dotio enemy while the debug menu stays usable") {
    Runtime runtime("Dotio inspector", 1280, 800);
    auto session = dotio::create_session(42, dotio::default_difficulty);
    SyntheticInput input;
    session->advance(0, input.next_frame(), runtime.camera);
    auto &application = session->application();
    auto &enemy = application.simulation().get_enemies()[0];
    enemy.reset();
    enemy.body.position = application.simulation().get_player().body.position + kinetra::Vec2{80, 0};
    input.move_to(runtime.camera.world_to_screen(dotio::to_world(enemy.body.position)));
    session->advance(0, input.click(MouseButton::right).next_frame(), runtime.camera);
    CHECK_FALSE(application.selected_enemy());
    session->advance(0, input.press(Key::shift).click(MouseButton::right).next_frame(), runtime.camera);
    REQUIRE(application.selected_enemy() == &enemy);

    input.release(Key::shift);
    session->advance(0, input.tap(Key::shift).tap(Key::control).next_frame(), runtime.camera);
    session->advance(
        0,
        input.move_to(kinetra_lab::debug_row_point(runtime.camera.viewport, session->debug_rows(), "RUNNING"))
            .click()
            .next_frame(),
        runtime.camera);
    CHECK(application.paused());
    CHECK(application.selected_enemy() == &enemy);
    session->advance(0, input.move_to({1260, 20}).click().next_frame(), runtime.camera);
    CHECK_FALSE(application.selected_enemy());
}

TEST_CASE("Dotio inspector allows world fire and Ghost teleport and consumes close clicks") {
    Runtime runtime("Dotio inspector pointer", 1280, 800);
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &camera = runtime.camera;
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    auto &application = session->application();
    auto &world = application.simulation();
    auto &enemy = world.get_enemies()[0];
    auto &player = world.get_player();
    enemy.reset();
    enemy.body.position = player.body.position + kinetra::Vec2{80, 0};
    const auto pick = [&] {
        input.press(Key::shift).move_to(camera.world_to_screen(dotio::to_world(enemy.body.position)));
        session->advance(0, input.click(MouseButton::right).next_frame(), camera);
        input.release(Key::shift);
        REQUIRE(application.selected_enemy() == &enemy);
    };
    const auto click = [&](Vec2 point, double seconds = 0) {
        session->advance(seconds, input.move_to(point).click().next_frame(), camera);
    };
    const Vec2 close{1260, 20};
    pick();
    player.cooldown = 0;
    click({650, 400}, dotio::Application::tick_seconds);
    CHECK(player.cooldown > 0);
    player.cooldown = 0;
    click(close, dotio::Application::tick_seconds);
    CHECK_FALSE(application.selected_enemy());
    CHECK(player.cooldown == 0);

    pick();
    application.debug = application.ghost = true;
    world.get_ghost().body.position = player.body.position;
    const auto free_target = [&](auto position) {
        const std::array offsets{kinetra::Vec2{16, 0}, kinetra::Vec2{-16, 0}, kinetra::Vec2{0, 16},
                                 kinetra::Vec2{0, -16}};
        for (auto offset : offsets)
            if (application.teleport_clear(position + offset, player.body.radius))
                return position + offset;
        FAIL("No nearby free teleport target");
        return position;
    };
    const auto target = free_target(player.body.position);
    const auto absolute = target + world.world_offset();
    click(camera.world_to_screen(dotio::to_world(target)));
    CHECK(kinetra::length(player.body.position + world.world_offset() - absolute) < 0.01f);
    REQUIRE(application.selected_enemy());
    const auto after_teleport = player.body.position + world.world_offset();
    const auto blocked_click_target = free_target(player.body.position);
    camera.position += dotio::to_world(blocked_click_target) - camera.screen_to_world(close);
    click(close);
    CHECK_FALSE(application.selected_enemy());
    CHECK(player.body.position + world.world_offset() == after_teleport);
}

TEST_CASE("Dotio plays by touch: the move stick moves the player and the FIRE stick fires along itself") {
    Runtime runtime("Dotio touch", 1280, 800);
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &camera = runtime.camera;
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    CHECK(session->device() == kinetra::Device::none);
    session->advance(0, input.touch_tap(1, {640, 200}).next_frame(), camera);
    CHECK_MESSAGE(session->device() == kinetra::Device::touch, "a finger must make the guide's device touch");

    auto layout = dotio::touch_controls();
    layout.read(SyntheticInput{}.next_frame(), dotio::bindings(), {}, camera.viewport);
    REQUIRE(layout.states().size() == 2);
    const auto move = layout.states()[0], fire = layout.states()[1];
    CHECK(move.center.x < camera.viewport.x / 2);
    CHECK(fire.center.x > camera.viewport.x / 2);

    auto &application = session->application();
    auto &world = application.simulation();
    auto &player = world.get_player();
    for (auto &enemy : world.get_enemies())
        enemy.is_active = false;
    const auto start = player.body.position + world.world_offset();
    session->advance(0, input.touch_down(2, move.center).next_frame(), camera);
    input.touch_move(2, move.center + Vec2{move.radius, 0});
    for (int frame = 0; frame < 20; ++frame)
        session->advance(dotio::Application::tick_seconds, input.next_frame(), camera);
    const auto walked = player.body.position + world.world_offset() - start;
    CHECK_MESSAGE(walked.x > 1, "the move stick pushed right must move the player right");
    CHECK(std::abs(walked.y) < walked.x / 4);
    session->advance(0, input.touch_up(2).next_frame(), camera);

    for (auto &bolt : world.get_bolts())
        bolt.is_active = false;
    player.cooldown = 0;
    player.mana = player.max_mana;
    session->advance(0, input.touch_down(3, fire.center).next_frame(), camera);
    CHECK_MESSAGE(player.cooldown == 0, "a finger on the FIRE stick's middle does not fire yet");
    session->advance(dotio::Application::tick_seconds,
                     input.touch_move(3, fire.center - Vec2{0, fire.radius}).next_frame(), camera);
    CHECK_MESSAGE(player.cooldown > 0, "a pointing FIRE stick must fire");
    int bolts = 0;
    for (const auto &bolt : world.get_bolts())
        if (bolt.is_active) {
            ++bolts;
            CHECK(bolt.body.velocity.y < 0);
            CHECK(std::abs(bolt.body.velocity.x) < std::abs(bolt.body.velocity.y) / 20);
        }
    CHECK(bolts == 1);
    session->advance(0, input.touch_up(3).next_frame(), camera);

    input.touch_down(2, move.center);
    session->advance(0, input.next_frame(), camera);
    input.touch_move(2, move.center + Vec2{move.radius, 0});
    for (int frame = 0; frame < 30; ++frame)
        session->advance(dotio::Application::tick_seconds, input.next_frame(), camera);
    for (auto &bolt : world.get_bolts())
        bolt.is_active = false;
    player.cooldown = 0;
    player.mana = player.max_mana;
    session->advance(0, input.touch_down(3, fire.center).next_frame(), camera);
    session->advance(3 * dotio::Application::tick_seconds,
                     input.touch_move(3, fire.center - Vec2{0, 0.2f * fire.radius}).next_frame(), camera);
    bolts = 0;
    for (const auto &bolt : world.get_bolts())
        if (bolt.is_active) {
            ++bolts;
            CHECK(bolt.body.velocity.y < 0);
            CHECK(std::abs(bolt.body.velocity.x) < std::abs(bolt.body.velocity.y) / 20);
        }
    CHECK(bolts == 1);
    session->advance(0, input.touch_up(3).touch_up(2).next_frame(), camera);
}

TEST_CASE("Dotio's FIRE stick shoots along the thumb, near its middle and at its rim, on a phone (#1072)") {
    Runtime runtime("Dotio touch aim", 412, 915);
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &camera = runtime.camera;
    SyntheticInput input;
    session->advance(0, input.touch_tap(1, {200, 200}).next_frame(), camera);
    REQUIRE(session->device() == kinetra::Device::touch);
    auto layout = dotio::touch_controls();
    dotio::Actions touched;
    touched.device = kinetra::Device::touch;
    layout.read(SyntheticInput{}.next_frame(), dotio::bindings(), touched, camera.viewport);
    const auto fire = layout.states()[1];
    auto &world = session->application().simulation();
    auto &player = world.get_player();
    constexpr float tolerance = 0.03f;
    for (const float fraction : {0.25f, 0.5f, 1.0f, 1.6f})
        for (int step = 0; step < 24; ++step) {
            const float angle = float(step) * 2 * std::numbers::pi_v<float> / 24;
            CAPTURE(fraction);
            CAPTURE(step);
            for (auto &enemy : world.get_enemies())
                enemy.is_active = false;
            for (auto &bolt : world.get_bolts())
                bolt.is_active = false;
            player.cooldown = 0;
            player.mana = player.max_mana;
            session->advance(0, input.touch_down(2, fire.center).next_frame(), camera);
            const Vec2 thumb = fire.center + kinetra::rotated(Vec2{fraction * fire.radius, 0}, angle);
            session->advance(dotio::Application::tick_seconds, input.touch_move(2, thumb).next_frame(),
                             camera);
            int bolts = 0;
            for (const auto &bolt : world.get_bolts())
                if (bolt.is_active) {
                    ++bolts;
                    CHECK(std::abs(kinetra::signed_angle(thumb - fire.center, bolt.body.velocity)) <
                          tolerance);
                }
            CHECK(bolts == 1);
            session->advance(0, input.touch_up(2).next_frame(), camera);
        }
}

TEST_CASE("Dotio's sticks come to where the thumb lands: no shot on the landing, the first along the slide "
          "(#1072)") {
    Runtime runtime("Dotio touch landing", 412, 915);
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &camera = runtime.camera;
    SyntheticInput input;
    session->advance(0, input.touch_tap(1, {200, 200}).next_frame(), camera);
    REQUIRE(session->device() == kinetra::Device::touch);
    auto layout = dotio::touch_controls();
    dotio::Actions touched;
    touched.device = kinetra::Device::touch;
    layout.read(SyntheticInput{}.next_frame(), dotio::bindings(), touched, camera.viewport);
    const auto move = layout.states()[0], fire = layout.states()[1];
    auto &application = session->application();
    auto &world = application.simulation();
    auto &player = world.get_player();
    const auto inside = [&camera](Vec2 point) {
        return point.x > 0 && point.y > 0 && point.x < camera.viewport.x && point.y < camera.viewport.y;
    };
    constexpr float tolerance = 0.03f;
    int landings = 0;
    for (const float fraction : {0.6f, 1.8f})
        for (int at = 0; at < 8; ++at) {
            const Vec2 landing =
                fire.center + kinetra::rotated(Vec2{fraction * fire.radius, 0},
                                               float(at) * 2 * std::numbers::pi_v<float> / 8);
            if (!inside(landing))
                continue;
            ++landings;
            for (int step = 0; step < 8; ++step) {
                const float angle = (float(step) + 0.5f) * 2 * std::numbers::pi_v<float> / 8;
                CAPTURE(fraction);
                CAPTURE(at);
                CAPTURE(step);
                for (auto &enemy : world.get_enemies())
                    enemy.is_active = false;
                for (auto &bolt : world.get_bolts())
                    bolt.is_active = false;
                player.cooldown = 0;
                player.mana = player.max_mana;
                const auto active = [&world] {
                    int count = 0;
                    for (const auto &bolt : world.get_bolts())
                        count += bolt.is_active ? 1 : 0;
                    return count;
                };
                session->advance(dotio::Application::tick_seconds, input.touch_down(2, landing).next_frame(),
                                 camera);
                CHECK_MESSAGE(active() == 0, "a thumb that lands on the FIRE stick must not fire yet");
                const Vec2 slide = kinetra::rotated(Vec2{0.8f * fire.radius, 0}, angle);
                session->advance(dotio::Application::tick_seconds,
                                 input.touch_move(2, landing + slide).next_frame(), camera);
                CHECK(active() == 1);
                for (const auto &bolt : world.get_bolts())
                    if (bolt.is_active)
                        CHECK(std::abs(kinetra::signed_angle(slide, bolt.body.velocity)) < tolerance);
                session->advance(0, input.touch_up(2).next_frame(), camera);
            }
        }
    CHECK(landings >= 6);

    const auto start = player.body.position + world.world_offset();
    const Vec2 landing = move.center + Vec2{0.9f * move.radius, -1.5f * move.radius};
    session->advance(0, input.touch_down(3, landing).next_frame(), camera);
    input.touch_move(3, landing + Vec2{-move.radius, 0});
    for (int frame = 0; frame < 20; ++frame)
        session->advance(dotio::Application::tick_seconds, input.next_frame(), camera);
    const auto walked = player.body.position + world.world_offset() - start;
    CHECK_MESSAGE(walked.x < -1,
                  "a slide left from where the thumb landed right of the move stick walks left");
    CHECK(std::abs(walked.y) < -walked.x / 4);
    session->advance(0, input.touch_up(3).next_frame(), camera);
}

TEST_CASE("Dotio's HUD bars sit between the touch sticks while they show, bottom left otherwise") {
    dotio::Application application(42);
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{800, 400}, Vec2{360, 640}, Vec2{390, 844}}) {
        CAPTURE(viewport.x);
        auto controls = dotio::touch_controls();
        controls.read(SyntheticInput{}.next_frame(), dotio::bindings(), {}, viewport);
        REQUIRE_FALSE(controls.shown());
        const auto keys = dotio::hud_layout(application, viewport, &controls);
        CHECK(keys.bars[0].corner.x == doctest::Approx(8 * keys.scale + dotio::hud_grip_size(viewport)));
        dotio::Actions touched;
        touched.device = kinetra::Device::touch;
        controls.read(SyntheticInput{}.next_frame(), dotio::bindings(), touched, viewport);
        REQUIRE(controls.shown());
        const auto touch = dotio::hud_layout(application, viewport, &controls);
        const auto move = controls.states()[0], fire = controls.states()[1];
        const float grip = dotio::hud_grip_size(viewport);
        for (const auto &bar : touch.bars) {
            CHECK(bar.corner.x - grip >= move.center.x + move.radius - 0.01f);
            CHECK(bar.corner.x + bar.size.x <= fire.center.x - fire.radius);
            CHECK(std::abs(bar.center().x - grip / 2 - viewport.x / 2) < 0.5f);
        }
        CHECK(touch.bars[2].corner.y + touch.bars[2].size.y < viewport.y);
    }
}

namespace {
bool apart(const kinetra::ui::Rect &a, const kinetra::ui::Rect &b) {
    return a.right() <= b.left() || b.right() <= a.left() || a.bottom() <= b.top() || b.bottom() <= a.top();
}

void rates(dotio::Application &application, int rate) {
    for (auto *counter : {&application.frame_rate, &application.update_rate, &application.decision_rate}) {
        counter->count(rate);
        counter->advance(1);
    }
}
}

TEST_CASE("Dotio's touch strip starts at the bars above the sticks, at every rate and slow label, on phones "
          "and larger windows (#1156, #1237)") {
    for (const Vec2 viewport :
         {Vec2{360, 640}, Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 800}, Vec2{1920, 1080}}) {
        CAPTURE(viewport.x);
        CAPTURE(viewport.y);
        dotio::Application application(42);
        application.statistics = true;
        application.debug = true;
        auto controls = dotio::touch_controls();
        dotio::Actions touched;
        touched.device = kinetra::Device::touch;
        controls.read(SyntheticInput{}.next_frame(), dotio::bindings(), touched, viewport);
        REQUIRE(controls.shown());
        const auto move = controls.states()[0], fire = controls.states()[1];
        for (int slowed = 0; slowed < 4; ++slowed) {
            CAPTURE(slowed);
            if (slowed > 0)
                application.time().slower();
            REQUIRE(application.time().speed_index() == static_cast<std::size_t>(slowed));
            for (const int rate : {0, 7, 60, 144, 999, 2400, 9999}) {
                CAPTURE(rate);
                rates(application, rate);
                const auto hud = dotio::hud_layout(application, viewport, &controls);
                REQUIRE(hud.statistics.size() == 2);
                CHECK(hud.statistics.back().size() == (slowed == 0 ? 3 : 4));
                const auto &panel = hud.strip.panel;
                CHECK(panel.left() == doctest::Approx(hud.bars_group.left()));
                CHECK(panel.left() >= move.center.x + move.radius - 0.01f);
                CHECK(panel.right() <= viewport.x);
                CHECK(panel.bottom() <= std::min(move.center.y - move.radius, fire.center.y - fire.radius));
                CHECK(panel.top() > kinetra::SettingsOverlay::toolbar_height);
                CHECK(apart(panel, hud.bars_group));
            }
        }
    }
}

TEST_CASE("Dotio's strip stands in the bottom right corner without touch, clear of the bars (#1156, #1237)") {
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 800}, Vec2{1920, 1080}}) {
        CAPTURE(viewport.x);
        dotio::Application application(42);
        application.statistics = true;
        application.debug = true;
        for (const int rate : {7, 144, 9999}) {
            CAPTURE(rate);
            rates(application, rate);
            const auto hud = dotio::hud_layout(application, viewport);
            const auto &panel = hud.strip.panel;
            CHECK(panel.right() == doctest::Approx(viewport.x - hud::margin));
            CHECK(panel.left() >= hud::margin - 0.01f);
            CHECK(panel.bottom() <= viewport.y - hud::margin);
            CHECK(apart(panel, hud.bars_group));
            if (viewport.x >= 1280)
                CHECK(panel.bottom() == doctest::Approx(viewport.y - hud::margin));
        }
    }
}

TEST_CASE("Dotio's strip stands above bars the player moved into its corner (#1237)") {
    dotio::Application application(42);
    application.statistics = true;
    dotio::HudPlaces places;
    places.bars.placement = kinetra::ui::Placement{kinetra::ui::Anchor::bottom_right, {}};
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{1280, 800}}) {
        CAPTURE(viewport.x);
        const auto hud = dotio::hud_layout(application, viewport, nullptr, places);
        CHECK(hud.strip.panel.bottom() <= hud.bars_group.top());
    }
}

TEST_CASE(
    "Dotio's strip stays in the window under the toolbar and clear of the bars and the sticks, wherever the "
    "player puts the bars (#1237)") {
    dotio::Application application(42);
    application.statistics = true;
    application.debug = true;
    application.time().slower();
    rates(application, 144);
    for (const Vec2 viewport : {Vec2{360, 640}, Vec2{390, 844}, Vec2{640, 360}, Vec2{667, 375},
                                Vec2{844, 390}, Vec2{1280, 800}, Vec2{1920, 1080}})
        for (const bool touch : {false, true}) {
            auto controls = dotio::touch_controls();
            dotio::Actions read;
            read.device = touch ? kinetra::Device::touch : kinetra::Device::keyboard;
            controls.read(SyntheticInput{}.next_frame(), dotio::bindings(), read, viewport);
            REQUIRE(controls.shown() == touch);
            const auto free = dotio::hud_layout(application, viewport, &controls);
            const Vec2 room = viewport - free.bars_group.size;
            for (int step = 0; step < 33 * 33; ++step) {
                const int row = step / 33;
                const Vec2 share{float(step % 33) / 32, float(row) / 32};
                CAPTURE(viewport.x);
                CAPTURE(touch);
                CAPTURE(share.x);
                CAPTURE(share.y);
                dotio::HudPlaces places;
                places.bars.placement = kinetra::ui::Placement{kinetra::ui::Anchor::top_left,
                                                               Vec2{room.x * share.x, room.y * share.y} /
                                                                   DebugMenu::scale(viewport)};
                const auto hud = dotio::hud_layout(application, viewport, &controls, places);
                const auto &panel = hud.strip.panel;
                REQUIRE(panel.size.x > 0);
                CHECK(panel.left() >= 0);
                CHECK(panel.right() <= viewport.x);
                CHECK(panel.top() >= kinetra::SettingsOverlay::toolbar_height);
                CHECK(panel.bottom() <= viewport.y);
                CHECK(apart(panel, hud.bars_group));
                if (touch)
                    for (const auto &state : controls.states()) {
                        const Vec2 nearest{std::clamp(state.center.x, panel.left(), panel.right()),
                                           std::clamp(state.center.y, panel.top(), panel.bottom())};
                        CHECK(kinetra::length(state.center - nearest) >= state.radius);
                    }
            }
        }
}

TEST_CASE("Dotio's strip stays clear of the corner map and of the inspector's space (#1237)") {
    dotio::Application application(42);
    application.statistics = true;
    application.debug = true;
    application.time().slower();
    rates(application, 144);
    DebugMenu menu;
    const auto theme = dotio::theme();
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 800}, Vec2{1920, 1080}})
        for (const bool touch : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(touch);
            auto controls = dotio::touch_controls();
            dotio::Actions read;
            read.device = touch ? kinetra::Device::touch : kinetra::Device::keyboard;
            controls.read(SyntheticInput{}.next_frame(), dotio::bindings(), read, viewport);
            const auto panel = dotio::hud_layout(application, viewport, &controls).strip.panel;
            const auto map = dotio::map_layout(application, theme, viewport, false);
            REQUIRE(map.corner.has_value());
            CHECK(apart(panel, *map.corner));
            if (!touch)
                CHECK(panel.top() >=
                      inspector_area(menu, viewport, true, kinetra_lab::statistics_space).max.y);
        }
}

TEST_CASE("Dotio's strip above bars the player moved up stays clear of the corner map (#1237)") {
    dotio::Application application(42);
    application.statistics = true;
    rates(application, 144);
    const auto theme = dotio::theme();
    for (const bool debug : {false, true})
        for (const Vec2 viewport : {Vec2{390, 844}, Vec2{568, 320}, Vec2{640, 360}, Vec2{667, 375},
                                    Vec2{844, 390}, Vec2{1280, 800}})
            for (const bool touch : {false, true}) {
                application.debug = debug;
                auto controls = dotio::touch_controls();
                dotio::Actions read;
                read.device = touch ? kinetra::Device::touch : kinetra::Device::keyboard;
                controls.read(SyntheticInput{}.next_frame(), dotio::bindings(), read, viewport);
                const Vec2 room =
                    viewport - dotio::hud_layout(application, viewport, &controls).bars_group.size;
                const auto map = dotio::map_layout(application, theme, viewport, false).corner;
                REQUIRE(map.has_value());
                for (int step = 0; step < 33 * 33; ++step) {
                    const int row = step / 33;
                    const Vec2 share{float(step % 33) / 32, float(row) / 32};
                    CAPTURE(viewport.x);
                    CAPTURE(debug);
                    CAPTURE(touch);
                    CAPTURE(share.x);
                    CAPTURE(share.y);
                    dotio::HudPlaces places;
                    places.bars.placement = kinetra::ui::Placement{kinetra::ui::Anchor::top_left,
                                                                   Vec2{room.x * share.x, room.y * share.y} /
                                                                       DebugMenu::scale(viewport)};
                    const auto hud = dotio::hud_layout(application, viewport, &controls, places);
                    if (!apart(hud.bars_group, *map))
                        continue;
                    CHECK(apart(hud.strip.panel, *map));
                    CHECK(apart(hud.strip.panel, hud.bars_group));
                    CHECK(hud.strip.panel.left() >= 0);
                }
            }
}

TEST_CASE("Dotio's UPS meter measures against the set rate times the slow motion's speed (#1237)") {
    dotio::Application application(42);
    application.statistics = true;
    const auto ups = [&] {
        const auto hud = dotio::hud_layout(application, {1280, 800});
        return hud.statistics.back().at(1);
    };
    rates(application, 30);
    CHECK(ups().value == "30 / 60");
    CHECK(ups().meter.value() == doctest::Approx(0.5));
    application.time().slower();
    CHECK(ups().value == "30 / 30");
    CHECK(ups().meter.value() == doctest::Approx(1));
    application.statistics = false;
    const auto off = dotio::hud_layout(application, {1280, 800});
    CHECK(off.statistics.empty());
    CHECK(off.strip.panel.size.x == 0);
}

TEST_CASE("Dotio's UPS meter stays full in every slow motion while the game keeps up (#1237)") {
    dotio::Application application(42);
    application.statistics = true;
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    for (std::size_t speed = 0; speed < kinetra::TimeControl::speeds.size(); ++speed) {
        CAPTURE(application.time().speed());
        for (int frame = 0; frame < 130; ++frame)
            application.advance(1.0 / 60, {}, camera);
        double least = 1;
        for (int frame = 0; frame < 240; ++frame) {
            application.advance(1.0 / 60, {}, camera);
            least = std::min(
                least, dotio::hud_layout(application, camera.viewport).statistics.back().at(1).meter.value());
        }
        CHECK(least >= 0.9);
        application.time().slower();
    }
}

TEST_CASE("Dotio's HUD bars stay where they are while both thumbs hold their sticks away from their rest "
          "(#1072)") {
    dotio::Application application(42);
    constexpr Vec2 viewport{390, 844};
    auto controls = dotio::touch_controls();
    dotio::Actions touched;
    touched.device = kinetra::Device::touch;
    SyntheticInput input;
    touched = controls.read(input.next_frame(), dotio::bindings(), touched, viewport);
    touched.device = kinetra::Device::touch;
    const auto rest = dotio::hud_layout(application, viewport, &controls);
    const auto move = controls.states()[0], fire = controls.states()[1];
    const Vec2 move_landing = move.center + Vec2{1.5f * move.radius, -1.5f * move.radius};
    const Vec2 fire_landing = fire.center + Vec2{-1.5f * fire.radius, -1.5f * fire.radius};
    controls.read(input.touch_down(1, move_landing).touch_down(2, fire_landing).next_frame(),
                  dotio::bindings(), touched, viewport);
    REQUIRE(controls.holds(1));
    REQUIRE(controls.holds(2));
    REQUIRE(controls.states()[0].origin == move_landing);
    REQUIRE(controls.states()[1].origin == fire_landing);
    const auto held = dotio::hud_layout(application, viewport, &controls);
    REQUIRE(held.bars.size() == rest.bars.size());
    for (std::size_t i = 0; i < rest.bars.size(); ++i) {
        CAPTURE(i);
        CHECK(held.bars[i].corner == rest.bars[i].corner);
        CHECK(held.bars[i].size == rest.bars[i].size);
    }
}

TEST_CASE("Dotio draws its touch controls only while touch is the device") {
    Runtime runtime("Dotio touch drawing", 640, 400);
    runtime.reader().read_back(true);
    auto session = dotio::create_session(42, dotio::default_difficulty);
    SyntheticInput input;
    auto layout = dotio::touch_controls();
    layout.read(SyntheticInput{}.next_frame(), dotio::bindings(), {}, runtime.camera.viewport);
    const auto fire = layout.states()[1];
    const auto frame_at = [&](const kinetra::Input &frame_input) {
        session->advance(0, frame_input, runtime.camera);
        session->render(runtime);
        const auto pixel =
            runtime.reader().frame().pixel(int(fire.center.x + fire.radius - 2), int(fire.center.y));
        return std::array{pixel[0], pixel[1], pixel[2]};
    };
    const auto without = frame_at(input.next_frame());
    frame_at(input.touch_tap(1, {320, 100}).next_frame());
    const auto with = frame_at(input.next_frame());
    CHECK_MESSAGE(with != without, "the FIRE stick's ring must show while touch is the device");
    frame_at(input.tap(Key::w).next_frame());
    CHECK_MESSAGE(frame_at(input.next_frame()) == without, "a key must hide the controls");
}

namespace {
int statistics_pixels(const Runtime &runtime, const kinetra::ui::Rect &panel,
                      std::vector<bool> *rows = nullptr) {
    const auto &frame = runtime.reader().frame();
    int count = 0;
    for (int y = int(panel.top()); y < std::min(frame.height, int(panel.bottom())); ++y) {
        bool row = false;
        for (int x = int(panel.left()); x < std::min(frame.width, int(panel.right())); ++x)
            if (const auto pixel = frame.pixel(x, y); pixel[0] > 180 && pixel[1] > 180 && pixel[2] > 190) {
                ++count;
                row = true;
            }
        if (rows)
            rows->push_back(row);
    }
    return count;
}
int ghost_marker_pixels(const Runtime &runtime) {
    const auto &frame = runtime.reader().frame();
    int count = 0;
    for (int y = frame.height / 2 - 16; y < frame.height / 2 + 16; ++y)
        for (int x = frame.width / 2 - 16; x < frame.width / 2 + 16; ++x) {
            const auto pixel = frame.pixel(x, y);
            count += pixel[0] > 80 && pixel[0] < 125 && pixel[1] < 20 && pixel[2] > 240;
        }
    return count;
}
void ai_label_placement(Runtime &runtime, dotio::Application &application) {
    auto &enemy = application.simulation().get_enemies()[0];
    enemy.is_active = true;
    enemy.body.position = dotio::from_world(runtime.camera.position);
    application.debug = true;
    std::array<std::optional<std::pair<int, int>>, 2> label_size;
    for (const float zoom : {2.5f, 25.f, 60.f}) {
        runtime.camera.pixels_per_unit = zoom;
        CAPTURE(zoom);
        for (const bool kamikaze : {false, true}) {
            CAPTURE(kamikaze);
            if (kamikaze)
                enter(enemy, AiState::kamikaze);
            else
                enter(enemy, AiState::wander);
            application.layers.deselect(dotio::Layer::ai_states);
            dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
            const auto without_label = runtime.reader().frame().rgba;
            application.layers.select(dotio::Layer::ai_states);
            dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
            const auto with_label = runtime.reader().frame().rgba;
            const int width = int(runtime.camera.viewport.x), height = int(runtime.camera.viewport.y);
            int left = width, right = -1, top = height, bottom = -1;
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x) {
                    const auto offset = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                                         static_cast<std::size_t>(x)) *
                                        4;
                    if (with_label[offset] != without_label[offset] ||
                        with_label[offset + 1] != without_label[offset + 1] ||
                        with_label[offset + 2] != without_label[offset + 2]) {
                        left = std::min(left, x);
                        right = std::max(right, x);
                        top = std::min(top, y);
                        bottom = std::max(bottom, y);
                    }
                }
            CHECK_MESSAGE(
                (right >= left && std::abs(float(left + right + 1) / 2.f - float(width) / 2.f) <= 1),
                "AI label is missing or not centered above the agent");
            const auto label_width = kinetra::drawn_text_width(runtime, enemy.state_traits().label);
            CHECK_MESSAGE((std::abs(float(right - left + 1) - label_width) <= 2 &&
                           std::abs(float(bottom - top + 1) - kinetra::font::cap_height) <= 2),
                          "AI label is not the size of its text");
            auto &size = label_size[kamikaze ? 1 : 0];
            if (!size)
                size = std::pair{right - left, bottom - top};
            CHECK_MESSAGE((*size == std::pair{right - left, bottom - top}),
                          "AI label size changed with camera zoom");
            const float body_top = float(height) / 2.f - enemy.body.radius / 25 * zoom;
            CHECK_MESSAGE(std::abs(body_top - float(bottom + 1) - 6) <= 1,
                          "AI label lost its screen-pixel clearance above the projected body");
        }
    }
    enemy.is_active = false;
    application.debug = false;
    application.layers.deselect(dotio::Layer::ai_states);
    runtime.camera.pixels_per_unit = 25;
}
int statistics_bands(const Runtime &runtime, const kinetra::ui::Rect &panel) {
    std::vector<bool> rows;
    statistics_pixels(runtime, panel, &rows);
    constexpr int line_gap = 5;
    int bands = 0, dark = line_gap;
    for (const bool row : rows) {
        bands += row && dark >= line_gap;
        dark = row ? 0 : dark + 1;
    }
    return bands;
}
}

TEST_CASE("the summary names the systems that are off, and only while one is") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &application = session->application();
    const auto summary = [&session] { return session->status(); };
    const auto ordinary = summary();
    CHECK(ordinary.find("systems off") == std::string::npos);
    application.game_tick().disable(4);
    application.game_tick().disable(6);
    CHECK(summary() == ordinary + " | systems off: DECIDE, MOVE ENEMIES");
    application.game_tick().enable(4);
    application.game_tick().enable(6);
    CHECK(summary() == ordinary);
}

TEST_CASE("drawing interpolates the player and leaves the simulation and camera untouched") {
    Runtime reopened("Dotio interpolation", 320, 240);
    dotio::Application application(42);
    dotio::Commands commands;
    commands.direction = {1, 0};
    application.advance(0, commands, reopened.camera);
    application.advance(5.5 / 60, commands, reopened.camera);
    CHECK(application.interpolation() == doctest::Approx(0.5).epsilon(0.01));
    const auto objects = application.moving_objects().size();
    REQUIRE((application.before_tick().size() == objects && application.after_tick().size() == objects));
    auto &player = application.simulation().get_player();
    const auto simulated = player.body.position;
    const auto offset = application.simulation().world_offset();
    REQUIRE(application.after_tick()[0]);
    CHECK_MESSAGE(*application.after_tick()[0] == simulated + offset,
                  "The snapshot after the last tick must match the simulated player");
    CHECK_MESSAGE(application.before_tick()[0]->x != application.after_tick()[0]->x,
                  "The moving player did not move during the last tick");
    {
        const dotio::PresentedPositions presented(application);
        const auto &before = *application.before_tick()[0], &after = *application.after_tick()[0];
        const float blend = float(application.interpolation());
        CHECK_MESSAGE(
            (std::abs(player.body.position.x + offset.x - (before.x + (after.x - before.x) * blend)) <
                 1e-3f &&
             std::abs(player.body.position.y + offset.y - (before.y + (after.y - before.y) * blend)) < 1e-3f),
            "While drawing, the player must sit between its last two ticks");
    }
    CHECK_MESSAGE(player.body.position == simulated,
                  "PresentedPositions did not restore the simulated position");
    const auto camera = reopened.camera.position;
    dotio::render(reopened, application, settings_for(application), kinetra::DebugMenu{});
    CHECK_MESSAGE(player.body.position == simulated,
                  "Drawing left the interpolated position in the simulation");
    CHECK_MESSAGE(reopened.camera.position == camera, "Drawing left the camera on the interpolated player");
}

TEST_CASE("wall colors vary across the map without seams or low contrast") {
    const auto first_color = dotio::wall_color(-120, 30);
    const auto distant_color = dotio::wall_color(120, -30);
    CHECK_MESSAGE(std::abs(first_color.r - distant_color.r) + std::abs(first_color.g - distant_color.g) >
                      0.05f,
                  "Walls lost their spatial color variation");
    for (int row = -200; row <= 200; ++row) {
        const auto color = dotio::wall_color(row, row * 2);
        const auto next = dotio::wall_color(row + 1, row * 2 + 1);
        CHECK_MESSAGE((color.r >= 0.19f && color.g >= 0.21f && color.b >= 0.26f && color.r <= 0.45f &&
                       color.g <= 0.51f && color.b <= 0.58f && color.a == 1),
                      "Wall palette lost contrast against the black background");
        CHECK_MESSAGE((std::abs(color.r - next.r) < 0.02f && std::abs(color.g - next.g) < 0.02f &&
                       std::abs(color.b - next.b) < 0.02f),
                      "Wall gradient has a color seam");
    }
}

TEST_CASE("input culling statistics AI labels and the Ghost marker render as specified") {
    Runtime reopened("Dotio presentation", 320, 240);
    reopened.reader().read_back(true);
    SyntheticInput controls;
    controls.tap(Key::space).press(Key::shift).press(Key::right).press(Key::w);
    controls.move_to({150, 200}).press_button(MouseButton::left).scroll(2);
    const auto mapped = dotio::read_commands(controls.next_frame(), reopened.camera);
    CHECK_MESSAGE((mapped.teleport && mapped.shoot && mapped.zoom_steps == 2),
                  "Dotio teleport/shoot/wheel mapping failed");
    CHECK_MESSAGE((mapped.direction.x == 1 && mapped.direction.y == 1 && mapped.camera_pan.x == 1),
                  "Dotio WASD and arrows must share movement intent");
    dotio::Application application(42);
    application.advance(0, {}, reopened.camera);
    dotio::render(reopened, application, settings_for(application), kinetra::DebugMenu{});
    const auto panel = [&] {
        dotio::Application shown(42);
        shown.statistics = true;
        shown.debug = application.debug;
        return dotio::hud_layout(shown, reopened.camera.viewport).strip.panel;
    };
    CHECK_MESSAGE(statistics_pixels(reopened, panel()) == 0,
                  "Disabled statistics rendered outside debug mode");
    const auto geometry_triangles = [&]() {
        GLuint query = 0;
        glGenQueries(1, &query);
        glBeginQuery(GL_PRIMITIVES_GENERATED, query);
        dotio::render(reopened, application, settings_for(application), kinetra::DebugMenu{});
        glEndQuery(GL_PRIMITIVES_GENERATED);
        GLuint triangles = 0;
        glGetQueryObjectuiv(query, GL_QUERY_RESULT, &triangles);
        glDeleteQueries(1, &query);
        return triangles;
    };
    const auto baseline_triangles = geometry_triangles();
    auto &enemy = application.simulation().get_enemies()[0];
    enemy.is_active = true;
    enemy.body.position = dotio::from_world(reopened.camera.position + Vec2{1000, 1000});
    CHECK_MESSAGE(geometry_triangles() == baseline_triangles,
                  "Offscreen enemy still submits circle geometry");
    const float half_width = reopened.camera.viewport.x / (2 * reopened.camera.pixels_per_unit);
    enemy.body.position = dotio::from_world(reopened.camera.position + Vec2{half_width + 0.2f, 0});
    CHECK_MESSAGE(geometry_triangles() > baseline_triangles, "Culling removed an edge-crossing enemy circle");
    enemy.is_active = false;
    auto &arrow = application.simulation().get_arrows()[0];
    arrow.is_active = true;
    arrow.body.velocity = {1, 0};
    arrow.body.position = dotio::from_world(reopened.camera.position + Vec2{1000, 1000});
    CHECK_MESSAGE(geometry_triangles() == baseline_triangles,
                  "Offscreen arrow still submits segment geometry");
    arrow.body.position = dotio::from_world(reopened.camera.position + Vec2{half_width + 0.2f, 0});
    CHECK_MESSAGE(geometry_triangles() > baseline_triangles,
                  "Culling removed an edge-crossing arrow segment");
    arrow.is_active = false;

    ai_label_placement(reopened, application);

    application.statistics = true;
    dotio::render(reopened, application, settings_for(application), kinetra::DebugMenu{});
    CHECK_MESSAGE((!application.debug && statistics_pixels(reopened, panel()) > 0),
                  "Enabled statistics are hidden outside debug mode");
    CHECK_MESSAGE(statistics_bands(reopened, panel()) == 1, "Normal statistics is not a single row");
    application.debug = true;
    dotio::render(reopened, application, settings_for(application), kinetra::DebugMenu{});
    CHECK_MESSAGE(statistics_bands(reopened, panel()) == 2,
                  "Agent counts are not on a separate row above timing statistics");
    application.debug = false;
    application.statistics = false;
    dotio::render(reopened, application, settings_for(application), kinetra::DebugMenu{});
    CHECK_MESSAGE(statistics_pixels(reopened, panel()) == 0, "Statistics toggle did not hide the overlay");
    application.debug = application.statistics = true;
    for (const auto layer : {dotio::Layer::velocity, dotio::Layer::collision_shapes, dotio::Layer::ai_states,
                             dotio::Layer::forces})
        application.layers.select(layer);
    select_paths(application);
    dotio::render(reopened, application, settings_for(application), kinetra::DebugMenu{});
    CHECK_MESSAGE(glGetError() == GL_NO_ERROR, "Dotio debug rendering failed");
    application.debug = application.ghost = true;
    application.simulation().get_ghost().body.position = application.simulation().get_player().body.position;
    application.simulation().get_ghost().body.position.x += 1000;
    reopened.camera.position = dotio::to_world(application.simulation().get_ghost().body.position);
    dotio::render(reopened, application, settings_for(application), kinetra::DebugMenu{});
    CHECK_MESSAGE(ghost_marker_pixels(reopened) == 0, "Ghost camera still draws a purple player marker");
}

TEST_CASE(
    "under the bitmap text fallback the statistics end at their edge and AI labels stay centered (#756)") {
    Runtime runtime("Dotio text fallback", 320, 240);
    runtime.reader().read_back(true);
    runtime.renderer().force_text_fallback(true);
    REQUIRE_FALSE(runtime.renderer().text_available());
    dotio::Application application(42);
    application.advance(0, {}, runtime.camera);
    ai_label_placement(runtime, application);
    application.statistics = true;
    dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
    const auto &frame = runtime.reader().frame();
    REQUIRE(frame.width == 320);
    const auto hud = dotio::hud_layout(application, runtime.camera.viewport);
    const float edge = hud.strip.rows.back().back().item.right();
    int rightmost = -1;
    for (int y = int(hud.strip.panel.top()); y < int(hud.strip.panel.bottom()); ++y)
        for (int x = int(hud.strip.panel.center().x); x < frame.width; ++x)
            if (const auto pixel = frame.pixel(x, y); pixel[0] > 180 && pixel[1] > 180 && pixel[2] > 190)
                rightmost = std::max(rightmost, x);
    CHECK_MESSAGE((float(rightmost) >= edge - 4 && float(rightmost) < edge + 1),
                  "right-aligned statistics do not end at their edge: ", rightmost);
}

TEST_CASE("an enemy's path passes under the player it crosses") {
    Runtime runtime("Dotio paths under bodies", 640, 480);
    runtime.reader().read_back(true);
    dotio::Application application(42);
    application.debug = true;
    select_paths(application);
    application.simulation().enemy_tuning().wander = dotio::WanderMode::path;
    runtime.camera.pixels_per_unit = 100;
    auto &world = application.simulation();
    const auto player_color = [](std::array<std::uint8_t, 4> pixel) {
        return std::abs(pixel[0] - 102) < 30 && pixel[1] < 30 && pixel[2] > 225;
    };
    std::optional<Vec2> crossing;
    Vec2 shift;
    for (int frame = 0; frame < 3000 && !crossing; ++frame) {
        application.advance(1.0 / 60, {}, runtime.camera);
        const auto &player = world.get_player();
        const auto simulated = dotio::to_world(player.body.position);
        const dotio::PresentedPositions presented(application);
        shift = dotio::to_world(player.body.position) - simulated;
        for (auto &enemy : world.get_enemies()) {
            if (!enemy.is_active || enemy.frozen || enemy.route.route().empty())
                continue;
            Vec2 from = enemy.body.position;
            for (const auto waypoint : enemy.route.route()) {
                const auto segment = waypoint - from;
                const float squared = dot(segment, segment);
                const auto point =
                    from +
                    segment * (squared > 0
                                   ? std::clamp(dot(player.body.position - from, segment) / squared, 0.f, 1.f)
                                   : 0.f);
                if (length(point - player.body.position) < 0.6f * player.body.radius) {
                    crossing = dotio::to_world(point);
                    break;
                }
                from = waypoint;
            }
            if (crossing)
                break;
        }
    }
    REQUIRE_MESSAGE(crossing, "No enemy path crossed the player");
    dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
    auto camera = runtime.camera;
    camera.position += shift;
    const auto at = camera.world_to_screen(*crossing);
    CHECK_MESSAGE(
        player_color(runtime.reader().frame().pixel(int(std::lround(at.x)), int(std::lround(at.y)))),
        "An enemy's path covers the player");
}

TEST_CASE("an enemy's force goes over the player it crosses") {
    Runtime runtime("Dotio forces over bodies", 640, 480);
    runtime.reader().read_back(true);
    dotio::Application application(42);
    application.debug = true;
    application.layers.select(dotio::Layer::forces);
    runtime.camera.pixels_per_unit = 100;
    auto &world = application.simulation();
    const auto player_color = [](std::array<std::uint8_t, 4> pixel) {
        return std::abs(pixel[0] - 102) < 30 && pixel[1] < 30 && pixel[2] > 225;
    };
    const auto shaft = [&](dotio::Enemy &enemy) {
        const auto start = dotio::to_world(enemy.body.position);
        const auto arrow = debug_arrow(start, share_arrow(enemy.steering(), enemy.steering_limit()),
                                       dotio::arrow_reference, runtime.camera.pixels_per_unit, force_arrow);
        return arrow ? std::pair{arrow->start, arrow->shaft_end} : std::pair{start, start};
    };
    world.enemy_tuning().wander = dotio::WanderMode::steering;
    auto &placed = world.get_enemies()[0];
    placed.is_active = true;
    placed.frozen = false;
    placed.body.velocity = {};
    placed.body.position = world.get_player().body.position + Vec2{2.5f * placed.body.radius, 0};
    placed.wander_heading = 3.14159265f;
    std::optional<Vec2> crossing;
    Vec2 shift;
    for (int frame = 0; frame < 3000 && !crossing; ++frame) {
        dotio::Commands walk;
        dotio::Enemy *nearest = nullptr;
        for (auto &enemy : world.get_enemies())
            if (enemy.is_active &&
                (!nearest || length(enemy.body.position - world.get_player().body.position) <
                                 length(nearest->body.position - world.get_player().body.position)))
                nearest = &enemy;
        if (nearest) {
            const auto [start, end] = shaft(*nearest);
            walk.direction =
                normalized((start + end) / 2 - dotio::to_world(world.get_player().body.position));
        }
        application.advance(1.0 / 60, walk, runtime.camera);
        const auto &player = world.get_player();
        const auto simulated = dotio::to_world(player.body.position);
        const dotio::PresentedPositions presented(application);
        shift = dotio::to_world(player.body.position) - simulated;
        const auto center = dotio::to_world(player.body.position);
        for (auto &enemy : world.get_enemies()) {
            if (!enemy.is_active)
                continue;
            const auto [start, end] = shaft(enemy);
            if (start == end)
                continue;
            const auto segment = end - start;
            const auto point =
                start + segment * std::clamp(dot(center - start, segment) / dot(segment, segment), 0.f, 1.f);
            if (length(point - center) < 0.8f * player.body.radius / 25 &&
                length(point - start) > 1.5f * enemy.body.radius / 25) {
                crossing = point;
                break;
            }
        }
    }
    REQUIRE_MESSAGE(crossing, "No enemy force crossed the player");
    dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
    auto camera = runtime.camera;
    camera.position += shift;
    const auto at = camera.world_to_screen(*crossing);
    CHECK_MESSAGE(
        !player_color(runtime.reader().frame().pixel(int(std::lround(at.x)), int(std::lround(at.y)))),
        "The player covers an enemy's force that crosses it");
}

TEST_CASE("the player's velocity vector goes over the enemies it crosses") {
    Runtime runtime("Dotio vectors over bodies", 640, 480);
    runtime.reader().read_back(true);
    dotio::Application application(42);
    application.debug = true;
    application.layers.select(dotio::Layer::velocity);
    runtime.camera.pixels_per_unit = 100;
    auto &world = application.simulation();
    const auto vector_color = [](std::array<std::uint8_t, 4> pixel) {
        return std::abs(pixel[0] - 204) < 25 && pixel[1] > 230 && std::abs(pixel[2] - 77) < 25;
    };
    const auto shaft = [&](Vec2 position, Vec2 velocity, float top_speed) {
        const auto start = dotio::to_world(position);
        return std::pair{start, start + share_arrow(velocity, top_speed)};
    };
    std::optional<Vec2> crossing;
    Vec2 shift;
    for (int frame = 0; frame < 3000 && !crossing; ++frame) {
        dotio::Commands walk;
        const dotio::Enemy *nearest = nullptr;
        for (auto &enemy : world.get_enemies())
            if (enemy.is_active &&
                (!nearest || length(enemy.body.position - world.get_player().body.position) <
                                 length(nearest->body.position - world.get_player().body.position)))
                nearest = &enemy;
        if (nearest)
            walk.direction = normalized(dotio::to_world(nearest->body.position) -
                                        dotio::to_world(world.get_player().body.position));
        application.advance(1.0 / 60, walk, runtime.camera);
        const auto &player = world.get_player();
        const auto simulated = dotio::to_world(player.body.position);
        const dotio::PresentedPositions presented(application);
        shift = dotio::to_world(player.body.position) - simulated;
        const auto [start, end] =
            shaft(player.body.position, player.body.velocity, player.settling_speed(player.speed));
        if (start == end)
            continue;
        for (auto &enemy : world.get_enemies()) {
            if (!enemy.is_active)
                continue;
            const auto center = dotio::to_world(enemy.body.position);
            const float radius = enemy.body.radius / 25;
            const auto segment = end - start;
            const auto point =
                start + segment * std::clamp(dot(center - start, segment) / dot(segment, segment), 0.f, 1.f);
            const auto [own_start, own_end] =
                shaft(enemy.body.position, enemy.body.velocity, enemy.settling_speed(enemy.steering_limit()));
            auto drawn = runtime.camera;
            drawn.position += shift;
            if (length(point - center) < 0.6f * radius &&
                distance_to_segment(point, own_start, own_end) > 0.3f * radius &&
                length(point - start) > 1.5f * player.body.radius / 25 &&
                drawn.world_to_screen(point).y < 0.6f * runtime.camera.viewport.y) {
                crossing = point;
                break;
            }
        }
    }
    REQUIRE_MESSAGE(crossing, "The player's vector crossed no enemy");
    dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
    auto camera = runtime.camera;
    camera.position += shift;
    const auto at = camera.world_to_screen(*crossing);
    bool covered = false;
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx)
            covered = covered || vector_color(runtime.reader().frame().pixel(int(std::lround(at.x)) + dx,
                                                                             int(std::lround(at.y)) + dy));
    CHECK_MESSAGE(covered, "An enemy covers the player's vector that crosses it");
}

TEST_CASE("an enemy's velocity vector starts over the enemy itself") {
    Runtime runtime("Dotio vector start", 640, 480);
    runtime.reader().read_back(true);
    dotio::Application application(42);
    application.debug = true;
    application.layers.select(dotio::Layer::velocity);
    runtime.camera.pixels_per_unit = 100;
    auto &world = application.simulation();
    const auto vector_color = [](std::array<std::uint8_t, 4> pixel) {
        return std::abs(pixel[0] - 204) < 25 && pixel[1] > 230 && std::abs(pixel[2] - 77) < 25;
    };
    std::optional<Vec2> start;
    Vec2 shift;
    for (int frame = 0; frame < 3000 && !start; ++frame) {
        application.advance(1.0 / 60, {}, runtime.camera);
        const auto simulated = dotio::to_world(world.get_player().body.position);
        const dotio::PresentedPositions presented(application);
        shift = dotio::to_world(world.get_player().body.position) - simulated;
        for (auto &enemy : world.get_enemies()) {
            if (!enemy.is_active || length(enemy.body.velocity) == 0)
                continue;
            const auto center = dotio::to_world(enemy.body.position);
            const float radius = enemy.body.radius / 25;
            const auto point = center + normalized(dotio::to_world(enemy.body.velocity)) * (0.5f * radius);
            bool clear = length(dotio::to_world(world.get_player().body.position) - center) > 3 * radius;
            for (auto &other : world.get_enemies())
                clear = clear && (&other == &enemy || !other.is_active ||
                                  length(dotio::to_world(other.body.position) - center) > 3 * radius);
            const auto at = runtime.camera.world_to_screen(point - shift);
            if (clear && at.x > 100 && at.y > 60 && at.x < 540 && at.y < 300) {
                start = point;
                break;
            }
        }
    }
    REQUIRE_MESSAGE(start, "No moving enemy stood clear of the others in view");
    dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
    auto camera = runtime.camera;
    camera.position += shift;
    const auto at = camera.world_to_screen(*start);
    bool shown = false;
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx)
            shown = shown || vector_color(runtime.reader().frame().pixel(int(std::lround(at.x)) + dx,
                                                                         int(std::lround(at.y)) + dy));
    CHECK_MESSAGE(shown, "An enemy's vector does not start over the enemy");
}

TEST_CASE("an enemy's force starts over the enemy itself") {
    Runtime runtime("Dotio force start", 640, 480);
    runtime.reader().read_back(true);
    dotio::Application application(42);
    application.debug = true;
    application.layers.select(dotio::Layer::forces);
    runtime.camera.pixels_per_unit = 100;
    auto &world = application.simulation();
    const auto force_color = [](std::array<std::uint8_t, 4> pixel) {
        return pixel[0] > 230 && std::abs(pixel[1] - 102) < 25 && std::abs(pixel[2] - 230) < 25;
    };
    std::optional<Vec2> start;
    Vec2 shift;
    for (int frame = 0; frame < 3000 && !start; ++frame) {
        application.advance(1.0 / 60, {}, runtime.camera);
        const auto simulated = dotio::to_world(world.get_player().body.position);
        const dotio::PresentedPositions presented(application);
        shift = dotio::to_world(world.get_player().body.position) - simulated;
        for (auto &enemy : world.get_enemies()) {
            if (!enemy.is_active || length(enemy.steering()) == 0)
                continue;
            const auto center = dotio::to_world(enemy.body.position);
            const float radius = enemy.body.radius / 25;
            const auto point = center + normalized(dotio::to_world(enemy.steering())) * (0.5f * radius);
            bool clear = length(dotio::to_world(world.get_player().body.position) - center) > 3 * radius;
            for (auto &other : world.get_enemies())
                clear = clear && (&other == &enemy || !other.is_active ||
                                  length(dotio::to_world(other.body.position) - center) > 3 * radius);
            const auto at = runtime.camera.world_to_screen(point - shift);
            if (clear && at.x > 100 && at.y > 60 && at.x < 540 && at.y < 300) {
                start = point;
                break;
            }
        }
    }
    REQUIRE_MESSAGE(start, "No steering enemy stood clear of the others in view");
    dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
    auto camera = runtime.camera;
    camera.position += shift;
    const auto at = camera.world_to_screen(*start);
    bool shown = false;
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx)
            shown = shown || force_color(runtime.reader().frame().pixel(int(std::lround(at.x)) + dx,
                                                                        int(std::lround(at.y)) + dy));
    CHECK_MESSAGE(shown, "An enemy's force does not start over the enemy");
}

TEST_CASE("an enemy's path is about 2.5 screen pixels wide at every zoom") {
    for (const float zoom : {5.f, 50.f}) {
        CAPTURE(zoom);
        Runtime runtime("Dotio path width", 640, 480);
        runtime.reader().read_back(true);
        dotio::Application application(42);
        application.debug = true;
        select_paths(application);
        application.simulation().enemy_tuning().wander = dotio::WanderMode::path;
        auto &world = application.simulation();
        std::optional<std::pair<Vec2, Vec2>> sample;
        Color color{};
        Vec2 shift;
        for (int frame = 0; frame < 12000 && !sample; ++frame) {
            runtime.camera.pixels_per_unit = zoom;
            application.advance(1.0 / 60, {}, runtime.camera);
            const auto simulated = dotio::to_world(world.get_player().body.position);
            const dotio::PresentedPositions presented(application);
            shift = dotio::to_world(world.get_player().body.position) - simulated;
            for (auto &enemy : world.get_enemies()) {
                const auto route = enemy.route.route();
                if (!enemy.is_active || enemy.frozen || route.size() < 2)
                    continue;
                for (std::size_t i = 1; i < route.size() && !sample; ++i) {
                    const auto a = dotio::to_world(route[i - 1]), b = dotio::to_world(route[i]);
                    const bool straight = std::abs(a.x - b.x) < 0.01f || std::abs(a.y - b.y) < 0.01f;
                    const auto middle = (a + b) / 2;
                    const auto at = runtime.camera.world_to_screen(middle - shift);
                    bool clear = length(dotio::to_world(world.get_player().body.position) - middle) > 2;
                    for (auto &other : world.get_enemies())
                        clear = clear && (!other.is_active ||
                                          length(dotio::to_world(other.body.position) - middle) > 2);
                    const auto map =
                        dotio::map_layout(application, dotio::theme(), runtime.camera.viewport, false);
                    const bool under_map = map.corner && at.x > map.corner->corner.x - 20 &&
                                           at.y < map.corner->corner.y + map.corner->size.y + 20;
                    if (straight && clear && length(b - a) > 0 && at.x > 20 && at.y > 20 && at.x < 620 &&
                        at.y < 460 && !(at.x < 400 && at.y > 330) && !under_map) {
                        sample = std::pair{middle, perpendicular(normalized(b - a))};
                        color = state_of(enemy) == AiState::kamikaze  ? dotio::state_color::kamikaze
                                : state_of(enemy) == AiState::recover ? dotio::state_color::recover
                                : state_of(enemy) == AiState::pursue  ? dotio::state_color::pursue
                                                                      : dotio::state_color::wander;
                    }
                }
                if (sample)
                    break;
            }
        }
        REQUIRE_MESSAGE(sample, "No straight path segment stood clear in view");
        REQUIRE(runtime.camera.pixels_per_unit == zoom);
        dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
        auto camera = runtime.camera;
        camera.position += shift;
        const auto matches = [&](std::array<std::uint8_t, 4> pixel) {
            return std::abs(pixel[0] - int(color.r * 255)) < 30 &&
                   std::abs(pixel[1] - int(color.g * 255)) < 30 &&
                   std::abs(pixel[2] - int(color.b * 255)) < 30;
        };
        const auto center = camera.world_to_screen(sample->first);
        const Vec2 across{sample->second.x, -sample->second.y};
        int pixels = 0;
        for (int step = -8; step <= 8; ++step) {
            const auto at = center + across * float(step);
            pixels += matches(runtime.reader().frame().pixel(int(std::lround(at.x)), int(std::lround(at.y))));
        }
        CHECK(pixels >= 2);
        CHECK(pixels <= 3);
    }
}

TEST_CASE("an enemy's velocity and forces are as long as their share of the limit at every zoom") {
    Runtime runtime("Dotio arrow lengths", 800, 800);
    runtime.reader().read_back(true);
    dotio::Application application(42);
    application.debug = application.invulnerable = true;
    runtime.camera.pixels_per_unit = 100;
    auto &world = application.simulation();
    dotio::Enemy *found = nullptr;
    for (int frame = 0; frame < 3000 && !found; ++frame) {
        application.advance(1.0 / 60, {}, runtime.camera);
        for (auto &enemy : world.get_enemies()) {
            if (!enemy.is_active || enemy.frozen || enemy.steered_passing() ||
                length(enemy.steering()) < 0.5f * enemy.steering_limit() || enemy.separation() != Vec2{} ||
                length(enemy.body.velocity) < 0.3f * enemy.settling_speed(enemy.steering_limit()))
                continue;
            const float clearance = 25 * 2 * dotio::arrow_reference;
            bool clear = length(world.get_player().body.position - enemy.body.position) > clearance;
            for (auto &other : world.get_enemies())
                clear = clear && (&other == &enemy || !other.is_active ||
                                  length(other.body.position - enemy.body.position) > clearance);
            for (const auto &prop : world.get_objects())
                clear = clear && length(prop.body.position - enemy.body.position) > clearance;
            if (clear) {
                found = &enemy;
                break;
            }
        }
    }
    REQUIRE_MESSAGE(found, "No steering enemy stood clear of the other bodies");
    auto &enemy = *found;
    Vec2 center;
    {
        const auto simulated = dotio::to_world(world.get_player().body.position);
        const dotio::PresentedPositions presented(application);
        center = dotio::to_world(enemy.body.position);
        runtime.camera.position = center - (dotio::to_world(world.get_player().body.position) - simulated);
    }
    const auto pixel_at = [&](Vec2 offset) {
        dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
        const auto &frame = runtime.reader().frame();
        const auto at = Vec2{float(frame.width) / 2, float(frame.height) / 2} +
                        Vec2{offset.x, -offset.y} * runtime.camera.pixels_per_unit;
        return frame.pixel(int(std::lround(at.x)), int(std::lround(at.y)));
    };
    const auto velocity_color = [](std::array<std::uint8_t, 4> pixel) {
        return std::abs(pixel[0] - 204) < 25 && pixel[1] > 230 && std::abs(pixel[2] - 77) < 25;
    };
    const auto state_color = [](std::array<std::uint8_t, 4> pixel) {
        return pixel[0] > 230 && std::abs(pixel[1] - 102) < 25 && std::abs(pixel[2] - 230) < 25;
    };
    const auto white = [](std::array<std::uint8_t, 4> pixel) {
        return pixel[0] > 215 && pixel[1] > 215 && pixel[2] > 215;
    };
    const float limit = enemy.steering_limit();
    const auto velocity = share_arrow(enemy.body.velocity, enemy.settling_speed(limit));
    const auto state = share_arrow(enemy.steering(), limit);
    const auto result = share_arrow(enemy.steering() + enemy.separation(), limit);
    CHECK(length(state) == doctest::Approx(dotio::arrow_reference * length(enemy.steering()) / limit));
    for (const float zoom : {100.f, 40.f}) {
        CAPTURE(zoom);
        runtime.camera.pixels_per_unit = zoom;
        application.layers.select(dotio::Layer::velocity);
        application.layers.deselect(dotio::Layer::forces);
        CHECK_MESSAGE(velocity_color(pixel_at(velocity * 0.7f)),
                      "The velocity arrow does not reach its share of the top speed");
        CHECK_MESSAGE(!velocity_color(pixel_at(velocity * 1.15f)),
                      "The velocity arrow is longer than its share of the top speed");
        application.layers.deselect(dotio::Layer::velocity);
        application.layers.select(dotio::Layer::forces);
        select_force_parts(application, {dotio::Layer::state_force});
        CHECK_MESSAGE(state_color(pixel_at(state * 0.5f)), "STATE does not reach its share of the limit");
        CHECK_MESSAGE(!state_color(pixel_at(state * 1.15f)), "STATE is longer than its share of the limit");
        select_force_parts(application, {dotio::Layer::result_force});
        CHECK_MESSAGE(white(pixel_at(result * 0.4f)), "RESULT does not reach its share of the limit");
        CHECK_MESSAGE(!white(pixel_at(result * 1.15f)), "RESULT is longer than its share of the limit");
        select_force_parts(application, {dotio::Layer::state_force, dotio::Layer::passing_force,
                                         dotio::Layer::separation_force, dotio::Layer::result_force});
        CHECK_MESSAGE(state_color(pixel_at(state * 0.5f)), "RESULT hides the part that decides it");
        select_force_parts(application, {dotio::Layer::passing_force, dotio::Layer::separation_force});
        const auto no_force = pixel_at(state * 0.5f);
        CHECK_MESSAGE((!state_color(no_force) && !white(no_force)), "A part shows while it is off");
    }
    runtime.camera.pixels_per_unit = 100;
    select_force_parts(application, {dotio::Layer::state_force});
    world.settings().movement_multiplier *= 2;
    CHECK_MESSAGE(!state_color(pixel_at(state * 0.7f)), "STATE ignores the steering limit");
    CHECK_MESSAGE(state_color(pixel_at(state * 0.25f)), "STATE is not half as long at twice the limit");
}

TEST_CASE("a ring around the selected enemy shows where an arrow at its limit ends") {
    Runtime runtime("Dotio limit ring", 800, 800);
    runtime.reader().read_back(true);
    dotio::Application application(42);
    application.debug = application.invulnerable = true;
    application.layers.select(dotio::Layer::velocity);
    runtime.camera.pixels_per_unit = 100;
    auto &world = application.simulation();
    dotio::Enemy *found = nullptr;
    for (int frame = 0; frame < 3000 && !found; ++frame) {
        application.advance(1.0 / 60, {}, runtime.camera);
        for (auto &enemy : world.get_enemies())
            if (enemy.is_active && !enemy.frozen) {
                found = &enemy;
                break;
            }
    }
    REQUIRE_MESSAGE(found, "No enemy is awake");
    Vec2 center;
    {
        const auto simulated = dotio::to_world(world.get_player().body.position);
        const dotio::PresentedPositions presented(application);
        center = dotio::to_world(found->body.position);
        runtime.camera.position = center - (dotio::to_world(world.get_player().body.position) - simulated);
    }
    const auto ring = [&] {
        dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
        const auto &frame = runtime.reader().frame();
        std::array<int, 16> brightness{};
        for (std::size_t i = 0; i < brightness.size(); ++i) {
            const float angle = 6.2831853f * float(i) / float(brightness.size());
            const auto at = Vec2{float(frame.width) / 2, float(frame.height) / 2} +
                            Vec2{std::cos(angle), std::sin(angle)} *
                                (dotio::arrow_reference * runtime.camera.pixels_per_unit);
            const auto pixel = frame.pixel(int(std::lround(at.x)), int(std::lround(at.y)));
            brightness[i] = pixel[0] + pixel[1] + pixel[2];
        }
        return brightness;
    };
    const auto brighter = [](const std::array<int, 16> &with, const std::array<int, 16> &without) {
        int count = 0;
        for (std::size_t i = 0; i < with.size(); ++i)
            count += with[i] > without[i] + 60;
        return count;
    };
    const auto unselected = ring();
    application.select_enemy(dotio::to_world(found->body.position));
    REQUIRE(application.selected_enemy() == found);
    CHECK_MESSAGE(brighter(ring(), unselected) >= 10, "No ring at the limit around the selected enemy");
    application.layers.deselect(dotio::Layer::velocity);
    const auto without_layers = ring();
    application.clear_selected_enemy();
    CHECK_MESSAGE(brighter(without_layers, ring()) == 0, "The ring shows without VELOCITY or FORCES");
}

namespace {
int pixels_of(const Runtime &runtime, kinetra::Color color) {
    const auto &frame = runtime.reader().frame();
    int count = 0;
    for (int y = 0; y < frame.height; ++y)
        for (int x = 0; x < frame.width; ++x) {
            const auto pixel = frame.pixel(x, y);
            const auto near = [](std::uint8_t channel, float value) {
                return std::abs(float(channel) - value * 255) <= 20;
            };
            count += near(pixel[0], color.r) && near(pixel[1], color.g) && near(pixel[2], color.b);
        }
    return count;
}
}

TEST_CASE("the aids of the selected enemy draw what it wants, its trail and the cells it searched") {
    Runtime runtime("Dotio aids", 800, 800);
    runtime.reader().read_back(true);
    dotio::Application application(42);
    application.debug = application.invulnerable = true;
    runtime.camera.pixels_per_unit = 40;
    auto &world = application.simulation();
    dotio::Enemy *found = nullptr;
    for (int frame = 0; frame < 3000 && !found; ++frame) {
        application.advance(1.0 / 60, {}, runtime.camera);
        for (auto &enemy : world.get_enemies())
            if (enemy.is_active && !enemy.frozen) {
                found = &enemy;
                break;
            }
    }
    REQUIRE_MESSAGE(found, "No enemy is awake");
    application.select_enemy(dotio::to_world(found->body.position));
    REQUIRE(application.selected_enemy() == found);
    application.camera_locked = true;
    application.layers.select(dotio::Layer::aids);
    for (int frame = 0; frame < 240; ++frame) {
        application.advance(1.0 / 60, {}, runtime.camera);
        REQUIRE(application.selected_enemy() == found);
    }
    REQUIRE(found->wanted() != Vec2{});
    const auto colors =
        std::array{dotio::layer_color::wanted, dotio::layer_color::trail, dotio::layer_color::sensing};
    const auto counts = [&] {
        dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
        std::array<int, 3> result{};
        for (std::size_t i = 0; i < colors.size(); ++i)
            result[i] = pixels_of(runtime, colors[i]);
        return result;
    };
    const auto with = counts();
    application.layers.deselect(dotio::Layer::aids);
    const auto without = counts();
    for (std::size_t i = 0; i < colors.size(); ++i) {
        CAPTURE(i);
        CHECK(with[i] > without[i] + 40);
    }
    application.layers.select(dotio::Layer::aids);
    application.layers.deselect(dotio::Layer::sensing);
    CHECK(counts()[2] <= without[2]);
}

TEST_CASE("in Debug Mode an enemy's body shows its state's color and glyph, without INVULNERABLE") {
    Runtime runtime("Dotio state colors", 640, 480);
    runtime.reader().read_back(true);
    dotio::Application application(42);
    REQUIRE_FALSE(application.invulnerable);
    runtime.camera.pixels_per_unit = 100;
    auto &world = application.simulation();
    dotio::Enemy *found = nullptr;
    Vec2 shift;
    for (int frame = 0; frame < 3000 && !found; ++frame) {
        application.advance(1.0 / 60, {}, runtime.camera);
        const auto simulated = dotio::to_world(world.get_player().body.position);
        const dotio::PresentedPositions presented(application);
        shift = dotio::to_world(world.get_player().body.position) - simulated;
        for (auto &enemy : world.get_enemies()) {
            const auto state = state_of(enemy);
            if (!enemy.is_active || state == AiState::attack || state == AiState::kamikaze)
                continue;
            const auto center = dotio::to_world(enemy.body.position);
            const float radius = enemy.body.radius / 25;
            bool clear = length(dotio::to_world(world.get_player().body.position) - center) > 3 * radius;
            for (auto &other : world.get_enemies())
                clear = clear && (&other == &enemy || !other.is_active ||
                                  length(dotio::to_world(other.body.position) - center) > 3 * radius);
            if (clear) {
                found = &enemy;
                break;
            }
        }
    }
    REQUIRE_MESSAGE(found, "No enemy outside ATTACK and KAMIKAZE stood clear of the others");
    runtime.camera.position = dotio::to_world(found->body.position);
    const std::string state = found->state_traits().label;
    CAPTURE(state);
    const auto is = [](std::array<std::uint8_t, 4> pixel, Color color) {
        return std::abs(pixel[0] - int(color.r * 255)) < 30 && std::abs(pixel[1] - int(color.g * 255)) < 30 &&
               std::abs(pixel[2] - int(color.b * 255)) < 30;
    };
    struct Drawn {
        std::array<std::uint8_t, 4> body;
        int ink;
    };
    const auto drawn = [&] {
        dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
        auto camera = runtime.camera;
        camera.position += shift;
        const auto at = camera.world_to_screen(dotio::to_world(found->body.position));
        const float radius = found->body.radius / 25 * camera.pixels_per_unit;
        const auto &frame = runtime.reader().frame();
        Drawn result{frame.pixel(int(std::lround(at.x)), int(std::lround(at.y - 0.75f * radius))), 0};
        const int reach = int(radius / 2);
        for (int dy = -reach; dy <= reach; ++dy)
            for (int dx = -reach; dx <= reach; ++dx)
                if (dx * dx + dy * dy <= reach * reach &&
                    is(frame.pixel(int(std::lround(at.x)) + dx, int(std::lround(at.y)) + dy),
                       dotio::state_color::floor))
                    ++result.ink;
        return result;
    };
    const auto plain = drawn();
    CHECK_MESSAGE(is(plain.body, dotio::state_color::attack), "Outside Debug Mode an enemy is not vermilion");
    CHECK_MESSAGE(plain.ink > 0, "Outside Debug Mode an enemy shows no glyph");
    application.debug = true;
    const auto debug = drawn();
    CHECK_MESSAGE(is(debug.body, found->state_traits().color),
                  "In Debug Mode an enemy hides its state's color");
    CHECK_MESSAGE(debug.ink > 0, "In Debug Mode an enemy shows no glyph");
    CHECK(debug.ink != plain.ink);
    runtime.camera.pixels_per_unit = dotio::zoom_limits.minimum;
    CHECK_MESSAGE(drawn().ink > 0, "At the play zoom an enemy shows no glyph");
}

namespace {
bool same_effect(const kinetra::SoundEffect &a, const kinetra::SoundEffect &b) {
    if (a.count != b.count)
        return false;
    for (std::size_t i = 0; i < a.count; ++i)
        if (a.tones[i].wave != b.tones[i].wave || a.tones[i].start_hz != b.tones[i].start_hz ||
            a.tones[i].delay != b.tones[i].delay)
            return false;
    return true;
}

std::vector<kinetra_lab::SoundCues::Cue> moments_of(dotio::SoundMoments &moments, dotio::Simulation &world,
                                                    double elapsed = 1.0 / 60.0, std::uint64_t ticks = 1) {
    kinetra_lab::SoundCues cues(std::make_shared<kinetra::SoundSettings>());
    moments.observe(world, ticks, elapsed, cues);
    return {cues.pending().begin(), cues.pending().end()};
}

std::uint64_t state_hash(dotio::Application &application) {
    std::uint64_t hash = 1469598103934665603ull;
    const auto mix = [&hash](std::uint64_t value) {
        hash ^= value;
        hash *= 1099511628211ull;
    };
    const auto mix_float = [&mix](float value) { mix(std::bit_cast<std::uint32_t>(value)); };
    auto &world = application.simulation();
    const auto &player = world.get_player();
    mix_float(player.body.position.x);
    mix_float(player.body.position.y);
    mix_float(player.health);
    mix_float(player.mana);
    mix(static_cast<std::uint64_t>(player.kills));
    mix(world.reset_count());
    for (const auto &enemy : world.get_enemies()) {
        if (!enemy.is_active)
            continue;
        mix_float(enemy.body.position.x);
        mix_float(enemy.body.position.y);
        mix(static_cast<std::uint64_t>(state_of(enemy)));
    }
    return hash;
}
}

TEST_CASE("Dotio's sound moments: a hit, a catch, a death and a new kamikaze each queue their effect") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto &player = world.get_player();
    dotio::SoundMoments moments;
    CHECK_MESSAGE(moments_of(moments, world).empty(), "the first frame only looks");
    CHECK(moments_of(moments, world).empty());

    const auto arrow = [&world, &player] {
        world.clear_moments();
        world.add_arrow(player.body.position - Vec2{40, 0}, {60, 0});
        world.update_arrows(1, false);
    };
    arrow();
    auto cues = moments_of(moments, world);
    REQUIRE(cues.size() == 1);
    CHECK(same_effect(cues[0].effect, kinetra::sounds::hit()));
    world.clear_moments();
    CHECK(moments_of(moments, world).empty());

    player.mana = 50.0f;
    CHECK_MESSAGE(moments_of(moments, world).empty(), "spent mana plays nothing");
    player.mana += 20.0f;
    cues = moments_of(moments, world);
    REQUIRE(cues.size() == 1);
    CHECK(same_effect(cues[0].effect, kinetra::sounds::pickup()));
    CHECK(cues[0].gain == doctest::Approx(0.8f));

    world.reset();
    cues = moments_of(moments, world);
    REQUIRE(cues.size() == 1);
    CHECK_MESSAGE(same_effect(cues[0].effect, kinetra::sounds::death()), "a death plays no hit too");

    auto &enemies = world.get_enemies();
    const auto hunter = [&enemies](std::size_t index) {
        auto &enemy = enemies[index];
        enemy.reset();
        enemy.frozen = false;
        enter(enemy, AiState::kamikaze);
    };
    hunter(0);
    cues = moments_of(moments, world);
    REQUIRE(cues.size() == 1);
    CHECK(same_effect(cues[0].effect, kinetra::sounds::warning()));
    hunter(1);
    CHECK_MESSAGE(moments_of(moments, world, 1.0).empty(), "a second hunter within 2 s beeps not");
    hunter(2);
    cues = moments_of(moments, world, 1.0);
    REQUIRE_MESSAGE(cues.size() == 1, "after 2 s a new hunter beeps again");
    CHECK(same_effect(cues[0].effect, kinetra::sounds::warning()));

    enemies[0].frozen = true;
    CHECK(moments_of(moments, world, 3.0).empty());
    enemies[0].frozen = false;
    CHECK_MESSAGE(moments_of(moments, world, 3.0).empty(), "an unfrozen kamikaze beeps not");
}

TEST_CASE("Dotio warns with a sound once when a hunter is announced, also right after a kamikaze's (#479)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    dotio::SoundMoments moments;
    CHECK(moments_of(moments, world).empty());
    auto &enemy = world.get_enemies()[0];
    enemy.reset();
    enemy.frozen = false;
    enter(enemy, AiState::kamikaze);
    REQUIRE(moments_of(moments, world).size() == 1);
    dotio::testing::call_hunter(world);
    const auto cues = moments_of(moments, world);
    REQUIRE(cues.size() == 1);
    CHECK(same_effect(cues[0].effect, kinetra::sounds::warning()));
    world.clear_moments();
    CHECK(moments_of(moments, world).empty());
}

TEST_CASE("Dotio's hit sounds also when a health gift gives back more than the hit took (#479)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto &player = world.get_player();
    dotio::SoundMoments moments;
    player.health = 50;
    CHECK(moments_of(moments, world).empty());
    world.add_arrow(player.body.position - Vec2{40, 0}, {60, 0});
    world.update_arrows(1, false);
    world.add_gift({.kind = dotio::GiftKind::health, .position = player.body.position});
    world.take_gifts();
    REQUIRE(player.health == 65);
    const auto cues = moments_of(moments, world);
    REQUIRE(cues.size() == 1);
    CHECK(same_effect(cues[0].effect, kinetra::sounds::hit()));
}

TEST_CASE("Dotio's death sound plays at the death in AfterDeath::wait, and the continue is silent (#476)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    REQUIRE(world.after_death() == dotio::AfterDeath::wait);
    dotio::SoundMoments moments;
    CHECK(moments_of(moments, world).empty());
    world.get_player().health = 0;
    world.end_round(dotio::DeathCause::arrow, {1, 0});
    auto cues = moments_of(moments, world);
    REQUIRE(cues.size() == 1);
    CHECK_MESSAGE(same_effect(cues[0].effect, kinetra::sounds::death()), "a death plays no hit too");
    CHECK_MESSAGE(moments_of(moments, world).empty(), "the dying ticks play nothing more");
    world.continue_round();
    CHECK_MESSAGE(moments_of(moments, world).empty(), "the new round's full bars are no catch and no death");
}

TEST_CASE("Dotio's sound moments expect a frame's regeneration at a high UPS") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto &player = world.get_player();
    dotio::SoundMoments moments;
    player.health = 50.0f;
    player.mana = 20.0f;
    CHECK(moments_of(moments, world).empty());
    constexpr std::uint64_t ticks = 50;
    player.health += 0.01f * ticks;
    player.mana += 0.1f * ticks;
    CHECK_MESSAGE(moments_of(moments, world, 1.0 / 60.0, ticks).empty(), "regeneration alone is no catch");
    player.mana = 30.0f;
    CHECK(moments_of(moments, world).empty());
    world.add_arrow(player.body.position - Vec2{40, 0}, {60, 0});
    world.update_arrows(1, false);
    player.health += 0.01f * 1000;
    auto cues = moments_of(moments, world, 1.0 / 60.0, 1000);
    REQUIRE_MESSAGE(cues.size() == 1, "an arrow that regeneration made up for is still a hit");
    CHECK(same_effect(cues[0].effect, kinetra::sounds::hit()));
    world.clear_moments();
    player.health = player.max_health;
    player.mana = player.max_mana;
    moments_of(moments, world);
    CHECK(moments_of(moments, world, 1.0 / 60.0, 1000).empty());
}

TEST_CASE("Dotio clicks for a click its settings toolbar takes, not for a shot") {
    Runtime runtime("Dotio clicks", 1280, 800);
    auto quiet_memory = std::make_shared<kinetra_lab::GuideMemory>();
    quiet_memory->sound->ui = false;
    auto quiet = dotio::create_session(42, dotio::default_difficulty, quiet_memory);
    SyntheticInput quiet_input;
    quiet->advance(0, quiet_input.next_frame(), runtime.camera);
    quiet->advance(0,
                   quiet_input
                       .move_to({kinetra::SettingsOverlay::settings_button_right / 2,
                                 kinetra::SettingsOverlay::toolbar_height / 2})
                       .click()
                       .next_frame(),
                   runtime.camera);
    CHECK_MESSAGE(quiet->sounds().empty(), "UI sounds off play no UI click");

    auto memory = std::make_shared<kinetra_lab::GuideMemory>();
    REQUIRE_MESSAGE(memory->sound->ui, "UI sounds are on by default");
    auto session = dotio::create_session(42, dotio::default_difficulty, memory);
    SyntheticInput input;
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    session->advance(0, input.move_to({900, 500}).click().next_frame(), runtime.camera);
    CHECK_MESSAGE(session->sounds().empty(), "a click on the world shoots silently");
    session->render(runtime);
    const float y = kinetra::SettingsOverlay::toolbar_height / 2;
    session->advance(
        0, input.move_to({kinetra::SettingsOverlay::settings_button_right / 2, y}).click().next_frame(),
        runtime.camera);
    REQUIRE(session->sounds().size() == 1);
    CHECK(same_effect(session->sounds()[0].effect, kinetra::sounds::ui::click()));
    session->render(runtime);
    CHECK_MESSAGE(session->sounds().empty(), "render() played the queue");
    const auto mirror = settings_for(session->application());
    const auto resume = mirror.screen_point(runtime.camera.viewport,
                                            {kinetra::SettingsOverlay::resume_x, mirror.actions_y() + 3});
    session->advance(0, input.touch_tap(1, resume).next_frame(), runtime.camera);
    REQUIRE_MESSAGE(session->sounds().size() == 1, "a tap the panel takes clicks");
    CHECK(same_effect(session->sounds()[0].effect, kinetra::sounds::ui::click()));
    session->render(runtime);
    CHECK(session->sounds().empty());
    session->advance(0, input.touch_tap(1, {900, 500}).next_frame(), runtime.camera);
    CHECK_MESSAGE(session->sounds().empty(), "a tap on the world plays nothing");
}

TEST_CASE("Dotio reaches the same states with sound on, with sound off, and never drawn") {
    Runtime runtime("Dotio sound determinism", 320, 240);
    const auto start = [](bool on) {
        auto memory = std::make_shared<kinetra_lab::GuideMemory>();
        memory->sound->on = on;
        auto session = dotio::create_session(42, dotio::default_difficulty, memory);
        session->run_every_due_tick();
        return session;
    };
    std::array sessions{start(true), start(false), start(true)};
    std::array<kinetra::Camera2D, 3> cameras;
    cameras.fill(runtime.camera);
    SyntheticInput input;
    input.move_to({300, 60}).press(Key::d).press_button(MouseButton::left);
    std::size_t heard = 0;
    for (int frame = 1; frame <= 20 * 60; ++frame) {
        if (frame % 120 == 0) {
            const bool right = (frame / 120) % 2 == 0;
            input.release(right ? Key::a : Key::d).press(right ? Key::d : Key::a);
            for (auto &session : sessions)
                session->application().simulation().get_player().health -= 10.0f;
        }
        const kinetra::Input frame_input = input.next_frame();
        for (std::size_t i = 0; i < sessions.size(); ++i) {
            sessions[i]->advance(1.0 / 60.0, frame_input, cameras[i]);
            if (i == 0)
                heard += sessions[i]->sounds().size();
            if (i < 2) {
                runtime.camera = cameras[i];
                sessions[i]->render(runtime);
            }
        }
        if (frame % 60 == 0) {
            const auto loud = state_hash(sessions[0]->application());
            CHECK(loud == state_hash(sessions[1]->application()));
            CHECK(loud == state_hash(sessions[2]->application()));
        }
    }
    CHECK_MESSAGE(heard >= 10, "the loud world played its hits");
    CHECK(runtime.audio().settings().on == false);
}

TEST_CASE("Dotio's moved bars sit at their placement in both input modes, inside the window (#943)") {
    dotio::Application application(42);
    using kinetra::ui::Anchor;
    using kinetra::ui::Placement;
    for (const Vec2 viewport : {Vec2{1920, 1080}, Vec2{1280, 800}, Vec2{390, 844}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        CAPTURE(viewport.y);
        const float scale = DebugMenu::scale(viewport);
        auto controls = dotio::touch_controls();
        controls.read(SyntheticInput{}.next_frame(), dotio::bindings(), {}, viewport);
        dotio::Actions touched;
        touched.device = kinetra::Device::touch;
        for (const bool touch : {false, true}) {
            CAPTURE(touch);
            if (touch)
                controls.read(SyntheticInput{}.next_frame(), dotio::bindings(), touched, viewport);
            REQUIRE(controls.shown() == touch);
            const auto automatic = dotio::hud_layout(application, viewport, &controls);
            const auto none = dotio::hud_layout(application, viewport, &controls, dotio::HudPlaces{});
            CHECK(none.bars == automatic.bars);
            CHECK(automatic.bars_group.corner == automatic.bars[0].corner);
            CHECK(automatic.bars_group.bottom() == doctest::Approx(automatic.bars[2].bottom()));
            CHECK(automatic.bars_group.right() == doctest::Approx(automatic.bars[2].right()));

            dotio::HudPlaces places;
            places.bars.placement = Placement{Anchor::top, {0, 20}};
            const auto moved = dotio::hud_layout(application, viewport, &controls, places);
            CHECK(moved.bars_group.size == automatic.bars_group.size);
            CHECK(moved.bars_group.center().x == doctest::Approx(viewport.x / 2));
            CHECK(moved.bars_group.top() ==
                  doctest::Approx(std::max(20 * scale, SettingsOverlay::toolbar_height)));
            for (std::size_t i = 0; i < moved.bars.size(); ++i) {
                CHECK(moved.bars[i].size == automatic.bars[i].size);
                CHECK(moved.bars[i].corner.x - moved.bars_group.corner.x ==
                      doctest::Approx(automatic.bars[i].corner.x - automatic.bars_group.corner.x));
                CHECK(moved.bars[i].corner.y - moved.bars_group.corner.y ==
                      doctest::Approx(automatic.bars[i].corner.y - automatic.bars_group.corner.y));
            }
            places.bars.placement = Placement{Anchor::bottom_right, {300, 300}};
            const auto clamped = dotio::hud_layout(application, viewport, &controls, places);
            CHECK(clamped.bars_group.left() >= 0);
            CHECK(clamped.bars_group.right() <= viewport.x + 0.01f);
            CHECK(clamped.bars_group.bottom() <= viewport.y + 0.01f);
            CHECK(clamped.bars_group.top() >= SettingsOverlay::toolbar_height);
        }
    }
}

namespace {
std::optional<kinetra::ui::Rect> shown_rect(const kinetra_lab::Session &session, std::string_view card) {
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card)
            return entry.rect;
    return std::nullopt;
}
}

TEST_CASE("a restarted Dotio session shows the saved places, and a capture's memory shows today's (#943)") {
    const auto folder = std::filesystem::temp_directory_path() / "kinetra_dotio_hud_restart";
    std::filesystem::remove_all(folder);
    const auto store = std::make_shared<kinetra_lab::FolderStore>(folder);
    dotio::HudPlaces places;
    places.map.placement = kinetra::ui::Placement{kinetra::ui::Anchor::bottom_left, {10, -10}};
    places.bars.placement = kinetra::ui::Placement{kinetra::ui::Anchor::top, {0, 40}};
    REQUIRE(dotio::save_hud(*store, places));

    Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = dotio::initial_zoom;
    const float scale = DebugMenu::scale(camera.viewport);
    const auto shown = [&](std::shared_ptr<kinetra_lab::GuideMemory> memory) {
        auto session = dotio::create_session(42, dotio::default_difficulty, std::move(memory));
        SyntheticInput input;
        input.move_to({600, 500});
        for (int frame = 0; frame < 3; ++frame)
            session->advance(1.0 / 60, input.next_frame(), camera);
        const auto map = shown_rect(*session, "dotio.hud.map");
        const auto health = shown_rect(*session, "dotio.hud.health");
        REQUIRE(map.has_value());
        REQUIRE(health.has_value());
        return std::pair{*map, *health};
    };
    const auto [map, health] = shown(kinetra_lab::guide_memory(store, "dotio"));
    CHECK(map.left() == doctest::Approx(10 * scale));
    CHECK(map.bottom() == doctest::Approx(camera.viewport.y - 10 * scale));
    CHECK(health.top() == doctest::Approx(40 * scale));

    auto capture = std::make_shared<kinetra_lab::GuideMemory>();
    capture->store = store;
    const auto [today_map, today_health] = shown(capture);
    CHECK(today_map.right() == doctest::Approx(camera.viewport.x - kinetra::hud::margin));
    CHECK(today_health.left() < camera.viewport.x / 4);
    CHECK(today_health.top() > camera.viewport.y / 2);
    std::filesystem::remove_all(folder);
}

TEST_CASE("the map's and the bars' opacity reach their drawing (#943)") {
    Runtime runtime("Dotio HUD opacity", 640, 400);
    runtime.reader().read_back(true);
    const auto theme = dotio::theme();
    const auto pixels = [&](float opacity) {
        const auto store = std::make_shared<kinetra_lab::MemoryStore>();
        dotio::HudPlaces places;
        places.map.opacity = opacity;
        places.bars.opacity = opacity;
        if (opacity != 1)
            REQUIRE(dotio::save_hud(*store, places));
        auto session =
            dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
        SyntheticInput input;
        input.move_to({300, 200});
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
        const auto map = dotio::map_layout(session->application(), theme, runtime.camera.viewport, false);
        const auto hud = dotio::hud_layout(session->application(), runtime.camera.viewport);
        const auto &frame = runtime.reader().frame();
        REQUIRE(map.corner.has_value());
        const auto at = [&](Vec2 point) {
            const auto pixel = frame.pixel(int(point.x), int(point.y));
            return std::array{pixel[0], pixel[1], pixel[2]};
        };
        return std::pair{at({map.opacity.left() - 3, map.corner->top() + 3}),
                         at({hud.bars[0].right() - 3, hud.bars[0].center().y})};
    };
    const auto opaque = pixels(1), faded = pixels(0.3f);
    CHECK_MESSAGE(opaque.first != faded.first, "the map must fade");
    CHECK_MESSAGE(opaque.second != faded.second, "the bars must fade");
}

namespace {
constexpr double end_frame = 1.0 / 60.0;

kinetra::Camera2D end_camera() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = dotio::initial_zoom;
    return camera;
}

bool end_screen_shows(const kinetra_lab::Session &session) {
    return std::ranges::any_of(session.explained().entries(),
                               [](const auto &entry) { return entry.card == dotio::end_screen_card; });
}

bool end_screen_shows(const dotio::Session &session) {
    const bool registered = end_screen_shows(static_cast<const kinetra_lab::Session &>(session));
    CHECK(registered == (session.end_screen() != nullptr));
    return session.end_screen() != nullptr;
}

void die(dotio::Session &session) {
    session.application().simulation().end_round(dotio::DeathCause::arrow, {-1, 0});
}

int frames_until_end_screen(dotio::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
                            int limit = 240) {
    int frames = 0;
    while (frames < limit && !session.end_screen()) {
        session.advance(end_frame, input.next_frame(), camera);
        ++frames;
    }
    return frames;
}
}

TEST_CASE("a Dotio death slows the world to a stop, freezes it and then shows the end screen (#476)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    CHECK_MESSAGE(world.after_death() == dotio::AfterDeath::wait, "a person's session waits at the death");
    auto camera = end_camera();
    SyntheticInput input;
    for (int frame = 0; frame < 10; ++frame)
        session->advance(end_frame, input.next_frame(), camera);
    CHECK_FALSE(end_screen_shows(*session));
    die(*session);
    REQUIRE(world.round_over());
    std::uint64_t slowed = 0, first_half = 0;
    for (int frame = 0; frame < 60; ++frame) {
        session->advance(end_frame, input.next_frame(), camera);
        slowed += session->application().ticks_run();
        if (frame < 30)
            first_half += session->application().ticks_run();
        CHECK_FALSE(end_screen_shows(*session));
    }
    CHECK(slowed >= 17);
    CHECK(slowed <= 22);
    CHECK_MESSAGE(first_half > slowed - first_half, "the world slows down, it does not stop at once");
    for (int frame = 0; frame < 15; ++frame) {
        session->advance(end_frame, input.next_frame(), camera);
        CHECK_MESSAGE(session->application().ticks_run() == 0, "frozen during the hold");
        CHECK_FALSE(end_screen_shows(*session));
    }
    CHECK(frames_until_end_screen(*session, input, camera) <= 5);
    CHECK(session->application().ticks_run() == 0);

    const auto resets = world.reset_count();
    session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
    CHECK(world.round_over());
    for (int frame = 0; frame < 30; ++frame)
        session->advance(end_frame, input.next_frame(), camera);
    CHECK(world.round_over());
    CHECK_FALSE(session->application().time().paused());
    session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
    CHECK_FALSE(world.round_over());
    CHECK(resets == 0);
    CHECK(world.reset_count() == 0);
    CHECK(world.get_player().health == world.get_player().max_health);
    session->advance(end_frame, input.next_frame(), camera);
    CHECK_FALSE(end_screen_shows(*session));
    CHECK_MESSAGE(session->application().ticks_run() == 1, "the new round runs at full speed");
}

TEST_CASE("a fire button held from before a Dotio death does not skip the end screen, a tap does (#476)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    input.move_to({900, 300}).press_button(MouseButton::left).press(Key::d);
    session->advance(end_frame, input.next_frame(), camera);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    for (int frame = 0; frame < 60; ++frame)
        session->advance(end_frame, input.next_frame(), camera);
    CHECK_MESSAGE(world.round_over(), "the button and the key held since the death take no action");
    input.release_button(MouseButton::left).release(Key::d);
    session->advance(end_frame, input.next_frame(), camera);
    CHECK(world.round_over());
    session->advance(end_frame, input.touch_tap(1, {640, 200}).next_frame(), camera);
    CHECK_FALSE_MESSAGE(world.round_over(), "a tap on the screen continues");
}

TEST_CASE("in calm mode a Dotio death freezes the world at once and shows the end screen (#476)") {
    auto memory = std::make_shared<kinetra_lab::GuideMemory>();
    memory->accessibility->calm = true;
    auto session = dotio::create_session(42, dotio::default_difficulty, memory);
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.next_frame(), camera);
    die(*session);
    session->advance(end_frame, input.next_frame(), camera);
    CHECK_MESSAGE(session->application().ticks_run() == 0, "no slow-down: the picture freezes at the death");
    const int frames = frames_until_end_screen(*session, input, camera);
    CHECK(frames >= 16);
    CHECK(frames <= 20);
}

TEST_CASE("Dotio's end screen says what hit, from where, the round's numbers and why it does not count") {
    dotio::RoundEnd end;
    end.numbers = {.difficulty = dotio::Difficulty::hard,
                   .seconds_survived = 102.7f,
                   .kills = 37,
                   .highest_bolt_speed = 9.25f};
    end.cause = dotio::DeathCause::kamikaze;
    end.from = {0, 1};
    end.health_trace.fill(0.5f);
    auto screen = dotio::end_screen_of(end, {});
    CHECK(screen.subtitle == "A kamikaze from below blew up beside you.");
    CHECK(screen.card == dotio::end_screen_card);
    REQUIRE(screen.sections.size() == 2);
    const auto &figures = std::get<kinetra::ui::EndFigures>(screen.sections[0]).figures;
    REQUIRE(figures.size() == 4);
    CHECK(figures[0].value == "1:42");
    CHECK(figures[1].value == "37");
    CHECK(figures[2].value == "9.2");
    CHECK(figures[3].value == "HARD");
    for (const auto &figure : figures)
        CHECK_MESSAGE(figure.comparison.empty(), "no record to compare with yet");
    CHECK(std::get<kinetra::ui::EndSeries>(screen.sections[1]).samples.size() ==
          dotio::RoundEnd::trace_samples);

    end.invulnerable_used = true;
    screen = dotio::end_screen_of(end, {.slowed = true, .stepped = true});
    REQUIRE(screen.sections.size() == 3);
    const auto &notes = std::get<kinetra::ui::EndNotes>(screen.sections[2]).lines;
    CHECK(notes.size() == 4);

    CHECK(dotio::hit_side({-1, 0.2f}) == "the left");
    CHECK(dotio::hit_side({0.9f, -0.2f}) == "the right");
    CHECK(dotio::hit_side({0.1f, -1}) == "above");
    CHECK(dotio::hit_side({}).empty());
    CHECK(dotio::survival_time(59.9f) == "0:59");
    CHECK(dotio::survival_time(-1) == "0:00");
}

TEST_CASE("a Dotio round played in slow motion is not counted on its end screen, the next one is (#476)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    const auto notes = [&session]() -> std::vector<std::string> {
        REQUIRE(session->end_screen());
        for (const auto &section : session->end_screen()->sections)
            if (const auto *lines = std::get_if<kinetra::ui::EndNotes>(&section))
                return lines->lines;
        return {};
    };
    session->application().time().slower();
    session->advance(end_frame, input.next_frame(), camera);
    session->application().time().faster();
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    CHECK_MESSAGE(end_screen_shows(*session), "the end screen is registered with its card");
    CHECK_MESSAGE(kinetra::ui::unexplained(session->explained(), session->cards()).empty(),
                  "Dotio's cards hold the end screen's");
    const auto slowed = notes();
    CHECK(std::ranges::find(slowed, "Time ran slower than real time.") != slowed.end());
    for (int frame = 0; frame < 40; ++frame)
        session->advance(end_frame, input.next_frame(), camera);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_FALSE(world.round_over());
    session->advance(end_frame, input.next_frame(), camera);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    CHECK_MESSAGE(notes().empty(), "a round at full speed counts");
}

namespace {
std::vector<std::string> end_notes(const dotio::Session &session) {
    REQUIRE(session.end_screen());
    for (const auto &section : session.end_screen()->sections)
        if (const auto *lines = std::get_if<kinetra::ui::EndNotes>(&section))
            return lines->lines;
    return {};
}

bool mentions(const std::vector<std::string> &lines, std::string_view part) {
    return std::ranges::any_of(
        lines, [part](const std::string &line) { return line.find(part) != std::string::npos; });
}

void idle(dotio::Session &session, SyntheticInput &input, kinetra::Camera2D &camera, int frames) {
    for (int frame = 0; frame < frames; ++frame)
        session.advance(end_frame, input.next_frame(), camera);
}
}

TEST_CASE("the settings panel stays closed under Dotio's end screen, and the lock runs on (#1056)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.next_frame(), camera);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    session->advance(end_frame, input.tap(Key::control).next_frame(), camera);
    session->advance(end_frame, input.press(Key::shift).tap(Key::control).next_frame(), camera);
    session->advance(end_frame, input.release(Key::shift).next_frame(), camera);
    CHECK(session->request() == kinetra::SessionRequest::none);
    CHECK_FALSE(session->application().time().paused());
    idle(*session, input, camera, 40);
    CHECK(world.round_over());
    session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
    CHECK_FALSE_MESSAGE(world.round_over(), "no panel opened behind the card");
    CHECK(session->request() == kinetra::SessionRequest::none);
}

TEST_CASE("a click or tap on the dimmed SETTINGS button under Dotio's end screen does nothing (#1056)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.next_frame(), camera);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    idle(*session, input, camera, 40);
    const kinetra::Vec2 settings{kinetra::SettingsOverlay::settings_button_right / 2,
                                 kinetra::SettingsOverlay::toolbar_height / 2};
    session->advance(end_frame, input.move_to(settings).click().next_frame(), camera);
    session->advance(end_frame, input.touch_tap(3, settings).next_frame(), camera);
    idle(*session, input, camera, 2);
    CHECK_MESSAGE(world.round_over(), "reaching for the settings does not play again");
    CHECK(session->request() == kinetra::SessionRequest::none);
    session->advance(end_frame, input.move_to({640, 700}).click().next_frame(), camera);
    CHECK_FALSE_MESSAGE(world.round_over(), "a click elsewhere still plays again");
}

TEST_CASE("under Dotio's end screen a click and a tap on GIF each save one GIF and keep the ending (#498)") {
    for (const bool debug : {false, true}) {
        CAPTURE(debug);
        auto guide = std::make_shared<kinetra_lab::GuideMemory>();
        guide->gif = std::make_shared<kinetra_lab::GifPress>();
        auto session = dotio::create_session(42, dotio::default_difficulty, guide);
        session->application().debug = debug;
        const auto &world = session->application().simulation();
        auto camera = end_camera();
        SyntheticInput input;
        session->advance(end_frame, input.next_frame(), camera);
        die(*session);
        REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
        idle(*session, input, camera, 40);
        CHECK_FALSE(guide->gif->take());
        const auto gif = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown).center();
        session->advance(end_frame, input.move_to(gif).click().next_frame(), camera);
        CHECK(guide->gif->take());
        idle(*session, input, camera, 2);
        session->advance(end_frame, input.touch_tap(3, gif).next_frame(), camera);
        CHECK(guide->gif->take());
        idle(*session, input, camera, 2);
        CHECK_FALSE(guide->gif->take());
        CHECK_MESSAGE(world.round_over(), "saving the end of a round does not start the next one");
        CHECK(session->end_screen());
        CHECK(session->request() == kinetra::SessionRequest::none);
        session->advance(end_frame, input.move_to({640, 700}).click().next_frame(), camera);
        CHECK_FALSE(guide->gif->take());
        CHECK_FALSE_MESSAGE(world.round_over(), "a click elsewhere still plays again");
    }
}

namespace {
kinetra::ui::Rect launcher_on(const dotio::Session &session, const kinetra::Camera2D &camera) {
    const auto none = SyntheticInput{}.next_frame();
    kinetra::ui::FrameState state;
    const auto theme = kinetra::ui::default_theme();
    const kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(camera.viewport), state, nullptr);
    return dotio::launcher_layout(frame, {{0, 0}, camera.viewport}, *session.end_screen());
}
}

TEST_CASE("LAUNCHER on Dotio's end screen leaves by click, tap or Escape, only after the lock (#1056)") {
    enum class Way { click, tap, escape };
    for (const Way way : {Way::click, Way::tap, Way::escape}) {
        CAPTURE(static_cast<int>(way));
        auto session = dotio::create_session(42, dotio::default_difficulty);
        auto &world = session->application().simulation();
        auto camera = end_camera();
        SyntheticInput input;
        session->advance(end_frame, input.next_frame(), camera);
        die(*session);
        REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
        const auto launcher = launcher_on(*session, camera);
        REQUIRE(launcher.size.x > 0);
        const auto take = [&] {
            switch (way) {
            case Way::click:
                input.move_to(launcher.center()).click();
                break;
            case Way::tap:
                input.touch_tap(1, launcher.center());
                break;
            case Way::escape:
                input.tap(Key::escape);
                break;
            }
            session->advance(end_frame, input.next_frame(), camera);
            idle(*session, input, camera, 1);
        };
        take();
        CHECK(session->request() == kinetra::SessionRequest::none);
        CHECK(world.round_over());
        idle(*session, input, camera, 40);
        take();
        CHECK(session->request() == kinetra::SessionRequest::menu);
        CHECK_MESSAGE(world.round_over(), "LAUNCHER does not also play again");
    }
}

TEST_CASE("Escape while the seed is being typed ends the edit, not the end screen (#1056)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.next_frame(), camera);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    idle(*session, input, camera, 40);
    kinetra::ui::FrameState state;
    const auto theme = kinetra::ui::default_theme();
    const auto waiting = input.next_frame();
    const kinetra::ui::Frame frame(waiting, theme, kinetra::DebugMenu::scale(camera.viewport), state,
                                   nullptr);
    const auto rects = dotio::seed_entry_layout(frame, {{0, 0}, camera.viewport}, *session->end_screen());
    REQUIRE(rects);
    session->advance(end_frame, input.move_to(rects->field.center()).click().next_frame(), camera);
    idle(*session, input, camera, 1);
    session->advance(end_frame, input.tap(Key::escape).next_frame(), camera);
    CHECK(session->request() == kinetra::SessionRequest::none);
    session->advance(end_frame, input.tap(Key::escape).next_frame(), camera);
    CHECK_MESSAGE(session->request() == kinetra::SessionRequest::menu, "a second Escape leaves");
}

TEST_CASE("a Dotio round with a single step is not counted, a paused one is (#476)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    session->application().time().set_paused(true);
    idle(*session, input, camera, 60);
    session->application().time().set_paused(false);
    idle(*session, input, camera, 2);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    CHECK_MESSAGE(end_notes(*session).empty(), "a paused round still counts");
    idle(*session, input, camera, 40);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_FALSE(world.round_over());

    session->application().time().request_step();
    idle(*session, input, camera, 2);
    session->application().time().set_paused(false);
    idle(*session, input, camera, 2);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    const auto notes = end_notes(*session);
    CHECK(mentions(notes, "stepped"));
    CHECK_FALSE_MESSAGE(mentions(notes, "slower"), "a step is not a slower speed");
}

TEST_CASE("a Dotio round at a UPS below real time is not counted (#476)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    session->application().ups = 30;
    idle(*session, input, camera, 2);
    session->application().ups = dotio::Application::real_time_ups;
    idle(*session, input, camera, 2);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    CHECK(mentions(end_notes(*session), "slower"));
}

TEST_CASE("a second Dotio death in one session slows down and shows the end screen again (#476)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    for (int round = 0; round < 2; ++round) {
        CAPTURE(round);
        idle(*session, input, camera, 5);
        die(*session);
        std::uint64_t ticks = 0;
        for (int frame = 0; frame < 60; ++frame) {
            session->advance(end_frame, input.next_frame(), camera);
            ticks += session->application().ticks_run();
            CHECK_FALSE(session->end_screen());
        }
        CHECK_MESSAGE(ticks >= 17, "the world slows down again, it does not freeze at once");
        CHECK(ticks <= 22);
        REQUIRE(frames_until_end_screen(*session, input, camera) <= 30);
        session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
        CHECK(world.round_over());
        idle(*session, input, camera, 35);
        session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
        REQUIRE_FALSE(world.round_over());
        session->advance(end_frame, input.next_frame(), camera);
        CHECK_MESSAGE(session->application().ticks_run() == 1, "the new round runs at full speed");
    }
}

TEST_CASE("a single step queued on the end screen does not reach the next round (#476)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    idle(*session, input, camera, 2);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    session->application().time().request_step();
    idle(*session, input, camera, 40);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_FALSE(world.round_over());
    CHECK_FALSE(session->application().time().paused());
    CHECK_FALSE(session->application().time().step_pending());
    idle(*session, input, camera, 2);
    CHECK_MESSAGE(session->application().ticks_run() == 1, "the new round runs at full speed");
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    CHECK_MESSAGE(end_notes(*session).empty(), "the next round counts");
}

TEST_CASE("after the lock, a click the guide's `?` holds does not continue the round (#476)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.next_frame(), camera);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    idle(*session, input, camera, 60);
    const auto help = kinetra_lab::Guide::help_rect().center();
    session->advance(end_frame, input.move_to(help).click().next_frame(), camera);
    idle(*session, input, camera, 2);
    CHECK_MESSAGE(world.round_over(), "a click on ? does not continue");
    CHECK(session->explaining());
    session->advance(end_frame, input.move_to(help).click().next_frame(), camera);
    idle(*session, input, camera, 2);
    CHECK_FALSE(session->explaining());
    session->advance(end_frame, input.move_to({640, 700}).click().next_frame(), camera);
    CHECK_FALSE(world.round_over());
}

TEST_CASE(
    "a press on a toolbar button above Dotio's end screen, touch target included, starts no round (#731)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.next_frame(), camera);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    idle(*session, input, camera, 60);
    const auto help = kinetra_lab::Guide::help_rect();
    const kinetra::Vec2 below_help{help.center().x, kinetra::SettingsOverlay::toolbar_height + 6};
    const kinetra::Vec2 below_settings{20, kinetra::SettingsOverlay::toolbar_height + 6};
    REQUIRE(kinetra_lab::Guide::on_help(below_help, kinetra::Device::touch));
    int finger = 0;
    const auto tap = [&](kinetra::Vec2 at) {
        session->advance(end_frame, input.touch_tap(++finger, at).next_frame(), camera);
        idle(*session, input, camera, 2);
    };
    tap(below_settings);
    CHECK(world.round_over());
    CHECK_FALSE(session->explaining());
    for (const auto at : {help.center(), below_help}) {
        CAPTURE(at.y);
        tap(at);
        CHECK(session->explaining());
        CHECK(world.round_over());
        tap({640, 700});
        CHECK_MESSAGE(world.round_over(), "a tap that reads a card starts no round");
        tap(at);
        CHECK_FALSE(session->explaining());
        CHECK(world.round_over());
    }
    tap({640, 700});
    CHECK_FALSE(world.round_over());
}

namespace {
struct EndedRound {
    explicit EndedRound(bool debug = true, const std::shared_ptr<kinetra_lab::GuideMemory> &guide = nullptr)
        : session(dotio::create_session(42, dotio::default_difficulty, guide)) {
        session->application().debug = debug;
        frames(1);
        die(*session);
        REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
        frames(60);
        REQUIRE(over());
    }
    void frames(int count) {
        for (int frame = 0; frame < count; ++frame) {
            auto now = input.next_frame();
            now.density = density;
            session->advance(end_frame, now, camera);
        }
    }
    void tap(kinetra::Vec2 at) {
        input.touch_tap(++finger, at);
        frames(3);
    }
    bool over() const { return session->application().simulation().round_over(); }

    std::unique_ptr<dotio::Session> session;
    kinetra::Camera2D camera{end_camera()};
    SyntheticInput input;
    int finger{};
    float density{1};
};
}

TEST_CASE("a finger that just misses a toolbar button starts no round, with a key down and on a dense screen "
          "(#731)") {
    for (const float density : {1.f, 2.f}) {
        const float inside = density * kinetra::min_touch_target / 2;
        const float y = kinetra::SettingsOverlay::toolbar_height / 2 + inside - 2;
        for (const float x : {20.f, kinetra_lab::Guide::help_rect().center().x, 112.f})
            for (const bool key : {false, true}) {
                CAPTURE(density);
                CAPTURE(x);
                CAPTURE(key);
                EndedRound round;
                round.density = density;
                const auto aimed =
                    kinetra::SettingsOverlay::toolbar_at({x, y}, kinetra::Device::touch, density);
                REQUIRE(aimed);
                if (key)
                    round.input.press(Key::d);
                round.tap({x, y});
                CHECK(round.over());
                CHECK(round.session->explaining() == (aimed == kinetra::ToolbarButton::help));
            }
    }
}

TEST_CASE("a click just below the toolbar and a tap below its touch targets start the next round (#731)") {
    for (const float x : {20.f, kinetra_lab::Guide::help_rect().center().x, 112.f}) {
        CAPTURE(x);
        EndedRound clicked;
        clicked.input.move_to({x, kinetra::SettingsOverlay::toolbar_height + 1}).click();
        clicked.frames(1);
        CHECK_FALSE(clicked.over());
        EndedRound tapped;
        tapped.tap({x, kinetra::SettingsOverlay::toolbar_height / 2 + kinetra::min_touch_target / 2 + 2});
        CHECK_FALSE(tapped.over());
    }
}

TEST_CASE("a press right of `?` starts the next round while DEBUG is not drawn there, and not while it is "
          "(#731)") {
    const kinetra::Vec2 at{112, kinetra::SettingsOverlay::toolbar_height / 2};
    for (const bool debug : {false, true})
        for (const bool touch : {false, true}) {
            CAPTURE(debug);
            CAPTURE(touch);
            EndedRound round(debug);
            if (touch) {
                round.tap(at);
            } else {
                round.input.move_to(at).click();
                round.frames(1);
            }
            CHECK(round.over() == debug);
        }
}

TEST_CASE(
    "beside GIF, DEBUG above Dotio's end screen keeps its presses at its moved place, and only while it "
    "is drawn (#498, #731)") {
    const auto at = kinetra::SettingsOverlay::debug_cell(kinetra::GifButton::shown).center();
    for (const bool debug : {false, true})
        for (const bool touch : {false, true}) {
            CAPTURE(debug);
            CAPTURE(touch);
            auto guide = std::make_shared<kinetra_lab::GuideMemory>();
            guide->gif = std::make_shared<kinetra_lab::GifPress>();
            EndedRound round(debug, guide);
            if (touch) {
                round.tap(at);
            } else {
                round.input.move_to(at).click();
                round.frames(1);
            }
            CHECK(round.over() == debug);
            CHECK_FALSE(guide->gif->take());
        }
}

TEST_CASE("a slow tap on GIF, one that just misses it with a key down and a drag off it start no round "
          "(#498, #731)") {
    const auto gif = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown).center();
    const kinetra::Vec2 missed{gif.x, gif.y + kinetra::min_touch_target / 2 - 2}, card{640, 700};
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    guide->gif = std::make_shared<kinetra_lab::GifPress>();
    EndedRound round(true, guide);
    round.input.touch_down(1, gif);
    round.frames(30);
    round.input.touch_up(1);
    round.frames(3);
    CHECK(guide->gif->take());
    CHECK(round.over());
    round.finger = 1;
    round.input.press(Key::d);
    round.tap(missed);
    CHECK(guide->gif->take());
    CHECK(round.over());
    round.input.release(Key::d);
    round.input.touch_down(3, gif);
    round.frames(2);
    round.input.touch_move(3, card);
    round.frames(2);
    round.input.touch_up(3);
    round.frames(3);
    CHECK_FALSE(guide->gif->take());
    CHECK(round.over());
    round.input.move_to(gif).press_button(kinetra::MouseButton::left);
    round.frames(2);
    round.input.move_to(card);
    round.frames(2);
    round.input.release_button(kinetra::MouseButton::left);
    round.frames(3);
    CHECK(guide->gif->take());
    CHECK(round.over());
}

TEST_CASE("no key acts on Dotio's end screen while explain mode is open, and each does after it (#731)") {
    for (const Key key : {Key::space, Key::enter, Key::escape}) {
        CAPTURE(static_cast<int>(key));
        EndedRound round;
        round.tap(kinetra_lab::Guide::help_rect().center());
        REQUIRE(round.session->explaining());
        round.input.tap(key);
        round.frames(3);
        CHECK(round.over());
        CHECK(round.session->request() != kinetra::SessionRequest::menu);
        round.tap(kinetra_lab::Guide::help_rect().center());
        REQUIRE_FALSE(round.session->explaining());
        CHECK(round.over());
        round.input.tap(key);
        round.frames(1);
        CHECK(round.over() == (key == Key::escape));
        CHECK((round.session->request() == kinetra::SessionRequest::menu) == (key == Key::escape));
    }
}

namespace {
kinetra::ui::EndScreen card_of_round(std::shared_ptr<kinetra_lab::GuideMemory> memory, std::size_t difficulty,
                                     int frames, bool invulnerable = false) {
    auto session = dotio::create_session(42, difficulty, std::move(memory));
    session->application().debug = invulnerable;
    session->application().invulnerable = invulnerable;
    auto camera = end_camera();
    SyntheticInput input;
    for (int frame = 0; frame < frames; ++frame)
        session->advance(end_frame, input.next_frame(), camera);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    return *session->end_screen();
}

std::optional<dotio::Record> saved_record(kinetra_lab::Store &store, dotio::Difficulty difficulty) {
    return dotio::load_records(store).book.best(difficulty);
}

bool card_says(const kinetra::ui::EndScreen &screen, std::string_view line) {
    return std::ranges::any_of(screen.sections, [line](const auto &section) {
        const auto *notes = std::get_if<kinetra::ui::EndNotes>(&section);
        return notes && std::ranges::find(notes->lines, line) != notes->lines.end();
    });
}
}

TEST_CASE("a Dotio round that beats the record is saved, shown after a restart, per difficulty (#476)") {
    const auto folder = std::filesystem::temp_directory_path() / "kinetra_dotio_record_restart";
    std::filesystem::remove_all(folder);
    const std::vector<std::shared_ptr<kinetra_lab::Store>> stores{
        std::make_shared<kinetra_lab::MemoryStore>(), std::make_shared<kinetra_lab::FolderStore>(folder)};
    const auto medium = dotio::default_difficulty;
    const auto medium_difficulty = dotio::Difficulty::medium;
    REQUIRE(dotio::difficulty_names().at(medium) == "MEDIUM");
    for (const auto &store : stores) {
        CAPTURE(store->entries().size());
        const auto first = card_of_round(kinetra_lab::guide_memory(store, "dotio"), medium, 90);
        CHECK(first.badge == "NEW RECORD");
        const auto record = saved_record(*store, medium_difficulty);
        REQUIRE(record.has_value());
        CHECK(record->seconds_survived > 1.0f);
        CHECK(record->date.size() == 10);

        const auto shorter = card_of_round(kinetra_lab::guide_memory(store, "dotio"), medium, 70);
        CHECK(shorter.badge.empty());
        const auto *figures = std::get_if<kinetra::ui::EndFigures>(&shorter.sections.front());
        REQUIRE(figures);
        CHECK(figures->figures[0].comparison == "ties 0:01");
        CHECK(saved_record(*store, medium_difficulty) == record);

        const auto cheated = card_of_round(kinetra_lab::guide_memory(store, "dotio"), medium, 150, true);
        CHECK(cheated.badge.empty());
        CHECK(card_says(cheated, "INVULNERABLE was on."));
        CHECK(saved_record(*store, medium_difficulty) == record);

        auto capture = std::make_shared<kinetra_lab::GuideMemory>();
        capture->store = store;
        CHECK(card_of_round(capture, medium, 150).badge == "NEW RECORD");
        CHECK(saved_record(*store, medium_difficulty) == record);

        const auto easy = card_of_round(kinetra_lab::guide_memory(store, "dotio"), 0, 10);
        CHECK(easy.badge == "NEW RECORD");
        CHECK(saved_record(*store, dotio::Difficulty::easy).has_value());
        CHECK(saved_record(*store, medium_difficulty) == record);
    }
    std::filesystem::remove_all(folder);
}

namespace {
kinetra::ui::EndScreen play_to_card(dotio::Session &session, SyntheticInput &input, int frames,
                                    std::uint64_t ups = dotio::Application::real_time_ups) {
    auto camera = end_camera();
    session.application().ups = ups;
    for (int frame = 0; frame < frames; ++frame)
        session.advance(end_frame, input.next_frame(), camera);
    session.application().ups = dotio::Application::real_time_ups;
    die(session);
    REQUIRE(frames_until_end_screen(session, input, camera) < 240);
    return *session.end_screen();
}

kinetra::ui::EndScreen medium_card(const std::shared_ptr<kinetra_lab::Store> &store, int frames,
                                   std::uint64_t ups = dotio::Application::real_time_ups) {
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    SyntheticInput input;
    return play_to_card(*session, input, frames, ups);
}

const std::vector<kinetra::ui::EndFigure> &card_figures(const kinetra::ui::EndScreen &screen) {
    const auto *figures = std::get_if<kinetra::ui::EndFigures>(&screen.sections.front());
    REQUIRE(figures);
    return figures->figures;
}

long whole(float seconds) {
    return static_cast<long>(seconds);
}
}

TEST_CASE("a Dotio round longer than the saved record replaces it after a restart, with its gain on the card "
          "(#476)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    REQUIRE(medium_card(store, 30).badge == "NEW RECORD");
    const auto old = saved_record(*store, dotio::Difficulty::medium);
    REQUIRE(old.has_value());

    const auto longer = medium_card(store, 200);
    CHECK(longer.badge == "NEW RECORD");
    const auto now = saved_record(*store, dotio::Difficulty::medium);
    REQUIRE(now.has_value());
    CHECK(now->seconds_survived > old->seconds_survived);
    const auto &figures = card_figures(longer);
    CHECK(figures[0].comparison ==
          "+" + std::to_string(whole(now->seconds_survived) - whole(old->seconds_survived)) + " s");
    CHECK(figures[0].trend == kinetra::ui::Trend::better);
    CHECK(figures[1].comparison == "record " + std::to_string(old->kills));
}

TEST_CASE(
    "after PLAY AGAIN, a Dotio session compares the next round with the record the last one set (#476)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    SyntheticInput input;
    REQUIRE(play_to_card(*session, input, 200).badge == "NEW RECORD");
    const auto record = saved_record(*store, dotio::Difficulty::medium);
    REQUIRE(record.has_value());

    auto camera = end_camera();
    for (int frame = 0; frame < 40; ++frame)
        session->advance(end_frame, input.next_frame(), camera);
    session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
    REQUIRE_FALSE(session->application().simulation().round_over());

    const auto shorter = play_to_card(*session, input, 30);
    CHECK_MESSAGE(shorter.badge.empty(), "a shorter round in the same session is no new record");
    CHECK(card_figures(shorter)[0].trend == kinetra::ui::Trend::worse);
    CHECK(card_figures(shorter)[0].comparison.ends_with(" short of " +
                                                        dotio::survival_time(record->seconds_survived)));
    CHECK(saved_record(*store, dotio::Difficulty::medium) == record);
}

TEST_CASE("a Dotio round at a slower speed does not count: the note, and nothing saved (#476)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    const auto slowed = medium_card(store, 120, dotio::Application::real_time_ups / 2);
    CHECK(slowed.badge.empty());
    CHECK(card_says(slowed, "Time ran slower than real time."));
    CHECK_FALSE(saved_record(*store, dotio::Difficulty::medium).has_value());
    CHECK_FALSE(store->read(dotio::record_entry).has_value());
}

TEST_CASE("over a newer build's record book, a Dotio record shows the badge and the note and keeps that book "
          "(#476)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    const std::string newer = R"({"format": "dotio.record", "version": 2, "data": {"easy": []}})";
    REQUIRE(store->write(dotio::record_entry, newer));
    const auto card = medium_card(store, 30);
    CHECK(card.badge == "NEW RECORD");
    CHECK(card_says(card, "The new record could not be saved."));
    CHECK(store->read(dotio::record_entry) == newer);
}

TEST_CASE("a Dotio round of another difficulty is not compared with MEDIUM's record (#476)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    REQUIRE(medium_card(store, 200).badge == "NEW RECORD");
    auto session = dotio::create_session(42, 0, kinetra_lab::guide_memory(store, "dotio"));
    SyntheticInput input;
    const auto easy = play_to_card(*session, input, 30);
    CHECK(easy.badge == "NEW RECORD");
    for (const auto &figure : card_figures(easy))
        CHECK_MESSAGE(figure.comparison.empty(), "EASY has no record yet: " << figure.label);
}

namespace {
dotio::SeedEntryLayout seed_entry(const dotio::Session &session, const kinetra::Camera2D &camera) {
    SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    kinetra::ui::FrameState state;
    const auto theme = kinetra::ui::default_theme();
    const kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(camera.viewport), state, nullptr);
    REQUIRE(session.end_screen());
    const auto layout = dotio::seed_entry_layout(frame, {{0, 0}, camera.viewport}, *session.end_screen());
    REQUIRE(layout);
    return *layout;
}

bool seed_refused(const dotio::Session &session) {
    REQUIRE(session.end_screen());
    REQUIRE(session.end_screen()->title_control);
    return session.end_screen()->title_control->refusal;
}

void to_open_card(dotio::Session &session, SyntheticInput &input, kinetra::Camera2D &camera) {
    idle(session, input, camera, 5);
    die(session);
    REQUIRE(frames_until_end_screen(session, input, camera) <= 120);
    idle(session, input, camera, 40);
}

void clear_seed_field(dotio::Session &session, SyntheticInput &input, kinetra::Camera2D &camera) {
    input.move_to(seed_entry(session, camera).field.center()).click();
    session.advance(end_frame, input.next_frame(), camera);
    for (int step = 0; step < int(dotio::seed_digits); ++step)
        session.advance(end_frame, input.tap(Key::right).next_frame(), camera);
    for (int erase = 0; erase < int(dotio::seed_digits); ++erase)
        session.advance(end_frame, input.tap(Key::backspace).next_frame(), camera);
}
}

TEST_CASE("Dotio's end screen shows the run's seed, and PLAY AGAIN plays that maze from its start (#477)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto fresh = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input, fresh_input;
    idle(*session, input, camera, 120);
    to_open_card(*session, input, camera);
    CHECK(session->seed() == 42);
    CHECK(session->seed_text() == "42");
    CHECK_FALSE(seed_refused(*session));
    session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK_FALSE(world.round_over());
    CHECK(session->seed() == 42);
    CHECK(world.reset_count() == 0);
    for (int frame = 0; frame < 90; ++frame) {
        session->advance(end_frame, input.next_frame(), camera);
        fresh->advance(end_frame, fresh_input.next_frame(), camera);
    }
    const auto &player = world.get_player(), &other = fresh->application().simulation().get_player();
    CHECK(player.body.position.x == other.body.position.x);
    CHECK(player.body.position.y == other.body.position.y);
    CHECK(world.survival_seconds() == fresh->application().simulation().survival_seconds());
    to_open_card(*session, input, camera);
    CHECK(session->seed_text() == "42");
}

TEST_CASE("a seed typed on Dotio's end screen plays that maze and shows on the next card (#477)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    to_open_card(*session, input, camera);
    clear_seed_field(*session, input, camera);
    session->advance(end_frame, input.type("1234").next_frame(), camera);
    session->advance(end_frame, input.tap(Key::m).type("m").next_frame(), camera);
    CHECK_FALSE(session->application().large_map);
    session->advance(end_frame, input.tap(Key::backspace).next_frame(), camera);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK(session->seed() == 1234);
    const auto start = session->application().simulation().get_player().body.position;
    auto fresh = dotio::create_session(1234, dotio::default_difficulty);
    CHECK(start.x == fresh->application().simulation().get_player().body.position.x);
    CHECK(start.y == fresh->application().simulation().get_player().body.position.y);
    to_open_card(*session, input, camera);
    CHECK(session->seed_text() == "1234");
}

TEST_CASE("an entry on Dotio's end screen that is no seed is refused on the card and starts nothing (#477)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    to_open_card(*session, input, camera);
    for (const std::string_view entry : {"12a", "4294967296", "99999999999"}) {
        CAPTURE(entry);
        clear_seed_field(*session, input, camera);
        session->advance(end_frame, input.type(entry).next_frame(), camera);
        session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
        REQUIRE(session->end_screen());
        CHECK(world.round_over());
        CHECK(session->seed() == 42);
        CHECK(seed_refused(*session));
        session->advance(end_frame, input.move_to({640, 790}).click().next_frame(), camera);
        CHECK(world.round_over());
    }
    clear_seed_field(*session, input, camera);
    CHECK_FALSE(seed_refused(*session));
    session->advance(end_frame, input.type("0").next_frame(), camera);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK(session->seed() == 0);
}

TEST_CASE("Space typed into Dotio's seed field is the field's: it starts nothing, and a space inside is "
          "refused (#477)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    to_open_card(*session, input, camera);
    clear_seed_field(*session, input, camera);
    session->advance(end_frame, input.type("12").next_frame(), camera);
    session->advance(end_frame, input.tap(Key::space).type(" ").next_frame(), camera);
    REQUIRE(session->end_screen());
    CHECK(world.round_over());
    CHECK(session->seed() == 42);
    session->advance(end_frame, input.type("34").next_frame(), camera);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE(session->end_screen());
    CHECK(session->seed() == 42);
    CHECK(seed_refused(*session));
    session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
    CHECK(world.round_over());
    clear_seed_field(*session, input, camera);
    session->advance(end_frame, input.type("7").next_frame(), camera);
    session->advance(end_frame, input.move_to({640, 790}).click().next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK(session->seed() == 7);
}

TEST_CASE(
    "M on Dotio's end screen opens no map behind the card, and opens it again in the next run (#1384)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &application = session->application();
    auto camera = end_camera();
    SyntheticInput input;
    to_open_card(*session, input, camera);
    REQUIRE_FALSE(application.large_map);
    for (int press = 0; press < 3; ++press) {
        session->advance(end_frame, input.tap(Key::m).next_frame(), camera);
        CHECK_FALSE(application.large_map);
    }
    REQUIRE(session->end_screen());
    CHECK(application.simulation().round_over());
    input.press(Key::m);
    idle(*session, input, camera, 2);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    idle(*session, input, camera, 2);
    CHECK_FALSE_MESSAGE(application.large_map, "a key held since the end screen opens nothing");
    input.release(Key::m);
    idle(*session, input, camera, 1);
    session->advance(end_frame, input.tap(Key::m).next_frame(), camera);
    CHECK(application.large_map);
}

TEST_CASE("a large map open when Dotio's run ends closes with the end screen, whose keys and buttons keep "
          "working (#1384)") {
    enum class Way { space, enter, click, fresh, launcher, escape };
    for (const Way way : {Way::space, Way::enter, Way::click, Way::fresh, Way::launcher, Way::escape}) {
        CAPTURE(static_cast<int>(way));
        auto session = dotio::create_session(42, dotio::default_difficulty);
        auto &application = session->application();
        auto camera = end_camera();
        SyntheticInput input;
        session->advance(end_frame, input.tap(Key::m).next_frame(), camera);
        REQUIRE(application.large_map);
        to_open_card(*session, input, camera);
        CHECK_FALSE(application.large_map);
        session->advance(end_frame, input.tap(Key::m).next_frame(), camera);
        CHECK_FALSE(application.large_map);
        if (way == Way::space)
            input.tap(Key::space);
        else if (way == Way::enter)
            input.tap(Key::enter);
        else if (way == Way::escape)
            input.tap(Key::escape);
        else if (way == Way::click)
            input.move_to({640, 790}).click();
        else if (way == Way::fresh)
            input.move_to(seed_entry(*session, camera).fresh.center()).click();
        else
            input.move_to(launcher_on(*session, camera).center()).click();
        session->advance(end_frame, input.next_frame(), camera);
        if (way == Way::launcher || way == Way::escape) {
            CHECK(session->request() == kinetra::SessionRequest::menu);
            continue;
        }
        REQUIRE_FALSE(session->end_screen());
        CHECK_FALSE(application.large_map);
        session->advance(end_frame, input.tap(Key::m).next_frame(), camera);
        CHECK(application.large_map);
    }
}

TEST_CASE("Enter, Space and Escape work on Dotio's end screen while the pointer rests over the debug menu, "
          "and a click there does not (#1886)") {
    for (const Key key : {Key::enter, Key::space, Key::escape}) {
        CAPTURE(static_cast<int>(key));
        auto session = dotio::create_session(42, dotio::default_difficulty);
        auto camera = end_camera();
        SyntheticInput input;
        session->advance(end_frame, input.press(Key::shift).tap(Key::control).next_frame(), camera);
        input.release(Key::shift);
        to_open_card(*session, input, camera);
        REQUIRE(session->application().debug);
        input.move_to(kinetra_lab::debug_row_point(camera.viewport, session->debug_rows(), "UPS"));
        session->advance(end_frame, input.click().next_frame(), camera);
        idle(*session, input, camera, 2);
        REQUIRE_MESSAGE(session->end_screen(), "the menu keeps the click");
        session->advance(end_frame, input.tap(key).next_frame(), camera);
        if (key == Key::escape)
            CHECK(session->request() == kinetra::SessionRequest::menu);
        else
            CHECK_FALSE(session->end_screen());
    }
}

TEST_CASE(
    "the seed's field on Dotio's end screen takes a click where it lies over the hidden debug menu in a "
    "small window (#1900, #1918)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    camera.viewport = {320, 568};
    SyntheticInput input;
    session->advance(end_frame, input.press(Key::shift).tap(Key::control).next_frame(), camera);
    input.release(Key::shift);
    to_open_card(*session, input, camera);
    REQUIRE(session->application().debug);
    kinetra::DebugMenu menu;
    menu.screen_origin = kinetra::SettingsOverlay::debug_menu_origin;
    const auto panel = menu.panel_rect(camera.viewport, session->debug_rows().size());
    const auto field = seed_entry(*session, camera).field;
    const kinetra::Vec2 both{field.left() + 4, field.center().y};
    REQUIRE(field.contains(both));
    REQUIRE(panel.contains(both));
    session->advance(end_frame, input.move_to(both).click().next_frame(), camera);
    REQUIRE(session->end_screen());
    session->advance(end_frame, input.type("7").next_frame(), camera);
    CHECK(session->seed_text().size() == 3);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    CHECK_FALSE(session->end_screen());
    CHECK_FALSE(session->application().simulation().round_over());
    CHECK(session->seed() != 42);
}

namespace {
void to_card_over_debug_menu(dotio::Session &session, SyntheticInput &input, kinetra::Camera2D &camera) {
    camera.viewport = {320, 568};
    session.advance(end_frame, input.press(Key::shift).tap(Key::control).next_frame(), camera);
    input.release(Key::shift);
    to_open_card(session, input, camera);
    REQUIRE(session.application().debug);
}

kinetra::ui::Rect field_over_debug_menu(const dotio::Session &session, const kinetra::Camera2D &camera,
                                        std::size_t rows) {
    kinetra::DebugMenu menu;
    menu.screen_origin = kinetra::SettingsOverlay::debug_menu_origin;
    const auto panel = menu.panel_rect(camera.viewport, rows);
    const auto field = seed_entry(session, camera).field;
    const kinetra::Vec2 from{std::max(field.left(), panel.left()), std::max(field.top(), panel.top())};
    const kinetra::Vec2 to{std::min(field.right(), panel.right()), std::min(field.bottom(), panel.bottom())};
    REQUIRE(to.x - from.x > 2);
    REQUIRE(to.y - from.y > 2);
    return {from, to - from};
}
}

TEST_CASE("a click at each corner of the seed field's part over the hidden debug menu lets a seed be typed "
          "(#1900, #1918)") {
    for (const kinetra::Vec2 at :
         {kinetra::Vec2{0.02f, 0.02f}, {0.98f, 0.02f}, {0.02f, 0.98f}, {0.98f, 0.98f}}) {
        CAPTURE(at.x);
        CAPTURE(at.y);
        auto session = dotio::create_session(42, dotio::default_difficulty);
        auto camera = end_camera();
        SyntheticInput input;
        to_card_over_debug_menu(*session, input, camera);
        const auto hidden = field_over_debug_menu(*session, camera, session->debug_rows().size());
        input.move_to(hidden.corner + kinetra::Vec2{hidden.size.x * at.x, hidden.size.y * at.y});
        session->advance(end_frame, input.click().next_frame(), camera);
        REQUIRE(session->end_screen());
        session->advance(end_frame, input.type("7").next_frame(), camera);
        CHECK(session->seed_text().size() == 3);
        session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
        CHECK_FALSE(session->end_screen());
        CHECK(session->seed() != 42);
    }
}

TEST_CASE("NEW with the hidden debug menu open waits for the lock of Dotio's end screen (#1900)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    camera.viewport = {800, 480};
    SyntheticInput input;
    session->advance(end_frame, input.press(Key::shift).tap(Key::control).next_frame(), camera);
    input.release(Key::shift);
    idle(*session, input, camera, 5);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) <= 120);
    idle(*session, input, camera, 20);
    input.move_to(seed_entry(*session, camera).fresh.center());
    session->advance(end_frame, input.click().next_frame(), camera);
    CHECK(session->end_screen());
    CHECK(session->seed() == 42);
    idle(*session, input, camera, 40);
    REQUIRE_MESSAGE(session->end_screen(), "a click from before the lock's end is lost");
    session->advance(end_frame, input.click().next_frame(), camera);
    CHECK_FALSE(session->end_screen());
    CHECK(session->seed() != 42);
}

TEST_CASE("Enter, Space and Escape keep their work while the pointer rests on the seed field over the hidden "
          "debug menu (#1886, #1900, #1918)") {
    for (const Key key : {Key::enter, Key::space, Key::escape}) {
        CAPTURE(static_cast<int>(key));
        auto session = dotio::create_session(42, dotio::default_difficulty);
        auto camera = end_camera();
        SyntheticInput input;
        to_card_over_debug_menu(*session, input, camera);
        input.move_to(field_over_debug_menu(*session, camera, session->debug_rows().size()).center());
        idle(*session, input, camera, 2);
        REQUIRE_MESSAGE(session->end_screen(), "resting on the field is no click");
        session->advance(end_frame, input.tap(key).next_frame(), camera);
        if (key == Key::escape) {
            CHECK(session->request() == kinetra::SessionRequest::menu);
        } else {
            CHECK_FALSE(session->end_screen());
            CHECK_MESSAGE(session->seed() == 42, "the key plays the same maze again");
        }
    }
}

TEST_CASE("NEW with the hidden debug menu open starts a fresh maze, not the seed typed on the card (#1900)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    to_card_over_debug_menu(*session, input, camera);
    clear_seed_field(*session, input, camera);
    session->advance(end_frame, input.type("1234").next_frame(), camera);
    input.move_to(seed_entry(*session, camera).fresh.center());
    session->advance(end_frame, input.click().next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK(session->seed() != 42);
    CHECK(session->seed() != 1234);
}

namespace {
kinetra::ui::Rect end_card(const dotio::Session &session, const kinetra::Camera2D &camera) {
    const auto none = SyntheticInput{}.next_frame();
    kinetra::ui::FrameState state;
    const auto theme = kinetra::ui::default_theme();
    const kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(camera.viewport), state, nullptr);
    REQUIRE(session.end_screen());
    return kinetra::ui::end_screen_layout(frame, {{0, 0}, camera.viewport}, *session.end_screen()).card;
}

enum class CardPart { seed_field, empty, fresh };
enum class CardAnswer { nothing, same_maze, fresh_maze, takes_seed };

struct CardClick {
    CardAnswer answer{};
    std::size_t sounds{};
};

CardClick click_on_card(kinetra::Vec2 viewport, CardPart part, bool over_menu) {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    camera.viewport = viewport;
    SyntheticInput input;
    session->advance(end_frame, input.press(Key::shift).tap(Key::control).next_frame(), camera);
    input.release(Key::shift);
    to_open_card(*session, input, camera);
    kinetra::DebugMenu menu;
    menu.screen_origin = kinetra::SettingsOverlay::debug_menu_origin;
    const auto panel = menu.panel_rect(viewport, session->debug_rows().size());
    const auto entry = seed_entry(*session, camera);
    const auto target = part == CardPart::fresh        ? entry.fresh
                        : part == CardPart::seed_field ? entry.field
                                                       : end_card(*session, camera);
    const float x = target.left() + 4;
    const kinetra::Vec2 at{x, over_menu ? target.top() + 1 : target.bottom() - 2};
    REQUIRE(target.contains(at));
    REQUIRE(panel.contains(at) == over_menu);
    const std::size_t earlier = session->sounds().size();
    session->advance(end_frame, input.move_to(at).click().next_frame(), camera);
    const std::size_t sounds = session->sounds().size() - earlier;
    if (!session->end_screen())
        return {session->seed() == 42 ? CardAnswer::same_maze : CardAnswer::fresh_maze, sounds};
    session->advance(end_frame, input.type("7").next_frame(), camera);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    return {session->seed() == 42 ? CardAnswer::nothing : CardAnswer::takes_seed, sounds};
}

void check_card_answers_alike(kinetra::Vec2 upright, kinetra::Vec2 wide) {
    struct Case {
        CardPart part;
        kinetra::Vec2 viewport;
        bool over_menu;
        CardAnswer answer;
    };
    for (const Case &expected : {Case{CardPart::seed_field, upright, true, CardAnswer::takes_seed},
                                 Case{CardPart::seed_field, wide, false, CardAnswer::takes_seed},
                                 Case{CardPart::empty, wide, true, CardAnswer::same_maze},
                                 Case{CardPart::empty, wide, false, CardAnswer::same_maze},
                                 Case{CardPart::fresh, upright, false, CardAnswer::fresh_maze},
                                 Case{CardPart::fresh, wide, false, CardAnswer::fresh_maze}}) {
        CAPTURE(static_cast<int>(expected.part));
        CAPTURE(expected.viewport.x);
        CAPTURE(expected.over_menu);
        const auto click = click_on_card(expected.viewport, expected.part, expected.over_menu);
        CHECK(click.answer == expected.answer);
        CHECK(click.sounds == 0);
    }
}
}

TEST_CASE(
    "the seed's field and an empty part of Dotio's end card answer a click alike, with the same sound, over "
    "the hidden debug menu and beside it, and NEW beside it (#1911, #1918)") {
    check_card_answers_alike({320, 568}, {800, 480});
}

TEST_CASE("Dotio's end card answers a click alike over the hidden debug menu and beside it in larger windows "
          "(#1911, #1918)") {
    check_card_answers_alike({390, 844}, {900, 500});
}

TEST_CASE(
    "a number half typed in the debug menu under Dotio's end card leaves the keys to the card (#1911)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    camera.viewport = {800, 480};
    SyntheticInput input;
    session->advance(end_frame, input.press(Key::shift).tap(Key::control).next_frame(), camera);
    input.release(Key::shift);
    idle(*session, input, camera, 1);
    const auto row = kinetra_lab::debug_row_point(camera.viewport, session->debug_rows(), "UPS");
    const kinetra::Vec2 at{120, row.y};
    input.move_to(at);
    const auto ups = session->application().ups;
    session->advance(end_frame, input.type("9").next_frame(), camera);
    to_open_card(*session, input, camera);
    REQUIRE(end_card(*session, camera).contains(at));
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    CHECK_FALSE(session->end_screen());
    CHECK(session->seed() == 42);
    CHECK(session->application().ups == ups);
}

TEST_CASE("a tap on Dotio's end card works while the mouse rests on the debug menu beside the card (#1911)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.press(Key::shift).tap(Key::control).next_frame(), camera);
    input.release(Key::shift);
    to_open_card(*session, input, camera);
    input.move_to(kinetra_lab::debug_row_point(camera.viewport, session->debug_rows(), "UPS"));
    idle(*session, input, camera, 2);
    REQUIRE(session->end_screen());
    const auto card = end_card(*session, camera);
    session->advance(end_frame, input.touch_tap(1, card.corner + kinetra::Vec2{4, 4}).next_frame(), camera);
    idle(*session, input, camera, 2);
    CHECK_FALSE(session->end_screen());
}

namespace {
struct CardOverMenu {
    explicit CardOverMenu(kinetra::Vec2 viewport, int settled = 40) {
        camera.viewport = viewport;
        session->advance(end_frame, input.press(Key::shift).tap(Key::control).next_frame(), camera);
        input.release(Key::shift);
        idle(*session, input, camera, 5);
        die(*session);
        REQUIRE(frames_until_end_screen(*session, input, camera) <= 120);
        idle(*session, input, camera, settled);
        REQUIRE(session->application().debug);
        card = end_card(*session, camera);
        kinetra::DebugMenu menu;
        menu.screen_origin = kinetra::SettingsOverlay::debug_menu_origin;
        panel = menu.panel_rect(viewport, session->debug_rows().size());
    }
    std::size_t click(kinetra::Vec2 at) {
        const std::size_t earlier = session->sounds().size();
        session->advance(end_frame, input.move_to(at).click().next_frame(), camera);
        return session->sounds().size() - earlier;
    }

    std::unique_ptr<dotio::Session> session{dotio::create_session(42, dotio::default_difficulty)};
    kinetra::Camera2D camera{end_camera()};
    SyntheticInput input;
    kinetra::ui::Rect card, panel;
};
}

TEST_CASE("the far corners of the end card's part over the hidden debug menu play Dotio's maze again, in "
          "two upright windows and a large one (#1911)") {
    for (const kinetra::Vec2 viewport : {kinetra::Vec2{320, 480}, {390, 844}, {1280, 800}})
        for (const bool last : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(last);
            CardOverMenu shown(viewport);
            const kinetra::Vec2 first_corner{std::max(shown.card.left(), shown.panel.left()) + 2,
                                             std::max(shown.card.top(), shown.panel.top()) + 2};
            const kinetra::Vec2 last_corner{std::min(shown.card.right(), shown.panel.right()) - 2,
                                            std::min(shown.card.bottom(), shown.panel.bottom()) - 2};
            const kinetra::Vec2 at = last ? last_corner : first_corner;
            REQUIRE(shown.card.contains(at));
            REQUIRE(shown.panel.contains(at));
            CHECK(shown.click(at) == 0);
            CHECK_FALSE(shown.session->end_screen());
            CHECK(shown.session->seed() == 42);
        }
}

TEST_CASE("the debug menu keeps a click right beside Dotio's end card, and the card takes one right inside "
          "its edge (#1886, #1911)") {
    for (const kinetra::Vec2 viewport : {kinetra::Vec2{800, 480}, {1280, 800}}) {
        CAPTURE(viewport.x);
        CardOverMenu shown(viewport);
        const float y = (shown.card.top() + std::min(shown.card.bottom(), shown.panel.bottom())) / 2;
        const kinetra::Vec2 outside{shown.card.left() - 2, y}, inside{shown.card.left() + 2, y};
        REQUIRE(shown.panel.contains(outside));
        REQUIRE(shown.panel.contains(inside));
        CHECK_MESSAGE(shown.click(outside) == 1, "the menu's own click sound");
        idle(*shown.session, shown.input, shown.camera, 2);
        REQUIRE(shown.session->end_screen());
        CHECK(shown.click(inside) == 0);
        CHECK_FALSE(shown.session->end_screen());
        CHECK(shown.session->seed() == 42);
    }
}

TEST_CASE("an empty part of Dotio's end card over the hidden debug menu waits for the end screen's lock "
          "(#1911)") {
    CardOverMenu shown({800, 480}, 20);
    const kinetra::Vec2 at = shown.card.corner + kinetra::Vec2{4, 4};
    REQUIRE(shown.panel.contains(at));
    shown.click(at);
    idle(*shown.session, shown.input, shown.camera, 40);
    REQUIRE_MESSAGE(shown.session->end_screen(), "a click from before the lock's end is lost");
    shown.click(at);
    CHECK_FALSE(shown.session->end_screen());
}

TEST_CASE("the debug menu takes the keys and the click again where Dotio's end card lay, in the next run "
          "(#1911)") {
    CardOverMenu shown({800, 480});
    auto &application = shown.session->application();
    const auto row = kinetra_lab::debug_row_point(shown.camera.viewport, shown.session->debug_rows(), "UPS");
    const kinetra::Vec2 at{shown.card.left() + 40, row.y};
    REQUIRE(shown.card.contains(at));
    REQUIRE(shown.panel.contains(at));
    REQUIRE(application.ups != 90);
    shown.click(at);
    REQUIRE_FALSE(shown.session->end_screen());
    idle(*shown.session, shown.input, shown.camera, 2);
    for (const std::string_view digit : {"9", "0"})
        shown.session->advance(end_frame, shown.input.type(digit).next_frame(), shown.camera);
    shown.session->advance(end_frame, shown.input.tap(Key::enter).next_frame(), shown.camera);
    CHECK(application.ups == 90);
    CHECK_MESSAGE(shown.click(at) == 1, "the menu's own click sound");
}

TEST_CASE(
    "a number half typed in the debug menu when Dotio's round ends keeps Enter from the end screen until "
    "the pointer leaves its row (#1886)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.press(Key::shift).tap(Key::control).next_frame(), camera);
    input.release(Key::shift);
    idle(*session, input, camera, 1);
    input.move_to(kinetra_lab::debug_row_point(camera.viewport, session->debug_rows(), "UPS"));
    session->advance(end_frame, input.type("9").next_frame(), camera);
    to_open_card(*session, input, camera);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_MESSAGE(session->end_screen(), "the number keeps the key");
    input.move_to({640, 790});
    idle(*session, input, camera, 1);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    CHECK_FALSE(session->end_screen());
}

TEST_CASE(
    "a seed typed on Dotio's end screen goes to its field, not to the debug menu's row under the pointer, "
    "and Escape there ends only the edit (#1886)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.press(Key::shift).tap(Key::control).next_frame(), camera);
    input.release(Key::shift);
    to_open_card(*session, input, camera);
    clear_seed_field(*session, input, camera);
    const auto ups = session->application().ups;
    input.move_to(kinetra_lab::debug_row_point(camera.viewport, session->debug_rows(), "UPS"));
    session->advance(end_frame, input.type("1234").next_frame(), camera);
    session->advance(end_frame, input.tap(Key::escape).next_frame(), camera);
    CHECK(session->request() == kinetra::SessionRequest::none);
    REQUIRE(session->end_screen());
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK(session->seed() == 1234);
    CHECK(session->application().ups == ups);
}

TEST_CASE("Enter over the debug menu waits for the lock of Dotio's end screen (#1886)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.press(Key::shift).tap(Key::control).next_frame(), camera);
    input.release(Key::shift);
    idle(*session, input, camera, 5);
    input.move_to(kinetra_lab::debug_row_point(camera.viewport, session->debug_rows(), "UPS"));
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) <= 120);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    idle(*session, input, camera, 40);
    REQUIRE_MESSAGE(session->end_screen(), "a key from before the lock's end is lost");
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    CHECK_FALSE(session->end_screen());
}

TEST_CASE(
    "Dotio's end screen draws SEED beside its field, and under the title row a refusal in the colour of "
    "danger, only while the seed is refused (#1884, #1918)") {
    Runtime runtime("Dotio seed line", 1280, 800);
    runtime.reader().read_back(true);
    runtime.camera = end_camera();
    auto session = dotio::create_session(42, dotio::default_difficulty);
    SyntheticInput input;
    to_open_card(*session, input, runtime.camera);
    const auto count = [&](kinetra::ui::Rect area, auto wanted) {
        const auto &frame = runtime.reader().frame();
        const auto ground = frame.pixel(int(area.left()) - 4, int(area.center().y));
        int found = 0;
        for (int y = int(std::ceil(area.top())); y < int(area.bottom()); ++y)
            for (int x = int(area.left()); x < int(area.right()); ++x)
                found += wanted(frame.pixel(x, y), ground) ? 1 : 0;
        return found;
    };
    const auto marked = [](const auto &pixel, const auto &ground) {
        return std::abs(int(pixel[0]) - int(ground[0])) + std::abs(int(pixel[1]) - int(ground[1])) +
                   std::abs(int(pixel[2]) - int(ground[2])) >
               60;
    };
    const auto red = [](const auto &pixel, const auto &) {
        return int(pixel[0]) > int(pixel[1]) + 60 && int(pixel[0]) > int(pixel[2]) + 60;
    };
    const auto label_of = [](const dotio::SeedEntryLayout &entry) {
        return kinetra::ui::Rect{entry.control.corner,
                                 {entry.field.left() - entry.control.left() - 1, entry.control.size.y}};
    };
    session->render(runtime);
    const auto entry = seed_entry(*session, runtime.camera);
    CHECK(count(label_of(entry), marked) > 30);
    CHECK(count(label_of(entry), red) == 0);
    CHECK(entry.refusal.size.y == 0);

    clear_seed_field(*session, input, runtime.camera);
    session->advance(end_frame, input.type("12a").next_frame(), runtime.camera);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), runtime.camera);
    REQUIRE(seed_refused(*session));
    session->render(runtime);
    const auto refused = seed_entry(*session, runtime.camera);
    REQUIRE(refused.refusal.size.y > 0);
    const int shown = count(refused.refusal, red);
    CHECK(count(label_of(refused), marked) > 30);

    clear_seed_field(*session, input, runtime.camera);
    CHECK_FALSE(seed_refused(*session));
    session->render(runtime);
    CHECK(seed_entry(*session, runtime.camera).refusal.size.y == 0);
    CHECK(shown > count(refused.refusal, red) + 300);
}

TEST_CASE(
    "in three window sizes the seed's field on Dotio's end screen takes ten digits, a click on its label "
    "starts nothing, a refusal leaves the field in place, and NEW starts a fresh maze (#1918)") {
    for (const kinetra::Vec2 viewport : {kinetra::Vec2{1280, 800}, {800, 480}, {320, 568}}) {
        CAPTURE(viewport.x);
        auto session = dotio::create_session(42, dotio::default_difficulty);
        auto camera = end_camera();
        camera.viewport = viewport;
        SyntheticInput input;
        to_open_card(*session, input, camera);
        const auto entry = seed_entry(*session, camera);
        REQUIRE(entry.field.size.y > 0);
        const kinetra::Vec2 label{entry.control.left() + 2, entry.control.center().y};
        REQUIRE_FALSE(entry.field.contains(label));
        session->advance(end_frame, input.move_to(label).click().next_frame(), camera);
        idle(*session, input, camera, 2);
        REQUIRE_MESSAGE(session->end_screen(), "the label is no PLAY AGAIN");

        clear_seed_field(*session, input, camera);
        session->advance(end_frame, input.type("4294967296").next_frame(), camera);
        CHECK(session->seed_text() == "4294967296");
        session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
        REQUIRE(session->end_screen());
        CHECK(seed_refused(*session));
        const auto refused = seed_entry(*session, camera);
        CHECK(refused.field.size.x == entry.field.size.x);
        CHECK(refused.refusal.top() >= refused.field.bottom());

        clear_seed_field(*session, input, camera);
        CHECK_FALSE(seed_refused(*session));
        session->advance(end_frame, input.type("4294967295").next_frame(), camera);
        CHECK(session->seed_text() == "4294967295");
        CHECK(session->end_screen());
        session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
        REQUIRE_FALSE(session->end_screen());
        CHECK(session->seed() == 4294967295u);

        to_open_card(*session, input, camera);
        input.move_to(seed_entry(*session, camera).fresh.center()).click();
        session->advance(end_frame, input.next_frame(), camera);
        REQUIRE_FALSE(session->end_screen());
        CHECK(session->seed() != 4294967295u);
    }
}

TEST_CASE("by touch, in three window sizes, SEED starts nothing, its field takes a typed seed and NEW starts "
          "a fresh maze on Dotio's end screen (#1918)") {
    for (const kinetra::Vec2 viewport : {kinetra::Vec2{1280, 800}, {800, 480}, {320, 568}}) {
        CAPTURE(viewport.x);
        auto session = dotio::create_session(42, dotio::default_difficulty);
        auto camera = end_camera();
        camera.viewport = viewport;
        SyntheticInput input;
        const auto tap = [&](kinetra::Vec2 at) {
            session->advance(end_frame, input.touch_tap(1, at).next_frame(), camera);
            idle(*session, input, camera, 1);
        };
        to_open_card(*session, input, camera);
        const auto entry = seed_entry(*session, camera);
        tap({entry.control.left() + 2, entry.control.center().y});
        REQUIRE_MESSAGE(session->end_screen(), "the label is no PLAY AGAIN");
        CHECK(session->seed() == 42);
        tap(entry.field.center());
        REQUIRE_MESSAGE(session->end_screen(), "the field is no PLAY AGAIN");
        session->advance(end_frame, input.type("7").next_frame(), camera);
        const std::string typed(session->seed_text());
        CHECK(typed.size() == 3);
        tap(seed_entry(*session, camera).fresh.center());
        REQUIRE_FALSE(session->end_screen());
        CHECK(session->seed() != 42);
        CHECK_MESSAGE(std::to_string(session->seed()) != typed, "NEW does not play the typed seed");
        CHECK(session->request() == kinetra::SessionRequest::none);
    }
}

TEST_CASE("NEW starts a fresh maze over a refused seed, and the next card of Dotio shows that maze's seed "
          "without a refusal (#1918)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    to_open_card(*session, input, camera);
    clear_seed_field(*session, input, camera);
    session->advance(end_frame, input.type("12a").next_frame(), camera);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE(seed_refused(*session));
    session->advance(end_frame,
                     input.move_to(seed_entry(*session, camera).fresh.center()).click().next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    const auto drawn = session->seed();
    CHECK(drawn != 42);
    to_open_card(*session, input, camera);
    CHECK_FALSE(seed_refused(*session));
    CHECK(session->seed_text() == std::to_string(drawn));
}

TEST_CASE(
    "a press on NEW held from the lock of Dotio's end screen starts nothing, a new click does (#1918)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    idle(*session, input, camera, 5);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) <= 120);
    input.move_to(seed_entry(*session, camera).fresh.center()).press_button(MouseButton::left);
    idle(*session, input, camera, 60);
    input.release_button(MouseButton::left);
    idle(*session, input, camera, 2);
    REQUIRE(session->end_screen());
    CHECK(session->seed() == 42);
    session->advance(end_frame, input.click().next_frame(), camera);
    CHECK_FALSE(session->end_screen());
    CHECK(session->seed() != 42);
}

TEST_CASE("turning the window while a seed is typed on Dotio's end screen keeps the entry and plays it "
          "(#1918)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    camera.viewport = {568, 320};
    SyntheticInput input;
    to_open_card(*session, input, camera);
    clear_seed_field(*session, input, camera);
    session->advance(end_frame, input.type("12").next_frame(), camera);
    camera.viewport = {320, 568};
    session->advance(end_frame, input.next_frame(), camera);
    session->advance(end_frame, input.type("34").next_frame(), camera);
    CHECK(session->seed_text() == "1234");
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK(session->seed() == 1234);
}

TEST_CASE("no input reaches Dotio's world, camera or HUD behind the end screen (#1384)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &application = session->application();
    auto camera = end_camera();
    SyntheticInput input;
    application.debug = true;
    to_open_card(*session, input, camera);
    const auto player = application.simulation().get_player().body.position;
    const auto position = camera.position;
    const auto zoom = camera.pixels_per_unit;
    session->advance(end_frame, input.scroll(3).tap(Key::t).next_frame(), camera);
    input.press(Key::d);
    idle(*session, input, camera, 20);
    REQUIRE(session->end_screen());
    CHECK(camera.pixels_per_unit == zoom);
    CHECK(camera.position.x == position.x);
    CHECK(camera.position.y == position.y);
    CHECK(application.simulation().get_player().body.position.x == player.x);
    CHECK(application.simulation().get_player().body.position.y == player.y);
}

TEST_CASE("NEW and an empty seed field on Dotio's end screen start a fresh maze on another seed (#477)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    to_open_card(*session, input, camera);
    input.move_to(seed_entry(*session, camera).fresh.center()).click();
    session->advance(end_frame, input.next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK(session->seed() != 42);
    CHECK(world.reset_count() == 0);
    const auto drawn = session->seed();
    to_open_card(*session, input, camera);
    CHECK(session->seed_text() == std::to_string(drawn));
    clear_seed_field(*session, input, camera);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK(session->seed() != drawn);
}

TEST_CASE("NEW on Dotio's end screen waits for the lock like the card's action (#477)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    idle(*session, input, camera, 5);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) <= 120);
    idle(*session, input, camera, 20);
    input.move_to(seed_entry(*session, camera).fresh.center()).click();
    session->advance(end_frame, input.next_frame(), camera);
    CHECK(session->end_screen());
    CHECK(session->seed() == 42);
}

TEST_CASE("a seed typed with leading zeros on Dotio's end screen plays that seed and shows it without them "
          "(#477)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    to_open_card(*session, input, camera);
    clear_seed_field(*session, input, camera);
    session->advance(end_frame, input.type("0000000010").next_frame(), camera);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK(session->seed() == 10);
    to_open_card(*session, input, camera);
    CHECK(session->seed_text() == "10");
}

TEST_CASE("PLAY AGAIN on Dotio's end screen drops the debug menu's tuning for the session's balance (#477)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    const auto settings = world.settings();
    const auto tuning = world.enemy_tuning();
    auto camera = end_camera();
    SyntheticInput input;
    world.settings().active_spawn_limit = settings.active_spawn_limit + 5;
    world.settings().projectile_speed = settings.projectile_speed + 3;
    world.enemy_tuning().strength = tuning.strength + 1;
    to_open_card(*session, input, camera);
    session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK(world.settings() == settings);
    CHECK(world.enemy_tuning() == tuning);
}

namespace {
bool settings_panel_shows(const kinetra_lab::Session &session) {
    return std::ranges::any_of(session.explained().entries(), [](const auto &entry) {
        return !entry.world && entry.card == "dotio.settings.reset_hud";
    });
}
}

TEST_CASE("under Dotio's end screen Ctrl opens no panel whose EXIT or DIFFICULTY could leave, and after "
          "PLAY AGAIN Ctrl opens it again (#1056)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.tap(Key::control).next_frame(), camera);
    idle(*session, input, camera, 1);
    REQUIRE(settings_panel_shows(*session));
    session->advance(end_frame, input.tap(Key::control).next_frame(), camera);
    idle(*session, input, camera, 1);
    REQUIRE_FALSE(settings_panel_shows(*session));
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    idle(*session, input, camera, 40);
    const auto mirror = settings_for(session->application());
    for (const float x : {kinetra::SettingsOverlay::exit_x, kinetra::SettingsOverlay::leave_x}) {
        CAPTURE(x);
        REQUIRE(world.round_over());
        session->advance(end_frame, input.tap(Key::control).next_frame(), camera);
        idle(*session, input, camera, 1);
        const Vec2 row = mirror.screen_point(camera.viewport, {x, mirror.actions_y() + 3});
        REQUIRE_FALSE(launcher_on(*session, camera).contains(row));
        session->advance(end_frame, input.move_to(row).click().next_frame(), camera);
        idle(*session, input, camera, 1);
        CHECK(session->request() == kinetra::SessionRequest::none);
        if (!world.round_over()) {
            die(*session);
            REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
            idle(*session, input, camera, 40);
        }
    }
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_FALSE(world.round_over());
    idle(*session, input, camera, 1);
    REQUIRE(session->end_screen() == nullptr);
    session->advance(end_frame, input.tap(Key::control).next_frame(), camera);
    idle(*session, input, camera, 1);
    CHECK_MESSAGE(settings_panel_shows(*session), "the gate lifts with the card");
}

TEST_CASE("Escape or a press on LAUNCHER held from the lock does not leave Dotio's end screen, a new one "
          "does (#1056)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.next_frame(), camera);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    const auto launcher = launcher_on(*session, camera);
    REQUIRE(launcher.size.x > 0);
    input.press(Key::escape).move_to(launcher.center()).press_button(MouseButton::left);
    idle(*session, input, camera, 60);
    input.release(Key::escape).release_button(MouseButton::left);
    idle(*session, input, camera, 2);
    CHECK(session->request() == kinetra::SessionRequest::none);
    CHECK(world.round_over());
    REQUIRE(session->end_screen() != nullptr);
    session->advance(end_frame, input.tap(Key::escape).next_frame(), camera);
    CHECK(session->request() == kinetra::SessionRequest::menu);
}

TEST_CASE("PLAY AGAIN and NEW never ask for the launcher, and LAUNCHER leaves from a session's second "
          "card (#1056)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    to_open_card(*session, input, camera);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_FALSE(session->application().simulation().round_over());
    idle(*session, input, camera, 2);
    CHECK(session->request() == kinetra::SessionRequest::none);
    to_open_card(*session, input, camera);
    session->advance(end_frame,
                     input.move_to(seed_entry(*session, camera).fresh.center()).click().next_frame(), camera);
    REQUIRE_FALSE(session->application().simulation().round_over());
    idle(*session, input, camera, 2);
    CHECK(session->request() == kinetra::SessionRequest::none);
    to_open_card(*session, input, camera);
    session->advance(end_frame, input.move_to(launcher_on(*session, camera).center()).click().next_frame(),
                     camera);
    CHECK(session->request() == kinetra::SessionRequest::menu);
    CHECK(session->application().simulation().round_over());
}

namespace {
int killcam_chip_pixels(const Runtime &runtime) {
    const auto &frame = runtime.reader().frame();
    const auto danger = dotio::theme().colors.danger;
    const auto near = [](std::uint8_t channel, float value) {
        return std::abs(float(channel) - value * 255) <= 3;
    };
    int count = 0;
    for (int y = 0; y < frame.height; ++y)
        for (int x = 0; x < frame.width; ++x) {
            const auto pixel = frame.pixel(x, y);
            count += near(pixel[0], danger.r) && near(pixel[1], danger.g) && near(pixel[2], danger.b);
        }
    return count;
}

const kinetra::ui::EndSeries &killcam_series(const dotio::Session &session) {
    const auto *screen = session.end_screen();
    REQUIRE(screen);
    const auto index = dotio::killcam_section(*screen);
    REQUIRE(index);
    return std::get<kinetra::ui::EndSeries>(screen->sections[*index]);
}
}

TEST_CASE("Dotio's killcam fades in with the end card instead of an empty box (SMB-M87/Kinetra#586)") {
    Runtime runtime("Dotio killcam fade", 1280, 800);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = dotio::initial_zoom;
    auto session = dotio::create_session(42, dotio::default_difficulty);
    session->application().simulation().get_player().health = 1;
    SyntheticInput input;
    int frames = 0;
    while (!session->end_screen() && frames < 60 * 300) {
        session->advance(end_frame, input.next_frame(), runtime.camera);
        ++frames;
    }
    REQUIRE(session->end_screen());
    REQUIRE(killcam_series(*session).view);
    for (int tick = 0; tick < 6; ++tick)
        session->advance(end_frame, input.next_frame(), runtime.camera);
    session->render(runtime);
    const auto none = input.next_frame();
    kinetra::ui::FrameState state;
    const kinetra::ui::Frame frame(none, runtime.theme(), kinetra::DebugMenu::scale(runtime.camera.viewport),
                                   state, nullptr);
    const auto view = dotio::killcam_view(frame, {{0, 0}, runtime.camera.viewport}, *session->end_screen());
    REQUIRE(view);
    const auto &picture = runtime.reader().frame();
    const float sx = float(picture.width) / runtime.camera.viewport.x;
    const float sy = float(picture.height) / runtime.camera.viewport.y;
    int chip = 0;
    for (int y = int(view->top() * sy); y < int((view->top() + 24) * sy); ++y)
        for (int x = int(view->left() * sx); x < int((view->left() + 60) * sx); ++x) {
            const auto pixel = picture.pixel(x, y);
            chip += pixel[0] > pixel[1] + 30 && pixel[0] > pixel[2] + 30;
        }
    CHECK_MESSAGE(chip > 40, "the killcam's view is an empty box while the end card fades in");
    CHECK_MESSAGE(killcam_chip_pixels(runtime) == 0,
                  "the killcam is drawn opaque before the card has faded in");
    for (int tick = 0; tick < 30; ++tick)
        session->advance(end_frame, input.next_frame(), runtime.camera);
    session->render(runtime);
    CHECK_MESSAGE(killcam_chip_pixels(runtime) > 0, "the killcam does not reach full opacity with the card");
}

namespace {
std::unique_ptr<dotio::Session> killed_with_killcam(SyntheticInput &input, kinetra::Camera2D &camera) {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    session->application().simulation().get_player().health = 1;
    int frames = 0;
    while (!session->end_screen() && frames < 60 * 300) {
        session->advance(end_frame, input.next_frame(), camera);
        ++frames;
    }
    REQUIRE(session->end_screen());
    REQUIRE(killcam_series(*session).view);
    return session;
}

kinetra::ui::Rect killcam_slot(const Runtime &runtime, const dotio::Session &session, SyntheticInput &input) {
    const auto none = input.next_frame();
    kinetra::ui::FrameState state;
    const kinetra::ui::Frame frame(none, runtime.theme(), kinetra::DebugMenu::scale(runtime.camera.viewport),
                                   state, nullptr);
    const auto view = dotio::killcam_view(frame, {{0, 0}, runtime.camera.viewport}, *session.end_screen());
    REQUIRE(view);
    return *view;
}

kinetra::ui::Rect launcher_rect(const Runtime &runtime, const dotio::Session &session,
                                SyntheticInput &input) {
    const auto none = input.next_frame();
    kinetra::ui::FrameState state;
    const kinetra::ui::Frame frame(none, runtime.theme(), kinetra::DebugMenu::scale(runtime.camera.viewport),
                                   state, nullptr);
    return dotio::launcher_layout(frame, {{0, 0}, runtime.camera.viewport}, *session.end_screen());
}

float chip_redness(const Runtime &runtime, kinetra::ui::Rect view) {
    const auto &picture = runtime.reader().frame();
    const float sx = float(picture.width) / runtime.camera.viewport.x;
    const float sy = float(picture.height) / runtime.camera.viewport.y;
    float sum = 0;
    int count = 0;
    for (int y = int((view.top() + 10) * sy); y < int((view.top() + 14) * sy); ++y)
        for (int x = int((view.left() + 10) * sx); x < int((view.left() + 14) * sx); ++x) {
            const auto pixel = picture.pixel(x, y);
            sum += float(pixel[0]) - 0.5f * (float(pixel[1]) + float(pixel[2]));
            ++count;
        }
    return count ? sum / float(count) : 0.f;
}

std::array<float, 3> mean_color(const Runtime &runtime, kinetra::ui::Rect rect) {
    const auto &picture = runtime.reader().frame();
    const float sx = float(picture.width) / runtime.camera.viewport.x;
    const float sy = float(picture.height) / runtime.camera.viewport.y;
    std::array<float, 3> sum{};
    int count = 0;
    for (int y = int((rect.top() + 2) * sy); y < int((rect.bottom() - 2) * sy); ++y)
        for (int x = int((rect.left() + 2) * sx); x < int((rect.right() - 2) * sx); ++x) {
            const auto pixel = picture.pixel(x, y);
            for (std::size_t channel = 0; channel < 3; ++channel)
                sum[channel] += float(pixel[channel]);
            ++count;
        }
    for (auto &channel : sum)
        channel /= float(std::max(count, 1));
    return sum;
}
}

TEST_CASE(
    "Dotio's killcam passes through partial opacity while the end card fades in (SMB-M87/Kinetra#586)") {
    Runtime runtime("Dotio killcam partial fade", 1280, 800);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = dotio::initial_zoom;
    SyntheticInput input;
    auto session = killed_with_killcam(input, runtime.camera);
    const auto view = killcam_slot(runtime, *session, input);
    std::vector<float> redness;
    for (int tick = 0; tick < 30; ++tick) {
        session->render(runtime);
        redness.push_back(chip_redness(runtime, view));
        session->advance(end_frame, input.next_frame(), runtime.camera);
    }
    session->render(runtime);
    const float full = chip_redness(runtime, view);
    const float range = full - redness.front();
    REQUIRE(range > 40);
    for (std::size_t tick = 1; tick < redness.size(); ++tick) {
        const float step = redness[tick] - redness[tick - 1];
        CHECK_MESSAGE(step >= -4, "the killcam fades out again during the fade-in");
        CHECK_MESSAGE(step <= 0.25f * range, "the killcam pops in one frame instead of fading with the card");
    }
}

TEST_CASE("the killcam's fade does not reach the launcher button drawn after it (SMB-M87/Kinetra#586)") {
    Runtime runtime("Dotio killcam fade scope", 1280, 800);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = dotio::initial_zoom;
    SyntheticInput input;
    auto session = killed_with_killcam(input, runtime.camera);
    for (int tick = 0; tick < 6; ++tick)
        session->advance(end_frame, input.next_frame(), runtime.camera);
    const auto launcher = launcher_rect(runtime, *session, input);
    REQUIRE(launcher.size.x > 8);
    session->render(runtime);
    const auto with_killcam = mean_color(runtime, launcher);

    for (int tick = 0; tick < 60; ++tick)
        session->advance(end_frame, input.next_frame(), runtime.camera);
    session->advance(end_frame, input.tap(Key::space).next_frame(), runtime.camera);
    REQUIRE_FALSE(session->end_screen());
    for (int frame = 0; frame < 10; ++frame)
        session->advance(end_frame, input.next_frame(), runtime.camera);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, runtime.camera) < 240);
    REQUIRE_FALSE(killcam_series(*session).view);
    for (int tick = 0; tick < 6; ++tick)
        session->advance(end_frame, input.next_frame(), runtime.camera);
    const auto plain_launcher = launcher_rect(runtime, *session, input);
    REQUIRE(plain_launcher.size.x > 8);
    session->render(runtime);
    const auto without_killcam = mean_color(runtime, plain_launcher);
    for (std::size_t channel = 0; channel < 3; ++channel)
        CHECK_MESSAGE(std::abs(with_killcam[channel] - without_killcam[channel]) <= 6,
                      "the launcher button is faded again by the killcam's opacity");
}

TEST_CASE("a Dotio death plays its last seconds again in the end card, and a new run clears it (#477)") {
    Runtime runtime("Dotio killcam", 1280, 800);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = dotio::initial_zoom;
    auto session = dotio::create_session(42, dotio::default_difficulty);
    session->application().simulation().get_player().health = 1;
    SyntheticInput input;
    int frames = 0;
    while (!session->end_screen() && frames < 60 * 300) {
        session->advance(end_frame, input.next_frame(), runtime.camera);
        ++frames;
    }
    REQUIRE(session->end_screen());
    const auto &shown = killcam_series(*session);
    REQUIRE(shown.view);
    REQUIRE(shown.marker);
    const float start = *shown.marker;
    for (int frame = 0; frame < 60; ++frame)
        session->advance(end_frame, input.next_frame(), runtime.camera);
    CHECK_MESSAGE(*killcam_series(*session).marker > start, "the playhead walks with the killcam");
    session->render(runtime);
    CHECK_MESSAGE(killcam_chip_pixels(runtime) > 0, "the KILLCAM chip is drawn on the panel");

    session->advance(end_frame, input.tap(Key::space).next_frame(), runtime.camera);
    REQUIRE_FALSE(session->end_screen());
    for (int frame = 0; frame < 10; ++frame)
        session->advance(end_frame, input.next_frame(), runtime.camera);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, runtime.camera) < 240);
    CHECK_FALSE_MESSAGE(killcam_series(*session).view, "a death the re-run cannot reach shows no killcam");
    session->render(runtime);
    CHECK(killcam_chip_pixels(runtime) == 0);
}

namespace {
std::optional<kinetra::ui::Rect> explained_rect(const kinetra_lab::Session &session, std::string_view card,
                                                std::size_t occurrence = 0) {
    for (const auto &entry : session.explained().entries())
        if (entry.card == card && occurrence-- == 0)
            return entry.rect;
    return std::nullopt;
}

void click(dotio::Session &session, SyntheticInput &input, kinetra::Camera2D &camera, kinetra::Vec2 at) {
    input.move_to(at);
    session.advance(end_frame, input.next_frame(), camera);
    session.advance(end_frame, input.click(MouseButton::left).next_frame(), camera);
}

void play_to_death(dotio::Session &session, SyntheticInput &input, kinetra::Camera2D &camera) {
    input.move_to({900, 300}).press_button(MouseButton::left).press(Key::d);
    int frames = 0;
    while (!session.application().simulation().round_over() && frames < 60 * 120) {
        session.advance(end_frame, input.next_frame(), camera);
        ++frames;
    }
    input.release_button(MouseButton::left).release(Key::d);
    REQUIRE(frames_until_end_screen(session, input, camera, 600) < 600);
    for (int frame = 0; frame < 40; ++frame)
        session.advance(end_frame, input.next_frame(), camera);
}
}

TEST_CASE("Dotio's large map never shows with the end screen, however late in the slow-down M is pressed "
          "(#1384)") {
    for (const bool calm : {false, true})
        for (const bool open_at_death : {false, true}) {
            CAPTURE(calm);
            CAPTURE(open_at_death);
            auto memory = std::make_shared<kinetra_lab::GuideMemory>();
            memory->accessibility->calm = calm;
            auto session = dotio::create_session(42, dotio::default_difficulty, memory);
            auto &application = session->application();
            auto camera = end_camera();
            SyntheticInput input;
            idle(*session, input, camera, 5);
            if (open_at_death)
                session->advance(end_frame, input.tap(Key::m).next_frame(), camera);
            REQUIRE(application.large_map == open_at_death);
            die(*session);
            int opened = 0, frames = 0;
            while (!session->end_screen() && frames < 240) {
                session->advance(end_frame, input.tap(Key::m).next_frame(), camera);
                opened += application.large_map ? 1 : 0;
                ++frames;
            }
            REQUIRE(session->end_screen());
            CHECK_MESSAGE(opened > 0, "M still works until the end screen shows");
            CHECK_FALSE(application.large_map);
            for (int frame = 0; frame < 5; ++frame) {
                session->advance(end_frame, input.tap(Key::m).next_frame(), camera);
                CHECK_FALSE(application.large_map);
            }
        }
}

TEST_CASE("a click or tap where Dotio's small map lies under the end screen opens no large map, not in the "
          "next run either (#1384)") {
    for (const bool touch : {false, true}) {
        CAPTURE(touch);
        auto session = dotio::create_session(42, dotio::default_difficulty);
        auto &application = session->application();
        auto camera = end_camera();
        SyntheticInput input;
        idle(*session, input, camera, 5);
        const auto map = shown_rect(*session, "dotio.hud.map");
        REQUIRE(map);
        to_open_card(*session, input, camera);
        if (touch)
            input.touch_tap(1, map->center());
        else
            input.move_to(map->center()).click();
        session->advance(end_frame, input.next_frame(), camera);
        CHECK_FALSE(application.large_map);
        idle(*session, input, camera, 3);
        CHECK_FALSE(application.large_map);
    }
}

TEST_CASE("M does nothing on Dotio's end screen after its replay was watched and left (#1384)") {
    auto memory = kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "dotio");
    auto session = dotio::create_session(42, static_cast<std::size_t>(dotio::Difficulty::legendary), memory);
    auto &application = session->application();
    auto camera = end_camera();
    SyntheticInput input;
    play_to_death(*session, input, camera);
    const auto watch = shown_rect(*session, dotio::studio_card);
    REQUIRE(watch);
    click(*session, input, camera, watch->center());
    idle(*session, input, camera, 2);
    REQUIRE(shown_rect(*session, dotio::studio_bar_card));
    session->advance(end_frame, input.tap(Key::m).next_frame(), camera);
    session->advance(end_frame, input.tap(Key::escape).next_frame(), camera);
    idle(*session, input, camera, 1);
    REQUIRE(session->end_screen());
    REQUIRE_FALSE(shown_rect(*session, dotio::studio_bar_card));
    CHECK_FALSE(application.large_map);
    session->advance(end_frame, input.tap(Key::m).next_frame(), camera);
    CHECK_FALSE(application.large_map);
}

TEST_CASE("SHIFT with a right click behind Dotio's end screen inspects no enemy (#1384)") {
    for (const bool card : {false, true}) {
        CAPTURE(card);
        auto session = dotio::create_session(42, dotio::default_difficulty);
        auto &application = session->application();
        auto camera = end_camera();
        SyntheticInput input;
        idle(*session, input, camera, 5);
        if (card)
            to_open_card(*session, input, camera);
        auto &world = application.simulation();
        auto &enemy = world.get_enemies()[0];
        enemy.is_active = true;
        enemy.body.position = world.get_player().body.position;
        enemy.body.position.y += 3 * enemy.body.radius;
        application.clear_selected_enemy();
        const auto at = camera.world_to_screen(dotio::to_world(enemy.body.position));
        input.move_to(at).press(Key::shift).click(MouseButton::right);
        session->advance(0, input.next_frame(), camera);
        CHECK((application.selected_enemy() != nullptr) == !card);
    }
}

TEST_CASE("a finger that taps Dotio's PLAY AGAIN after a run by keyboard finds the move stick at its first "
          "touch in the next run (#1384)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.tap(Key::d).next_frame(), camera);
    to_open_card(*session, input, camera);
    session->advance(end_frame, input.touch_tap(1, {640, 200}).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    idle(*session, input, camera, 2);
    REQUIRE(session->device() == kinetra::Device::touch);

    auto layout = dotio::touch_controls();
    layout.read(SyntheticInput{}.next_frame(), dotio::bindings(), {}, camera.viewport);
    const auto move = layout.states()[0];
    auto &world = session->application().simulation();
    for (auto &enemy : world.get_enemies())
        enemy.is_active = false;
    const auto start = world.get_player().body.position + world.world_offset();
    session->advance(0, input.touch_down(2, move.center).next_frame(), camera);
    input.touch_move(2, move.center + Vec2{move.radius, 0});
    idle(*session, input, camera, 20);
    const auto walked = world.get_player().body.position + world.world_offset() - start;
    CHECK_MESSAGE(walked.x > 1, "the first finger on the move stick must move the player");
}

TEST_CASE("Space on Dotio's end screen after a run by touch puts the touch controls away in the next run "
          "(#1384)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.touch_tap(1, {640, 200}).next_frame(), camera);
    idle(*session, input, camera, 2);
    REQUIRE(session->device() == kinetra::Device::touch);
    REQUIRE(shown_rect(*session, "dotio.hud.move_stick"));
    to_open_card(*session, input, camera);
    session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    idle(*session, input, camera, 2);
    CHECK(session->device() == kinetra::Device::keyboard);
    CHECK_FALSE(shown_rect(*session, "dotio.hud.move_stick"));
}

TEST_CASE("a Dotio run's end screen opens its replay, which plays the run again and keeps it (#477)") {
    Runtime runtime("Dotio replay", 1280, 800);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = dotio::initial_zoom;
    auto memory = kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "dotio");
    auto session = dotio::create_session(42, static_cast<std::size_t>(dotio::Difficulty::legendary), memory);
    SyntheticInput input;
    play_to_death(*session, input, runtime.camera);
    const auto died = session->application().ticks_total();
    const auto print = session->application().fingerprint();
    const auto kept = memory->store->entries();
    REQUIRE(kept.size() >= 1);
    CHECK(std::ranges::count_if(
              kept, [](const auto &entry) { return entry.name.starts_with(dotio::replay_folder); }) >= 1);

    session->render(runtime);
    const auto watch = explained_rect(*session, dotio::studio_card);
    REQUIRE(watch);
    const auto camera_before = runtime.camera;
    click(*session, input, runtime.camera, watch->center());
    session->render(runtime);
    REQUIRE(explained_rect(*session, dotio::studio_bar_card));
    for (int frame = 0; frame < 120; ++frame) {
        session->advance(end_frame, input.next_frame(), runtime.camera);
        session->render(runtime);
    }
    REQUIRE(explained_rect(*session, dotio::studio_bar_card));
    CHECK_MESSAGE(session->application().ticks_total() == died, "the live run stays at its death");
    CHECK(session->application().fingerprint() == print);

    session->advance(end_frame, input.tap(Key::escape).next_frame(), runtime.camera);
    session->render(runtime);
    CHECK_FALSE(explained_rect(*session, dotio::studio_bar_card));
    CHECK(runtime.camera.pixels_per_unit == camera_before.pixels_per_unit);
    CHECK(session->end_screen());

    const auto list = explained_rect(*session, dotio::replays_card);
    REQUIRE(list);
    click(*session, input, runtime.camera, list->center());
    session->render(runtime);
    CHECK(explained_rect(*session, dotio::replays_card));
    CHECK_FALSE(explained_rect(*session, dotio::end_screen_card));
    session->advance(end_frame, input.tap(Key::escape).next_frame(), runtime.camera);
    session->render(runtime);
    CHECK(explained_rect(*session, dotio::end_screen_card));
}

namespace {
struct FakePage final : kinetra_lab::PageFiles {
    std::vector<std::string> names, texts, media_types;
    bool refuses{};
    std::vector<kinetra_lab::FileWanted> wanted;
    kinetra_lab::TakenIn pick;

    bool download(std::string_view name, std::string_view bytes, std::string_view media_type) override {
        if (refuses)
            return false;
        names.emplace_back(name);
        texts.emplace_back(bytes);
        media_types.emplace_back(media_type);
        return true;
    }
    void choose(const kinetra_lab::FileWanted &asked) override { wanted.push_back(asked); }
    kinetra_lab::TakenIn chosen() override { return pick; }
    void restart() override {}
};

std::optional<kinetra::ui::Rect> last_explained_rect(const kinetra_lab::Session &session,
                                                     std::string_view card, std::size_t from_last = 0) {
    const auto &entries = session.explained().entries();
    const auto count = static_cast<std::size_t>(
        std::ranges::count_if(entries, [card](const auto &entry) { return entry.card == card; }));
    return count > from_last ? explained_rect(session, card, count - 1 - from_last) : std::nullopt;
}
}

TEST_CASE("on a page, DOWNLOAD in Dotio's studio and in its list hands out the kept replay as text (#475)") {
    Runtime runtime("Dotio replay download", 1280, 800);
    runtime.camera.pixels_per_unit = dotio::initial_zoom;
    auto memory = kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "dotio");
    const auto page = std::make_shared<FakePage>();
    memory->files = page;
    auto session = dotio::create_session(42, static_cast<std::size_t>(dotio::Difficulty::legendary), memory);
    SyntheticInput input;
    play_to_death(*session, input, runtime.camera);
    const auto replays = dotio::list_replays(*memory->store, dotio::load_records(*memory->store).book);
    REQUIRE_FALSE(replays.empty());
    const auto kept = memory->store->read(replays.front().entry);
    REQUIRE(kept);

    session->render(runtime);
    const auto watch = explained_rect(*session, dotio::studio_card);
    const auto list = explained_rect(*session, dotio::replays_card);
    REQUIRE(watch);
    REQUIRE(list);
    click(*session, input, runtime.camera, watch->center());
    session->render(runtime);
    const auto from_studio = last_explained_rect(*session, dotio::studio_card);
    REQUIRE(from_studio);
    click(*session, input, runtime.camera, from_studio->center());
    REQUIRE(page->texts.size() == 1);

    session->advance(end_frame, input.tap(Key::escape).next_frame(), runtime.camera);
    session->render(runtime);
    click(*session, input, runtime.camera, list->center());
    session->render(runtime);
    const auto from_list = last_explained_rect(*session, dotio::replays_card, 1);
    REQUIRE(from_list);
    click(*session, input, runtime.camera, from_list->center());
    REQUIRE(page->texts.size() == 2);

    CHECK(page->texts == std::vector<std::string>{*kept, *kept});
    CHECK(page->media_types == std::vector<std::string>{"text/plain", "text/plain"});
    CHECK(page->names[0] == page->names[1]);
    CHECK(page->names[0].starts_with("dotio-replay-42-"));
}

TEST_CASE("a page that refuses a download shows the refusal in the studio's note, until a download is made "
          "(#475)") {
    Runtime runtime("Dotio replay refused", 1280, 800);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = dotio::initial_zoom;
    auto memory = kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "dotio");
    const auto page = std::make_shared<FakePage>();
    page->refuses = true;
    memory->files = page;
    auto session = dotio::create_session(42, static_cast<std::size_t>(dotio::Difficulty::legendary), memory);
    SyntheticInput input;
    play_to_death(*session, input, runtime.camera);
    session->render(runtime);
    const auto watch = explained_rect(*session, dotio::studio_card);
    REQUIRE(watch);
    click(*session, input, runtime.camera, watch->center());
    session->render(runtime);

    const auto refusal_pixels = [&] {
        const auto card = explained_rect(*session, dotio::studio_card);
        REQUIRE(card);
        const auto danger = dotio::theme().colors.danger;
        const auto &frame = runtime.reader().frame();
        const auto near = [](std::uint8_t channel, float value) {
            return std::abs(float(channel) - value * 255) <= 8;
        };
        int count = 0;
        for (int y = int(card->top()); y < int(card->bottom()); ++y)
            for (int x = int(card->left()); x < int(card->right()); ++x) {
                const auto pixel = frame.pixel(x, y);
                count += near(pixel[0], danger.r) && near(pixel[1], danger.g) && near(pixel[2], danger.b);
            }
        return count;
    };
    const auto press_download = [&] {
        const auto button = last_explained_rect(*session, dotio::studio_card);
        REQUIRE(button);
        click(*session, input, runtime.camera, button->center());
        session->render(runtime);
    };
    CHECK(refusal_pixels() == 0);
    press_download();
    CHECK(page->texts.empty());
    CHECK(refusal_pixels() > 50);

    page->refuses = false;
    press_download();
    CHECK(page->texts.size() == 1);
    CHECK(refusal_pixels() == 0);
}

#ifndef _WIN32
TEST_CASE("on the desktop, DOWNLOAD in Dotio's studio saves the kept replay in the Downloads folder, and a "
          "second one beside it (#475)") {
    namespace fs = std::filesystem;
    const fs::path folder = kinetra_lab::testing::unique_temporary_path("dotio-downloads");
    struct Downloads {
        explicit Downloads(const fs::path &path) : folder(path) {
            if (const char *old = std::getenv("XDG_DOWNLOAD_DIR"))
                previous = old;
            ::setenv("XDG_DOWNLOAD_DIR", folder.c_str(), 1);
        }
        ~Downloads() {
            if (previous)
                ::setenv("XDG_DOWNLOAD_DIR", previous->c_str(), 1);
            else
                ::unsetenv("XDG_DOWNLOAD_DIR");
            std::error_code ignored;
            fs::remove_all(folder, ignored);
        }
        Downloads(const Downloads &) = delete;
        Downloads &operator=(const Downloads &) = delete;

        fs::path folder;
        std::optional<std::string> previous;
    };
    const Downloads downloads(folder);
    Runtime runtime("Dotio replay saved", 1280, 800);
    runtime.camera.pixels_per_unit = dotio::initial_zoom;
    auto memory = kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "dotio");
    auto session = dotio::create_session(42, static_cast<std::size_t>(dotio::Difficulty::legendary), memory);
    SyntheticInput input;
    play_to_death(*session, input, runtime.camera);
    const auto replays = dotio::list_replays(*memory->store, dotio::load_records(*memory->store).book);
    REQUIRE_FALSE(replays.empty());
    const auto kept = memory->store->read(replays.front().entry);
    REQUIRE(kept);
    const auto opening = dotio::open_replay(*kept);
    REQUIRE(opening.replay);
    const fs::path name = dotio::replay_download_name(*opening.replay);

    session->render(runtime);
    const auto watch = explained_rect(*session, dotio::studio_card);
    REQUIRE(watch);
    click(*session, input, runtime.camera, watch->center());
    session->render(runtime);
    const auto button = last_explained_rect(*session, dotio::studio_card);
    REQUIRE(button);
    CHECK_FALSE(fs::exists(folder));
    click(*session, input, runtime.camera, button->center());
    session->render(runtime);
    click(*session, input, runtime.camera, button->center());

    const auto text = [&folder](const fs::path &file) {
        std::ifstream in(folder / file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    CHECK(text(name) == *kept);
    CHECK(text(name.stem().string() + "-2" + name.extension().string()) == *kept);
    CHECK(std::distance(fs::directory_iterator(folder), fs::directory_iterator()) == 2);
}
#endif

namespace {
struct ReplaysRun {
    explicit ReplaysRun(Runtime &window, std::shared_ptr<kinetra_lab::PageFiles> page = nullptr)
        : runtime(window),
          memory(kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "dotio")) {
        runtime.camera.pixels_per_unit = dotio::initial_zoom;
        memory->files = std::move(page);
        session = dotio::create_session(42, static_cast<std::size_t>(dotio::Difficulty::legendary), memory);
        play_to_death(*session, input, runtime.camera);
        session->render(runtime);
        const auto replays = dotio::list_replays(*memory->store, dotio::load_records(*memory->store).book);
        REQUIRE_FALSE(replays.empty());
        kept = memory->store->read(replays.front().entry).value_or("");
        REQUIRE_FALSE(kept.empty());
    }
    void frame(const kinetra::Input &given) {
        session->advance(end_frame, given, runtime.camera);
        session->render(runtime);
    }
    void press(const std::optional<kinetra::ui::Rect> &button) {
        REQUIRE(button);
        click(*session, input, runtime.camera, button->center());
        session->render(runtime);
    }
    void open_list() { press(explained_rect(*session, dotio::replays_card)); }
    [[nodiscard]] bool watching() const {
        return explained_rect(*session, dotio::studio_bar_card).has_value();
    }
    [[nodiscard]] bool listing() const {
        return !watching() && !explained_rect(*session, dotio::end_screen_card) &&
               explained_rect(*session, dotio::replays_card);
    }
    [[nodiscard]] std::ptrdiff_t list_parts() const {
        return std::ranges::count_if(session->explained().entries(),
                                     [](const auto &entry) { return entry.card == dotio::replays_card; });
    }

    Runtime &runtime;
    std::shared_ptr<kinetra_lab::GuideMemory> memory;
    std::unique_ptr<dotio::Session> session;
    SyntheticInput input;
    std::string kept;
};

constexpr std::ptrdiff_t list_parts_with_open = 6;

struct TemporaryReplay {
    TemporaryReplay() = default;
    ~TemporaryReplay() {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }
    TemporaryReplay(const TemporaryReplay &) = delete;
    TemporaryReplay &operator=(const TemporaryReplay &) = delete;
    void write(const std::string &bytes) const { std::ofstream(path, std::ios::binary) << bytes; }
    [[nodiscard]] std::string text() const { return kinetra_lab::utf8_text(path.u8string()); }

    std::filesystem::path path = kinetra_lab::testing::unique_temporary_path("dotio-replay", ".txt");
};
}

TEST_CASE("on a page, OPEN A FILE in Dotio's list asks for a replay and opens the one chosen (#475)") {
    Runtime runtime("Dotio replay chosen", 1280, 800);
    const auto page = std::make_shared<FakePage>();
    ReplaysRun run(runtime, page);
    run.open_list();
    REQUIRE(run.list_parts() == list_parts_with_open);
    const auto open = last_explained_rect(*run.session, dotio::replays_card);
    run.press(open);
    REQUIRE(page->wanted.size() == 1);
    CHECK(kinetra_lab::accepted_files(page->wanted.front()) == ".txt,text/plain");
    CHECK(page->wanted.front().limit == dotio::replay_file_limit);
    run.frame(run.input.next_frame());
    CHECK(run.listing());

    page->pick = {kinetra_lab::TakenIn::State::cancelled};
    run.frame(run.input.next_frame());
    CHECK(run.listing());

    page->pick = {};
    run.press(open);
    page->pick = kinetra_lab::taken_too_large("film.txt", dotio::replay_file_limit);
    run.frame(run.input.next_frame());
    CHECK(run.listing());

    page->pick = {};
    run.press(open);
    CHECK(page->wanted.size() == 3);
    page->pick = {kinetra_lab::TakenIn::State::chosen, "run.txt", run.kept};
    run.frame(run.input.next_frame());
    CHECK(run.watching());
}

TEST_CASE("a Dotio replay opened with OPEN A FILE plays the same run in every view, drawn in that view") {
    Runtime runtime("Dotio chosen replay in every view", 1280, 800);
    runtime.reader().read_back(true);
    std::vector<std::vector<std::uint8_t>> own, flat;
    for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(name);
        runtime.camera = {};
        runtime.camera.viewport = {1280, 800};
        const auto page = std::make_shared<FakePage>();
        ReplaysRun run(runtime, page);
        run.memory->view = view;
        run.open_list();
        run.press(last_explained_rect(*run.session, dotio::replays_card));
        REQUIRE(page->wanted.size() == 1);
        page->pick = {kinetra_lab::TakenIn::State::chosen, "run.txt", run.kept};
        run.frame(run.input.next_frame());
        REQUIRE(run.watching());
        for (int second = 0; second < 3; ++second) {
            for (int tick = 0; tick < 60; ++tick)
                run.frame(run.input.next_frame());
            CHECK(run.watching());
            own.push_back(runtime.reader().frame().rgba);
            run.memory->view = {};
            run.session->render(runtime);
            flat.push_back(runtime.reader().frame().rgba);
            run.memory->view = view;
        }
    }
    REQUIRE(own.size() == 9);
    for (std::size_t shot = 0; shot < 3; ++shot) {
        CAPTURE(shot);
        CHECK(own[shot] == flat[shot]);
        CHECK(flat[shot + 3] == flat[shot]);
        CHECK(flat[shot + 6] == flat[shot]);
        CHECK(own[shot + 3] != flat[shot]);
        CHECK(own[shot + 6] != flat[shot]);
        CHECK(own[shot + 6] != own[shot + 3]);
    }
    CHECK(flat[0] != flat[1]);
    CHECK(flat[1] != flat[2]);
}

TEST_CASE("a file chosen while a new Dotio run plays waits for the list, one chosen at its end opens at once "
          "(#475)") {
    Runtime runtime("Dotio replay held", 1280, 800);
    const TemporaryReplay file;
    ReplaysRun run(runtime);
    file.write(run.kept);
    run.frame(run.input.cancel_file().next_frame());
    CHECK(run.session->end_screen());
    CHECK_FALSE(run.listing());
    run.frame(run.input.fail_file("broken").next_frame());
    CHECK_FALSE(run.listing());
    run.frame(run.input.choose_file(file.text()).next_frame());
    CHECK(run.watching());
    run.frame(run.input.tap(Key::escape).next_frame());
    REQUIRE(run.listing());
    run.frame(run.input.fail_file("broken").next_frame());
    CHECK(run.listing());
    run.frame(run.input.tap(Key::escape).next_frame());
    REQUIRE(run.session->end_screen());

    run.frame(run.input.tap(Key::enter).next_frame());
    REQUIRE_FALSE(run.session->end_screen());
    run.frame(run.input.choose_file(file.text()).next_frame());
    run.frame(run.input.next_frame());
    CHECK_FALSE(run.watching());
    CHECK_FALSE(run.session->application().simulation().round_over());
    run.session->application().simulation().end_round(dotio::DeathCause::arrow, {-1, 0});
    REQUIRE(frames_until_end_screen(*run.session, run.input, runtime.camera, 600) < 600);
    for (int frame = 0; frame < 40; ++frame)
        run.frame(run.input.next_frame());
    CHECK_MESSAGE(run.session->end_screen(), "the end screen is not taken over by an older choice");
    CHECK_FALSE(run.watching());
    run.open_list();
    run.frame(run.input.next_frame());
    CHECK(run.watching());
}

TEST_CASE("a file chosen while a Dotio run played takes over neither WATCH nor a dropped replay (#475)") {
    Runtime runtime("Dotio replay kept waiting", 1280, 800);
    const TemporaryReplay replay, other;
    ReplaysRun run(runtime);
    replay.write(run.kept);
    other.write("a shopping list");
    run.frame(run.input.tap(Key::enter).next_frame());
    REQUIRE_FALSE(run.session->end_screen());
    run.frame(run.input.choose_file(other.text()).next_frame());
    run.session->application().simulation().end_round(dotio::DeathCause::arrow, {-1, 0});
    REQUIRE(frames_until_end_screen(*run.session, run.input, runtime.camera, 600) < 600);
    for (int frame = 0; frame < 40; ++frame)
        run.frame(run.input.next_frame());
    REQUIRE(run.session->end_screen());

    SUBCASE("WATCH shows the run that just ended") {
        run.press(explained_rect(*run.session, dotio::studio_card));
    }
    SUBCASE("a replay dropped on the end screen opens") {
        run.frame(run.input.drop(replay.text()).next_frame());
    }
    CHECK(run.watching());
    run.frame(run.input.next_frame());
    CHECK(run.watching());
    CHECK_FALSE(run.listing());
}

TEST_CASE("the refusal of a dropped file stays in REPLAYS while a chosen replay waits (#475)") {
    Runtime runtime("Dotio refusal kept", 1280, 800);
    const TemporaryReplay replay, other;
    ReplaysRun run(runtime);
    replay.write(run.kept);
    other.write("a shopping list");
    run.frame(run.input.tap(Key::enter).next_frame());
    REQUIRE_FALSE(run.session->end_screen());
    run.frame(run.input.choose_file(replay.text()).next_frame());
    run.session->application().simulation().end_round(dotio::DeathCause::arrow, {-1, 0});
    REQUIRE(frames_until_end_screen(*run.session, run.input, runtime.camera, 600) < 600);
    for (int frame = 0; frame < 40; ++frame)
        run.frame(run.input.next_frame());
    REQUIRE(run.session->end_screen());

    run.frame(run.input.drop(other.text()).next_frame());
    for (int frame = 0; frame < 5; ++frame) {
        CHECK(run.listing());
        CHECK_FALSE(run.watching());
        run.frame(run.input.next_frame());
    }
    run.frame(run.input.tap(Key::escape).next_frame());
    REQUIRE_FALSE(run.listing());
    for (int frame = 0; frame < 40; ++frame)
        run.frame(run.input.next_frame());
    CHECK_FALSE(run.watching());
    run.press(explained_rect(*run.session, dotio::replays_card));
    run.frame(run.input.next_frame());
    CHECK(run.watching());
}

TEST_CASE("a file chosen in the frame of a drop waits for REPLAYS, one chosen in the studio opens (#475)") {
    Runtime runtime("Dotio replay chosen and dropped", 1280, 800);
    const TemporaryReplay replay, other;
    ReplaysRun run(runtime);
    replay.write(run.kept);
    other.write("a shopping list");
    run.input.choose_file(other.text());
    run.frame(run.input.drop(replay.text()).next_frame());
    CHECK(run.watching());
    run.frame(run.input.next_frame());
    REQUIRE(run.watching());

    SUBCASE("back in REPLAYS the waiting file opens, once") {
        other.write(run.kept);
        run.input.choose_file(other.text());
        run.frame(run.input.drop(replay.text()).next_frame());
        run.frame(run.input.tap(Key::escape).next_frame());
        REQUIRE(run.listing());
        run.frame(run.input.next_frame());
        CHECK(run.watching());
        run.frame(run.input.tap(Key::escape).next_frame());
        run.frame(run.input.next_frame());
        CHECK(run.listing());
    }
    SUBCASE("an answer in the studio is taken at once") {
        run.frame(run.input.choose_file(other.text()).next_frame());
        CHECK(run.listing());
    }
}

TEST_CASE("a replay that starts with a byte-order mark opens and is kept without it (#475)") {
    Runtime runtime("Dotio replay with a mark", 1280, 800);
    const auto page = std::make_shared<FakePage>();
    const TemporaryReplay file;
    std::optional<ReplaysRun> run;
    const auto marked = [&] { return "\xEF\xBB\xBF" + run->kept; };
    SUBCASE("dropped") {
        run.emplace(runtime);
        file.write(marked());
        run->frame(run->input.drop(file.text()).next_frame());
    }
    SUBCASE("chosen in the dialog") {
        run.emplace(runtime);
        file.write(marked());
        run->frame(run->input.choose_file(file.text()).next_frame());
    }
    SUBCASE("chosen on a page") {
        run.emplace(runtime, page);
        run->open_list();
        run->press(last_explained_rect(*run->session, dotio::replays_card));
        page->pick = {kinetra_lab::TakenIn::State::chosen, "run.txt", marked()};
        run->frame(run->input.next_frame());
    }
    REQUIRE(run);
    CHECK(run->watching());
    int kept = 0;
    for (const auto &entry : run->memory->store->entries())
        if (entry.name.starts_with(dotio::replay_folder)) {
            CHECK(run->memory->store->read(entry.name) == run->kept);
            ++kept;
        }
    CHECK(kept >= 2);
}

TEST_CASE("a file dropped while a Dotio run plays opens nothing, then or later (#477)") {
    Runtime runtime("Dotio replay dropped in play", 1280, 800);
    const TemporaryReplay file;
    ReplaysRun run(runtime);
    file.write(run.kept);
    run.frame(run.input.tap(Key::enter).next_frame());
    REQUIRE_FALSE(run.session->end_screen());
    run.frame(run.input.drop(file.text()).next_frame());
    run.frame(run.input.next_frame());
    CHECK_FALSE(run.watching());
    CHECK_FALSE(run.listing());
    run.session->application().simulation().end_round(dotio::DeathCause::arrow, {-1, 0});
    REQUIRE(frames_until_end_screen(*run.session, run.input, runtime.camera, 600) < 600);
    for (int frame = 0; frame < 40; ++frame)
        run.frame(run.input.next_frame());
    run.open_list();
    run.frame(run.input.next_frame());
    CHECK(run.listing());
}

TEST_CASE("Dotio's REPLAYS keeps a long refusal inside the panel (#475)") {
    for (const kinetra::Vec2 size : {kinetra::Vec2{1280, 800}, kinetra::Vec2{390, 844}}) {
        CAPTURE(size.x);
        Runtime runtime("Dotio replays refusal", static_cast<int>(size.x), static_cast<int>(size.y));
        runtime.reader().read_back(true);
        const TemporaryReplay one_line;
        one_line.write(std::string(4000, 'x'));
        ReplaysRun run(runtime);
        run.open_list();
        struct Picture {
            kinetra::FramePixels pixels;
            kinetra::ui::Rect rows;
        };
        const auto refused = [&run, &runtime](const std::string &path) {
            run.frame(run.input.choose_file(path).next_frame());
            run.frame(run.input.next_frame());
            REQUIRE(run.listing());
            const auto rows = explained_rect(*run.session, dotio::replays_card, 1);
            REQUIRE(rows);
            return Picture{runtime.reader().frame(), *rows};
        };
        const auto brief = refused("none.txt");
        for (const auto &path : {std::string(251, 'W') + ".txt", one_line.text()}) {
            CAPTURE(path);
            const auto shown = refused(path);
            int changed = 0;
            for (int y = 0; y < static_cast<int>(brief.rows.top()) - 2; ++y)
                for (int x = 0; x < static_cast<int>(size.x); ++x)
                    changed += shown.pixels.pixel(x, y) != brief.pixels.pixel(x, y);
            CHECK_MESSAGE(changed == 0, "the refusal is drawn over the title or above the panel");
            CHECK_MESSAGE(shown.rows.size.y > 0, "the refusal leaves no room for the replays");
        }
    }
}

TEST_CASE("a file that is no replay is refused without holding Dotio up, however long its line (#475)") {
    Runtime runtime("Dotio replay refused", 1280, 800);
    const TemporaryReplay file;
    ReplaysRun run(runtime);
    file.write(std::string(std::size_t{1} << 19U, 'x'));
    const auto start = std::chrono::steady_clock::now();
    run.frame(run.input.choose_file(file.text()).next_frame());
    const std::chrono::duration<double> spent = std::chrono::steady_clock::now() - start;
    CHECK(run.listing());
    CHECK_MESSAGE(spent.count() < 1, "one frame took ", spent.count(), " seconds");
}

TEST_CASE("no note of Dotio's REPLAYS takes the room of the replays, however long or tall (#475)") {
    dotio::ReplayList long_note({}, true);
    std::string characters;
    while (characters.size() < 4000)
        characters += "\xe6\x9d\xb1";
    long_note.set_note({characters, true});
    CHECK(long_note.note().bad);
    CHECK(long_note.note().text.size() <= dotio::longest_list_note);
    CHECK(long_note.note().text.ends_with("..."));
    CHECK(kinetra_lab::valid_utf8(long_note.note().text));

    for (const kinetra::Vec2 size : {kinetra::Vec2{1280, 800}, kinetra::Vec2{390, 844},
                                     kinetra::Vec2{844, 390}, kinetra::Vec2{320, 480}}) {
        CAPTURE(size.x);
        Runtime runtime("Dotio replays notes", static_cast<int>(size.x), static_cast<int>(size.y));
        runtime.reader().read_back(true);
        struct Picture {
            kinetra::FramePixels pixels;
            kinetra::ui::Rect rows, button;
        };
        const auto picture = [&](const std::string &note) {
            dotio::ReplayList list({}, true);
            list.set_note({note, true});
            const auto input = SyntheticInput{}.next_frame();
            kinetra::ui::FrameState state;
            runtime.begin();
            const auto theme = dotio::theme();
            kinetra::ui::Frame frame(input, theme, kinetra::DebugMenu::scale(size), state, &runtime);
            list.frame(frame, {{0, 0}, size}, true);
            runtime.end();
            const auto &entries = frame.explained().entries();
            REQUIRE(entries.size() == 6);
            return Picture{runtime.reader().frame(), entries[1].rect, entries[2].rect};
        };
        const auto brief = picture("Could not read none.txt.");
        const std::string path = "Saved to /" + std::string(4000, 'W') + "/dotio-replay-42.txt.";
        const std::string tall = "Could not read " + std::string(70, '\n') + ".txt.";
        for (const auto &note : {path, tall, std::string(4000, 'W')}) {
            CAPTURE(note.substr(0, 20));
            const auto shown = picture(note);
            CHECK(shown.rows.size.y * 5 > (shown.button.top() - shown.rows.top()) * 2);
            int changed = 0;
            for (int y = 0; y < static_cast<int>(shown.rows.bottom()) - 3; ++y)
                for (int x = 0; x < static_cast<int>(size.x); ++x)
                    changed += shown.pixels.pixel(x, y) != brief.pixels.pixel(x, y);
            CHECK_MESSAGE(changed == 0, "the note is drawn over the replays or the title");
        }
    }
}

TEST_CASE("Dotio's REPLAYS keeps its hint and its notes inside the panel, on a phone too (#475)") {
    for (const kinetra::Vec2 size :
         {kinetra::Vec2{1280, 800}, kinetra::Vec2{980, 730}, kinetra::Vec2{430, 932}, kinetra::Vec2{390, 844},
          kinetra::Vec2{844, 390}}) {
        CAPTURE(size.x);
        Runtime runtime("Dotio replays hint", static_cast<int>(size.x), static_cast<int>(size.y));
        runtime.reader().read_back(true);
        const auto theme = dotio::theme();
        struct Picture {
            kinetra::FramePixels pixels;
            kinetra::ui::Rect panel, rows, button;
        };
        const auto picture = [&](bool can_open, bool dialog, const std::string &note) {
            dotio::ReplayList list({}, can_open, dialog);
            list.set_note({note, true});
            const auto input = SyntheticInput{}.next_frame();
            kinetra::ui::FrameState state;
            runtime.begin();
            kinetra::ui::Frame frame(input, theme, kinetra::DebugMenu::scale(size), state, &runtime);
            list.frame(frame, {{0, 0}, size}, true);
            runtime.end();
            const auto &entries = frame.explained().entries();
            REQUIRE(entries.size() == (can_open ? 6 : 5));
            return Picture{runtime.reader().frame(), entries[0].rect, entries[1].rect, entries[2].rect};
        };
        const auto lit = [](const Picture &shown, float left, float right, float top, float bottom) {
            const auto background = shown.pixels.pixel(static_cast<int>(shown.panel.left()) + 4,
                                                       static_cast<int>(shown.rows.bottom()) + 3);
            int count = 0;
            for (int y = static_cast<int>(top); y < static_cast<int>(bottom); ++y)
                for (int x = static_cast<int>(left); x < static_cast<int>(right); ++x)
                    count += shown.pixels.pixel(x, y) != background;
            return count;
        };
        const std::string path = "Saved to /home/someone/with-a-long-name/Downloads/dotio-replay-42.txt.";
        for (const auto &shown : {picture(false, false, ""), picture(true, false, ""),
                                  picture(true, true, ""), picture(true, true, path)}) {
            CHECK(shown.rows.size.y > 0);
            const float top = shown.rows.bottom() + 2, bottom = shown.button.top() - 2;
            CHECK_MESSAGE(lit(shown, shown.rows.left(), shown.rows.right(), top, bottom) > 50,
                          "the line is drawn between the rows and the buttons");
            CHECK_MESSAGE(lit(shown, shown.rows.right() + 1, shown.panel.right() - 3, top, bottom) == 0,
                          "the line runs past the rows");
        }
    }
}

TEST_CASE(
    "on a 360x640 phone the longest notes of Dotio's REPLAYS are drawn whole, inside the panel (#1296)") {
    const kinetra::Vec2 size{360, 640};
    Runtime runtime("Dotio replays whole notes", static_cast<int>(size.x), static_cast<int>(size.y));
    runtime.reader().read_back(true);
    const auto theme = dotio::theme();
    const float scale = kinetra::DebugMenu::scale(size);
    const auto small = kinetra::ui::TextRole::small;
    const std::string fixed = "OPEN A FILE opens your computer's file dialog; dropping a file still works.";
    const std::string refusal =
        std::string(kinetra_lab::longest_shown_name - 4, 'W') + ".txt is larger than 8 MB.";
    std::string saved = "Saved to ";
    while (saved.size() < dotio::longest_list_note - 20)
        saved += "/a-folder";
    saved += "/dotio.txt.";
    REQUIRE(saved.size() <= dotio::longest_list_note);
    for (const auto &text : {fixed, refusal, saved}) {
        CAPTURE(text);
        dotio::ReplayList list({}, true, true);
        if (text != fixed)
            list.set_note({text, false});
        const auto input = SyntheticInput{}.next_frame();
        kinetra::ui::FrameState state;
        runtime.begin();
        kinetra::ui::Frame frame(input, theme, scale, state, &runtime);
        list.frame(frame, {{0, 0}, size}, true);
        runtime.end();
        const auto pixels = runtime.reader().frame();
        const auto &entries = frame.explained().entries();
        REQUIRE(entries.size() == 6);
        const auto panel = entries[0].rect, rows = entries[1].rect, button = entries[2].rect;
        const auto background =
            pixels.pixel(static_cast<int>(panel.left()) + 4, static_cast<int>(rows.bottom()) + 3);
        const auto last_ink = [&](float top, float bottom) {
            int last = -1;
            for (int y = static_cast<int>(top); y < static_cast<int>(bottom); ++y)
                for (int x = static_cast<int>(panel.left()) + 4; x < static_cast<int>(panel.right()) - 3; ++x)
                    if (pixels.pixel(x, y) != background)
                        last = std::max(last, x);
            return static_cast<float>(last);
        };
        const auto lines = kinetra::ui::wrap_text(theme, small, text, rows.size.x / scale);
        REQUIRE(lines.size() > 1);
        const float gap = theme.metrics.gap * scale;
        const float line = kinetra::ui::text_height(theme, small) * scale + gap;
        float top = rows.bottom() + 2 * gap;
        for (const auto &each : lines) {
            CAPTURE(each);
            const float end = rows.left() + kinetra::ui::text_width(theme, small, each) * scale;
            CHECK(end <= rows.right());
            CHECK_MESSAGE(std::abs(last_ink(top, top + line - 1) - end) < 4,
                          "the line does not end where its text ends");
            top += line;
        }
        CHECK_MESSAGE(top <= button.top(), "the note runs into the buttons");
        CHECK_MESSAGE(button.bottom() <= panel.bottom(), "the note pushes the buttons out of the panel");
    }
}

#if defined(__linux__) && !defined(__EMSCRIPTEN__)
namespace {
class DialogDesktop {
  public:
    explicit DialogDesktop(const std::string &script)
        : folder_(kinetra_lab::testing::unique_temporary_path("dotio-dialog")) {
        std::filesystem::create_directory(folder_);
        const auto program = folder_ / "zenity";
        std::ofstream(program) << "#!/bin/sh\nhere='" << folder_.string() << "'\n" << script;
        std::filesystem::permissions(program, std::filesystem::perms::owner_all);
        set("PATH", folder_.string());
        set("XDG_CURRENT_DESKTOP", "");
        set("DISPLAY", ":0");
    }
    DialogDesktop(const DialogDesktop &) = delete;
    DialogDesktop &operator=(const DialogDesktop &) = delete;
    ~DialogDesktop() {
        for (const auto &[name, value] : before_)
            value ? ::setenv(name, value->c_str(), 1) : ::unsetenv(name);
        std::error_code ignored;
        std::filesystem::remove_all(folder_, ignored);
    }
    [[nodiscard]] const std::filesystem::path &folder() const { return folder_; }

  private:
    void set(const char *name, const std::string &value) {
        const char *old = std::getenv(name);
        before_.emplace_back(name, old ? std::optional<std::string>(old) : std::nullopt);
        ::setenv(name, value.c_str(), 1);
    }
    std::filesystem::path folder_;
    std::vector<std::pair<const char *, std::optional<std::string>>> before_;
};
}

TEST_CASE("on the desktop, OPEN A FILE in Dotio's list opens the system's dialog and its replay (#475)") {
    const DialogDesktop desktop("for word in \"$@\"; do echo \"$word\"; done > \"$here/asked\"\n"
                                "echo \"$here/run.txt\"\n");
    Runtime runtime("Dotio replay dialog", 1280, 800);
    REQUIRE(runtime.can_open_file());
    ReplaysRun run(runtime);
    std::ofstream(desktop.folder() / "run.txt", std::ios::binary) << run.kept;
    run.open_list();
    REQUIRE(run.list_parts() == list_parts_with_open);
    CHECK_FALSE(std::filesystem::exists(desktop.folder() / "asked"));
    run.press(last_explained_rect(*run.session, dotio::replays_card));
    for (int frame = 0; frame < 3000 && !run.watching(); ++frame) {
        REQUIRE(runtime.poll(false));
        run.frame(runtime.input());
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    CHECK(run.watching());
    std::ifstream in(desktop.folder() / "asked");
    const std::string asked{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    CHECK(asked.find("--title=Open a Dotio replay") != std::string::npos);
    CHECK(asked.find("Dotio replays") != std::string::npos);
}

TEST_CASE("OPEN A FILE opens one dialog at a time, and a cancel leaves Dotio's list as it was (#475)") {
    const DialogDesktop desktop("echo asked >> \"$here/asked\"\n"
                                "while [ ! -e \"$here/close\" ]; do /bin/sleep 0.01; done\n"
                                "exit 1\n");
    const auto asked = [&desktop] {
        std::ifstream in(desktop.folder() / "asked");
        return std::count(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>(), '\n');
    };
    Runtime runtime("Dotio replay dialog cancelled", 1280, 800);
    ReplaysRun run(runtime);
    const auto frames_until = [&](const auto &done, int most) {
        for (int frame = 0; frame < most && !done(); ++frame) {
            REQUIRE(runtime.poll(false));
            run.frame(runtime.input());
            std::this_thread::sleep_for(std::chrono::milliseconds{5});
        }
        return done();
    };
    const auto never = [] { return false; };
    run.open_list();
    const auto open = last_explained_rect(*run.session, dotio::replays_card);
    run.press(open);
    REQUIRE(frames_until([&] { return asked() == 1; }, 2000));
    run.press(open);
    frames_until(never, 40);
    CHECK_MESSAGE(asked() == 1, "a second press opens no second dialog");

    std::ofstream(desktop.folder() / "close") << "";
    REQUIRE(frames_until([&] { return runtime.input().file.has_value(); }, 2000));
    CHECK(runtime.input().file->outcome == kinetra::FileOutcome::cancelled);
    frames_until(never, 40);
    CHECK(run.listing());
    CHECK_MESSAGE(asked() == 1, "the refused press is not kept for later");

    run.press(open);
    CHECK(frames_until([&] { return asked() == 2; }, 2000));
    CHECK(run.listing());
}

TEST_CASE("a desktop without a file dialog has no OPEN A FILE, and a dropped replay opens (#475)") {
    const DialogDesktop desktop("");
    std::filesystem::remove(desktop.folder() / "zenity");
    Runtime runtime("Dotio replay without dialog", 1280, 800);
    REQUIRE_FALSE(runtime.can_open_file());
    ReplaysRun run(runtime);
    const auto file = desktop.folder() / "run.txt";
    std::ofstream(file, std::ios::binary) << run.kept;
    run.open_list();
    CHECK(run.list_parts() == list_parts_with_open - 1);
    run.frame(run.input.drop((desktop.folder() / "none.txt").string()).next_frame());
    CHECK(run.listing());
    run.frame(run.input.drop(file.string()).next_frame());
    CHECK(run.watching());
}
#endif

TEST_CASE("on a phone upright and on its side, Dotio's death overview draws the killcam, and a tap reaches "
          "WATCH, REPLAYS and LAUNCHER (#1168)") {
    for (const kinetra::Vec2 size : {kinetra::Vec2{390, 844}, kinetra::Vec2{844, 390},
                                     kinetra::Vec2{412, 915}, kinetra::Vec2{915, 412}}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        Runtime runtime("Dotio phone end card", static_cast<int>(size.x), static_cast<int>(size.y));
        runtime.reader().read_back(true);
        runtime.camera.pixels_per_unit = dotio::initial_zoom;
        auto memory = kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "dotio");
        auto session = dotio::create_session(42, dotio::default_difficulty, memory);
        session->application().simulation().get_player().health = 1;
        SyntheticInput input;
        int frames = 0;
        while (!session->end_screen() && frames < 60 * 300) {
            session->advance(end_frame, input.next_frame(), runtime.camera);
            ++frames;
        }
        REQUIRE(session->end_screen());
        REQUIRE(killcam_series(*session).view);
        idle(*session, input, runtime.camera, 40);
        session->render(runtime);
        CHECK_MESSAGE(killcam_chip_pixels(runtime) > 0, "the killcam's preview is drawn");
        const auto watch = explained_rect(*session, dotio::studio_card);
        const auto list = explained_rect(*session, dotio::replays_card);
        REQUIRE_MESSAGE(watch, "WATCH is drawn");
        REQUIRE_MESSAGE(list, "REPLAYS is drawn");

        session->advance(end_frame, input.touch_tap(1, watch->center()).next_frame(), runtime.camera);
        idle(*session, input, runtime.camera, 1);
        session->render(runtime);
        CHECK_MESSAGE(explained_rect(*session, dotio::studio_bar_card), "a tap on WATCH opens the run");
        session->advance(end_frame, input.tap(Key::escape).next_frame(), runtime.camera);
        idle(*session, input, runtime.camera, 1);
        session->render(runtime);
        REQUIRE(explained_rect(*session, dotio::end_screen_card));

        session->advance(end_frame, input.touch_tap(2, list->center()).next_frame(), runtime.camera);
        idle(*session, input, runtime.camera, 1);
        session->render(runtime);
        CHECK_MESSAGE(explained_rect(*session, dotio::replays_card), "a tap on REPLAYS opens the list");
        CHECK_FALSE(explained_rect(*session, dotio::end_screen_card));
        session->advance(end_frame, input.tap(Key::escape).next_frame(), runtime.camera);
        idle(*session, input, runtime.camera, 1);
        session->render(runtime);
        REQUIRE(explained_rect(*session, dotio::end_screen_card));

        const auto launcher = launcher_rect(runtime, *session, input);
        REQUIRE(launcher.size.x > 0);
        session->advance(end_frame, input.touch_tap(3, launcher.center()).next_frame(), runtime.camera);
        idle(*session, input, runtime.camera, 1);
        CHECK_MESSAGE(session->request() == kinetra::SessionRequest::menu, "a tap on LAUNCHER leaves");
        CHECK(session->application().simulation().round_over());
    }
}

namespace {
std::vector<dotio::ListedReplay> widest_replays() {
    std::vector<dotio::ListedReplay> replays;
    for (int row = 0; row < 14; ++row)
        replays.push_back({.entry = std::to_string(row),
                           .seed = 4294967295u - static_cast<std::uint32_t>(row),
                           .difficulty = dotio::Difficulty::legendary,
                           .kills = 1234,
                           .ticks = static_cast<std::uint64_t>(dotio::Application::real_time_ups) * 5999,
                           .date = "2026-12-21",
                           .best = row < 4});
    return replays;
}

struct ListPicture {
    kinetra::FramePixels pixels;
    kinetra::ui::Rect panel, rows;
};

ListPicture list_picture(Runtime &runtime, dotio::ReplayList &list) {
    const auto input = SyntheticInput{}.next_frame();
    const Vec2 viewport = runtime.camera.viewport;
    const auto theme = dotio::theme();
    kinetra::ui::FrameState state;
    runtime.begin();
    kinetra::ui::Frame frame(input, theme, kinetra::DebugMenu::scale(viewport), state, &runtime);
    list.frame(frame, {{0, 0}, viewport}, true);
    runtime.end();
    const auto &entries = frame.explained().entries();
    REQUIRE(entries.size() >= 2);
    return {runtime.reader().frame(), entries[0].rect, entries[1].rect};
}

int lit_pixels_right_of_panel(const ListPicture &picture) {
    const auto background = picture.pixels.pixel(0, 0);
    int count = 0;
    for (int y = 0; y < picture.pixels.height; ++y)
        for (int x = static_cast<int>(std::ceil(picture.panel.right())) + 1; x < picture.pixels.width; ++x)
            count += picture.pixels.pixel(x, y)[1] > background[1] + 8;
    return count;
}

int differing_pixels(const ListPicture &a, const ListPicture &b, bool inside_rows) {
    REQUIRE(a.pixels.width == b.pixels.width);
    REQUIRE(a.pixels.height == b.pixels.height);
    int count = 0;
    for (int y = 0; y < a.pixels.height; ++y)
        for (int x = 0; x < a.pixels.width; ++x)
            count += a.rows.contains({float(x) + 0.5f, float(y) + 0.5f}) == inside_rows &&
                     a.pixels.pixel(x, y) != b.pixels.pixel(x, y);
    return count;
}
}

TEST_CASE(
    "at every phone width from 360 to 430 each note Dotio's REPLAYS can get shows its last word, beside "
    "nothing and above the buttons (#1296)") {
    const std::string name = std::string(300, 'W') + ".txt";
    const kinetra_lab::HandoutPlace no_place{nullptr, {}, "the Downloads folder"};
    const auto unsaved =
        kinetra_lab::hand_out({"dotio-replay-4294967295.txt", "replay", "text/plain"}, no_place);
    REQUIRE(unsaved.refused);
    const std::vector<std::string> notes{kinetra_lab::taken_too_large(name, dotio::replay_file_limit).refusal,
                                         kinetra_lab::taken_unread(name).refusal,
                                         unsaved.note,
                                         dotio::open_replay("").refusal,
                                         dotio::open_replay("no replay at all\n").refusal,
                                         "This browser refused the download.",
                                         "Saved to /home/" + std::string(200, 'W') + "/dotio.txt."};
    for (int width = 360; width <= 430; width += 10) {
        CAPTURE(width);
        Runtime runtime("Dotio replays every note", width, 640);
        runtime.reader().read_back(true);
        for (const bool can_open : {false, true})
            for (const bool full : {false, true})
                for (const auto &note : notes) {
                    CAPTURE(can_open);
                    CAPTURE(full);
                    CAPTURE(note);
                    REQUIRE(note.size() > 2);
                    REQUIRE(note.size() <= dotio::longest_list_note);
                    const auto shown = [&](const std::string &text) {
                        dotio::ReplayList list(full ? widest_replays() : std::vector<dotio::ListedReplay>{},
                                               can_open);
                        list.set_note({text, true});
                        return list_picture(runtime, list);
                    };
                    auto other = note;
                    other[other.size() - 2] = '#';
                    const auto whole = shown(note);
                    CHECK_MESSAGE(differing_pixels(whole, shown(other), false) > 0,
                                  "the end of the note is not drawn");
                    const auto background = whole.pixels.pixel(static_cast<int>(whole.panel.left()) + 4,
                                                               static_cast<int>(whole.rows.bottom()) + 3);
                    int beside = 0;
                    for (int y = static_cast<int>(whole.rows.bottom()) + 2;
                         y < static_cast<int>(whole.panel.bottom()) - 4; ++y)
                        for (int x = static_cast<int>(whole.rows.right()) + 2;
                             x < static_cast<int>(whole.panel.right()) - 3; ++x)
                            beside += whole.pixels.pixel(x, y) != background;
                    CHECK_MESSAGE(beside == 0, "the note runs past the rows");
                }
    }
}

TEST_CASE(
    "on a desktop window a note of Dotio's REPLAYS that fits keeps one line and the room of the replays "
    "(#1296)") {
    for (const kinetra::Vec2 size : {kinetra::Vec2{1280, 720}, kinetra::Vec2{1920, 1080}}) {
        CAPTURE(size.x);
        Runtime runtime("Dotio replays desktop note", static_cast<int>(size.x), static_cast<int>(size.y));
        runtime.reader().read_back(true);
        const float scale = kinetra::DebugMenu::scale(size);
        const auto theme = dotio::theme();
        const float text_height = kinetra::ui::text_height(theme, kinetra::ui::TextRole::small) * scale;
        const float button_height =
            (kinetra::ui::text_height(theme, kinetra::ui::TextRole::body) + 2 * theme.metrics.padding) *
            scale;
        std::optional<float> room;
        for (const std::string note : {"", "Could not read none.txt.", "This browser refused the download.",
                                       "Saved to /home/me/Downloads/dotio.txt."}) {
            CAPTURE(note);
            dotio::ReplayList list(widest_replays(), true, true);
            list.set_note({note, false});
            const auto shown = list_picture(runtime, list);
            const float gap = theme.metrics.gap * scale;
            if (!room)
                room = shown.rows.size.y;
            CHECK(shown.rows.size.y == doctest::Approx(*room));
            const auto background = shown.pixels.pixel(static_cast<int>(shown.panel.left()) + 4,
                                                       static_cast<int>(shown.rows.bottom()) + 3);
            int first = -1, last = -1;
            const int from = static_cast<int>(shown.rows.bottom()) + 2;
            const int to = static_cast<int>(shown.rows.bottom() + gap + button_height);
            for (int y = from; y < to; ++y)
                for (int x = static_cast<int>(shown.rows.left()); x < static_cast<int>(shown.rows.right());
                     ++x)
                    if (shown.pixels.pixel(x, y) != background) {
                        first = first < 0 ? y : first;
                        last = y;
                    }
            REQUIRE(first >= 0);
            CHECK(static_cast<float>(last - first) <= text_height);
        }
    }
}

TEST_CASE("on a phone 360 to 430 wide every row of Dotio's REPLAYS stays inside the panel and shows its "
          "whole run (#1230)") {
    for (const Vec2 size : {Vec2{390, 844}, Vec2{360, 640}, Vec2{360, 800}, Vec2{430, 932}}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        Runtime runtime("Dotio replays phone", static_cast<int>(size.x), static_cast<int>(size.y));
        runtime.reader().read_back(true);
        for (const bool can_open : {false, true}) {
            CAPTURE(can_open);
            dotio::ReplayList none({}, can_open), full(widest_replays(), can_open);
            const auto empty = list_picture(runtime, none), shown = list_picture(runtime, full);
            CHECK(shown.panel.right() <= size.x);
            CHECK(shown.rows.right() <= shown.panel.right());
            CHECK_MESSAGE(lit_pixels_right_of_panel(empty) == 0, "the empty list's text runs past the panel");
            CHECK_MESSAGE(lit_pixels_right_of_panel(shown) == 0, "a row runs past the panel");
            CHECK_MESSAGE(differing_pixels(shown, empty, false) == 0, "a row runs past the list");
            CHECK(differing_pixels(shown, empty, true) > 0);

            const auto changed = [&](auto change) {
                auto replays = widest_replays();
                change(replays.front());
                dotio::ReplayList other(std::move(replays), can_open);
                return differing_pixels(shown, list_picture(runtime, other), true);
            };
            CHECK_MESSAGE(changed([](auto &run) { run.best = false; }) > 0, "BEST shows");
            CHECK_MESSAGE(changed([](auto &run) { run.difficulty = dotio::Difficulty::easy; }) > 0,
                          "the difficulty shows");
            CHECK_MESSAGE(changed([](auto &run) { run.ticks /= 2; }) > 0, "the length shows");
            CHECK_MESSAGE(changed([](auto &run) { run.kills = 1235; }) > 0, "the kills show");
            CHECK_MESSAGE(changed([](auto &run) { run.seed -= 5; }) > 0, "the seed's last digit shows");
            CHECK_MESSAGE(changed([](auto &run) { run.date = "2026-12-22"; }) > 0,
                          "the date's last digit shows");
        }
    }
}

TEST_CASE("on a phone a tap on either line of a Dotio replay selects it, and PLAY opens that one (#1230)") {
    const Vec2 size{390, 844};
    const auto theme = dotio::theme();
    const float scale = kinetra::DebugMenu::scale(size);
    kinetra::ui::FrameState state;
    dotio::ReplayList list(widest_replays(), true);
    const auto step = [&](const kinetra::Input &input, std::vector<kinetra::ui::Rect> &rects) {
        kinetra::ui::Frame frame(input, theme, scale, state);
        const auto choice = list.frame(frame, {{0, 0}, size}, false);
        rects.clear();
        for (const auto &entry : frame.explained().entries())
            rects.push_back(entry.rect);
        return choice;
    };
    SyntheticInput input;
    std::vector<kinetra::ui::Rect> rects;
    step(input.next_frame(), rects);
    REQUIRE(rects.size() == 6);
    const auto rows = rects[1], play = rects[3];
    const float row = (theme.metrics.row_height + theme.metrics.gap +
                       kinetra::ui::text_height(theme, kinetra::ui::TextRole::body)) *
                      scale;
    int finger = 0;
    for (const std::size_t item : {std::size_t{0}, std::size_t{3}, std::size_t{7}})
        for (const float line : {0.25f, 0.75f}) {
            CAPTURE(item);
            CAPTURE(line);
            const Vec2 at{rows.center().x, rows.top() + (static_cast<float>(item) + line) * row};
            CHECK(step(input.touch_tap(++finger, at).next_frame(), rects).action == dotio::ListAction::none);
            step(input.next_frame(), rects);
            const auto choice = step(input.touch_tap(++finger, play.center()).next_frame(), rects);
            CHECK(choice.action == dotio::ListAction::play);
            CHECK(choice.index == item);
            step(input.next_frame(), rects);
        }
}

TEST_CASE("on a desktop window Dotio's REPLAYS keeps one line per replay (#1230)") {
    for (const Vec2 size : {Vec2{1280, 800}, Vec2{1920, 1080}}) {
        CAPTURE(size.x);
        Runtime runtime("Dotio replays desktop", static_cast<int>(size.x), static_cast<int>(size.y));
        runtime.reader().read_back(true);
        dotio::ReplayList list(widest_replays(), true);
        const auto shown = list_picture(runtime, list);
        std::vector<std::string> items;
        for (const auto &replay : widest_replays())
            items.push_back(dotio::listed_text(replay));
        CHECK(items.front() == "BEST  LEGENDARY  99:59  1234 KILLS  SEED 4294967295  2026-12-21");
        const auto theme = dotio::theme();
        const auto none = SyntheticInput{}.next_frame();
        kinetra::ui::FrameState state;
        kinetra::ui::ListState selected;
        runtime.begin();
        kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(size), state, &runtime);
        kinetra::ui::panel(frame, shown.panel, "REPLAYS", dotio::replays_card);
        kinetra::ui::list(frame, shown.rows, items, selected, dotio::replays_card);
        runtime.end();
        const ListPicture plain{runtime.reader().frame(), shown.panel, shown.rows};
        CHECK(differing_pixels(shown, plain, true) == 0);
    }
}

namespace {
struct ReplaysHand {
    dotio::ReplayList &list;
    kinetra::ui::FrameState state{};
    SyntheticInput input{};
    std::vector<kinetra::ui::Rect> rects{};
    int finger{};

    dotio::ListChoice step(Vec2 size) {
        const auto theme = dotio::theme();
        const kinetra::Input now = input.next_frame();
        kinetra::ui::Frame frame(now, theme, kinetra::DebugMenu::scale(size), state);
        const auto choice = list.frame(frame, {{0, 0}, size}, false);
        rects.clear();
        for (const auto &entry : frame.explained().entries())
            rects.push_back(entry.rect);
        REQUIRE(rects.size() == 6);
        return choice;
    }
    dotio::ListChoice tap(Vec2 size, Vec2 at) {
        input.touch_tap(++finger, at);
        const auto choice = step(size);
        step(size);
        return choice;
    }
    void drag(Vec2 size, Vec2 from, Vec2 by) {
        input.touch_down(++finger, from);
        step(size);
        for (int part = 1; part <= 20; ++part) {
            input.touch_move(finger, from + by * (static_cast<float>(part) / 20));
            step(size);
        }
        input.touch_up(finger);
        step(size);
        step(size);
    }
    std::size_t played(Vec2 size) {
        const auto choice = tap(size, rects[3].center());
        CHECK(choice.action == dotio::ListAction::play);
        return choice.index;
    }
    Vec2 first_row() const { return {rects[1].center().x, rects[1].top() + 4}; }
};
}

TEST_CASE("on a phone the keys and a finger reach the last of Dotio's replays and stop there (#1230)") {
    const Vec2 size{360, 640};
    std::vector<dotio::ListedReplay> many;
    for (int copy = 0; copy < 3; ++copy)
        for (auto &replay : widest_replays())
            many.push_back(std::move(replay));
    const std::size_t last = many.size() - 1;
    SUBCASE("the keys") {
        dotio::ReplayList list(many, true);
        ReplaysHand hand{list};
        hand.step(size);
        hand.tap(size, hand.first_row());
        for (std::size_t press = 0; press < last + 3; ++press) {
            hand.input.tap(Key::down);
            hand.step(size);
        }
        CHECK(hand.played(size) == last);
        hand.tap(size, hand.first_row());
        const std::size_t top = hand.played(size);
        CHECK(top > 0);
        CHECK(top < last);
    }
    SUBCASE("a finger") {
        dotio::ReplayList list(many, true);
        ReplaysHand hand{list};
        hand.step(size);
        const auto rows = hand.rects[1];
        for (int drag = 0; drag < 12; ++drag)
            hand.drag(size, {rows.center().x, rows.bottom() - 8}, {0, 16 - rows.size.y});
        hand.tap(size, hand.first_row());
        CHECK(hand.played(size) > 0);
        std::size_t lowest = 0;
        for (float y = rows.top() + 4; y < rows.bottom(); y += 8) {
            hand.tap(size, {rows.center().x, y});
            lowest = std::max(lowest, hand.played(size));
        }
        CHECK(lowest == last);
        for (int drag = 0; drag < 12; ++drag)
            hand.drag(size, {rows.center().x, rows.top() + 8}, {0, rows.size.y - 16});
        hand.tap(size, hand.first_row());
        CHECK(hand.played(size) == 0);
    }
}

TEST_CASE("turning the phone keeps the chosen Dotio replay (#1230)") {
    const Vec2 upright{390, 844}, wide{1280, 800};
    dotio::ReplayList list(widest_replays(), true);
    ReplaysHand hand{list};
    hand.step(upright);
    hand.tap(upright, hand.first_row());
    for (int press = 0; press < 9; ++press) {
        hand.input.tap(Key::down);
        hand.step(upright);
    }
    hand.step(wide);
    CHECK(hand.played(wide) == 9);
    hand.step(upright);
    CHECK(hand.played(upright) == 9);
}

TEST_CASE("on a phone Dotio's empty REPLAYS plays and downloads nothing, and BACK leaves it (#1230)") {
    const Vec2 size{360, 640};
    dotio::ReplayList list({}, true);
    ReplaysHand hand{list};
    hand.step(size);
    CHECK(hand.tap(size, hand.first_row()).action == dotio::ListAction::none);
    CHECK(hand.tap(size, hand.rects[3].center()).action == dotio::ListAction::none);
    CHECK(hand.tap(size, hand.rects[4].center()).action == dotio::ListAction::none);
    CHECK(hand.tap(size, hand.rects[2].center()).action == dotio::ListAction::back);
}

TEST_CASE("at every width between a phone and a desktop Dotio's REPLAYS rows stay in the list, a long date "
          "too (#1230)") {
    for (const Vec2 size :
         {Vec2{320, 568}, Vec2{412, 915}, Vec2{600, 960}, Vec2{768, 1024}, Vec2{844, 390}, Vec2{640, 360}}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        Runtime runtime("Dotio replays widths", static_cast<int>(size.x), static_cast<int>(size.y));
        runtime.reader().read_back(true);
        dotio::ReplayList none({}, true), full(widest_replays(), true);
        auto dated = widest_replays();
        for (auto &replay : dated)
            replay.date = std::string(300, 'W');
        dotio::ReplayList long_dates(std::move(dated), true);
        const auto empty = list_picture(runtime, none), shown = list_picture(runtime, full),
                   cut = list_picture(runtime, long_dates);
        CHECK(differing_pixels(shown, empty, true) > 0);
        CHECK(differing_pixels(shown, empty, false) == 0);
        CHECK(differing_pixels(cut, empty, false) == 0);
    }
}

TEST_CASE("a Dotio replay's two lines hold what its one line holds, without a date too (#1230)") {
    const dotio::ListedReplay dated{.entry = "a",
                                    .seed = 7,
                                    .difficulty = dotio::Difficulty::easy,
                                    .kills = 1,
                                    .ticks =
                                        static_cast<std::uint64_t>(dotio::Application::real_time_ups) * 61,
                                    .date = "2026-12-21",
                                    .best = false};
    CHECK(dotio::listed_lines(dated) ==
          std::array<std::string, 2>{"EASY  1:01  1 KILL", "SEED 7  2026-12-21"});
    CHECK(dotio::listed_text(dated) == "EASY  1:01  1 KILL  SEED 7  2026-12-21");
    auto undated = dated;
    undated.date.clear();
    undated.best = true;
    undated.kills = 0;
    CHECK(dotio::listed_lines(undated) == std::array<std::string, 2>{"BEST  EASY  1:01  0 KILLS", "SEED 7"});
    CHECK(dotio::listed_text(undated) == "BEST  EASY  1:01  0 KILLS  SEED 7");
}

TEST_CASE(
    "on a phone a tap on ? turns Dotio's explain mode on, and it stays on after the finger lifts (#1167)") {
    Runtime runtime("Dotio phone", 412, 915);
    auto session =
        dotio::create_session(42, dotio::default_difficulty, std::make_shared<kinetra_lab::GuideMemory>());
    SyntheticInput input;
    const auto frame = [&] {
        REQUIRE(runtime.poll(false));
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    frame();
    input.touch_tap(1, kinetra_lab::Guide::help_rect().center());
    frame();
    CHECK(session->explaining());
    for (int i = 0; i < 10; ++i)
        frame();
    CHECK_MESSAGE(session->explaining(), "the drawn frame took the lifted finger as a second tap");
}

namespace {
std::optional<kinetra::ui::Rect> inspect_nearby_enemy(dotio::Session &session, Runtime &runtime,
                                                      SyntheticInput &input) {
    session.advance(0, input.next_frame(), runtime.camera);
    auto &application = session.application();
    auto &enemy = application.simulation().get_enemies()[0];
    enemy.reset();
    enemy.body.position = application.simulation().get_player().body.position + Vec2{80, 0};
    application.select_enemy(dotio::to_world(enemy.body.position));
    session.advance(0, input.next_frame(), runtime.camera);
    return shown_rect(session, "dotio.inspector.panel");
}

std::vector<std::uint8_t> card_rows(kinetra_lab::Session &session, Runtime &runtime, kinetra::ui::Rect card) {
    session.render(runtime);
    std::vector<std::uint8_t> pixels;
    const auto &frame = runtime.reader().frame();
    for (int y = int(card.top()) + 26; y < int(card.bottom()) - 2; ++y)
        for (int x = int(card.left()) + 2; x < int(card.right()) - 6; ++x)
            for (const auto channel : frame.pixel(x, y))
                pixels.push_back(channel);
    return pixels;
}

void finger_drag(kinetra_lab::Session &session, SyntheticInput &input, Camera2D &camera, Vec2 from,
                 float by) {
    session.advance(0, input.touch_down(1, from).next_frame(), camera);
    for (int step = 1; step <= 12; ++step)
        session.advance(0, input.touch_move(1, from + Vec2{0, by * float(step) / 12}).next_frame(), camera);
    session.advance(0, input.touch_up(1).next_frame(), camera);
}
}

TEST_CASE("on a phone on its side a finger drag scrolls the enemy inspector, one begun beside it does not "
          "(#1170)") {
    Runtime runtime("Dotio inspector on its side", 844, 390);
    runtime.reader().read_back(true);
    auto session = dotio::create_session(42, dotio::default_difficulty);
    SyntheticInput input;
    const auto card = inspect_nearby_enemy(*session, runtime, input);
    REQUIRE(card.has_value());
    const auto *enemy = session->application().selected_enemy();
    REQUIRE(enemy != nullptr);

    const auto first = card_rows(*session, runtime, *card);
    finger_drag(*session, input, runtime.camera, {card->left() - 40, card->bottom() - 6}, -120);
    CHECK_MESSAGE(card_rows(*session, runtime, *card) == first,
                  "a drag begun beside the card scrolls nothing");
    finger_drag(*session, input, runtime.camera, {card->center().x, card->bottom() - 6}, -120);
    CHECK_MESSAGE(card_rows(*session, runtime, *card) != first, "a drag begun on the card scrolls it");
    CHECK(session->application().selected_enemy() == enemy);
}

TEST_CASE(
    "on a phone on its side a finger drag scrolls the enemy inspector to the wheel's last line and back "
    "to its first (#1170)") {
    Runtime runtime("Dotio inspector reach", 844, 390);
    runtime.reader().read_back(true);
    auto session = dotio::create_session(42, dotio::default_difficulty);
    SyntheticInput input;
    const auto card = inspect_nearby_enemy(*session, runtime, input);
    REQUIRE(card.has_value());

    const auto rows = [&] { return card_rows(*session, runtime, *card); };
    const auto wheel = [&](float notches) {
        session->advance(0, input.move_to(card->center()).scroll(notches).next_frame(), runtime.camera);
    };
    const auto first = rows();
    wheel(-100);
    const auto last = rows();
    REQUIRE_MESSAGE(last != first, "the wheel scrolls the card");
    wheel(100);
    REQUIRE(rows() == first);
    session->advance(0, input.move_to({1, 1}).next_frame(), runtime.camera);

    for (int pass = 0; pass < 6; ++pass)
        finger_drag(*session, input, runtime.camera, {card->center().x, card->bottom() - 6}, -150);
    CHECK_MESSAGE(rows() == last, "a finger drag reaches the line the wheel ends at, the card's last");
    for (int pass = 0; pass < 6; ++pass)
        finger_drag(*session, input, runtime.camera, {card->center().x, card->top() + 30}, 150);
    CHECK_MESSAGE(rows() == first, "a finger drag down returns the card to its first line");
}

namespace {
constexpr std::array feedback_viewports{Vec2{1280, 800}, Vec2{390, 844}, Vec2{844, 390}};

using Pixels = std::vector<std::array<std::uint8_t, 3>>;

struct FeedbackScene {
    Runtime runtime;
    dotio::Application application{42};
    dotio::Feedback feedback{42};
    SceneView view{};

    FeedbackScene(Vec2 size, bool calm)
        : runtime("Dotio feedback", static_cast<int>(size.x), static_cast<int>(size.y)) {
        runtime.reader().read_back(true);
        runtime.camera.pixels_per_unit = dotio::initial_zoom;
        auto theme = dotio::theme();
        if (calm)
            theme.motion = ui::calm_motion;
        runtime.set_theme(theme);
        application.advance(0, {}, runtime.camera);
        application.time().set_paused(true);
    }
    dotio::Simulation &world() { return application.simulation(); }
    Vec2 player() { return world().get_player().body.position; }
    void advance(double seconds) {
        feedback.advance(seconds, world(), runtime.theme().motion);
        world().clear_moments();
    }
    void moment(dotio::MomentKind kind, Vec2 at) {
        world().add_moment({.kind = kind, .at = at, .color = dotio::state_color::pursue});
        advance(1.0 / 60);
    }
    Pixels pixels(bool with_feedback = true, const dotio::Ghost *ghost = nullptr) {
        dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{}, nullptr, {},
                      nullptr, {}, with_feedback ? &feedback : nullptr, view, ghost);
        const auto &frame = runtime.reader().frame();
        Pixels drawn;
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x) {
                const auto pixel = frame.pixel(x, y);
                drawn.push_back({pixel[0], pixel[1], pixel[2]});
            }
        return drawn;
    }
    int width() { return static_cast<int>(runtime.camera.viewport.x); }
    ui::Rect changed(const Pixels &before, const Pixels &after) {
        REQUIRE(before.size() == after.size());
        Vec2 low = runtime.camera.viewport, high{};
        for (std::size_t at = 0; at < before.size(); ++at) {
            if (before[at] == after[at])
                continue;
            const auto wide = static_cast<std::size_t>(width());
            const std::size_t column = at % wide, row = at / wide;
            const Vec2 place{static_cast<float>(column), static_cast<float>(row)};
            low = {std::min(low.x, place.x), std::min(low.y, place.y)};
            high = {std::max(high.x, place.x + 1), std::max(high.y, place.y + 1)};
        }
        return {low, high - low};
    }
};

bool overlap(const ui::Rect &a, const ui::Rect &b) {
    return a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom();
}

double red_share(const Pixels &pixels) {
    double red = 0, all = 1;
    for (const auto &pixel : pixels) {
        red += pixel[0];
        all += pixel[0] + pixel[1] + pixel[2];
    }
    return red / all;
}
}

TEST_CASE("a hit on Dotio's player shakes and reddens the view, in calm it draws a border and an outline "
          "over a still picture") {
    for (const Vec2 size : feedback_viewports)
        for (const bool calm : {false, true}) {
            CAPTURE(size.x);
            CAPTURE(calm);
            FeedbackScene scene(size, calm);
            const auto before = scene.pixels(false);
            CHECK_MESSAGE(scene.pixels() == before, "feedback without a moment draws something");
            scene.moment(dotio::MomentKind::player_hit, scene.player());
            const auto shown = scene.pixels();
            const auto wide = static_cast<std::size_t>(scene.width());
            const std::size_t edge = before.size() / 2 / wide * wide + 1;
            CHECK(shown[edge][0] > before[edge][0] + 40);
            if (calm) {
                const Vec2 center = scene.runtime.camera.world_to_screen(dotio::to_world(scene.player()));
                const float reach = 2 * dotio::world_length(scene.world().get_player().body.radius) *
                                    scene.runtime.camera.pixels_per_unit;
                int inside = 0, outside = 0;
                for (std::size_t at = 0; at < shown.size(); ++at) {
                    if (shown[at] == before[at])
                        continue;
                    const std::size_t column = at % wide, row = at / wide;
                    const Vec2 place{static_cast<float>(column), static_cast<float>(row)};
                    const float to_edge =
                        std::min({place.x, place.y, size.x - 1 - place.x, size.y - 1 - place.y});
                    if (length(place - center) <= reach)
                        ++inside;
                    else if (to_edge >= 2 * kinetra::highlight_width(scene.runtime.theme()))
                        ++outside;
                }
                CHECK(inside > 20);
                CHECK(outside == 0);
                scene.advance(1.0 / 60);
                CHECK_MESSAGE(scene.pixels() == shown, "the steady form moves");
            } else {
                CHECK(red_share(shown) > red_share(before) + 0.1);
                scene.advance(kinetra::feedback_playful.flash_seconds);
                CHECK_MESSAGE(scene.pixels() != before, "the world does not shake after the flash");
            }
            scene.advance(1);
            CHECK(scene.pixels() == before);
        }
}

TEST_CASE("a ring in Dotio is drawn at its enemy, and a touch swells the player except in calm") {
    for (const Vec2 size : feedback_viewports)
        for (const bool calm : {false, true}) {
            CAPTURE(size.x);
            CAPTURE(calm);
            FeedbackScene scene(size, calm);
            const auto before = scene.pixels();
            const Vec2 at = scene.player() + Vec2{0, 120};
            scene.moment(dotio::MomentKind::kill, at);
            const auto ring = scene.changed(before, scene.pixels());
            const Vec2 center = scene.runtime.camera.world_to_screen(dotio::to_world(at));
            CHECK(ring.size.x > 10);
            CHECK(ring.center().x == doctest::Approx(center.x).epsilon(0.02));
            CHECK(ring.center().y == doctest::Approx(center.y).epsilon(0.02));
            scene.advance(1);
            REQUIRE(scene.pixels() == before);

            const int body = pixels_of(scene.runtime, dotio::player_color);
            scene.moment(dotio::MomentKind::touch, at);
            scene.advance(0.05);
            CHECK(scene.pixels() != before);
            const int swollen = pixels_of(scene.runtime, dotio::player_color);
            if (calm)
                CHECK(swollen == body);
            else
                CHECK(swollen > body * 5 / 4);
            scene.advance(1);
            CHECK(scene.pixels() == before);
        }
}

TEST_CASE(
    "Dotio's gifts and what a pickup gave show on a desktop and on a phone, mana and health in their own "
    "shape (#478)") {
    for (const Vec2 size : {Vec2{1280, 720}, Vec2{390, 844}})
        for (const bool calm : {false, true}) {
            CAPTURE(size.x);
            CAPTURE(calm);
            FeedbackScene scene(size, calm);
            const auto before = scene.pixels();
            const Vec2 at = scene.player() - Vec2{0, 100};
            const Vec2 center = scene.runtime.camera.world_to_screen(dotio::to_world(at));
            const float reach =
                dotio::world_length(dotio::Pickups::radius) * scene.runtime.camera.pixels_per_unit;
            std::array<Pixels, 2> drawn;
            for (const auto kind : {dotio::GiftKind::mana, dotio::GiftKind::health}) {
                CAPTURE(static_cast<int>(kind));
                const auto &gift = dotio::traits_of(kind);
                scene.world().add_gift({.kind = kind, .position = at});
                const auto lying = scene.pixels();
                drawn[static_cast<std::size_t>(kind)] = lying;
                const auto place = scene.changed(before, lying);
                CHECK(length(place.center() - center) < 1.5f);
                CHECK(place.size.x == doctest::Approx(2 * reach).epsilon(0.12));
                CHECK(place.size.y == doctest::Approx(2 * reach).epsilon(0.12));
                CHECK(pixels_of(scene.runtime, gift.color) > 300);

                auto &player = scene.world().get_player();
                const Vec2 home = player.body.position;
                player.body.position = at;
                player.*gift.value -= gift.amount;
                scene.world().take_gifts();
                player.body.position = home;
                scene.advance(1.0 / 60);
                CHECK(scene.pixels() != before);
                scene.advance(kinetra::feedback_playful.pulse_seconds);
                const auto named = scene.pixels();
                const auto text = scene.changed(before, named);
                CHECK(pixels_of(scene.runtime, gift.color) > 50);
                CHECK(text.size.x > 60);
                CHECK(text.left() >= 4);
                CHECK(text.right() <= size.x - 4);
                CHECK(text.center().x == doctest::Approx(center.x).epsilon(0.02));
                CHECK(text.bottom() < center.y - reach);
                CHECK(text.top() > kinetra::SettingsOverlay::toolbar_height);
                scene.advance(dotio::gift_text_seconds);
                CHECK(scene.pixels() == before);
            }
            const auto wide = static_cast<std::size_t>(size.x);
            int apart = 0;
            for (std::size_t i = 0; i < before.size(); ++i) {
                const auto lit = [&](std::size_t kind) {
                    const auto &pixel = drawn[kind][i];
                    return std::max({pixel[0], pixel[1], pixel[2]}) > 200;
                };
                const std::size_t column = i % wide, row = i / wide;
                const Vec2 pixel{static_cast<float>(column), static_cast<float>(row)};
                apart += length(pixel - center) < reach / 2 && lit(0) != lit(1);
            }
            CHECK_MESSAGE(apart > 40, "mana and health have the same shape");
        }
}

TEST_CASE("the ring of a Dotio gift runs out clockwise from the top, over the floor, on a desktop and on a "
          "phone (#478)") {
    for (const Vec2 size : {Vec2{1280, 720}, Vec2{390, 844}})
        for (const auto kind : {dotio::GiftKind::mana, dotio::GiftKind::health}) {
            CAPTURE(size.x);
            CAPTURE(static_cast<int>(kind));
            FeedbackScene scene(size, false);
            const auto before = scene.pixels();
            const Vec2 at = scene.player() - Vec2{0, 100};
            const Vec2 center = scene.runtime.camera.world_to_screen(dotio::to_world(at));
            const float unit = scene.runtime.camera.pixels_per_unit;
            const float ring = dotio::world_length(dotio::Pickups::radius) * unit;
            const auto pixel = [&](const Pixels &drawn, float clockwise, float reach) {
                const float angle = clockwise * 2 * std::numbers::pi_v<float>;
                const Vec2 place = center + Vec2{std::sin(angle), -std::cos(angle)} * reach;
                return drawn[static_cast<std::size_t>(place.y) * static_cast<std::size_t>(size.x) +
                             static_cast<std::size_t>(place.x)];
            };
            for (const int left : {900, 540, 225, 0}) {
                CAPTURE(left);
                if (left > 0)
                    scene.world().add_gift({.kind = kind, .position = at, .lasts = 900, .ticks_left = left});
                else
                    scene.world().add_gift({.kind = kind, .position = at});
                const float share = left > 0 ? static_cast<float>(left) / 900 : 1;
                const auto drawn = scene.pixels();
                for (int step = 0; step < 24; ++step) {
                    const float turn = (static_cast<float>(step) + 0.5f) / 24;
                    CAPTURE(turn);
                    CHECK(pixel(drawn, turn, (0.68f + 0.86f) / 2 * unit) ==
                          pixel(before, turn, (0.68f + 0.86f) / 2 * unit));
                    if (std::abs(turn - share) < 0.03f)
                        continue;
                    CHECK((pixel(drawn, turn, ring) != pixel(before, turn, ring)) == (turn < share));
                }
                for (int tick = 0; tick < left; ++tick)
                    scene.world().take_gifts();
                if (left > 0)
                    CHECK(scene.pixels() == before);
            }
        }
}

TEST_CASE("a cracked Dotio crate shows its cracks and the mark of its gift, in every view and on a phone "
          "(#478)") {
    struct Shown {
        Vec2 size;
        SceneView view;
    };
    std::vector<Shown> all{{{390, 844}, {}}};
    for (const auto &[name, view] : kinetra_lab::testing::scene_views)
        all.push_back({{1280, 720}, view});
    for (const auto &[size, view] : all) {
        CAPTURE(size.x);
        CAPTURE(static_cast<int>(view.mode));
        FeedbackScene scene(size, false);
        scene.view = view;
        int far = 4;
        const auto shown = [&](std::optional<dotio::GiftKind> gift) {
            auto &world = scene.world();
            const auto cell = [&] {
                for (far += 4;; ++far) {
                    const dotio::math::GridEntry at{18, 18 + 32 * far};
                    if (world.grid().terrain_cell(42, at.row, at.column) == 0 &&
                        dotio::crate_gift(42, at) == gift)
                        return at;
                }
            }();
            world.get_player().body.position =
                dotio::Grid::center_of(cell) - world.world_offset() + Vec2{0, 90};
            scene.application.advance(0, {}, scene.runtime.camera);
            const auto &crates = world.get_objects();
            const auto found = std::ranges::find_if(crates, [&](const auto &crate) {
                return crate.row == cell.row && crate.column == cell.column;
            });
            REQUIRE(found != crates.end());
            scene.pixels();
            const auto &frame = scene.runtime.reader().frame();
            const Vec2 middle = scene.runtime.camera.viewport / 2;
            struct Counts {
                int mana, health, dark;
            } counts{};
            const Vec2 crate =
                view.mode == ViewMode::flat
                    ? scene.runtime.camera.world_to_screen(dotio::to_world(found->body.position))
                    : middle;
            const int reach = view.mode == ViewMode::flat ? 20 : 120;
            const int first_x = static_cast<int>(crate.x) - reach,
                      first_y = static_cast<int>(crate.y) - reach;
            for (int y = first_y; y < first_y + 2 * reach; ++y)
                for (int x = first_x; x < first_x + 2 * reach; ++x) {
                    const auto pixel = frame.pixel(x, y);
                    const auto like = [&](kinetra::Color color) {
                        return std::abs(int(pixel[0]) - int(color.r * 255)) < 30 &&
                               std::abs(int(pixel[1]) - int(color.g * 255)) < 30 &&
                               std::abs(int(pixel[2]) - int(color.b * 255)) < 30;
                    };
                    counts.mana += like(dotio::gift_color::mana);
                    counts.health += like(dotio::gift_color::health);
                    counts.dark += length(Vec2{static_cast<float>(x), static_cast<float>(y)} - crate) < 18 &&
                                   int(pixel[0]) + int(pixel[1]) + int(pixel[2]) < 60;
                }
            return counts;
        };
        const auto whole = shown(std::nullopt), mana = shown(dotio::GiftKind::mana),
                   health = shown(dotio::GiftKind::health);
        CHECK(whole.mana == 0);
        CHECK(whole.health == 0);
        CHECK(mana.mana > 15);
        CHECK(mana.health == 0);
        CHECK(health.health > 15);
        CHECK(health.mana == 0);
        if (view.mode == ViewMode::flat) {
            CHECK(whole.dark == 0);
            CHECK(mana.dark > 60);
            CHECK(health.dark > 60);
        }
    }
}

TEST_CASE("two kinds of Dotio gifts taken at once are both named, one above the other, on a desktop and on a "
          "phone (#478)") {
    for (const Vec2 size : {Vec2{1280, 720}, Vec2{390, 844}})
        for (const bool calm : {false, true}) {
            CAPTURE(size.x);
            CAPTURE(calm);
            FeedbackScene scene(size, calm);
            auto &player = scene.world().get_player();
            player.mana = player.health = 10;
            for (const auto kind : {dotio::GiftKind::health, dotio::GiftKind::mana, dotio::GiftKind::mana})
                scene.world().add_gift({.kind = kind, .position = player.body.position});
            scene.world().take_gifts();
            scene.advance(1.0 / 60);
            const auto extent = [&](kinetra::Color color) {
                scene.pixels();
                const auto &frame = scene.runtime.reader().frame();
                const auto limit = static_cast<int>(size.y) / 2 - 10;
                Vec2 low = size, high{};
                int lit = 0;
                for (int y = 60; y < limit; ++y)
                    for (int x = static_cast<int>(size.x) / 2 - 150; x < static_cast<int>(size.x) / 2 + 150;
                         ++x) {
                        const auto pixel = frame.pixel(x, y);
                        if (std::abs(int(pixel[0]) - int(color.r * 255)) > 3 ||
                            std::abs(int(pixel[1]) - int(color.g * 255)) > 3 ||
                            std::abs(int(pixel[2]) - int(color.b * 255)) > 3)
                            continue;
                        ++lit;
                        low = {std::min(low.x, static_cast<float>(x)),
                               std::min(low.y, static_cast<float>(y))};
                        high = {std::max(high.x, static_cast<float>(x)),
                                std::max(high.y, static_cast<float>(y))};
                    }
                CHECK(lit > 30);
                return ui::Rect{low, high - low};
            };
            scene.advance(kinetra::feedback_playful.pulse_seconds);
            const auto mana = extent(dotio::gift_color::mana), health = extent(dotio::gift_color::health);
            CHECK(health.bottom() < mana.top());
            CHECK(health.size.x > 60);
            CHECK(mana.size.x > 60);
            CHECK(std::abs(health.center().x - mana.center().x) < 4);
            CHECK(health.left() >= 4);
            CHECK(health.right() <= size.x - 4);
        }
}

TEST_CASE(
    "a Dotio elite is larger, with a gold ring and a dot per hit, spent ones smaller, in every view and "
    "on a phone (#479)") {
    struct Shown {
        Vec2 size;
        SceneView view;
    };
    std::vector<Shown> all{{{390, 844}, {}}};
    for (const auto &[name, view] : kinetra_lab::testing::scene_views)
        all.push_back({{1280, 720}, view});
    for (const auto &[size, view] : all) {
        CAPTURE(size.x);
        CAPTURE(static_cast<int>(view.mode));
        FeedbackScene scene(size, false);
        scene.view = view;
        const auto before = scene.pixels();
        const Vec2 at = scene.player() + Vec2{0, 110};
        auto &enemy = dotio::testing::wake(scene.world(), 0, at);
        const auto show = [&](bool elite, int spent) {
            scene.world().settings().enemy_hits = 4;
            enemy.set_elite(elite);
            enemy.reset();
            enemy.frozen = false;
            enter(enemy, AiState::attack);
            enemy.hits_remaining = enemy.full_hits() - spent;
            auto drawn = scene.pixels();
            const auto wide = static_cast<std::size_t>(size.x), high = static_cast<std::size_t>(size.y);
            for (std::size_t i = 0; i < drawn.size(); ++i)
                if (i / wide < high / 2 || i % wide < wide / 2 - 120 || i % wide > wide / 2 + 120)
                    drawn[i] = before[i];
            return scene.changed(before, drawn);
        };
        const auto gold = [&] { return pixels_of(scene.runtime, dotio::elite_color::left); };
        const auto ordinary = show(false, 0);
        CHECK(gold() == 0);
        const auto fresh = show(true, 0);
        const int all_left = gold();
        CHECK(fresh.size.x > 1.9f * ordinary.size.x);
        CHECK(fresh.size.y > 1.5f * ordinary.size.y);
        scene.world().add_gift(
            {.kind = dotio::GiftKind::mana, .position = scene.player() - Vec2{0, 110}, .large = true});
        scene.pixels();
        CHECK_MESSAGE(gold() == all_left, "a gift's see-through disc takes the elite's marks away");
        CHECK(pixels_of(scene.runtime, dotio::gift_color::mana) > 200);
        const auto hit = show(true, 6);
        const int half_left = gold();
        const auto last = show(true, 11);
        const int one_left = gold();
        CHECK(half_left < all_left * 0.8);
        CHECK(one_left < half_left * 0.8);
        CHECK(one_left > 100);
        CHECK(last.size.x <= hit.size.x);
        if (view.mode != ViewMode::flat)
            continue;
        const float unit = scene.runtime.camera.pixels_per_unit;
        const Vec2 center = scene.runtime.camera.world_to_screen(dotio::to_world(at));
        scene.pixels();
        const auto &frame = scene.runtime.reader().frame();
        for (int hits = 0; hits < 12; ++hits) {
            const float turn = static_cast<float>(hits) / 12 * 2 * std::numbers::pi_v<float>;
            const auto lit = [&](float out) {
                const Vec2 place = center + Vec2{std::sin(turn), -std::cos(turn)} * (1.76f + out) * unit;
                const auto pixel = frame.pixel(static_cast<int>(place.x), static_cast<int>(place.y));
                return int(pixel[0]) + int(pixel[1]) + int(pixel[2]);
            };
            CAPTURE(hits);
            CHECK(lit(0) > 150);
            CHECK((lit(0.17f) > 300) == (hits == 0));
        }
    }
}

TEST_CASE("a large Dotio gift is drawn 1.4 times as large, with its ring and mark (#479)") {
    for (const Vec2 size : {Vec2{1280, 720}, Vec2{390, 844}})
        for (const auto kind : dotio::gift_kinds) {
            CAPTURE(size.x);
            CAPTURE(static_cast<int>(kind));
            FeedbackScene scene(size, false);
            const auto before = scene.pixels();
            const auto lit = [&](bool large) {
                scene.world().add_gift({.kind = kind,
                                        .position = scene.player() - Vec2{0, 100},
                                        .lasts = 900,
                                        .ticks_left = 900,
                                        .large = large});
                const auto place = scene.changed(before, scene.pixels());
                const int pixels = pixels_of(scene.runtime, dotio::traits_of(kind).color);
                for (int tick = 0; tick < 900; ++tick)
                    scene.world().take_gifts();
                return std::pair{place.size.x, pixels};
            };
            const auto small = lit(false), large = lit(true);
            CHECK(large.first == doctest::Approx(1.4 * double(small.first)).epsilon(0.06));
            CHECK(large.second > 1.7 * small.second);
            CHECK(scene.pixels() == before);
        }
}

TEST_CASE("a Dotio gift and the text of its pickup show in every view (#478)") {
    for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(name);
        FeedbackScene scene({1280, 720}, false);
        scene.view = view;
        const auto before = scene.pixels();
        const Vec2 at = scene.player() + Vec2{100, 0};
        scene.world().add_gift({.kind = dotio::GiftKind::mana, .position = at});
        const auto lying = scene.changed(before, scene.pixels());
        CHECK(lying.size.x > 25);
        CHECK(lying.size.x < 90);
        scene.world().get_player().body.position += Vec2{60, 0};
        scene.world().get_player().mana -= dotio::traits_of(dotio::GiftKind::mana).amount;
        scene.world().take_gifts();
        scene.world().get_player().body.position -= Vec2{60, 0};
        scene.advance(1.0 / 60);
        scene.advance(kinetra::feedback_playful.pulse_seconds);
        const auto text = scene.changed(before, scene.pixels());
        CHECK(text.size.x > 60);
        CHECK(text.center().x == doctest::Approx(lying.center().x).epsilon(0.02));
        CHECK(text.bottom() < lying.center().y);
    }
}

namespace {
int brightness(const Pixels &pixels, Vec2 at, Vec2 size) {
    const auto &pixel = pixels[static_cast<std::size_t>(at.y) * static_cast<std::size_t>(size.x) +
                               static_cast<std::size_t>(at.x)];
    return pixel[0] + pixel[1] + pixel[2];
}

struct CageScene : FeedbackScene {
    CageScene(Vec2 size, SceneView shown) : FeedbackScene(size, false) {
        view = shown;
        world().get_player().body.position = world().cages().all()[0].position;
        world().stream_around_player();
        world().get_player().body.position += Vec2{-90, 0};
        for (auto &enemy : world().get_enemies())
            enemy.is_active = false;
        application.advance(0, {}, runtime.camera);
        world().clear_moments();
    }
    dotio::Cage cage() {
        return std::ranges::min(world().cages().all(), {}, [this](const dotio::Cage &each) {
            return kinetra::length(each.position - player());
        });
    }
    Vec2 in_corridor() { return player() + Vec2{-100, 0}; }
};

struct CageView {
    Vec2 size;
    SceneView view;
};
std::vector<CageView> cage_views() {
    std::vector<CageView> all{{{390, 844}, {}}};
    for (const auto &[name, view] : kinetra_lab::testing::scene_views)
        all.push_back({{1280, 720}, view});
    return all;
}
}

TEST_CASE("a Dotio cage shows the creature behind its bars, an opened one is empty, in every view and on a "
          "phone (#480)") {
    for (const auto &[size, view] : cage_views()) {
        CAPTURE(size.x);
        CAPTURE(static_cast<int>(view.mode));
        CageScene scene(size, view);
        scene.pixels();
        const int bars = pixels_of(scene.runtime, dotio::ally_color::cage);
        const int held = pixels_of(scene.runtime, dotio::ally_color::held);
        CHECK(bars > 500);
        CHECK(held > 150);
        auto &enemy = dotio::testing::wake(scene.world(), 0, scene.cage().position - Vec2{0, 30});
        enter(enemy, AiState::attack);
        scene.pixels();
        CHECK_MESSAGE(pixels_of(scene.runtime, dotio::state_color::attack) > 150,
                      "a body behind the cage does not show");
        enemy.is_active = false;
        scene.world().free_ally(scene.cage());
        scene.world().ally().leave();
        scene.world().clear_moments();
        REQUIRE(scene.cage().opened);
        scene.pixels();
        const int left = pixels_of(scene.runtime, dotio::ally_color::cage);
        CHECK(pixels_of(scene.runtime, dotio::ally_color::held) == 0);
        CHECK(left > 100);
        CHECK(left < 0.7 * bars);
    }
}

TEST_CASE("a Dotio ally is drawn with its direction and a ring that shrinks with its health, and shrinks as "
          "it falls (#480)") {
    for (const auto &[size, view] : cage_views()) {
        CAPTURE(size.x);
        CAPTURE(static_cast<int>(view.mode));
        CageScene scene(size, view);
        auto &ally = scene.world().ally();
        const auto lit = [&] {
            scene.pixels();
            return pixels_of(scene.runtime, dotio::ally_color::ally);
        };
        const auto empty = scene.pixels();
        REQUIRE(lit() == 0);
        ally.free(scene.in_corridor());
        auto drawn = scene.pixels();
        const auto wide = static_cast<std::size_t>(size.x);
        for (std::size_t i = 0; i < drawn.size(); ++i)
            if (i % wide > wide / 2)
                drawn[i] = empty[i];
        const auto place = scene.changed(empty, drawn);
        const float ring = 2 * dotio::world_length(24) * scene.runtime.camera.pixels_per_unit;
        CHECK(place.size.x > 0.85f * ring);
        CHECK(place.size.x < 1.4f * ring);
        std::vector<int> shown{lit()};
        for (int hit = 1; hit < dotio::Ally::full_hits; ++hit) {
            ally.hit();
            shown.push_back(lit());
            CHECK(shown[shown.size() - 1] < shown[shown.size() - 2]);
        }
        CHECK(shown.back() < 0.85 * shown.front());
        CHECK(shown.back() > 300);
        scene.world().add_gift(
            {.kind = dotio::GiftKind::mana, .position = scene.in_corridor() + Vec2{0, 45}});
        CHECK_MESSAGE(lit() > 0.6 * shown.back(), "a gift's see-through disc takes the ally away");
        ally.hit();
        const int falling = lit();
        for (int tick = 0; tick < 20; ++tick)
            ally.update(1);
        REQUIRE(ally.is_active);
        CHECK(lit() < 0.5 * falling);
    }
}

TEST_CASE("the mark on a Dotio ally points where it goes or shoots (#480)") {
    CageScene scene({1280, 720}, {});
    auto &ally = scene.world().ally();
    ally.free(scene.in_corridor());
    const Vec2 center = scene.runtime.camera.world_to_screen(dotio::to_world(scene.in_corridor()));
    const auto dark = [&](Vec2 off) {
        const auto drawn = scene.pixels();
        const Vec2 at = center + off;
        return brightness(drawn, {std::round(at.x), std::round(at.y)}, {1280, 720}) < 150;
    };
    CHECK(dark(Vec2{6, 0}));
    CHECK_FALSE(dark(Vec2{-8, 0}));
    auto &enemy = dotio::testing::wake(scene.world(), 0, scene.in_corridor() + Vec2{0, 200});
    enter(enemy, AiState::attack);
    enemy.hits_remaining = 9;
    for (int tick = 0; tick < 2 * dotio::Ally::ticks_per_shot && ally.facing().y < 0.99f; ++tick)
        ally.tick();
    REQUIRE(ally.facing().y > 0.99f);
    CHECK(dark(Vec2{0, 6}));
    CHECK_FALSE(dark(Vec2{0, -8}));
}

TEST_CASE("the bolts of a Dotio ally are light green, the player's are not (#480)") {
    for (const auto &[size, view] : cage_views()) {
        CageScene scene(size, view);
        scene.world().add_bolt(scene.in_corridor(), {1, 0});
        scene.pixels();
        CHECK(pixels_of(scene.runtime, dotio::ally_color::ally) == 0);
        scene.world().add_ally_bolt(scene.in_corridor() + Vec2{0, 40}, {1, 0});
        scene.pixels();
        CHECK(pixels_of(scene.runtime, dotio::ally_color::ally) > 15);
    }
}

TEST_CASE("the debug layers of a Dotio ally show how it moves and the outline of its bolt (#480)") {
    for (const auto &[size, view] : cage_views()) {
        CAPTURE(size.x);
        CAPTURE(static_cast<int>(view.mode));
        CageScene scene(size, view);
        scene.application.debug = true;
        const auto shown = [&](kinetra::Color color, auto &&change) {
            scene.pixels();
            const int before = pixels_of(scene.runtime, color);
            change();
            scene.pixels();
            return pixels_of(scene.runtime, color) - before;
        };
        auto &ally = scene.world().ally();
        ally.free(scene.in_corridor());
        scene.application.layers.select(dotio::Layer::velocity);
        CHECK(shown(dotio::layer_color::vectors, [&] { ally.body.velocity = {-3, 0}; }) > 20);
        scene.application.layers.deselect(dotio::Layer::velocity);
        ally.leave();
        scene.application.layers.select(dotio::Layer::collision_shapes);
        CHECK(shown({1, 1, 0},
                    [&] { scene.world().add_ally_bolt(scene.in_corridor() + Vec2{0, 40}, {1, 0}); }) > 10);
    }
}

TEST_CASE("a closed Dotio cage says above it that there is one ally at a time, inside the window, in every "
          "view (#480)") {
    for (const auto &[size, view] : cage_views()) {
        CAPTURE(size.x);
        CAPTURE(static_cast<int>(view.mode));
        CageScene scene(size, view);
        const auto empty = scene.pixels();
        scene.world().get_player().body.position = scene.cage().position;
        scene.world().ally().free(scene.cage().position);
        scene.world().ally().tick();
        REQUIRE(scene.world().moments().size() == 1);
        scene.advance(1.0 / 60);
        scene.advance(kinetra::feedback_playful.pulse_seconds);
        scene.world().ally().leave();
        scene.world().get_player().body.position += Vec2{-90, 0};
        const auto text = scene.changed(empty, scene.pixels());
        const auto cage = dotio::to_world(scene.cage().position);
        const auto on_screen =
            kinetra::SceneCamera{scene.runtime.camera, view}.screen(kinetra::at_height(cage, 0));
        REQUIRE(on_screen);
        CHECK(text.size.x > 120);
        CHECK(text.left() >= 2);
        CHECK(text.right() <= size.x - 2);
        CHECK(text.bottom() < on_screen->y - 20);
    }
}

namespace {
struct HunterScene : FeedbackScene {
    HunterScene(Vec2 size, SceneView shown = {}) : FeedbackScene(size, false) {
        view = shown;
        clear();
    }
    void clear() {
        for (auto &enemy : world().get_enemies())
            enemy.is_active = enemy.hunter();
        world().clear_moments();
    }
    void call() {
        world().reset();
        dotio::testing::call_hunter(world(), runtime.camera.viewport / 2);
        clear();
        application.advance(0, {}, runtime.camera);
    }
    dotio::Enemy &send(Vec2 at) {
        auto &hunter = dotio::testing::send_hunter(world(), at, runtime.camera.viewport / 2);
        clear();
        return hunter;
    }
    Vec2 from() { return dotio::to_world(world().place_of(world().hunts().call()->from)); }
    std::optional<dotio::HunterWarning> warning(const dotio::Feedback *shown = nullptr) {
        const auto width = [this](std::string_view text) { return kinetra::drawn_text_width(runtime, text); };
        return dotio::hunter_warning(application, runtime.theme(), runtime.camera, width, false, nullptr, {},
                                     view, shown);
    }
};

const std::array hunter_sizes{Vec2{1280, 720}, Vec2{390, 844}};
}

TEST_CASE(
    "the arrow of an announced hunter lies at the edge of the screen and points to where it comes from, "
    "on every side and in every view (#479)") {
    for (const Vec2 size : hunter_sizes)
        for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
            CAPTURE(size.x);
            CAPTURE(name);
            HunterScene scene(size, view);
            CHECK_FALSE(scene.warning());
            const auto before = scene.pixels();
            std::array<bool, 4> sides{};
            for (int turn = 0; turn < 60 && std::ranges::count(sides, true) < 4; ++turn) {
                scene.call();
                const auto warning = scene.warning();
                REQUIRE(warning);
                const Vec2 place = warning->mark.place;
                const kinetra::SceneCamera eye{scene.runtime.camera, view};
                const auto target = kinetra::at_height(scene.from(), 0);
                const auto pixel = eye.screen(target);
                const Vec2 way =
                    kinetra::normalized(pixel ? *pixel - size / 2 : eye.screen_direction(target));
                CHECK(kinetra::dot(warning->mark.direction, way) > 0.999f);
                const Vec2 off = place - size / 2;
                CHECK(kinetra::dot(kinetra::normalized(off), way) > 0.999f);
                const Vec2 gap{size.x / 2 - std::abs(off.x), size.y / 2 - std::abs(off.y)};
                CHECK(std::min(gap.x, gap.y) > 24);
                CHECK(std::min(gap.x, gap.y) < 45);
                sides[0] |= gap.x < gap.y && off.x > 0;
                sides[1] |= gap.x < gap.y && off.x < 0;
                sides[2] |= gap.y < gap.x && off.y > 0;
                sides[3] |= gap.y < gap.x && off.y < 0;
                const auto corners = warning->corners();
                CHECK(kinetra::dot(corners[0] - place, way) == doctest::Approx(warning->mark_size));
                if (turn > 0)
                    continue;
                scene.pixels();
                CHECK(pixels_of(scene.runtime, dotio::state_color::hunt) > 100);
                CHECK(scene.pixels() != before);
            }
            CHECK(std::ranges::count(sides, true) == 4);
        }
}

TEST_CASE(
    "the text of an announced hunter counts down, clear of the edges and of the player, and goes when it "
    "comes (#479)") {
    for (const Vec2 size : hunter_sizes)
        for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
            CAPTURE(size.x);
            CAPTURE(name);
            HunterScene scene(size, view);
            scene.call();
            const auto warning = scene.warning();
            REQUIRE(warning);
            REQUIRE(warning->lines);
            const auto &[title, time] = *warning->lines;
            CHECK(title.text == "A HUNTER IS COMING");
            CHECK(time.text == "12 S");
            CHECK(title.area.size.y > 13);
            CHECK(title.area.left() >= 4);
            CHECK(title.area.right() <= size.x - 4);
            CHECK(title.area.top() > kinetra::SettingsOverlay::toolbar_height);
            CHECK(time.area.top() > title.area.bottom());
            CHECK(time.area.center().x == doctest::Approx(size.x / 2));
            const Vec2 player = scene.runtime.camera.world_to_screen(dotio::to_world(scene.player()));
            CHECK(time.area.bottom() < player.y - 20);
            scene.pixels();
            CHECK(pixels_of(scene.runtime, dotio::hunter_text_color) > 200);
            scene.world().stream_enemies(scene.player(), size / 2, size * 4.5f, size * 6.25f, 1.2f);
            scene.clear();
            CHECK(scene.warning()->lines->back().text == "11 S");
            scene.send(scene.player() + Vec2{2000, 0});
            CHECK_FALSE(scene.warning());
            scene.pixels();
            CHECK(pixels_of(scene.runtime, dotio::hunter_text_color) == 0);
        }
}

TEST_CASE(
    "a moment text such as ALLY DOWN, and ROUND OVER, take the place of the hunter's text, not of its arrow "
    "(#479)") {
    for (const Vec2 size : hunter_sizes) {
        CAPTURE(size.x);
        HunterScene scene(size);
        scene.call();
        CHECK(scene.warning(&scene.feedback)->lines);
        scene.moment(dotio::MomentKind::ally_fallen, scene.player());
        REQUIRE(scene.feedback.pop().started());
        REQUIRE(scene.warning(&scene.feedback));
        CHECK_FALSE(scene.warning(&scene.feedback)->lines);
        scene.pixels();
        CHECK(pixels_of(scene.runtime, dotio::hunter_text_color) == 0);
        scene.advance(dotio::wave_text_seconds);
        CHECK(scene.warning(&scene.feedback)->lines);
        scene.world().set_after_death(dotio::AfterDeath::wait);
        scene.world().end_round(dotio::DeathCause::arrow, {1, 0});
        CHECK_FALSE(scene.warning());
    }
}

TEST_CASE("a Dotio hunter has a glow, a ring that shrinks with its hits and a mark that points its way, in "
          "every view and on a phone (#479)") {
    for (const auto &[size, view] : cage_views()) {
        CAPTURE(size.x);
        CAPTURE(static_cast<int>(view.mode));
        HunterScene scene(size, view);
        const Vec2 at = scene.player() - Vec2{0, 110};
        auto &hunter = scene.send(at);
        hunter.is_active = false;
        const auto before = scene.pixels();
        hunter.is_active = true;
        const auto shown = [&] {
            auto drawn = scene.pixels();
            CHECK(pixels_of(scene.runtime, dotio::state_color::hunt) > 300);
            const auto wide = static_cast<std::size_t>(size.x);
            for (std::size_t i = 0; i < drawn.size(); ++i)
                if (i / wide < 185 || std::abs(float(i % wide) - size.x / 2) > 150)
                    drawn[i] = before[i];
            return scene.changed(before, drawn);
        };
        const auto place = shown();
        const float unit = dotio::world_length(1) * scene.runtime.camera.pixels_per_unit;
        CHECK(place.size.x > 2 * 50 * unit);
        CHECK(place.size.x < 2 * 75 * unit);
        const int full = pixels_of(scene.runtime, {1, 1, 1});
        hunter.hits_remaining = hunter.full_hits() / 2;
        shown();
        const int half = pixels_of(scene.runtime, {1, 1, 1});
        hunter.hits_remaining = 1;
        shown();
        const int last = pixels_of(scene.runtime, {1, 1, 1});
        CHECK(full > half + 30);
        CHECK(half > last + 30);
        CHECK(last > 20);
    }
}

TEST_CASE("COLLISION SHAPES outlines a Dotio hunter and VELOCITY shows where it goes, in every view (#479)") {
    for (const auto &[size, view] : cage_views()) {
        CAPTURE(size.x);
        CAPTURE(static_cast<int>(view.mode));
        HunterScene scene(size, view);
        scene.application.debug = true;
        auto &hunter = scene.send(scene.player() - Vec2{0, 110});
        hunter.body.velocity = {2, 0};
        for (const auto &[layer, color] :
             {std::pair{dotio::Layer::collision_shapes, dotio::layer_color::collisions},
              std::pair{dotio::Layer::velocity, dotio::layer_color::vectors}}) {
            CAPTURE(static_cast<int>(layer));
            const auto of_hunter = [&] {
                hunter.is_active = true;
                scene.pixels();
                const int with = pixels_of(scene.runtime, color);
                hunter.is_active = false;
                scene.pixels();
                return with - pixels_of(scene.runtime, color);
            };
            const int hidden = of_hunter();
            scene.application.layers.select(layer);
            CHECK(of_hunter() > hidden + 25);
            scene.application.layers.deselect(layer);
        }
    }
}

TEST_CASE("the layer of the pursuers' paths shows a Dotio hunter's route too (#479)") {
    HunterScene scene({1280, 720});
    scene.application.debug = true;
    auto &hunter = scene.send(scene.player() - Vec2{200, 110});
    hunter.target = hunter.body.position + Vec2{400, 0};
    const auto route_shown = [&] {
        hunter.route.stop();
        const auto without = scene.pixels();
        hunter.route.follow({hunter.target});
        return scene.pixels() != without;
    };
    scene.application.layers.select(dotio::Layer::paths);
    scene.application.layers.deselect(dotio::Layer::pursue_paths);
    CHECK_FALSE(route_shown());
    scene.application.layers.select(dotio::Layer::pursue_paths);
    CHECK(route_shown());
}

TEST_CASE("the mark on a Dotio hunter points where it walks (#479)") {
    HunterScene scene({1280, 720});
    const Vec2 at = scene.player() - Vec2{0, 110};
    auto &hunter = scene.send(at);
    const Vec2 center = scene.runtime.camera.world_to_screen(dotio::to_world(at));
    const auto white = [&](Vec2 off) {
        const auto drawn = scene.pixels();
        const Vec2 pixel = center + off;
        return brightness(drawn, {std::round(pixel.x), std::round(pixel.y)}, {1280, 720}) > 600;
    };
    const float tip = 11 * dotio::world_length(1) * scene.runtime.camera.pixels_per_unit;
    for (const Vec2 way : {Vec2{1, 0}, Vec2{-1, 0}, Vec2{0, 1}, Vec2{0, -1}}) {
        CAPTURE(way.x);
        CAPTURE(way.y);
        hunter.target = at + way * 300;
        CHECK(white(way * tip));
        CHECK_FALSE(white(-way * tip));
    }
}

TEST_CASE("the see-through glow of a Dotio hunter does not take a gift, an enemy or the player away (#479)") {
    for (const auto &[size, view] : cage_views()) {
        CAPTURE(size.x);
        CAPTURE(static_cast<int>(view.mode));
        HunterScene scene(size, view);
        auto &enemy = dotio::testing::wake(scene.world(), 0, scene.player() + Vec2{45, 0});
        enter(enemy, AiState::attack);
        scene.world().add_gift(
            {.kind = dotio::GiftKind::mana, .position = scene.player() + Vec2{-45, 0}, .large = true});
        const std::array colors{dotio::state_color::attack, dotio::player_color, dotio::gift_color::mana};
        std::array<int, 3> alone{};
        scene.pixels();
        for (std::size_t i = 0; i < colors.size(); ++i)
            alone[i] = pixels_of(scene.runtime, colors[i]);
        dotio::testing::send_hunter(scene.world(), scene.player() - Vec2{0, 65}, size / 2);
        for (auto &other : scene.world().get_enemies())
            other.is_active = other.hunter() || &other == &enemy;
        scene.pixels();
        for (std::size_t i = 0; i < colors.size(); ++i) {
            CAPTURE(i);
            REQUIRE(alone[i] > 40);
            CHECK(pixels_of(scene.runtime, colors[i]) > 0.5 * alone[i]);
        }
    }
}

namespace {
dotio::OpenedReplay walked_to_the_right() {
    dotio::Application application(42);
    application.simulation().set_after_death(dotio::AfterDeath::wait);
    dotio::ReplayRecorder recorder;
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    camera.pixels_per_unit = dotio::initial_zoom;
    for (int frame = 0; frame < 60; ++frame) {
        dotio::Commands commands;
        commands.direction = {1, 0};
        commands.shoot = true;
        commands.aim = dotio::to_world(application.simulation().get_player().body.position + Vec2{500, 0});
        recorder.before_frame(application, 42, dotio::Difficulty::medium);
        application.advance(1.0 / 60, commands, camera);
        recorder.after_frame(application);
    }
    const auto text = recorder.finish(application, "2026-12-22");
    REQUIRE(text);
    auto opening = dotio::open_replay(*text);
    REQUIRE(opening.replay);
    return std::move(*opening.replay);
}

struct GhostScene : FeedbackScene {
    dotio::Ghost ghost;

    GhostScene(Vec2 size, bool calm) : FeedbackScene(size, calm) {
        ghost.start(walked_to_the_right());
        application.time().set_paused(false);
        for (int frame = 0; frame < 30; ++frame) {
            application.advance(1.0 / 60, {}, runtime.camera);
            ghost.follow(application);
        }
        application.time().set_paused(true);
        ghost.follow(application);
        world().clear_moments();
        REQUIRE(ghost.shown());
    }
    Vec2 on_screen(Vec2 absolute) {
        return runtime.camera.world_to_screen(dotio::to_world(absolute - world().world_offset()));
    }
    void kill() {
        auto &enemy = world().get_enemies()[0];
        const int before = world().round_kills();
        for (int hit = 0; hit < 10 && world().round_kills() == before; ++hit) {
            if (hit == 0) {
                enemy.reset();
                enemy.body.position = player() - Vec2{100, 0};
                enemy.is_active = true;
                enemy.frozen = false;
            }
            world().add_bolt(enemy.body.position, {1, 0});
            world().update_bolts(1);
        }
        REQUIRE(world().round_kills() == before + 1);
        world().clear_moments();
        ghost.follow(application);
    }
};

}

TEST_CASE("the line of the best run makes place for the hunter's text (#479)") {
    GhostScene scene({1280, 720}, false);
    scene.kill();
    REQUIRE(scene.ghost.kills_ahead() == 1);
    scene.pixels(false, &scene.ghost);
    CHECK(pixels_of(scene.runtime, dotio::ghost_ahead_color) > 50);
    dotio::testing::call_hunter(scene.world());
    scene.pixels(false, &scene.ghost);
    CHECK(pixels_of(scene.runtime, dotio::ghost_ahead_color) == 0);
    CHECK(pixels_of(scene.runtime, dotio::hunter_text_color) > 200);
}

TEST_CASE(
    "the best run's ghost is drawn faint with its trail, its shots and its time, also in calm (#1120)") {
    for (const Vec2 size : {Vec2{1280, 720}, Vec2{390, 844}})
        for (const bool calm : {false, true}) {
            CAPTURE(size.x);
            CAPTURE(calm);
            GhostScene scene(size, calm);
            REQUIRE(scene.ghost.kills_ahead() == 0);
            const auto without = scene.pixels();
            const auto with = scene.pixels(true, &scene.ghost);
            const Vec2 center = scene.on_screen(scene.ghost.position());
            REQUIRE(length(scene.ghost.position() - scene.world().world_offset() - scene.player()) > 60);
            const auto place = scene.changed(without, with);
            const float reach =
                dotio::world_length(scene.ghost.radius()) * scene.runtime.camera.pixels_per_unit;

            CHECK(place.left() < center.x - 2 * reach);
            CHECK(place.top() < center.y - 2 * reach);
            CHECK(place.top() > center.y - 5 * reach);
            CHECK(place.bottom() < center.y + 2 * reach);
            const Vec2 body = center + Vec2{0, reach * 0.7f};
            const int full = 255 * 2;
            CHECK(brightness(with, body, size) > brightness(without, body, size) + 80);
            CHECK(brightness(with, body, size) < full);
            const Vec2 trail = scene.on_screen(scene.ghost.trail().points()[20]);
            CHECK(brightness(with, trail, size) > brightness(without, trail, size) + 20);
            REQUIRE_FALSE(scene.ghost.bolts().empty());
            const Vec2 shot = scene.on_screen(scene.ghost.bolts().front());
            if (shot.x < size.x - 10)
                CHECK(brightness(with, shot, size) > brightness(without, shot, size) + 40);
            CHECK(brightness(with, scene.runtime.camera.viewport / 2, size) ==
                  brightness(without, scene.runtime.camera.viewport / 2, size));
        }
}

TEST_CASE("the kills ahead of the best run stand in the upper third, clear of the map, the bars and the "
          "player, and give way to a moment's text (#1120)") {
    for (const Vec2 size : {Vec2{1280, 720}, Vec2{390, 844}})
        for (const bool calm : {false, true}) {
            CAPTURE(size.x);
            CAPTURE(calm);
            GhostScene scene(size, calm);
            scene.kill();
            REQUIRE(scene.ghost.kills_ahead() == 1);
            const auto without = scene.pixels();
            const auto with = scene.pixels(true, &scene.ghost);
            CHECK(pixels_of(scene.runtime, dotio::ghost_ahead_color) > 100);
            const auto line = dotio::ghost_standing(1);
            const auto layout = dotio::moment_text_layout(
                scene.application, scene.runtime.theme(), scene.runtime.camera,
                kinetra::drawn_text_width(scene.runtime, line), false, nullptr, {}, {}, dotio::ghost_text);
            const Vec2 text =
                Vec2{kinetra::drawn_text_width(scene.runtime, line), font::cap_height} * layout.scale;
            const ui::Rect area{layout.center - text / 2, text};
            CHECK(area.left() >= 4);
            CHECK(area.right() <= size.x - 4);
            CHECK(area.bottom() < size.y / 3);
            CHECK(area.top() > kinetra::SettingsOverlay::toolbar_height);
            CHECK(text.y >= 8);
            const auto map = dotio::map_layout(scene.application, scene.runtime.theme(), size, false).corner;
            if (map)
                CHECK_FALSE(overlap(area, *map));
            CHECK_FALSE(overlap(area, dotio::hud_layout(scene.application, size).bars_group));
            CHECK(scene.changed(without, with).top() <= area.top() + 2);

            scene.moment(dotio::MomentKind::death, scene.player());
            scene.advance(0.5);
            (void)scene.pixels(true, &scene.ghost);
            CHECK(pixels_of(scene.runtime, dotio::ghost_ahead_color) == 0);
        }
}

TEST_CASE("an enemy behind the best run's ghost shows through it in the tilted views (#1120)") {
    for (const auto &[name, view] : kinetra_lab::testing::tilted_views) {
        CAPTURE(name);
        GhostScene scene({1280, 720}, false);
        scene.view = view;
        const auto alone = scene.pixels();
        const auto ghost = scene.pixels(true, &scene.ghost);
        dotio::testing::wake(scene.world(), 0,
                             scene.ghost.position() - scene.world().world_offset() - Vec2{0, 30});
        const auto enemy = scene.pixels();
        const auto both = scene.pixels(true, &scene.ghost);
        int shared = 0, hidden = 0;
        for (std::size_t at = 0; at < alone.size(); ++at)
            if (enemy[at] != alone[at] && ghost[at] != alone[at]) {
                ++shared;
                hidden += both[at] == ghost[at];
            }
        CHECK(shared > 600);
        CAPTURE(shared);
        CHECK(hidden * 3 < shared);
    }
}

TEST_CASE("the ghost of the best run shows in every view, at its own place (#1120)") {
    for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(name);
        GhostScene scene({1280, 720}, false);
        scene.view = view;
        const auto place = scene.changed(scene.pixels(), scene.pixels(true, &scene.ghost));
        const auto at = kinetra::SceneCamera{scene.runtime.camera, view}.screen(
            kinetra::at_height(dotio::to_world(scene.ghost.position() - scene.world().world_offset()), 0));
        REQUIRE(at);
        CHECK(place.size.x > 60);
        CHECK(place.left() < at->x);
        CHECK(place.right() > at->x);
        CHECK(place.top() < at->y);
    }
}

TEST_CASE("Dotio's moment texts stand inside the upper third, clear of the player, the map and the bars") {
    for (const Vec2 size : feedback_viewports)
        for (const bool calm : {false, true})
            for (const bool death : {false, true}) {
                CAPTURE(size.x);
                CAPTURE(calm);
                CAPTURE(death);
                FeedbackScene scene(size, calm);
                const auto before = scene.pixels();
                if (death) {
                    scene.moment(dotio::MomentKind::death, scene.player());
                } else {
                    for (std::size_t slot = 0; slot < dotio::wave_enemies; ++slot)
                        enter(dotio::testing::wake(scene.world(), slot, scene.player() + Vec2{0, 200}),
                              AiState::attack);
                    scene.advance(1.0 / 60);
                    for (std::size_t slot = 0; slot < dotio::wave_enemies; ++slot)
                        scene.world().get_enemies()[slot].is_active = false;
                    scene.world().add_moment({.kind = dotio::MomentKind::kill,
                                              .at = scene.player() + Vec2{0, 200},
                                              .hunting = true});
                    scene.advance(1.0 / 60);
                }
                REQUIRE(scene.feedback.pop().started());
                CHECK(scene.feedback.text() == (death ? dotio::round_text : dotio::wave_text));
                scene.advance(1.2);
                const auto text = scene.changed(before, scene.pixels());
                CHECK(text.size.x > 100);
                CHECK(text.left() >= 4);
                CHECK(text.right() <= size.x - 4);
                CHECK(text.top() >= kinetra::SettingsOverlay::toolbar_height);
                CHECK(text.bottom() <= size.y / 3 + 1);
                const auto &body = scene.world().get_player().body;
                const float reach = dotio::world_length(body.radius) * scene.runtime.camera.pixels_per_unit;
                const Vec2 player = scene.runtime.camera.world_to_screen(dotio::to_world(body.position));
                CHECK_FALSE(overlap(text, {player - Vec2{reach, reach}, Vec2{2 * reach, 2 * reach}}));
                const auto map =
                    dotio::map_layout(scene.application, scene.runtime.theme(), size, false).corner;
                REQUIRE(map);
                CHECK_FALSE(overlap(text, *map));
                const auto hud = dotio::hud_layout(scene.application, size);
                CHECK_FALSE(overlap(text, hud.bars_group));
                scene.advance(dotio::wave_text_seconds);
                CHECK((scene.pixels() == before) == !death);
                scene.feedback.clear();
                CHECK(scene.pixels() == before);
            }
}

TEST_CASE("a moment's text makes room for bars dragged to the top of the screen") {
    for (const Vec2 size : feedback_viewports) {
        CAPTURE(size.x);
        dotio::Application application(42);
        kinetra::Camera2D camera;
        camera.viewport = size;
        camera.pixels_per_unit = dotio::initial_zoom;
        application.advance(0, {}, camera);
        const float width = ui::text_width(dotio::theme(), ui::TextRole::body, dotio::wave_text);
        const auto place = [&](const dotio::HudPlaces &places) {
            return dotio::moment_text_layout(application, dotio::theme(), camera, width, false, nullptr,
                                             places);
        };
        dotio::HudPlaces places;
        places.map_minimized = true;
        places.bars.placement = ui::Placement{.anchor = ui::Anchor::top, .offset = {}};
        const auto moved = place(places);
        const auto bars = dotio::hud_layout(application, size, nullptr, places).bars_group;
        const Vec2 text = Vec2{width, font::cap_height} * moved.scale;
        CHECK_FALSE(overlap({moved.center - text / 2, text}, bars));
    }
}

TEST_CASE("an arrow that hits in a Dotio session reddens the edge of the view for a moment") {
    for (const bool calm : {false, true}) {
        CAPTURE(calm);
        Runtime runtime("Dotio session feedback", 1280, 800);
        runtime.reader().read_back(true);
        runtime.camera.pixels_per_unit = dotio::initial_zoom;
        auto memory = std::make_shared<kinetra_lab::GuideMemory>();
        memory->accessibility->calm = calm;
        auto session = dotio::create_session(42, dotio::default_difficulty, memory);
        SyntheticInput input;
        const auto edge = [&] {
            session->render(runtime);
            const auto &frame = runtime.reader().frame();
            int red = 0;
            for (int y = 100; y < 700; ++y)
                red += frame.pixel(0, y)[0];
            return red / 600;
        };
        session->advance(end_frame, input.next_frame(), runtime.camera);
        const int before = edge();
        auto &world = session->application().simulation();
        world.add_arrow(world.get_player().body.position - Vec2{40, 0}, {60, 0});
        session->advance(end_frame, input.next_frame(), runtime.camera);
        CHECK(world.get_player().health < world.get_player().max_health - 5);
        CHECK(edge() > before + 40);
        for (int frame = 0; frame < 60; ++frame)
            session->advance(end_frame, input.next_frame(), runtime.camera);
        CHECK(edge() < before + 20);
    }
}

TEST_CASE("the end screen takes over from ROUND OVER in a Dotio session: its place shows no text any more") {
    Runtime runtime("Dotio round over", 1280, 800);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = dotio::initial_zoom;
    auto memory = std::make_shared<kinetra_lab::GuideMemory>();
    memory->accessibility->calm = true;
    auto session = dotio::create_session(42, dotio::default_difficulty, memory);
    SyntheticInput input;
    session->advance(end_frame, input.next_frame(), runtime.camera);
    auto theme = dotio::theme();
    theme.motion = ui::calm_motion;
    const auto place =
        dotio::moment_text_layout(session->application(), theme, runtime.camera,
                                  kinetra::drawn_text_width(runtime, dotio::round_text), false);
    const Vec2 size =
        Vec2{kinetra::drawn_text_width(runtime, dotio::round_text), font::cap_height} * place.scale;
    const Vec2 corner = place.center - size / 2;
    const auto brightness = [&] {
        session->render(runtime);
        const auto &frame = runtime.reader().frame();
        std::vector<int> drawn;
        for (int y = int(corner.y); y < int(corner.y + size.y); ++y)
            for (int x = int(corner.x); x < int(corner.x + size.x); ++x) {
                const auto pixel = frame.pixel(x, y);
                drawn.push_back(pixel[0] + pixel[1] + pixel[2]);
            }
        return drawn;
    };
    const auto before = brightness();
    auto &world = session->application().simulation();
    world.get_player().health = 5;
    world.add_arrow(world.get_player().body.position - Vec2{40, 0}, {60, 0});
    session->advance(end_frame, input.next_frame(), runtime.camera);
    REQUIRE(world.round_over());
    REQUIRE(session->end_screen() == nullptr);
    const auto shown = brightness();
    std::vector<std::size_t> letters;
    for (std::size_t at = 0; at < shown.size(); ++at)
        if (shown[at] > before[at] + 150)
            letters.push_back(at);
    REQUIRE_MESSAGE(letters.size() > shown.size() / 10, "the text does not show before the end screen");
    frames_until_end_screen(*session, input, runtime.camera);
    REQUIRE(session->end_screen() != nullptr);
    const auto after = brightness();
    const auto bright = [&](std::size_t at) { return after[at] > 150; };
    const auto left = std::ranges::count_if(letters, bright);
    CAPTURE(letters.size());
    CHECK_MESSAGE(left < std::ssize(letters) / 10, "ROUND OVER stays under the end screen");
}

TEST_CASE("Dotio aims at the height of the bodies over open floor, and teleports to the floor itself") {
    dotio::Application application(42);
    Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = dotio::initial_zoom;
    application.advance(dotio::Application::tick_seconds, {}, camera);
    for (auto &enemy : application.simulation().get_enemies())
        enemy.is_active = false;
    for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(name);
        const SceneCamera eye{camera, view};
        int open = 0;
        for (float y = 50; y < camera.viewport.y; y += 100)
            for (float x = 50; x < camera.viewport.x; x += 100) {
                const auto pointed = dotio::pointed_at(application.simulation(), eye, {x, y});
                const Vec2 ground = eye.ground({x, y});
                if (distance(pointed.at, ground) > 0) {
                    CHECK(pointed.aim == pointed.at);
                    continue;
                }
                CHECK(pointed.aim == eye.ground({x, y}, dotio::solid_height::enemy));
                CHECK((pointed.aim == pointed.at) == (view.mode == ViewMode::flat));
                ++open;
            }
        CHECK(open > 10);
    }
}

TEST_CASE("a Dotio shot aimed at the drawn top of an enemy hits it in every view") {
    for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(name);
        const auto memory = kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "dotio");
        memory->view = view;
        const auto session = dotio::create_session(42, dotio::default_difficulty, memory);
        session->run_every_due_tick();
        auto &application = session->application();
        application.invulnerable = true;
        Camera2D camera;
        camera.viewport = {1280, 800};
        camera.pixels_per_unit = dotio::initial_zoom;
        SyntheticInput input;
        session->advance(dotio::Application::tick_seconds, input.next_frame(), camera);
        auto &world = application.simulation();
        for (auto &enemy : world.get_enemies())
            enemy.is_active = false;
        const Vec2 player = world.get_player().body.position;
        std::optional<Vec2> stand;
        for (int turn = 0; turn < 16 && !stand; ++turn) {
            const Vec2 at = player + rotated(Vec2{170, 0}, 0.3927f * float(turn));
            const auto cell = grid_cell(at, dotio::Grid::cell_size);
            Vec2 hit{};
            if (!world.terrain_cell(cell.row, cell.column) &&
                !world.grid().is_intersecting_any_cell({player, at}, hit))
                stand = at;
        }
        REQUIRE(stand);
        auto &enemy = dotio::testing::wake(world, 0, *stand);
        enemy.frozen = true;
        const Vec2 pixel = kinetra_lab::testing::pixel_at(camera, view, dotio::to_world(*stand),
                                                          dotio::standing_height(enemy));
        auto &shooter = world.get_player();
        shooter.cooldown = 0;
        shooter.mana = shooter.max_mana;
        input.move_to(pixel).click();
        for (int frame = 0; frame < 60 && enemy.is_active; ++frame)
            session->advance(1.0 / 60, input.next_frame(), camera);
        CHECK_FALSE(enemy.is_active);
    }
}

TEST_CASE("the mark of an active enemy lies on its top in Dotio's tilted views") {
    Runtime runtime("Dotio tops", 1280, 800);
    runtime.reader().read_back(true);
    runtime.poll(false);
    dotio::Application application(42);
    auto &camera = runtime.camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = dotio::zoom_limits.maximum;
    application.debug = true;
    application.layers = {};
    for (const auto layer : {dotio::Layer::active_agents})
        if (!application.layers.selected(layer))
            application.layers.toggle(layer);
    application.advance(dotio::Application::tick_seconds, {}, camera);
    auto &world = application.simulation();
    for (auto &enemy : world.get_enemies())
        enemy.is_active = false;
    const auto &enemy = dotio::testing::wake(world, 0, world.get_player().body.position + Vec2{60, 0});
    for (const auto &[name, view] : kinetra_lab::testing::tilted_views) {
        CAPTURE(name);
        dotio::render_world(runtime, application, view);
        runtime.end();
        const Vec2 at = kinetra_lab::testing::pixel_at(camera, view, dotio::to_world(enemy.body.position),
                                                       dotio::standing_height(enemy));
        const auto pixel = runtime.reader().frame().pixel(int(at.x), int(at.y));
        CHECK(pixel[0] > 250);
        CHECK(pixel[1] > 250);
        CHECK(pixel[2] < 5);
    }
}

TEST_CASE("TAB while a Dotio replay plays goes one view on, tips the picture over and is kept") {
    Runtime runtime("Dotio replay views", 1280, 800);
    runtime.reader().read_back(true);
    ReplaysRun run(runtime);
    run.press(explained_rect(*run.session, dotio::studio_card));
    REQUIRE(run.watching());
    const auto died = run.session->application().ticks_total();
    const auto print = run.session->application().fingerprint();
    const std::array wanted{SceneView{angled_view}, SceneView{perspective_view}, SceneView{}};
    for (const auto &view : wanted) {
        CAPTURE(view_name(view.mode));
        const auto before = run.memory->view;
        run.input.press(Key::tab);
        run.frame(run.input.next_frame());
        CHECK(run.memory->chosen_view->mode == view.mode);
        CHECK(run.memory->view != before);
        CHECK(run.memory->view != view);
        for (int frame = 0; frame < 30; ++frame)
            run.frame(run.input.next_frame());
        run.input.release(Key::tab);
        run.frame(run.input.next_frame());
        CHECK(run.watching());
        CHECK(run.memory->chosen_view->mode == view.mode);
        CHECK(run.memory->view == view);
        run.frame(run.input.tap(Key::tab).lose_focus().next_frame());
        CHECK(run.memory->chosen_view->mode == view.mode);
    }
    CHECK(run.session->application().ticks_total() == died);
    CHECK(run.session->application().fingerprint() == print);
}

TEST_CASE(
    "TAB on Dotio's end screen goes one view on and is kept, and the run and the card stay as they are") {
    Runtime runtime("Dotio end screen views", 1280, 800);
    runtime.reader().read_back(true);
    ReplaysRun run(runtime);
    auto &session = *run.session;
    const auto died = session.application().ticks_total();
    const auto print = session.application().fingerprint();
    const auto figures = session.end_screen()->sections.size();
    const std::array wanted{SceneView{angled_view}, SceneView{perspective_view}, SceneView{}};
    const auto still_there = [&] {
        CHECK(session.end_screen());
        CHECK(session.end_screen()->sections.size() == figures);
        CHECK(end_screen_shows(session));
        CHECK_FALSE(run.watching());
        CHECK_FALSE(run.listing());
        CHECK(session.request() == kinetra::SessionRequest::none);
        CHECK(session.seed() == 42);
        CHECK(session.application().ticks_total() == died);
        CHECK(session.application().fingerprint() == print);
    };
    for (const auto &view : wanted) {
        CAPTURE(view_name(view.mode));
        const auto before = run.memory->view;
        run.input.press(Key::tab);
        run.frame(run.input.next_frame());
        CHECK(run.memory->chosen_view->mode == view.mode);
        CHECK(kinetra_lab::RunSettings(run.memory->store).view("dotio")->mode == view.mode);
        CHECK(run.memory->view != before);
        CHECK(run.memory->view != view);
        for (int frame = 0; frame < 30; ++frame)
            run.frame(run.input.next_frame());
        run.input.release(Key::tab);
        run.frame(run.input.next_frame());
        CHECK(run.memory->chosen_view->mode == view.mode);
        CHECK(run.memory->view == view);
        still_there();
    }

    const bool debug = session.application().debug, ghost = session.application().ghost;
    for (const Key key : {Key::control, Key::p, Key::q, Key::e, Key::r, Key::w, Key::right}) {
        CAPTURE(int(key));
        run.frame(run.input.tap(key).next_frame());
        run.frame(run.input.next_frame());
        still_there();
    }
    CHECK(session.application().debug == debug);
    CHECK(session.application().ghost == ghost);
    CHECK_FALSE(session.application().time().paused());

    run.press(explained_rect(session, dotio::studio_card));
    CHECK_MESSAGE(run.watching(), "WATCH still opens the replay");
    run.frame(run.input.tap(Key::escape).next_frame());
    REQUIRE(session.end_screen());
    for (int frame = 0; frame < 5; ++frame)
        run.frame(run.input.next_frame());
    run.frame(run.input.tap(Key::tab).tap(Key::space).next_frame());
    CHECK_FALSE_MESSAGE(session.end_screen(), "SPACE still plays again, also beside TAB");
    CHECK(run.memory->chosen_view->mode == ViewMode::angled);
    CHECK(session.seed() == 42);
}

TEST_CASE("TAB while a seed is typed on Dotio's end screen changes the view and leaves the entry alone") {
    auto memory = kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "dotio");
    auto session = dotio::create_session(42, dotio::default_difficulty, memory);
    auto camera = end_camera();
    SyntheticInput input;
    to_open_card(*session, input, camera);
    clear_seed_field(*session, input, camera);
    session->advance(end_frame, input.type("12").next_frame(), camera);
    session->advance(end_frame, input.tap(Key::tab).next_frame(), camera);
    CHECK(memory->chosen_view->mode == ViewMode::angled);
    session->advance(end_frame, input.type("34").next_frame(), camera);
    session->advance(end_frame, input.tap(Key::enter).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK(session->seed() == 1234);
}

TEST_CASE("FRAME SCENE right after TAB in a Dotio replay fits the scene in the view that TAB chose") {
    Runtime runtime("Dotio replay frame after TAB", 1280, 800);
    ReplaysRun run(runtime);
    run.press(explained_rect(*run.session, dotio::studio_card));
    REQUIRE(run.watching());
    run.press(explained_rect(*run.session, dotio::studio_card, 7));
    const auto frame_scene = [&] {
        for (const auto &entry : run.session->explained().entries())
            if (entry.card == "dotio.replay.frame_scene")
                return entry.rect.center();
        FAIL("no FRAME SCENE");
        return Vec2{};
    };
    for (const auto &view : {SceneView{angled_view}, SceneView{perspective_view}, SceneView{}}) {
        CAPTURE(view_name(view.mode));
        run.input.move_to(frame_scene());
        run.frame(run.input.next_frame());
        run.frame(run.input.tap(Key::tab).click(MouseButton::left).next_frame());
        run.frame(run.input.next_frame());
        REQUIRE(run.memory->view != view);
        for (int frame = 0; frame < 40; ++frame)
            run.frame(run.input.next_frame());
        REQUIRE(run.memory->view == view);
        const float shown = runtime.camera.pixels_per_unit;
        run.frame(run.input.click(MouseButton::left).next_frame());
        run.frame(run.input.next_frame());
        run.frame(run.input.next_frame());
        CHECK(shown == doctest::Approx(runtime.camera.pixels_per_unit));
    }
}

namespace {
constexpr int hunt_row = 60, hunt_column = 60;

void set_up_hunt(dotio::Application &application) {
    auto &world = application.simulation();
    world.grid().fill(1);
    const auto carve = [&](int row, int column) { world.grid().set_cell(row, column, 0); };
    for (int column = 0; column <= 10; ++column) {
        carve(hunt_row, hunt_column + column);
        carve(hunt_row + 2, hunt_column + column);
    }
    carve(hunt_row + 1, hunt_column);
    carve(hunt_row + 1, hunt_column + 10);
    const auto center = [](int row, int column) { return dotio::Grid::center_of({row, column}); };
    for (auto &enemy : world.get_enemies())
        enemy.is_active = false;
    world.get_player().body.position = center(hunt_row + 2, hunt_column + 5);
    world.enemy_tuning().strength = 3;
    for (std::size_t slot = 0; slot < 3; ++slot) {
        auto &enemy = dotio::testing::wake(world, slot, center(hunt_row, hunt_column + 1 + 4 * int(slot)));
        enemy.reset();
        enemy.body.position = center(hunt_row, hunt_column + 1 + 4 * int(slot));
        enter(enemy, AiState::pursue);
    }
    world.plan_pursuits();
}
}

TEST_CASE("PLAN draws the pursuers that hunt together and the player's expected way, only while it is on") {
    Runtime runtime("Dotio plan", 800, 800);
    runtime.reader().read_back(true);
    dotio::Application application(42);
    set_up_hunt(application);
    application.debug = true;
    runtime.camera.pixels_per_unit = 15;
    runtime.camera.position = dotio::to_world(dotio::Grid::center_of({hunt_row + 1, hunt_column + 5}));
    const auto drawn = [&] {
        dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
        return std::array{pixels_of(runtime, dotio::layer_color::plan),
                          pixels_of(runtime, dotio::layer_color::plan_player)};
    };
    const auto off = drawn();
    application.layers.select(dotio::Layer::plan);
    const auto on = drawn();
    CHECK(on[0] > off[0] + 500);
    CHECK(on[1] > off[1] + 100);
    application.debug = false;
    CHECK(drawn() == off);
}

TEST_CASE("PLAN draws the hunt in 2D, in 2.5D and in 3D") {
    Runtime runtime("Dotio plan in every view", 800, 800);
    runtime.reader().read_back(true);
    dotio::Application application(42);
    set_up_hunt(application);
    application.debug = true;
    runtime.camera.pixels_per_unit = 15;
    runtime.camera.position = dotio::to_world(dotio::Grid::center_of({hunt_row + 1, hunt_column + 5}));
    for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(name);
        const auto drawn = [&] {
            dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{}, nullptr, {},
                          nullptr, {}, nullptr, view);
            return std::array{pixels_of(runtime, dotio::layer_color::plan),
                              pixels_of(runtime, dotio::layer_color::plan_player)};
        };
        application.layers.deselect(dotio::Layer::plan);
        const auto off = drawn();
        application.layers.select(dotio::Layer::plan);
        const auto on = drawn();
        CHECK(on[0] > off[0] + 300);
        CHECK(on[1] > off[1] + 60);
    }
}

TEST_CASE("PLAN marks each hunter's own goal and leaves out a pursuer that is not in the group") {
    dotio::Application application(42);
    set_up_hunt(application);
    auto &world = application.simulation();
    for (const int strength : {1, 2, 3, 4}) {
        CAPTURE(strength);
        world.enemy_tuning().strength = strength;
        world.plan_pursuits();
        const auto expected = world.expected_pursuit();
        REQUIRE(expected);
        const auto hunters = std::size_t(std::min(strength, 3));
        const auto tracks = dotio::plan_tracks(world);
        REQUIRE(tracks.size() == hunters + 1);
        CHECK(std::ranges::count_if(tracks, &dotio::PlanTrack::player) == 1);
        std::size_t marked = 0;
        for (const auto &enemy : world.get_enemies()) {
            const auto track = std::ranges::find_if(tracks, [&](const dotio::PlanTrack &found) {
                return !found.player && found.body == enemy.body.position;
            });
            if (!enemy.is_active || !enemy.pursuit_goal) {
                CHECK((!enemy.is_active || track == tracks.end()));
                continue;
            }
            REQUIRE(track != tracks.end());
            CHECK(track->stops.at(track->goal).at == *enemy.pursuit_goal);
            for (std::size_t i = 0; i < track->stops.size(); ++i)
                CHECK((track->stops[i].first_round <= expected->goal_round) == (i <= track->goal));
            ++marked;
        }
        CHECK(marked == hunters);
    }
}

TEST_CASE("a plan's track starts in the present cell, joins equal steps and leaves out who left the hunt") {
    dotio::Application application(42);
    set_up_hunt(application);
    auto &world = application.simulation();
    const auto expected = world.expected_pursuit();
    REQUIRE(expected);
    auto tracks = dotio::plan_tracks(world);
    REQUIRE(tracks.size() == 4);
    CHECK(tracks.back().player);
    for (const auto &track : tracks) {
        REQUIRE_FALSE(track.stops.empty());
        CHECK(track.stops.front().at == track.body);
        CHECK(track.goal < track.stops.size());
        for (std::size_t i = 1; i < track.stops.size(); ++i) {
            CHECK(track.stops[i].at != track.stops[i - 1].at);
            CHECK(track.stops[i].first_round > track.stops[i - 1].last_round);
        }
    }
    const auto way = tracks.back().stops;
    REQUIRE(way.size() > 2);
    world.get_player().body.position = way[1].at + Vec2{3, -4};
    tracks = dotio::plan_tracks(world);
    CHECK(tracks.back().stops == std::vector(way.begin() + 1, way.end()));
    world.get_enemies()[expected->pursuers[0].slot].is_active = false;
    CHECK(dotio::plan_tracks(world).size() == 3);
    world.get_enemies()[expected->pursuers[1].slot].reset();
    CHECK(dotio::plan_tracks(world).size() == 2);
    world.enemy_tuning().strength = 0;
    world.plan_pursuits();
    CHECK(dotio::plan_tracks(world).empty());
}

TEST_CASE("a hunter that holds its goal has a disc beside it, and no goal's label runs past the goal round") {
    dotio::Application application(7, dotio::Difficulty::hard);
    application.invulnerable = true;
    auto &world = application.simulation();
    world.enemy_tuning().strength = 3;
    Runtime runtime("Dotio plan held", 800, 800);
    runtime.reader().read_back(true);
    application.debug = true;
    int held = 0, moving = 0;
    for (int frame = 0; frame < 6000; ++frame) {
        dotio::Commands commands;
        commands.direction = {std::cos(float(frame) * 0.01f), std::sin(float(frame) * 0.01f)};
        application.advance(1.0 / 60, commands, runtime.camera);
        const auto expected = world.expected_pursuit();
        for (auto tracks = dotio::plan_tracks(world); const auto &track : tracks) {
            const auto &goal = track.stops.at(track.goal);
            if (goal.first_round <= expected->goal_round)
                CHECK(goal.last_round <= expected->goal_round);
            if (track.player || track.holds_until == 0) {
                moving += !track.player;
                continue;
            }
            CHECK(track.holds_until == expected->goal_round);
            if (held++ > 0)
                continue;
            runtime.camera.position = dotio::to_world(track.body);
            runtime.camera.pixels_per_unit = dotio::initial_zoom;
            const auto rose = [&](std::span<const dotio::PlanTrack> drawn) {
                runtime.begin();
                dotio::draw_plan_rounds(runtime, kinetra::SceneCamera{runtime.camera}, drawn);
                runtime.end();
                return pixels_of(runtime, dotio::layer_color::plan);
            };
            auto without = track;
            without.holds_until = 0;
            CHECK(rose(std::span(&track, 1)) > rose(std::span(&without, 1)) + 300);
        }
    }
    CHECK(held > 0);
    CHECK(moving > 0);
}

TEST_CASE("PLAN changes no bit of the world") {
    Runtime runtime("Dotio plan and world", 320, 240);
    const auto played = [&](bool plan) {
        dotio::Application application(7, dotio::Difficulty::hard);
        application.debug = application.invulnerable = true;
        application.simulation().enemy_tuning().strength = 3;
        if (plan)
            application.layers.select(dotio::Layer::plan);
        runtime.camera.position = {};
        runtime.camera.pixels_per_unit = dotio::initial_zoom;
        std::vector<std::string> states;
        int planned = 0;
        for (int frame = 0; frame < 1200; ++frame) {
            const float angle = float(frame) * 0.01f;
            dotio::Commands commands;
            commands.direction = {std::cos(angle), std::sin(angle)};
            application.advance(1.0 / 60, commands, runtime.camera);
            dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
            planned += application.simulation().expected_pursuit().has_value();
            if (frame % 60 == 59) {
                std::ostringstream state;
                application.store(state);
                states.push_back(state.str());
            }
        }
        CHECK(planned > 60);
        return states;
    };
    CHECK(played(true) == played(false));
}
