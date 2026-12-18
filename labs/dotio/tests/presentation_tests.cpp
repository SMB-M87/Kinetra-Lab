// Tests for the Dotio presentation: the wall palette without a window, then input
// mapping, culling, statistics, AI labels and the Ghost marker, read back from a real
// OpenGL context. Those context checks share one Runtime, because only one may exist at a
// time, so they form one case. The last cases check that enemy paths pass under the player and
// its forces over it, the player's vector over the enemies, that an enemy's vector and force
// start over the enemy, the width of a path, and the color of an enemy's body in and outside
// Debug Mode, and Dotio's sound: which moment queues which effect, and that a run with sound
// reaches the same states as one without. Last, the end of a round: the slow-down, the end
// screen and the continue (#476). CTest labels the suite `graphics`.
#include "dotio/presentation/end_screen.h"
#include "dotio/presentation/hud_file.h"
#include "dotio/presentation/hud_grips.h"
#include "dotio/presentation/presentation.h"
#include "dotio/presentation/record_file.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/sound.h"
#include "dotio/presentation/theme.h"
#include "dotio/testing/worlds.h"
#include "dotio/zoom.h"

#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"
#include "kinetra_lab/storage.h"
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/font.h>
#include <kinetra/runtime/hud_text.h>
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
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {
/// The settings toolbar a Dotio session draws over the world, over `application`'s flags.
kinetra::SettingsOverlay settings_for(dotio::Application &application) {
    static kinetra::Accessibility accessibility;
    static kinetra::SoundSettings sound;
    return kinetra::SettingsOverlay(
        kinetra_lab::settings_rows(application.statistics, application.debug, application.frame_times,
                                   accessibility, sound, {}, {}, {kinetra::ActionRow{"RESET HUD", [] {}}}),
        &application.debug);
}
} // namespace

using namespace kinetra;
using dotio::testing::AiState;
using dotio::testing::enter;
using dotio::testing::state_of;

namespace {
/// The arrow the presentation draws for `value` as its share of `limit`, both in legacy
/// pixels per update: one arrow_reference long at the limit, in world units and world axes.
Vec2 share_arrow(Vec2 value, float limit) {
    return dotio::to_world(value) * (25 * dotio::arrow_reference / limit);
}

/// Selects PATHS, its four parts and HIDING HITS.
void select_paths(dotio::Application &application) {
    for (const auto layer :
         {dotio::Layer::paths, dotio::Layer::wander_paths, dotio::Layer::pursue_paths,
          dotio::Layer::kamikaze_paths, dotio::Layer::recover_paths, dotio::Layer::hiding_hits})
        application.layers.select(layer);
}

/// Selects the parts of FORCES in `parts` and deselects its other parts.
void select_force_parts(dotio::Application &application, std::initializer_list<dotio::Layer> parts) {
    for (const auto part : {dotio::Layer::state_force, dotio::Layer::passing_force,
                            dotio::Layer::separation_force, dotio::Layer::result_force})
        application.layers.deselect(part);
    for (const auto part : parts)
        application.layers.select(part);
}
} // namespace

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
    // Shift and a right click on the enemy.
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
    // A first touch anywhere makes touch the device: the controls show from the next frame.
    session->advance(0, input.touch_tap(1, {640, 200}).next_frame(), camera);
    CHECK_MESSAGE(session->device() == kinetra::Device::touch, "a finger must make the guide's device touch");

    // Where the controls sit in this window.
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
    // Up on the screen: up in the world, which is -y in Dotio's legacy pixels.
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

    // Walking right at full speed while the FIRE stick points up just past its dead zone, over
    // a frame of three ticks: the bolt still flies up, not back toward where the player was.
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

