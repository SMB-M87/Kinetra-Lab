// Window-free tests of Demo's explain cards (labs/demo/docs/cards.md): every scene,
// with its debug menu, inspector and settings panel, shows nothing without a card, the
// tour starts by itself only in Learn's first scene, and it leaves the debug mode off.
#include "demo/application.h"
#include "demo/presentation/session.h"
#include "demo/testing/scenes.h"

#include "kinetra_lab/settings.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {
using kinetra::Key;
using kinetra::SyntheticInput;

/// The center of the `?` button, right of the toolbar's time controls.
constexpr kinetra::Vec2 help_button{kinetra::SettingsOverlay::time_controls_right + 12, 12};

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

/// Presses the Skip button of the tour the last frame of `session` showed, on step card `card`:
/// the last element registered with that card, since the tour registers its buttons last and
/// Skip after Next.
void skip_tour(demo::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
               std::string_view card) {
    const kinetra::ui::ExplainEntry *skip = nullptr;
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card)
            skip = &entry;
    REQUIRE(skip != nullptr);
    input.move_to(skip->rect.center()).click();
    run(session, input, camera, 1);
    input.move_to({0, 0});
}

/// How many screen elements of the last frame of `session` carry card `card`: a debug menu row
/// has one, a tour step on that card adds its card and buttons.
std::size_t count_shown(const demo::Session &session, std::string_view card) {
    std::size_t count = 0;
    for (const auto &entry : session.explained().entries())
        count += !entry.world && entry.card == card ? std::size_t{1} : std::size_t{0};
    return count;
}

/// Presses Next on the tour step on `card` in the last frame of `session`: the element
/// registered just before Skip, the last one with that card.
void next_step(demo::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
               std::string_view card) {
    std::vector<const kinetra::ui::ExplainEntry *> step;
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card)
            step.push_back(&entry);
    REQUIRE(step.size() >= 2);
    input.move_to(step[step.size() - 2]->rect.center()).click();
    run(session, input, camera, 1);
    input.move_to({0, 0});
    run(session, input, camera, 1);
}
} // namespace

TEST_CASE("a tour in a scene without agents skips the layers only agents draw") {
    // Gravity has no agents: after VELOCITY comes COLLISION SHAPES, not FORCES (#752).
    auto gravity = demo::create_session(8, 42, demo::Scenario::gravity);
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    run(*gravity, input, camera);
    next_step(*gravity, input, camera, "demo.layer.velocity");
    CHECK(count_shown(*gravity, "demo.layer.collision_shapes") > 1);
    CHECK(count_shown(*gravity, "demo.layer.forces") <= 1);

    // A scene with agents keeps every step: after VELOCITY comes FORCES.
    auto doorway =
        demo::create_session(8, 42, demo::Scenario::doorway, std::make_shared<demo::GuideMemory>());
    SyntheticInput doorway_input;
    run(*doorway, doorway_input, camera);
    doorway_input.move_to(help_button).click();
    run(*doorway, doorway_input, camera, 1);
    doorway_input.move_to({0, 0});
    run(*doorway, doorway_input, camera);
    REQUIRE(count_shown(*doorway, "demo.layer.velocity") > 1);
    next_step(*doorway, doorway_input, camera, "demo.layer.velocity");
    CHECK(count_shown(*doorway, "demo.layer.forces") > 1);
}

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
        // An agent selected for the inspector, the debug menu shown and explain mode on. The
        // agent first: `?` starts the tour, whose card could lie over the agent.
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

