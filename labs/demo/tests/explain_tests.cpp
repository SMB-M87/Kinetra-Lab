#include "demo/application.h"
#include "demo/presentation/renderer.h"
#include "demo/presentation/session.h"
#include "demo/testing/scenes.h"

#include "kinetra_lab/settings.h"
#include "kinetra_lab/testing/explain_session.h"
#include "kinetra_lab/testing/touch_session.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {
using kinetra::Key;
using kinetra::SyntheticInput;
using kinetra_lab::testing::check_place;
using kinetra_lab::testing::check_toolbar;
using kinetra_lab::testing::click_card;
using kinetra_lab::testing::overlap;
using kinetra_lab::testing::rect_of;
using kinetra_lab::testing::run;
using kinetra_lab::testing::shows;
using kinetra_lab::testing::toggle_debug_mode;
using kinetra_lab::testing::unexplained;

constexpr kinetra::Vec2 help_button{kinetra::SettingsOverlay::settings_button_right + 12, 12};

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
        input.tap(Key::control);
        run(*session, input, camera);
        REQUIRE(shows(*session, "demo.settings.panel"));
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
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    kinetra::ViewSettings view;
    const Overlay mirror(kinetra_lab::settings_rows(statistics, debug, frame_times, accessibility, sound, {},
                                                    {}, {}, kinetra::view_row(view)),
                         &debug);
    input.tap(Key::control);
    run(*session, input, camera, 1);
    input.move_to(mirror.row_point(camera.viewport, kinetra_lab::settings_row("DEBUG MODE", 0, true)))
        .click();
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
        input.move_to(help_button).click();
        run(*session, input, camera, 1);
        input.move_to({640, 400});
        run(*session, input, camera);
        for (const auto &entry : session->explained().entries())
            CHECK(entry.card.rfind("demo.layer.", 0) != 0);
    }
}

namespace {
const kinetra::Body &player_body(const demo::Session &session) {
    const auto &simulation = session.application().simulation();
    return simulation.bodies().world().body(simulation.bodies().player());
}
}

TEST_CASE("the touch controls have cards and clear the statistics") {
    for (const kinetra::Vec2 viewport :
         {kinetra::Vec2{1280, 800}, kinetra::Vec2{800, 400}, kinetra::Vec2{360, 640}}) {
        INFO(viewport.x);
        auto camera = demo::testing::session_camera();
        camera.viewport = viewport;
        SyntheticInput input;
        input.move_to(viewport / 2);
        auto session =
            demo::create_session(8, 42, demo::Scenario::terrain, std::make_shared<demo::GuideMemory>());
        run(*session, input, camera);
        CHECK_FALSE(shows(*session, "demo.hud.move_stick"));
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
        input.tap(Key::w);
        run(*session, input, camera);
        CHECK_FALSE(shows(*session, "demo.hud.move_stick"));
    }
}

TEST_CASE("Demo's touch cards lie on the stick and on each turn button, and the statistics fill the width "
          "between them (#1275)") {
    struct Screen {
        kinetra::Vec2 viewport;
        float scale;
    };
    for (const auto &[viewport, scale] :
         {Screen{{1280, 800}, 1.5f}, Screen{{800, 400}, 1}, Screen{{360, 640}, 0.9f}}) {
        CAPTURE(viewport.x);
        auto camera = demo::testing::session_camera();
        camera.viewport = viewport;
        auto session =
            demo::create_session(8, 42, demo::Scenario::terrain, std::make_shared<demo::GuideMemory>());
        kinetra_lab::testing::TouchSession touch{*session, camera};
        touch.show_controls();
        const float stick = 96 * scale, button = 52 * scale, edge = 24 * scale, gap = 14 * scale;
        const float bottom = viewport.y - edge, right = viewport.x - edge;
        check_place(*session, "demo.hud.move_stick", {{edge, bottom - stick}, {stick, stick}});
        check_place(*session, "demo.hud.turn_right", {{right - button, bottom - button}, {button, button}});
        check_place(*session, "demo.hud.turn_left",
                    {{right - button, bottom - 2 * button - gap}, {button, button}});
        const auto statistics = rect_of(*session, "demo.hud.statistics");
        REQUIRE(statistics.has_value());
        CHECK(statistics->left() == doctest::Approx(edge + stick + 10));
        CHECK(statistics->right() <= right - button - 10 + 0.01f);
    }
}