TEST_CASE("Dotio's HUD bars sit between the touch sticks while they show, bottom left otherwise") {
    dotio::Application application(42);
    const auto width = [](std::string_view text) { return kinetra::text_width(text); };
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{800, 400}, Vec2{360, 640}, Vec2{390, 844}}) {
        CAPTURE(viewport.x);
        auto controls = dotio::touch_controls();
        controls.read(SyntheticInput{}.next_frame(), dotio::bindings(), {}, viewport);
        REQUIRE_FALSE(controls.shown());
        const auto keys = dotio::hud_layout(application, viewport, width, &controls);
        // One grip right of the margin: the grip stands beside the bars, not over a label (#943).
        CHECK(keys.bars[0].corner.x == doctest::Approx(8 * keys.scale + dotio::hud_grip_size(viewport)));
        dotio::Actions touched;
        touched.device = kinetra::Device::touch;
        controls.read(SyntheticInput{}.next_frame(), dotio::bindings(), touched, viewport);
        REQUIRE(controls.shown());
        const auto touch = dotio::hud_layout(application, viewport, width, &controls);
        const auto move = controls.states()[0], fire = controls.states()[1];
        // The grip and the bars centered together; the grip, left of them, reaches no stick.
        const float grip = dotio::hud_grip_size(viewport);
        for (const auto &bar : touch.bars) {
            CHECK(bar.corner.x - grip >= move.center.x + move.radius - 0.01f);
            CHECK(bar.corner.x + bar.size.x <= fire.center.x - fire.radius);
            CHECK(std::abs(bar.center().x - grip / 2 - viewport.x / 2) < 0.5f);
        }
        CHECK(touch.bars[2].corner.y + touch.bars[2].size.y < viewport.y);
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
// Yellow statistics pixels in the right quarter of the frame that the last end() read back,
// and with `rows`, which of its rows hold one.
int statistics_pixels(const Runtime &runtime, std::vector<bool> *rows = nullptr) {
    const auto &frame = runtime.reader().frame();
    if (rows)
        rows->assign(std::size_t(frame.height), false);
    int count = 0;
    for (int y = 0; y < frame.height; ++y)
        for (int x = frame.width - frame.width / 4; x < frame.width; ++x)
            if (const auto pixel = frame.pixel(x, y); pixel[0] > 200 && pixel[1] > 200 && pixel[2] < 80) {
                ++count;
                if (rows)
                    (*rows)[std::size_t(y)] = true;
            }
    return count;
}
// Player-colored pixels in the 32 x 32 square at the center of the last read-back frame.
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
// Toggles AI labels on an enemy at the camera center and checks the changed pixels: a
// centered label of fixed screen size with fixed clearance above the body, at every zoom.
void ai_label_placement(Runtime &runtime, dotio::Application &application) {
    auto &enemy = application.simulation().get_enemies()[0];
    enemy.is_active = true;
    enemy.body.position = dotio::from_world(runtime.camera.position);
    application.debug = true;
    // The changed box's width and height per state, wander and kamikaze, at the first zoom.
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
            // Antialiased text inks a pixel or so beyond its box, so the size is checked
            // against its drawn width, in the bitmap font under the fallback, and the capital
            // height within that, and must be the same at every zoom.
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
int statistics_bands(const Runtime &runtime) {
    std::vector<bool> rows;
    statistics_pixels(runtime, &rows);
    int bands = 0;
    bool previous = false;
    for (const bool row : rows) {
        bands += row && !previous;
        previous = row;
    }
    return bands;
}
} // namespace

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
    // Five whole 60 Hz ticks and half of the next one; the clock runs at most eight a frame.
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
    CHECK_MESSAGE(statistics_pixels(reopened) == 0, "Disabled statistics rendered outside debug mode");
    // Submitted geometry must stay independent of the offscreen resident population. The
    // triangles of a whole frame are counted, shapes and text alike, since text splits the
    // shape batch into several uploads.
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
    CHECK_MESSAGE((!application.debug && statistics_pixels(reopened) > 0),
                  "Enabled statistics are hidden outside debug mode");
    CHECK_MESSAGE(statistics_bands(reopened) == 1, "Normal statistics is not a single row");
    application.debug = true;
    dotio::render(reopened, application, settings_for(application), kinetra::DebugMenu{});
    CHECK_MESSAGE(statistics_bands(reopened) == 2,
                  "Agent counts are not on a separate row above timing statistics");
    application.debug = false;
    application.statistics = false;
    dotio::render(reopened, application, settings_for(application), kinetra::DebugMenu{});
    CHECK_MESSAGE(statistics_pixels(reopened) == 0, "Statistics toggle did not hide the overlay");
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
    // At 320 x 240 both scales are 1, so the right-aligned rows end 9 pixels before the edge.
    const auto &frame = runtime.reader().frame();
    REQUIRE(frame.width == 320);
    int rightmost = -1;
    for (int y = 0; y < frame.height; ++y)
        for (int x = frame.width - frame.width / 4; x < frame.width; ++x)
            if (const auto pixel = frame.pixel(x, y); pixel[0] > 200 && pixel[1] > 200 && pixel[2] < 80)
                rightmost = std::max(rightmost, x);
    CHECK_MESSAGE((rightmost >= 320 - 9 - 3 && rightmost < 320 - 9),
                  "right-aligned statistics do not end at their edge: ", rightmost);
}