TEST_CASE("with the debug mode off, the tour switches neither it nor a layer on") {
    // #935: the LAYERS steps turned the debug mode and their layers on without the menu.
    auto session =
        demo::create_session(8, 42, demo::Scenario::doorway, std::make_shared<demo::GuideMemory>());
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    run(*session, input, camera);
    const auto paths_drawn = [&session] { return session->status().find("| paths ON") != std::string::npos; };
    REQUIRE(paths_drawn());
    // DEBUG MODE off in the settings panel, found through a panel with the same Lab rows.
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    const kinetra::SettingsOverlay mirror(
        kinetra_lab::settings_rows(statistics, debug, frame_times, accessibility, sound, {"LINE"}, {"LINE"}));
    input.tap(Key::control);
    run(*session, input, camera, 1);
    input.move_to(mirror.row_point(camera.viewport, kinetra_lab::settings_row("DEBUG MODE"))).click();
    run(*session, input, camera, 1);
    input.tap(Key::control);
    run(*session, input, camera, 1);
    input.move_to({0, 0});
    run(*session, input, camera);
    REQUIRE_FALSE(paths_drawn());
    REQUIRE_FALSE(shows(*session, "demo.settings.debug_button"));

    input.move_to(help_button).click();
    run(*session, input, camera, 1);
    input.move_to({0, 0});
    run(*session, input, camera);
    std::size_t steps = 0;
    for (const auto *card :
         {"demo.layer.velocity", "demo.layer.forces", "demo.layer.aids", "demo.layer.paths",
          "demo.layer.collision_shapes", "demo.layer.active_agents", "demo.layer.home_range"}) {
        INFO(card);
        REQUIRE(count_shown(*session, card) > 1);
        CHECK_FALSE(paths_drawn());
        CHECK_FALSE(shows(*session, "demo.settings.debug_button"));
        CHECK_FALSE(shows(*session, "demo.menu.panel"));
        next_step(*session, input, camera, card);
        ++steps;
    }
    CHECK(steps == 7);
    // DONE ended the tour, with the debug mode still off.
    CHECK(count_shown(*session, "demo.layer.home_range") <= 1);
    CHECK_FALSE(paths_drawn());
    CHECK_FALSE(shows(*session, "demo.menu.panel"));
}

TEST_CASE("the tour starts by itself in Gravity and shows the layers") {
    auto session = demo::create_session(8, 42, demo::Scenario::gravity);
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    run(*session, input, camera);
    // The first step opened the LAYERS section, so its target, the VELOCITY row, is on screen.
    bool velocity = false;
    for (const auto &entry : session->explained().entries())
        velocity = velocity || (!entry.world && entry.card == "demo.layer.velocity");
    CHECK(velocity);
    CHECK(unexplained(*session) == 0);
}

TEST_CASE("Space, T and V and the toolbar's buttons by click and tap hold Demo's time, and are explained") {
    using Overlay = kinetra::SettingsOverlay;
    auto session = demo::create_session(8, 42, demo::Scenario::terrain);
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    run(*session, input, camera);
    const auto paused = [&session] { return session->status().find("| PAUSED") != std::string::npos; };
    REQUIRE_FALSE(paused());
    for (const std::string_view card :
         {"demo.settings.pause_button", "demo.settings.step_button", "demo.settings.speed_button"})
        CHECK_MESSAGE(shows(*session, card), card);
    CHECK(unexplained(*session) == 0);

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

    constexpr float y = Overlay::toolbar_height / 2;
    const kinetra::Vec2 pause{(Overlay::debug_button_right + Overlay::pause_button_right) / 2, y},
        speed{(Overlay::step_button_right + Overlay::time_controls_right) / 2, y};
    input.move_to(pause).click();
    run(*session, input, camera, 1);
    CHECK_MESSAGE(!paused(), "a click on the toolbar's pause button plays");
    input.touch_tap(1, speed);
    run(*session, input, camera, 1);
    CHECK_MESSAGE(session->status().find("running 1/4x |") != std::string::npos, "a tap slows down");
    input.touch_tap(1, pause);
    run(*session, input, camera, 1);
    CHECK_MESSAGE(paused(), "a tap on the pause button pauses");
    CHECK_MESSAGE(session->status().find(" walking") == std::string::npos,
                  "a press on a time control reached the world");
}

TEST_CASE("the tour does not start by itself in Terrain") {
    auto session = demo::create_session(8, 42, demo::Scenario::terrain);
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    run(*session, input, camera);
    for (const auto &entry : session->explained().entries())
        CHECK(entry.card.rfind("demo.layer.", 0) != 0);
}

TEST_CASE("the tour starts by itself once per run, however often Gravity starts") {
    const auto guide = std::make_shared<demo::GuideMemory>();
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    auto first = demo::create_session(8, 42, demo::Scenario::gravity, guide);
    run(*first, input, camera);
    CHECK(shows(*first, "demo.layer.velocity"));
    CHECK_FALSE(guide->tour_due);
    // Back to the launcher and into Gravity again: a new session, the same run.
    auto again = demo::create_session(8, 42, demo::Scenario::gravity, guide);
    run(*again, input, camera);
    for (const auto &entry : again->explained().entries())
        CHECK(entry.card.rfind("demo.layer.", 0) != 0);
}

