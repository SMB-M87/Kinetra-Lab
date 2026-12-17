// Window-free tests of Demo's explain cards (labs/demo/docs/cards.md): every scene,
// with its debug menu, inspector and settings panel, shows nothing without a card, and a first
// start shows neither a tour nor a hint strip.
#include "demo/application.h"
#include "demo/presentation/session.h"
#include "demo/testing/scenes.h"

#include "kinetra_lab/settings.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {
using kinetra::Key;
using kinetra::SyntheticInput;

/// The center of the `?` button, in the toolbar's help cell right of SETTINGS.
constexpr kinetra::Vec2 help_button{kinetra::SettingsOverlay::settings_button_right + 12, 12};

/// Every element the last frame of `session` showed without a card of Demo's.
std::size_t unexplained(const demo::Session &session) {
    const auto missing = kinetra::ui::unexplained(session.explained(), session.cards());
    for (const auto &entry : missing)
        MESSAGE("no card for '" << entry.card << "' at " << entry.rect.corner.x << ","
                                << entry.rect.corner.y);
    return missing.size();
}

/// Whether the last frame of `session` showed an element with card `card`.
bool shows(const demo::Session &session, std::string_view card) {
    for (const auto &entry : session.explained().entries())
        if (entry.card == card)
            return true;
    return false;
}

/// Advances `session` `frames` frames with `input`'s next frame each.
void run(demo::Session &session, SyntheticInput &input, kinetra::Camera2D &camera, int frames = 3) {
    for (int frame = 0; frame < frames; ++frame)
        session.advance(1.0 / 60, input.next_frame(), camera);
}

/// The screen elements of the last frame of `session` on the toolbar's row from its left edge
/// to where the DEBUG cell ends, left to right (#939).
std::vector<kinetra::ui::ExplainEntry> toolbar(const kinetra_lab::Session &session) {
    using Overlay = kinetra::SettingsOverlay;
    std::vector<kinetra::ui::ExplainEntry> cells;
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.rect.corner.y < Overlay::toolbar_height &&
            entry.rect.corner.x < Overlay::debug_button_right)
            cells.push_back(entry);
    std::ranges::sort(cells, {}, [](const kinetra::ui::ExplainEntry &entry) { return entry.rect.corner.x; });
    return cells;
}

/// Checks that the toolbar of the last frame of `session` (toolbar()) holds the buttons with
/// `cards`, in that order, side by side and none past the DEBUG cell (#939).
void check_toolbar(const kinetra_lab::Session &session, const std::vector<std::string> &cards) {
    const auto cells = toolbar(session);
    std::string shown, expected;
    for (const auto &cell : cells)
        shown += cell.card + " ";
    for (const auto &card : cards)
        expected += card + " ";
    CHECK(shown == expected);
    for (std::size_t index = 1; index < cells.size(); ++index)
        CHECK(cells[index - 1].rect.corner.x + cells[index - 1].rect.size.x <= cells[index].rect.corner.x);
    if (!cells.empty())
        CHECK(cells.back().rect.corner.x + cells.back().rect.size.x <=
              kinetra::SettingsOverlay::debug_button_right);
}

/// Switches DEBUG MODE in the settings panel of `session`, which Control opens and closes, and
/// rests the pointer at `rest`.
void toggle_debug_mode(demo::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
                       kinetra::Vec2 rest) {
    // A panel with the same rows lays them out where the session's panel does.
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    const kinetra::SettingsOverlay mirror(
        kinetra_lab::settings_rows(statistics, debug, frame_times, accessibility, sound, {}, {}), &debug);
    input.tap(kinetra::Key::control);
    run(session, input, camera, 1);
    input.move_to(mirror.row_point(camera.viewport, kinetra_lab::settings_row("DEBUG MODE"))).click();
    run(session, input, camera, 1);
    input.tap(kinetra::Key::control);
    run(session, input, camera, 1);
    input.move_to(rest);
    run(session, input, camera, 1);
}
} // namespace

TEST_CASE("every scene shows nothing without an explain card") {
    for (std::size_t index = 0; index < demo::scenario_labels().size(); ++index) {
        const auto scenario = demo::scenario_at(index);
        INFO(demo::scenario_label(scenario));
        auto session = demo::create_session(8, 42, scenario);
        auto camera = demo::testing::session_camera();
        SyntheticInput input;
        input.move_to({640, 400});
        run(*session, input, camera);
        CHECK(session->explained().entries().size() > 1);
        CHECK(unexplained(*session) == 0);
        // An agent selected for the inspector, the debug menu shown and explain mode on.
        bool agents = false;
        for (const auto &agent : session->application().simulation().population().agents())
            if (agent.active()) {
                const auto &world = session->application().simulation().bodies().world();
                input.move_to(camera.world_to_screen(world.body(agent.body()).position)).click();
                agents = true;
                break;
            }
        run(*session, input, camera, 1);
        input.tap(Key::shift).tap(Key::control);
        run(*session, input, camera, 1);
        input.move_to(help_button).click();
        run(*session, input, camera);
        if (agents)
            REQUIRE(shows(*session, "demo.inspector.panel"));
        REQUIRE(shows(*session, "demo.menu.panel"));
        CHECK(unexplained(*session) == 0);
        // The settings panel.
        input.tap(Key::control);
        run(*session, input, camera);
        REQUIRE(shows(*session, "demo.settings.panel"));
        // The `?` button hides with the toolbar while the panel is open (#936).
        CHECK_FALSE(shows(*session, "demo.hud.help"));
        CHECK(unexplained(*session) == 0);
    }
}