TEST_CASE("an enemy's path passes under the player it crosses") {
    Runtime runtime("Dotio paths under bodies", 640, 480);
    runtime.reader().read_back(true);
    dotio::Application application(42);
    application.debug = true;
    select_paths(application);
    application.simulation().enemy_tuning().wander = dotio::WanderMode::path;
    // Zoomed in, so the player is large; the application keeps the zoom within its limits.
    runtime.camera.pixels_per_unit = 100;
    auto &world = application.simulation();
    const auto player_color = [](std::array<std::uint8_t, 4> pixel) {
        // The player, {0.4, 0, 1}.
        return std::abs(pixel[0] - 102) < 30 && pixel[1] < 30 && pixel[2] > 225;
    };
    // A point of an enemy's path inside the player, both as drawn this frame. The player has
    // no path of its own.
    std::optional<Vec2> crossing;
    Vec2 shift;
    for (int frame = 0; frame < 3000 && !crossing; ++frame) {
        application.advance(1.0 / 60, {}, runtime.camera);
        const auto &player = world.get_player();
        const auto simulated = dotio::to_world(player.body.position);
        const dotio::PresentedPositions presented(application);
        // The renderer moves the camera onto the drawn player for the frame.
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
    // The shaft of the arrow for what an enemy's state applied (world space): its share of the
    // enemy's steering limit, in the force style.
    const auto shaft = [&](dotio::Enemy &enemy) {
        const auto start = dotio::to_world(enemy.body.position);
        const auto arrow = debug_arrow(start, share_arrow(enemy.steering(), enemy.steering_limit()),
                                       dotio::arrow_reference, runtime.camera.pixels_per_unit, force_arrow);
        return arrow ? std::pair{arrow->start, arrow->shaft_end} : std::pair{start, start};
    };
    // An arrow at the limit is three enemy radii long, and enemies keep their distance, so one
    // is placed two and a half radii from the player, wandering straight at it: its force then
    // ends in the middle of the player.
    world.enemy_tuning().wander = dotio::WanderMode::steering;
    auto &placed = world.get_enemies()[0];
    placed.is_active = true;
    placed.frozen = false;
    placed.body.velocity = {};
    placed.body.position = world.get_player().body.position + Vec2{2.5f * placed.body.radius, 0};
    // Legacy coordinates: the heading points along (cos, sin), so pi is toward the player.
    placed.wander_heading = 3.14159265f;
    // The player walks to the middle of the nearest enemy's force until that force crosses the
    // middle of the player, past the enemy itself; as drawn this frame.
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
            // Within 0.8 of the player's radius: still well inside it.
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
    // A force is short: one that ended under a neighbor would not say how it ends.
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
        // The vectors, {0.8, 1, 0.3}.
        return std::abs(pixel[0] - 204) < 25 && pixel[1] > 230 && std::abs(pixel[2] - 77) < 25;
    };
    // The shaft of a velocity arrow (world space): the velocity's share of `top_speed`.
    const auto shaft = [&](Vec2 position, Vec2 velocity, float top_speed) {
        const auto start = dotio::to_world(position);
        return std::pair{start, start + share_arrow(velocity, top_speed)};
    };
    // The player walks to the nearest enemy until its vector crosses the middle of an enemy,
    // clear of that enemy's own vector and of the player, over which each starts; as drawn this
    // frame.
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
            // Above the HUD's bars, which cover the bottom of the window.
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
    // The two-pixel shaft may miss the computed pixel by one or two.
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
        // The vectors, {0.8, 1, 0.3}.
        return std::abs(pixel[0] - 204) < 25 && pixel[1] > 230 && std::abs(pixel[2] - 77) < 25;
    };
    // A point (world space) halfway out along a moving enemy's vector, inside that enemy and
    // clear of every other body, as drawn this frame.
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
            // In the middle of the view, clear of the HUD: the renderer moves the camera by `shift`.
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
        // STATE, {1, 0.4, 0.9}.
        return pixel[0] > 230 && std::abs(pixel[1] - 102) < 25 && std::abs(pixel[2] - 230) < 25;
    };
    // A point (world space) halfway out along a steering enemy's force, inside that enemy and
    // clear of every other body, as drawn this frame.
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
            // In the middle of the view, clear of the HUD: the renderer moves the camera by `shift`.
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
        // The middle of a straight, axis-aligned path segment on screen, away from every body
        // and every other path, with the direction across it; as drawn this frame.
        std::optional<std::pair<Vec2, Vec2>> sample;
        Color color{};
        Vec2 shift;
        // Long enough to find one off the HUD and the minimap at the closest zoom.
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
                    // Off the HUD bottom left and the minimap top right.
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
        // Count the path-colored pixels on a short line across the segment.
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
    // An enemy that steers at more than half its limit, pushed by no neighbor and clear of
    // every other body by more than the longest arrow.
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
    // The enemy as drawn this frame, and the camera on it: the renderer moves the camera by the
    // difference between the drawn and the simulated player.
    Vec2 center;
    {
        const auto simulated = dotio::to_world(world.get_player().body.position);
        const dotio::PresentedPositions presented(application);
        center = dotio::to_world(enemy.body.position);
        runtime.camera.position = center - (dotio::to_world(world.get_player().body.position) - simulated);
    }
    // The pixel at `offset` from the enemy's center (world units).
    const auto pixel_at = [&](Vec2 offset) {
        dotio::render(runtime, application, settings_for(application), kinetra::DebugMenu{});
        const auto &frame = runtime.reader().frame();
        const auto at = Vec2{float(frame.width) / 2, float(frame.height) / 2} +
                        Vec2{offset.x, -offset.y} * runtime.camera.pixels_per_unit;
        return frame.pixel(int(std::lround(at.x)), int(std::lround(at.y)));
    };
    const auto velocity_color = [](std::array<std::uint8_t, 4> pixel) {
        // VELOCITY, {0.8, 1, 0.3}.
        return std::abs(pixel[0] - 204) < 25 && pixel[1] > 230 && std::abs(pixel[2] - 77) < 25;
    };
    const auto state_color = [](std::array<std::uint8_t, 4> pixel) {
        // STATE, {1, 0.4, 0.9}.
        return pixel[0] > 230 && std::abs(pixel[1] - 102) < 25 && std::abs(pixel[2] - 230) < 25;
    };
    const auto white = [](std::array<std::uint8_t, 4> pixel) {
        return pixel[0] > 215 && pixel[1] > 215 && pixel[2] > 215;
    };
    const float limit = enemy.steering_limit();
    const auto velocity = share_arrow(enemy.body.velocity, enemy.settling_speed(limit));
    const auto state = share_arrow(enemy.steering(), limit);
    // No neighbor pushed it, so the result is what its state applied.
    const auto result = share_arrow(enemy.steering() + enemy.separation(), limit);
    CHECK(length(state) == doctest::Approx(dotio::arrow_reference * length(enemy.steering()) / limit));
    for (const float zoom : {100.f, 40.f}) {
        CAPTURE(zoom);
        runtime.camera.pixels_per_unit = zoom;
        // Each arrow covers its vector and ends there: it is neither stretched nor cut short.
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
        // With every part on, RESULT is drawn first and the widest, so STATE shows inside it.
        select_force_parts(application, {dotio::Layer::state_force, dotio::Layer::passing_force,
                                         dotio::Layer::separation_force, dotio::Layer::result_force});
        CHECK_MESSAGE(state_color(pixel_at(state * 0.5f)), "RESULT hides the part that decides it");
        // The approach to a passing target replaces the state's part; this enemy has none.
        select_force_parts(application, {dotio::Layer::passing_force, dotio::Layer::separation_force});
        const auto no_force = pixel_at(state * 0.5f);
        CHECK_MESSAGE((!state_color(no_force) && !white(no_force)), "A part shows while it is off");
    }
    // Twice the limit halves the share, and so the arrow.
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
    // Brightness of the frame at 16 points on a circle of the reference length around the enemy.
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
    // How many of the points are clearly brighter in `with` than in `without`.
    const auto brighter = [](const std::array<int, 16> &with, const std::array<int, 16> &without) {
        int count = 0;
        for (std::size_t i = 0; i < with.size(); ++i)
            count += with[i] > without[i] + 60;
        return count;
    };
    const auto unselected = ring();
    application.select_enemy(dotio::to_world(found->body.position));
    REQUIRE(application.selected_enemy() == found);
    // Walls and bodies may lie on a few of the points; most of the ring is clear.
    CHECK_MESSAGE(brighter(ring(), unselected) >= 10, "No ring at the limit around the selected enemy");
    // Without VELOCITY and FORCES there is no arrow to read against it.
    application.layers.deselect(dotio::Layer::velocity);
    const auto without_layers = ring();
    application.clear_selected_enemy();
    CHECK_MESSAGE(brighter(without_layers, ring()) == 0, "The ring shows without VELOCITY or FORCES");
}