TEST_CASE("Demo's frame graph has its card in the corner, and under the inspector with room for the "
          "statistics while an agent is selected (#1275)") {
    auto session = demo::create_session(8, 42, demo::Scenario::terrain);
    auto camera = demo::testing::session_camera();
    camera.viewport = {1280, 300};
    SyntheticInput input;
    const kinetra::Vec2 rest{640, 150};
    input.move_to(rest);
    run(*session, input, camera);
    CHECK_FALSE(shows(*session, "demo.hud.frame_times"));
    camera.viewport = {1280, 800};
    input.tap(Key::control);
    run(*session, input, camera, 1);
    click_card(*session, input, camera, "demo.settings.frame_times", rest);
    input.tap(Key::control);
    run(*session, input, camera, 1);
    camera.viewport = {1280, 300};
    run(*session, input, camera);
    CHECK_FALSE(shows(*session, "demo.inspector.panel"));
    check_place(*session, "demo.hud.frame_times", {{1024, 4}, {248, 92}});

    const auto &simulation = session->application().simulation();
    const auto agent = std::ranges::find_if(simulation.population().agents(),
                                            [](const auto &each) { return each.active(); });
    REQUIRE(agent != simulation.population().agents().end());
    camera.viewport = {1280, 800};
    run(*session, input, camera, 1);
    input.move_to(camera.world_to_screen(simulation.bodies().world().body(agent->body()).position)).click();
    run(*session, input, camera, 1);
    input.move_to(rest);
    camera.viewport = {1280, 300};
    run(*session, input, camera, 1);
    const auto inspector = rect_of(*session, "demo.inspector.panel");
    REQUIRE(inspector.has_value());
    CHECK(shows(*session, "demo.inspector.close"));
    CHECK(shows(*session, "demo.inspector.lock"));
    check_place(*session, "demo.hud.frame_times", {{1024, inspector->bottom() + 8}, {248, 92}});
    CHECK(rect_of(*session, "demo.hud.frame_times")->bottom() <= 300 - kinetra_lab::statistics_space);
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

TEST_CASE("the keys move Demo's player and a gamepad button reaches Demo, unlike Evo and i4sim (#1075)") {
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    input.move_to(camera.viewport / 2);
    auto session =
        demo::create_session(8, 42, demo::Scenario::terrain, std::make_shared<demo::GuideMemory>());
    input.touch_tap(1, {camera.viewport.x / 2, camera.viewport.y / 3});
    run(*session, input, camera);
    REQUIRE(session->device() == kinetra::Device::touch);
    input.tap(Key::pad_a);
    run(*session, input, camera);
    CHECK_MESSAGE(session->device() == kinetra::Device::keyboard,
                  "a gamepad button hides the touch controls");
    for (const Key key : {Key::w, Key::up}) {
        INFO(static_cast<int>(key));
        const auto start = player_body(*session).position;
        input.press(key);
        run(*session, input, camera, 30);
        input.release(key);
        run(*session, input, camera, 1);
        CHECK(kinetra::distance(player_body(*session).position, start) > 0.1f);
    }
}

TEST_CASE("a pinch zooms in Debug Mode as the wheel does") {
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    input.move_to(camera.viewport / 2);
    const auto guide = std::make_shared<demo::GuideMemory>();
    auto session = demo::create_session(8, 42, demo::Scenario::terrain, guide);
    run(*session, input, camera);
    const float zoom = camera.pixels_per_unit;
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
    toggle_debug_mode(*session, input, camera, rest, true);
    {
        INFO("DEBUG MODE off: two buttons");
        check_toolbar(*session, two);
        CHECK(unexplained(*session) == 0);
    }
    toggle_debug_mode(*session, input, camera, rest, true);
    {
        INFO("DEBUG MODE on again: three buttons");
        check_toolbar(*session, three);
    }
}

TEST_CASE("on a phone Demo's explain card keeps clear of its touch controls wherever the finger rests" *
          doctest::test_suite("long")) {
    auto camera = demo::testing::session_camera();
    camera.viewport = {844, 390};
    auto session =
        demo::create_session(8, 42, demo::Scenario::terrain, std::make_shared<demo::GuideMemory>());
    kinetra_lab::testing::TouchSession touch{*session, camera};
    touch.show_controls();
    const auto areas = kinetra_lab::testing::shown_areas(demo::touch_controls(), camera.viewport);
    REQUIRE(areas.size() == 3);
    touch.tap_help();
    REQUIRE(session->explaining());
    const auto sweep = kinetra_lab::testing::sweep_explain_cards(touch, areas);
    CHECK(sweep.shown > 0);
    for (const kinetra::Vec2 point : sweep.covering)
        FAIL_CHECK("the card covers a control with the finger at " << point.x << "," << point.y);
}

TEST_CASE("Demo hides its touch controls for digits typed into its debug menu, through the session") {
    auto camera = demo::testing::session_camera();
    auto session =
        demo::create_session(8, 42, demo::Scenario::terrain, std::make_shared<demo::GuideMemory>());
    kinetra_lab::testing::TouchSession touch{*session, camera};
    touch.show_controls();
    REQUIRE(touch.shows("demo.hud.move_stick"));
    const auto seen = kinetra_lab::testing::type_digit_on_debug_row(touch, "demo.hud.move_stick");
    REQUIRE_MESSAGE(seen.shown_with_finger, "the controls show while a finger rests on the menu");
    CHECK_FALSE_MESSAGE(seen.shown_after_digit, "a digit the debug menu kept still hides them");
}

namespace {
demo::RulePlan wave(float at, float every, std::size_t agents, kinetra::Aabb area) {
    return {.at = at, .every = every, .enter = {.agents = agents, .area = area, .stops = {{0, 12}}}};
}

void play(demo::Application &application, double seconds) {
    auto camera = demo::testing::session_camera();
    for (int frame = 0; frame < int(seconds / demo::testing::frame_seconds); ++frame)
        application.advance(demo::testing::frame_seconds, {}, camera);
}
}

TEST_CASE("a ring at the entrance runs out in the last five seconds, with the number of agents (#911)") {
    demo::SceneLayout layout;
    layout.walls = {demo::Wall::box({15, 0}, {1, 1})};
    layout.walls.back().name = "door";
    layout.rules = {{.at = 1, .open = demo::OpenPlan{"door", 2}},
                    wave(8, 6, 7, {{-20, -8}, {-16, -4}}),
                    wave(9, 0, 3, {{16, -8}, {20, -4}})};
    demo::Application application(42, layout, "Rings");
    play(application, 2.5);
    CHECK(demo::entrance_rings(application.simulation()).empty());
    play(application, 3);
    const auto rings = demo::entrance_rings(application.simulation());
    REQUIRE(rings.size() == 2);
    CHECK(rings[0].at.x == doctest::Approx(-18));
    CHECK(rings[0].at.y == doctest::Approx(-6));
    CHECK(rings[0].agents == 7);
    CHECK(rings[0].left == doctest::Approx(0.5).epsilon(0.02));
    CHECK(rings[1].agents == 3);
    CHECK(rings[1].left == doctest::Approx(0.7).epsilon(0.02));
    constexpr auto colors = kinetra::ui::default_theme().colors.categories;
    for (std::size_t group = 0; group < rings.size(); ++group) {
        CHECK(rings[group].color.r == colors[group].r);
        CHECK(rings[group].color.g == colors[group].g);
        CHECK(rings[group].color.b == colors[group].b);
    }
    play(application, 2.6);
    REQUIRE(application.simulation().rules().travellers().size() == 7);
    REQUIRE(demo::entrance_rings(application.simulation()).size() == 1);
    CHECK(demo::entrance_rings(application.simulation())[0].agents == 3);
    play(application, 1.4);
    REQUIRE(demo::entrance_rings(application.simulation()).size() == 1);
    CHECK(demo::entrance_rings(application.simulation())[0].agents == 7);
    CHECK(demo::entrance_rings(application.simulation())[0].left == doctest::Approx(0.9).epsilon(0.02));
}

TEST_CASE("two groups at one entrance show the ring of the sooner one (#911)") {
    demo::SceneLayout layout;
    layout.rules = {wave(5, 0, 4, {{-20, -8}, {-16, -4}}), wave(3, 0, 9, {{-19, -8}, {-15, -4}})};
    demo::Application application(42, layout, "One entrance");
    play(application, 1);
    REQUIRE(demo::entrance_rings(application.simulation()).size() == 1);
    CHECK(demo::entrance_rings(application.simulation())[0].agents == 9);
    play(application, 2.5);
    REQUIRE(demo::entrance_rings(application.simulation()).size() == 1);
    CHECK(demo::entrance_rings(application.simulation())[0].agents == 4);
}

TEST_CASE("Rush Hour's rings, groups and doors have their cards, the door open and shut (#911)") {
    auto session = demo::create_session(0, 42, demo::Scenario::rush_hour);
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    run(*session, input, camera);
    CHECK(shows(*session, "demo.object.entrance"));
    CHECK(shows(*session, "demo.object.door"));
    CHECK_FALSE(shows(*session, "demo.object.group"));
    CHECK(unexplained(*session) == 0);
    run(*session, input, camera, 13 * 60);
    REQUIRE(session->application().simulation().rules().doors().front().open);
    CHECK(shows(*session, "demo.object.group"));
    CHECK(shows(*session, "demo.object.door"));
    CHECK_FALSE(shows(*session, "demo.object.agent"));
    CHECK(unexplained(*session) == 0);
}