TEST_CASE("Space, T and V hold Demo's time in debug mode only, and the toolbar has no time buttons (#939)") {
    using Overlay = kinetra::SettingsOverlay;
    auto session = demo::create_session(8, 42, demo::Scenario::terrain);
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    run(*session, input, camera);
    const auto paused = [&session] { return session->status().find("| PAUSED") != std::string::npos; };
    REQUIRE_FALSE(paused());
    for (const std::string_view card :
         {"demo.settings.pause_button", "demo.settings.step_button", "demo.settings.speed_button"})
        CHECK_FALSE_MESSAGE(shows(*session, card), card);
    CHECK(unexplained(*session) == 0);

    INFO("Demo starts in debug mode: the keys hold the time");
    input.tap(Key::space);
    run(*session, input, camera, 1);
    CHECK(paused());
    input.tap(Key::space);
    run(*session, input, camera, 1);
    CHECK_FALSE(paused());
    input.tap(Key::t);
    run(*session, input, camera, 1);
    CHECK_MESSAGE(paused(), "one tick leaves the scene paused");
    input.tap(Key::v);
    run(*session, input, camera, 1);
    CHECK(session->status().find("PAUSED 1/2x |") != std::string::npos);
    input.tap(Key::space);
    run(*session, input, camera, 1);
    REQUIRE_FALSE(paused());

    INFO("with DEBUG MODE switched off in the settings panel, the keys change nothing");
    // A panel with the same rows lays them out where the session's panel does.
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    const Overlay mirror(
        kinetra_lab::settings_rows(statistics, debug, frame_times, accessibility, sound, {}, {}), &debug);
    input.tap(Key::control);
    run(*session, input, camera, 1);
    input.move_to(mirror.row_point(camera.viewport, kinetra_lab::settings_row("DEBUG MODE"))).click();
    run(*session, input, camera, 1);
    input.tap(Key::control);
    run(*session, input, camera, 1);
    const std::string status = session->status();
    for (const Key key : {Key::space, Key::t, Key::v}) {
        input.tap(key);
        run(*session, input, camera, 1);
    }
    CHECK_FALSE(paused());
    CHECK_MESSAGE(session->status().find("1/2x") != std::string::npos, "V left the speed at 1/2");
    CHECK(status.find("1/2x") != std::string::npos);
}

TEST_CASE("a first start shows neither a tour nor a hint strip, in Learn's first scene or elsewhere (#938)") {
    for (const auto scenario : {demo::Scenario::gravity, demo::Scenario::terrain}) {
        INFO(demo::scenario_label(scenario));
        auto session = demo::create_session(8, 42, scenario, std::make_shared<demo::GuideMemory>());
        auto camera = demo::testing::session_camera();
        SyntheticInput input;
        input.move_to({640, 400});
        run(*session, input, camera);
        CHECK(shows(*session, "demo.hud.help"));
        for (const auto &entry : session->explained().entries()) {
            CHECK(entry.card.rfind("demo.layer.", 0) != 0);
            CHECK(entry.card != "demo.hud.hints");
        }
        CHECK_FALSE(session->explained().entries().empty());
        // `?` turns explain mode on and starts nothing else: no layer card comes up.
        input.move_to(help_button).click();
        run(*session, input, camera, 1);
        input.move_to({640, 400});
        run(*session, input, camera);
        for (const auto &entry : session->explained().entries())
            CHECK(entry.card.rfind("demo.layer.", 0) != 0);
    }
}

namespace {
/// The screen rectangle of the last element of `session`'s last frame with card `card`.
std::optional<kinetra::ui::Rect> rect_of(const demo::Session &session, std::string_view card) {
    std::optional<kinetra::ui::Rect> found;
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card)
            found = entry.rect;
    return found;
}

bool overlap(const kinetra::ui::Rect &a, const kinetra::ui::Rect &b) {
    return a.corner.x < b.corner.x + b.size.x && b.corner.x < a.corner.x + a.size.x &&
           a.corner.y < b.corner.y + b.size.y && b.corner.y < a.corner.y + a.size.y;
}

/// The player's body in `session`'s simulation.
const kinetra::Body &player_body(const demo::Session &session) {
    const auto &simulation = session.application().simulation();
    return simulation.bodies().world().body(simulation.bodies().player());
}
} // namespace