namespace {
/// The pixels of the last frame within a small distance of `color`.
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
} // namespace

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
    // LOCKED keeps the enemy in the middle of the view while it moves.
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
    // A part that is off draws nothing more than the view without aids.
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
    // An enemy in a state whose color is not ATTACK's vermilion, and no kamikaze, which shows its
    // color in every mode; clear of every other body as drawn this frame. The camera then looks
    // at it: whether one passes the standing player depends on the maze of the seed.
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
    // The body's color three quarters of its radius above its center, clear of the glyph, and
    // how many pixels within half its radius have the glyph's ink, the floor's color.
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
    // Outside Debug Mode every enemy but a kamikaze shows ATTACK's color and cross.
    const auto plain = drawn();
    CHECK_MESSAGE(is(plain.body, dotio::state_color::attack), "Outside Debug Mode an enemy is not vermilion");
    CHECK_MESSAGE(plain.ink > 0, "Outside Debug Mode an enemy shows no glyph");
    application.debug = true;
    const auto debug = drawn();
    CHECK_MESSAGE(is(debug.body, found->state_traits().color),
                  "In Debug Mode an enemy hides its state's color");
    CHECK_MESSAGE(debug.ink > 0, "In Debug Mode an enemy shows no glyph");
    // Its state's own glyph, not the cross: the two cover different pixels.
    CHECK(debug.ink != plain.ink);
    // Dotio's farthest zoom in play still shows it.
    runtime.camera.pixels_per_unit = dotio::zoom_limits.minimum;
    CHECK_MESSAGE(drawn().ink > 0, "At the play zoom an enemy shows no glyph");
}

namespace {
/// Whether `a` and `b` are the same effect of Kinetra's palette.
bool same_effect(const kinetra::SoundEffect &a, const kinetra::SoundEffect &b) {
    if (a.count != b.count)
        return false;
    for (std::size_t i = 0; i < a.count; ++i)
        if (a.tones[i].wave != b.tones[i].wave || a.tones[i].start_hz != b.tones[i].start_hz ||
            a.tones[i].delay != b.tones[i].delay)
            return false;
    return true;
}

/// The cues one observe() of `moments` queues for `world` after a frame of `elapsed` seconds
/// that ran `ticks` ticks.
std::vector<kinetra_lab::SoundCues::Cue> moments_of(dotio::SoundMoments &moments, dotio::Simulation &world,
                                                    double elapsed = 1.0 / 60.0, std::uint64_t ticks = 1) {
    kinetra_lab::SoundCues cues(std::make_shared<kinetra::SoundSettings>());
    moments.observe(world, ticks, elapsed, cues);
    return {cues.pending().begin(), cues.pending().end()};
}

/// A hash of what Dotio's rules decide: the player, the world's resets and every simulated
/// enemy's position and AI state.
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
} // namespace

TEST_CASE("Dotio's sound moments: a hit, a catch, a death and a new kamikaze each queue their effect") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto &player = world.get_player();
    dotio::SoundMoments moments;
    CHECK_MESSAGE(moments_of(moments, world).empty(), "the first frame only looks");
    CHECK(moments_of(moments, world).empty());

    player.health -= 10.0f;
    auto cues = moments_of(moments, world);
    REQUIRE(cues.size() == 1);
    CHECK(same_effect(cues[0].effect, kinetra::sounds::hit()));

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

    // A kamikaze that froze outside the active area and comes back is no new hunter.
    enemies[0].frozen = true;
    CHECK(moments_of(moments, world, 3.0).empty());
    enemies[0].frozen = false;
    CHECK_MESSAGE(moments_of(moments, world, 3.0).empty(), "an unfrozen kamikaze beeps not");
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
    // 3000 UPS at 60 FPS: 50 ticks a frame regenerate 0.5 health and 5 mana.
    constexpr std::uint64_t ticks = 50;
    player.health += 0.01f * ticks;
    player.mana += 0.1f * ticks;
    CHECK_MESSAGE(moments_of(moments, world, 1.0 / 60.0, ticks).empty(), "regeneration alone is no catch");
    // 60 000 UPS: 1000 ticks regenerate 10 health, as much as an arrow takes.
    player.mana = 30.0f;
    CHECK(moments_of(moments, world).empty());
    auto cues = moments_of(moments, world, 1.0 / 60.0, 1000);
    REQUIRE_MESSAGE(cues.size() == 1, "an arrow that regeneration made up for is still a hit");
    CHECK(same_effect(cues[0].effect, kinetra::sounds::hit()));
    // A full bar stays full: no hit for the regeneration it did not get.
    player.health = player.max_health;
    player.mana = player.max_mana;
    moments_of(moments, world); // the refill, as a catch would
    CHECK(moments_of(moments, world, 1.0 / 60.0, 1000).empty());
}