TEST_CASE("a hint that went stays gone in the run's next session") {
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    auto fresh = demo::create_session(8, 42, demo::Scenario::terrain);
    run(*fresh, input, camera);
    CHECK(shows(*fresh, "demo.hud.hints"));
    // The ids of the session's hints by hand; the Skip test below takes them from the session,
    // so it notices a hint added later.
    const auto guide = std::make_shared<demo::GuideMemory>();
    guide->hints.gone = {"move", "explain", "select", "debug", "zoom"};
    auto later = demo::create_session(8, 42, demo::Scenario::terrain, guide);
    run(*later, input, camera);
    CHECK_FALSE(shows(*later, "demo.hud.hints"));
}

TEST_CASE("the move hint goes once the keys move the player") {
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    const auto guide = std::make_shared<demo::GuideMemory>();
    auto session = demo::create_session(8, 42, demo::Scenario::terrain, guide);
    run(*session, input, camera);
    CHECK_FALSE(kinetra::ui::hint_gone(guide->hints, "move"));
    input.press(Key::w);
    run(*session, input, camera);
    input.release(Key::w);
    run(*session, input, camera);
    CHECK(kinetra::ui::hint_gone(guide->hints, "move"));
}

TEST_CASE("a click the debug menu takes leaves the move hint") {
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    const auto guide = std::make_shared<demo::GuideMemory>();
    auto session = demo::create_session(8, 42, demo::Scenario::terrain, guide);
    input.tap(Key::shift).tap(Key::control);
    run(*session, input, camera);
    const kinetra::ui::ExplainEntry *menu = nullptr;
    for (const auto &entry : session->explained().entries())
        if (entry.card == "demo.menu.panel")
            menu = &entry;
    REQUIRE(menu != nullptr);
    input.move_to(menu->rect.center()).click();
    run(*session, input, camera);
    CHECK_FALSE(kinetra::ui::hint_gone(guide->hints, "move"));
}

TEST_CASE("Skip in the tour ends the hints and the tour for the rest of the run") {
    const auto guide = std::make_shared<demo::GuideMemory>();
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    auto gravity = demo::create_session(8, 42, demo::Scenario::gravity, guide);
    run(*gravity, input, camera);
    REQUIRE(shows(*gravity, "demo.layer.velocity"));
    skip_tour(*gravity, input, camera, "demo.layer.velocity");
    run(*gravity, input, camera);
    CHECK_FALSE(shows(*gravity, "demo.hud.hints"));
    CHECK_FALSE(guide->tour_due);
    // The run's next scene shows neither the hints nor the tour.
    auto terrain = demo::create_session(8, 42, demo::Scenario::terrain, guide);
    run(*terrain, input, camera);
    CHECK_FALSE(shows(*terrain, "demo.hud.hints"));
}

TEST_CASE("a tour skipped after ? in another scene does not start by itself in Gravity") {
    const auto guide = std::make_shared<demo::GuideMemory>();
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    auto terrain = demo::create_session(8, 42, demo::Scenario::terrain, guide);
    run(*terrain, input, camera);
    input.move_to(help_button).click();
    run(*terrain, input, camera);
    REQUIRE(shows(*terrain, "demo.layer.velocity"));
    skip_tour(*terrain, input, camera, "demo.layer.velocity");
    CHECK_FALSE(guide->tour_due);
    auto gravity = demo::create_session(8, 42, demo::Scenario::gravity, guide);
    run(*gravity, input, camera);
    for (const auto &entry : gravity->explained().entries())
        CHECK(entry.card.rfind("demo.layer.", 0) != 0);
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

TEST_CASE("the touch controls have cards and clear the statistics and the hint strip") {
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
            for (const std::string_view line : {"demo.hud.statistics", "demo.hud.hints"}) {
                INFO(line);
                const auto other = rect_of(*session, line);
                REQUIRE(other.has_value());
                CHECK_FALSE(overlap(*shown, *other));
            }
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
    CHECK(kinetra::ui::hint_gone(guide->hints, "move"));
    CHECK(session->device() == kinetra::Device::touch);

    const float angle = player_body(*session).angle;
    input.touch_down(3, left->center());
    run(*session, input, camera, 30);
    input.touch_up(3);
    run(*session, input, camera, 1);
    CHECK_MESSAGE(player_body(*session).angle > angle + 0.01f, "the < button held must turn the player left");
}

TEST_CASE("a pinch zooms in Debug Mode as the wheel does and ends the zoom hint") {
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
    CHECK(kinetra::ui::hint_gone(guide->hints, "zoom"));
}