TEST_CASE("the touch controls have cards and clear the statistics") {
    // A large, a phone-landscape and a portrait window.
    for (const kinetra::Vec2 viewport :
         {kinetra::Vec2{1280, 800}, kinetra::Vec2{800, 400}, kinetra::Vec2{360, 640}}) {
        INFO(viewport.x);
        auto camera = demo::testing::session_camera();
        camera.viewport = viewport;
        SyntheticInput input;
        // The mouse rests away from the origin, where an empty frame would put the pointer.
        input.move_to(viewport / 2);
        auto session =
            demo::create_session(8, 42, demo::Scenario::terrain, std::make_shared<demo::GuideMemory>());
        run(*session, input, camera);
        CHECK_FALSE(shows(*session, "demo.hud.move_stick"));
        // A first touch shows the controls from the next frame.
        input.touch_tap(1, {viewport.x / 2, viewport.y / 3});
        run(*session, input, camera);
        CHECK(session->device() == kinetra::Device::touch);
        CHECK(unexplained(*session) == 0);
        for (const std::string_view control :
             {"demo.hud.move_stick", "demo.hud.turn_left", "demo.hud.turn_right"}) {
            INFO(control);
            const auto shown = rect_of(*session, control);
            REQUIRE(shown.has_value());
            const auto statistics = rect_of(*session, "demo.hud.statistics");
            REQUIRE(statistics.has_value());
            CHECK_FALSE(overlap(*shown, *statistics));
        }
        // A key hides them again.
        input.tap(Key::w);
        run(*session, input, camera);
        CHECK_FALSE(shows(*session, "demo.hud.move_stick"));
    }
}

TEST_CASE("the move stick moves the player and the turn buttons turn it") {
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    input.move_to(camera.viewport / 2);
    const auto guide = std::make_shared<demo::GuideMemory>();
    auto session = demo::create_session(8, 42, demo::Scenario::terrain, guide);
    input.touch_tap(1, {camera.viewport.x / 2, camera.viewport.y / 3});
    run(*session, input, camera);
    const auto stick = rect_of(*session, "demo.hud.move_stick");
    const auto left = rect_of(*session, "demo.hud.turn_left");
    REQUIRE(stick.has_value());
    REQUIRE(left.has_value());

    const auto start = player_body(*session).position;
    input.touch_down(2, stick->center());
    run(*session, input, camera, 1);
    input.touch_move(2, stick->center() + kinetra::Vec2{stick->size.x / 2, 0});
    run(*session, input, camera, 30);
    input.touch_up(2);
    run(*session, input, camera, 1);
    CHECK_MESSAGE(player_body(*session).position.x > start.x + 0.1f,
                  "the move stick pushed right must move the player right");
    CHECK(session->device() == kinetra::Device::touch);

    const float angle = player_body(*session).angle;
    input.touch_down(3, left->center());
    run(*session, input, camera, 30);
    input.touch_up(3);
    run(*session, input, camera, 1);
    CHECK_MESSAGE(player_body(*session).angle > angle + 0.01f, "the < button held must turn the player left");
}

TEST_CASE("a pinch zooms in Debug Mode as the wheel does") {
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    input.move_to(camera.viewport / 2);
    const auto guide = std::make_shared<demo::GuideMemory>();
    auto session = demo::create_session(8, 42, demo::Scenario::terrain, guide);
    run(*session, input, camera);
    const float zoom = camera.pixels_per_unit;
    // Two fingers in the window's middle that spread apart.
    const kinetra::Vec2 middle = camera.viewport / 2;
    input.touch_down(1, middle - kinetra::Vec2{40, 0}).touch_down(2, middle + kinetra::Vec2{40, 0});
    run(*session, input, camera, 1);
    input.touch_move(1, middle - kinetra::Vec2{160, 0}).touch_move(2, middle + kinetra::Vec2{160, 0});
    run(*session, input, camera, 1);
    input.touch_up(1).touch_up(2);
    run(*session, input, camera, 30);
    CHECK_MESSAGE(camera.pixels_per_unit > zoom, "spreading two fingers must zoom in");
}

TEST_CASE("Demo's toolbar holds SETTINGS and ?, and DEBUG beside ? in debug mode only (#939)") {
    auto session = demo::create_session(8, 42, demo::Scenario::terrain);
    auto camera = demo::testing::session_camera();
    const kinetra::Vec2 rest = camera.viewport / 2.0f;
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    const std::vector<std::string> two{"demo.settings.settings_button", "demo.hud.help"},
        three{"demo.settings.settings_button", "demo.hud.help", "demo.settings.debug_button"};
    {
        INFO("Demo starts in debug mode: three buttons");
        check_toolbar(*session, three);
    }
    toggle_debug_mode(*session, input, camera, rest);
    {
        INFO("DEBUG MODE off: two buttons");
        check_toolbar(*session, two);
        CHECK(unexplained(*session) == 0);
    }
    toggle_debug_mode(*session, input, camera, rest);
    {
        INFO("DEBUG MODE on again: three buttons");
        check_toolbar(*session, three);
    }
}