TEST_CASE("Dotio clicks for a click its settings toolbar takes, not for a shot") {
    Runtime runtime("Dotio clicks", 1280, 800);
    // UI sounds are on by default since the user chose the felt set (SoundSettings::ui,
    // SMB-M87/Kinetra-Lab#946); a run that switches them off hears no UI click.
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
    // A tap on the open panel's RESUME closes it: a tap is a press too, though it sets no click.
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
            // Turn, and take a hit in every world alike, so the loud world has moments to play.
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
    const auto width = [](std::string_view text) { return kinetra::text_width(text); };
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
            // Without places: today's layout exactly.
            const auto automatic = dotio::hud_layout(application, viewport, width, &controls);
            const auto none = dotio::hud_layout(application, viewport, width, &controls, dotio::HudPlaces{});
            CHECK(none.bars == automatic.bars);
            CHECK(automatic.bars_group.corner == automatic.bars[0].corner);
            CHECK(automatic.bars_group.bottom() == doctest::Approx(automatic.bars[2].bottom()));
            CHECK(automatic.bars_group.right() == doctest::Approx(automatic.bars[2].right()));

            dotio::HudPlaces places;
            places.bars.placement = Placement{Anchor::top, {0, 20}};
            const auto moved = dotio::hud_layout(application, viewport, width, &controls, places);
            CHECK(moved.bars_group.size == automatic.bars_group.size);
            CHECK(moved.bars_group.center().x == doctest::Approx(viewport.x / 2));
            // Never over the settings toolbar.
            CHECK(moved.bars_group.top() ==
                  doctest::Approx(std::max(20 * scale, SettingsOverlay::toolbar_height)));
            for (std::size_t i = 0; i < moved.bars.size(); ++i) {
                CHECK(moved.bars[i].size == automatic.bars[i].size);
                CHECK(moved.bars[i].corner.x - moved.bars_group.corner.x ==
                      doctest::Approx(automatic.bars[i].corner.x - automatic.bars_group.corner.x));
                CHECK(moved.bars[i].corner.y - moved.bars_group.corner.y ==
                      doctest::Approx(automatic.bars[i].corner.y - automatic.bars_group.corner.y));
            }
            // A place past the window is kept inside it, below the toolbar.
            places.bars.placement = Placement{Anchor::bottom_right, {300, 300}};
            const auto clamped = dotio::hud_layout(application, viewport, width, &controls, places);
            CHECK(clamped.bars_group.left() >= 0);
            CHECK(clamped.bars_group.right() <= viewport.x + 0.01f);
            CHECK(clamped.bars_group.bottom() <= viewport.y + 0.01f);
            CHECK(clamped.bars_group.top() >= SettingsOverlay::toolbar_height);
        }
    }
}

namespace {
/// The rectangle of the first screen element with `card` in the last frame of `session`.
std::optional<kinetra::ui::Rect> shown_rect(const kinetra_lab::Session &session, std::string_view card) {
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card)
            return entry.rect;
    return std::nullopt;
}
} // namespace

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

    // A capture's or the tour's memory reads no saved settings, even over the same store.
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
        const auto hud = dotio::hud_layout(session->application(), runtime.camera.viewport,
                                           [](std::string_view text) { return dotio::hud_text_width(text); });
        const auto &frame = runtime.reader().frame();
        REQUIRE(map.corner.has_value());
        const auto at = [&](Vec2 point) {
            const auto pixel = frame.pixel(int(point.x), int(point.y));
            return std::array{pixel[0], pixel[1], pixel[2]};
        };
        // The map's title bar left of its buttons, and the health bar's right end.
        return std::pair{at({map.opacity.left() - 3, map.corner->top() + 3}),
                         at({hud.bars[0].right() - 3, hud.bars[0].center().y})};
    };
    const auto opaque = pixels(1), faded = pixels(0.3f);
    CHECK_MESSAGE(opaque.first != faded.first, "the map must fade");
    CHECK_MESSAGE(opaque.second != faded.second, "the bars must fade");
}

namespace {
/// A frame of the end-screen cases: 60 a second.
constexpr double end_frame = 1.0 / 60.0;

/// A window of a desktop size for the end-screen cases.
kinetra::Camera2D end_camera() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = dotio::initial_zoom;
    return camera;
}

/// Whether the last frame of `session` showed the end screen.
bool end_screen_shows(const kinetra_lab::Session &session) {
    return std::ranges::any_of(session.explained().entries(),
                               [](const auto &entry) { return entry.card == dotio::end_screen_card; });
}

/// Whether `session` shows its end screen, by what it says and by its registered card alike.
bool end_screen_shows(const dotio::Session &session) {
    const bool registered = end_screen_shows(static_cast<const kinetra_lab::Session &>(session));
    CHECK(registered == (session.end_screen() != nullptr));
    return session.end_screen() != nullptr;
}

/// Ends the round of `session` as an arrow from the left does in a tick.
void die(dotio::Session &session) {
    session.application().simulation().end_round(dotio::DeathCause::arrow, {-1, 0});
}

/// Runs frames of `session` until its end screen shows, at most `limit`; returns how many ran.
int frames_until_end_screen(dotio::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
                            int limit = 240) {
    int frames = 0;
    while (frames < limit && !session.end_screen()) {
        session.advance(end_frame, input.next_frame(), camera);
        ++frames;
    }
    return frames;
}
} // namespace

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
    // 1.0 s of slowing runs about a third of a second of the world, 20 ticks at 60 UPS, with
    // fewer ticks a frame toward the end; then the world stands still.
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

    // Space during the lock does nothing; after it, Space starts the next round.
    const auto resets = world.reset_count();
    session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
    CHECK(world.round_over());
    for (int frame = 0; frame < 30; ++frame)
        session->advance(end_frame, input.next_frame(), camera);
    CHECK(world.round_over());
    CHECK_FALSE(session->application().time().paused());
    session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
    CHECK_FALSE(world.round_over());
    // PLAY AGAIN starts a fresh world on the run's seed (#477): its count of resets starts over.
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

// Cases written by a tester from the contract (#476 step 2b): the settings over the card, the
// session's own reasons for the record, and a second death in one session.
namespace {
/// The notes of the end screen `session` shows, empty without notes; requires the screen.
std::vector<std::string> end_notes(const dotio::Session &session) {
    REQUIRE(session.end_screen());
    for (const auto &section : session.end_screen()->sections)
        if (const auto *lines = std::get_if<kinetra::ui::EndNotes>(&section))
            return lines->lines;
    return {};
}

/// Whether `lines` holds a line containing `part`.
bool mentions(const std::vector<std::string> &lines, std::string_view part) {
    return std::ranges::any_of(
        lines, [part](const std::string &line) { return line.find(part) != std::string::npos; });
}

/// Plays `frames` frames of `session` without input.
void idle(dotio::Session &session, SyntheticInput &input, kinetra::Camera2D &camera, int frames) {
    for (int frame = 0; frame < frames; ++frame)
        session.advance(end_frame, input.next_frame(), camera);
}
} // namespace

TEST_CASE("the settings panel stays closed under Dotio's end screen, and the lock runs on (#1056)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    session->advance(end_frame, input.next_frame(), camera);
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    // Ctrl, which opens the panel during play, and the debug chord open nothing under the card.
    session->advance(end_frame, input.tap(Key::control).next_frame(), camera);
    session->advance(end_frame, input.press(Key::shift).tap(Key::control).next_frame(), camera);
    session->advance(end_frame, input.release(Key::shift).next_frame(), camera);
    CHECK(session->request() == kinetra::SessionRequest::none);
    CHECK_FALSE(session->application().time().paused());
    // The lock ran on: an open panel would have held it and taken Space.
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

namespace {
/// Where LAUNCHER lies on the end screen `session` shows, as its headless frame lays it out.
kinetra::ui::Rect launcher_on(const dotio::Session &session, const kinetra::Camera2D &camera) {
    SyntheticInput none;
    kinetra::ui::FrameState state;
    const auto theme = kinetra::ui::default_theme();
    const kinetra::ui::Frame frame(none.next_frame(), theme, kinetra::DebugMenu::scale(camera.viewport),
                                   state, nullptr);
    return dotio::launcher_layout(frame, {{0, 0}, camera.viewport}, *session.end_screen());
}
} // namespace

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
        // During the lock nothing leaves the screen, nor plays again.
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
    const kinetra::ui::Frame frame(input.next_frame(), theme, kinetra::DebugMenu::scale(camera.viewport),
                                   state, nullptr);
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
    // Paused for a second, then running again: pausing is allowed.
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

    // One single tick, then the run resumes.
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
        // A fresh lock: Space at once does nothing, after half a second it continues.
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
    // The settings panel no longer opens over the card (#1056): its own test above.
    // A click on the guide's `?` turns explain mode on and leaves the card.
    const auto help = kinetra_lab::Guide::help_rect().center();
    session->advance(end_frame, input.move_to(help).click().next_frame(), camera);
    idle(*session, input, camera, 2);
    CHECK_MESSAGE(world.round_over(), "a click on ? does not continue");
    session->advance(end_frame, input.move_to({640, 700}).click().next_frame(), camera);
    CHECK_FALSE(world.round_over());
}

namespace {
/// Plays a round of `frames` frames in a new session over `memory` at the difficulty with index
/// `difficulty`, with INVULNERABLE on throughout when `invulnerable`, dies to an arrow and
/// returns the end screen's card.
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

/// The record of `difficulty` saved in `store`.
std::optional<dotio::Record> saved_record(kinetra_lab::Store &store, dotio::Difficulty difficulty) {
    return dotio::load_records(store).book.best(difficulty);
}

/// Whether `screen` has a notes line `line`.
bool card_says(const kinetra::ui::EndScreen &screen, std::string_view line) {
    return std::ranges::any_of(screen.sections, [line](const auto &section) {
        const auto *notes = std::get_if<kinetra::ui::EndNotes>(&section);
        return notes && std::ranges::find(notes->lines, line) != notes->lines.end();
    });
}
} // namespace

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
        // A first counted round is the record, saved in the run's store.
        const auto first = card_of_round(kinetra_lab::guide_memory(store, "dotio"), medium, 90);
        CHECK(first.badge == "NEW RECORD");
        const auto record = saved_record(*store, medium_difficulty);
        REQUIRE(record.has_value());
        CHECK(record->seconds_survived > 1.0f);
        CHECK(record->date.size() == 10);

        // A new session on the same store, as after a restart, compares a shorter round with it.
        const auto shorter = card_of_round(kinetra_lab::guide_memory(store, "dotio"), medium, 70);
        CHECK(shorter.badge.empty());
        const auto *figures = std::get_if<kinetra::ui::EndFigures>(&shorter.sections.front());
        REQUIRE(figures);
        CHECK(figures->figures[0].comparison == "ties 0:01");
        CHECK(saved_record(*store, medium_difficulty) == record);

        // A longer round with INVULNERABLE does not count: the note, and the book stays.
        const auto cheated = card_of_round(kinetra_lab::guide_memory(store, "dotio"), medium, 150, true);
        CHECK(cheated.badge.empty());
        CHECK(card_says(cheated, "INVULNERABLE was on."));
        CHECK(saved_record(*store, medium_difficulty) == record);

        // A capture's memory over the same store keeps its rounds out of the person's book.
        auto capture = std::make_shared<kinetra_lab::GuideMemory>();
        capture->store = store;
        CHECK(card_of_round(capture, medium, 150).badge == "NEW RECORD");
        CHECK(saved_record(*store, medium_difficulty) == record);

        // Each difficulty has its own record: EASY's first round is a new record of its own.
        const auto easy = card_of_round(kinetra_lab::guide_memory(store, "dotio"), 0, 10);
        CHECK(easy.badge == "NEW RECORD");
        CHECK(saved_record(*store, dotio::Difficulty::easy).has_value());
        CHECK(saved_record(*store, medium_difficulty) == record);
    }
    std::filesystem::remove_all(folder);
}

namespace {
/// Plays `frames` frames of the round `session` runs, with `ups` ticks a second, and lets it die
/// to an arrow; returns its end screen's card.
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

/// The card of a round of `frames` frames in a new session at MEDIUM over the run's `store`.
kinetra::ui::EndScreen medium_card(const std::shared_ptr<kinetra_lab::Store> &store, int frames,
                                   std::uint64_t ups = dotio::Application::real_time_ups) {
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    SyntheticInput input;
    return play_to_card(*session, input, frames, ups);
}

/// The figures of `screen`.
const std::vector<kinetra::ui::EndFigure> &card_figures(const kinetra::ui::EndScreen &screen) {
    const auto *figures = std::get_if<kinetra::ui::EndFigures>(&screen.sections.front());
    REQUIRE(figures);
    return figures->figures;
}

/// Whole seconds of `seconds`, as the card counts them.
long whole(float seconds) {
    return static_cast<long>(seconds);
}
} // namespace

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
/// Where the seed field and NEW lie on `session`'s end screen in `camera`'s window, as its
/// frames pick them without a render (the default theme).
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

/// The seed's figure on `session`'s end screen.
kinetra::ui::EndFigure seed_figure(const dotio::Session &session) {
    REQUIRE(session.end_screen());
    const auto index = dotio::seed_section(*session.end_screen());
    REQUIRE(index);
    return std::get<kinetra::ui::EndFigures>(session.end_screen()->sections[*index]).figures.at(0);
}

/// Ends a round of `session` after a few frames and waits until its card has faded in and its
/// lock is over.
void to_open_card(dotio::Session &session, SyntheticInput &input, kinetra::Camera2D &camera) {
    idle(session, input, camera, 5);
    die(session);
    REQUIRE(frames_until_end_screen(session, input, camera) <= 120);
    idle(session, input, camera, 40);
}

/// Clicks into the seed field of `session`'s card and erases what it holds.
void clear_seed_field(dotio::Session &session, SyntheticInput &input, kinetra::Camera2D &camera) {
    input.move_to(seed_entry(session, camera).field.center()).click();
    session.advance(end_frame, input.next_frame(), camera);
    // The click puts the caret where it lands: to the end first.
    for (int step = 0; step < int(dotio::seed_digits); ++step)
        session.advance(end_frame, input.tap(Key::right).next_frame(), camera);
    for (int erase = 0; erase < int(dotio::seed_digits); ++erase)
        session.advance(end_frame, input.tap(Key::backspace).next_frame(), camera);
}
} // namespace

TEST_CASE("Dotio's end screen shows the run's seed, and PLAY AGAIN plays that maze from its start (#477)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto fresh = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input, fresh_input;
    // A while of play first, so the world is no longer where it started.
    idle(*session, input, camera, 120);
    to_open_card(*session, input, camera);
    CHECK(session->seed() == 42);
    CHECK(seed_figure(*session).value == "42");
    CHECK(seed_figure(*session).comparison == dotio::seed_tip);
    session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK_FALSE(world.round_over());
    CHECK(session->seed() == 42);
    CHECK(world.reset_count() == 0);
    // The same maze from the same start: the run goes as a new session's on that seed.
    for (int frame = 0; frame < 90; ++frame) {
        session->advance(end_frame, input.next_frame(), camera);
        fresh->advance(end_frame, fresh_input.next_frame(), camera);
    }
    const auto &player = world.get_player(), &other = fresh->application().simulation().get_player();
    CHECK(player.body.position.x == other.body.position.x);
    CHECK(player.body.position.y == other.body.position.y);
    CHECK(world.survival_seconds() == fresh->application().simulation().survival_seconds());
    // The next card shows the same seed again.
    to_open_card(*session, input, camera);
    CHECK(seed_figure(*session).value == "42");
}

TEST_CASE("a seed typed on Dotio's end screen plays that maze and shows on the next card (#477)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto camera = end_camera();
    SyntheticInput input;
    to_open_card(*session, input, camera);
    clear_seed_field(*session, input, camera);
    // Typed letters stay out of the game: M opens no map while the field has the keys.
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
    CHECK(seed_figure(*session).value == "1234");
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
        CHECK(seed_figure(*session).comparison == dotio::seed_refusal);
        CHECK(seed_figure(*session).trend == kinetra::ui::Trend::worse);
        // A click on the backdrop, away from the guide's `?`, does not start it either.
        session->advance(end_frame, input.move_to({640, 790}).click().next_frame(), camera);
        CHECK(world.round_over());
    }
    // An edit takes the refusal back; a seed then plays.
    clear_seed_field(*session, input, camera);
    CHECK(seed_figure(*session).comparison == dotio::seed_tip);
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
    CHECK(seed_figure(*session).comparison == dotio::seed_refusal);
    // Once the field has let go of the keys (Enter did), Space plays again; here the refused
    // entry, so it still starts nothing.
    session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
    CHECK(world.round_over());
    // A click on the card while the field has the keys plays what it holds.
    clear_seed_field(*session, input, camera);
    session->advance(end_frame, input.type("7").next_frame(), camera);
    session->advance(end_frame, input.move_to({640, 790}).click().next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK(session->seed() == 7);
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
    // A random seed: 42 again is a chance of one in 4294967296.
    CHECK(session->seed() != 42);
    CHECK(world.reset_count() == 0);
    const auto drawn = session->seed();
    to_open_card(*session, input, camera);
    CHECK(seed_figure(*session).value == std::to_string(drawn));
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
    // Once faded in (0.25 s) the field and NEW show, while the lock (0.5 s) still holds.
    idle(*session, input, camera, 20);
    input.move_to(seed_entry(*session, camera).fresh.center()).click();
    session->advance(end_frame, input.next_frame(), camera);
    CHECK(session->end_screen());
    CHECK(session->seed() == 42);
}

// Written by a tester from the contract and the pull request's decisions (#477), not from the code.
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
    CHECK(session->seed() == 10); // Decimal, not octal.
    to_open_card(*session, input, camera);
    CHECK(seed_figure(*session).value == "10");
}

TEST_CASE("PLAY AGAIN on Dotio's end screen drops the debug menu's tuning for the session's balance (#477)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    const auto settings = world.settings();
    const auto tuning = world.enemy_tuning();
    auto camera = end_camera();
    SyntheticInput input;
    // The debug menu's rows tune the world in place during the round.
    world.settings().active_spawn_limit = settings.active_spawn_limit + 5;
    world.settings().projectile_speed = settings.projectile_speed + 3;
    world.enemy_tuning().strength = tuning.strength + 1;
    to_open_card(*session, input, camera);
    session->advance(end_frame, input.tap(Key::space).next_frame(), camera);
    REQUIRE_FALSE(session->end_screen());
    CHECK(world.settings() == settings);
    CHECK(world.enemy_tuning() == tuning);
}

// Cases written by a tester from the contract (#1056): the panel's gate lifts with the card, a
// held key or button from the lock does not leave, and the card's ways on hold on a second card.
namespace {
/// Whether `session`'s last frame showed the settings panel, by the card of its RESET HUD row.
bool settings_panel_shows(const kinetra_lab::Session &session) {
    return std::ranges::any_of(session.explained().entries(), [](const auto &entry) {
        return !entry.world && entry.card == "dotio.settings.reset_hud";
    });
}
} // namespace

TEST_CASE("under Dotio's end screen Ctrl opens no panel whose EXIT or DIFFICULTY could leave, and after "
          "PLAY AGAIN Ctrl opens it again (#1056)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto camera = end_camera();
    SyntheticInput input;
    // Ctrl opens the panel during play (on its release), and closes it again.
    session->advance(end_frame, input.tap(Key::control).next_frame(), camera);
    idle(*session, input, camera, 1);
    REQUIRE(settings_panel_shows(*session));
    session->advance(end_frame, input.tap(Key::control).next_frame(), camera);
    idle(*session, input, camera, 1);
    REQUIRE_FALSE(settings_panel_shows(*session));
    die(*session);
    REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
    idle(*session, input, camera, 40);
    // Under the card, after the lock: Ctrl, then a click where the open panel's EXIT and its
    // DIFFICULTY stand. Neither may ask to leave the run.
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
            // The click was the card's: PLAY AGAIN. Die again for the next probe.
            die(*session);
            REQUIRE(frames_until_end_screen(*session, input, camera) < 240);
            idle(*session, input, camera, 40);
        }
    }
    // The next round: the card is gone, and Ctrl opens the panel as before.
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
    // Pressed in the card's first frame, held past the lock, released.
    input.press(Key::escape).move_to(launcher.center()).press_button(MouseButton::left);
    idle(*session, input, camera, 60);
    input.release(Key::escape).release_button(MouseButton::left);
    idle(*session, input, camera, 2);
    CHECK(session->request() == kinetra::SessionRequest::none);
    CHECK(world.round_over());
    REQUIRE(session->end_screen() != nullptr);
    // A fresh press leaves.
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
