#include "demo/application.h"
#include "demo/input/picking.h"
#include "demo/presentation/renderer.h"
#include "demo/presentation/session.h"
#include "demo/testing/scenes.h"

#include "kinetra_lab/guide.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/testing/explain_session.h"
#include "kinetra_lab/testing/scene_views.h"
#include "kinetra_lab/testing/touch_session.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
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
    CHECK(rings[0].at.x == doctest::Approx(-18.1));
    CHECK(rings[0].at.y == doctest::Approx(-6.1));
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

namespace {
std::vector<std::size_t> enter_in_their_rings(demo::Simulation simulation, double seconds) {
    std::vector<std::size_t> groups;
    for (int ticks = 0; ticks < int(seconds / double(demo::testing::tick)); ++ticks) {
        CAPTURE(ticks);
        const auto rings = demo::entrance_rings(simulation);
        const auto inside = simulation.rules().travellers().size();
        simulation.update(demo::testing::tick, {});
        const auto travellers = simulation.rules().travellers();
        REQUIRE(travellers.size() >= inside);
        const auto entered = travellers.subspan(inside);
        if (entered.empty())
            continue;
        REQUIRE_FALSE(rings.empty());
        const auto &ring = rings.front();
        CHECK(ring.agents == entered.size());
        const auto place = [&](const demo::Traveller &traveller) {
            return simulation.bodies().body(traveller.body).position;
        };
        kinetra::Aabb stood{place(entered.front()), place(entered.front())};
        for (const auto &traveller : entered)
            stood = stood.merged({place(traveller), place(traveller)});
        CHECK(distance(ring.at, stood.center()) < 0.01f);
        CHECK(std::ranges::any_of(entered, [&](const demo::Traveller &traveller) {
            return distance(ring.at, place(traveller)) < demo::EntranceRing::radius;
        }));
        groups.push_back(entered.size());
    }
    return groups;
}
}

TEST_CASE("a ring lies where its group stands in the tick it enters (#911)") {
    using Groups = std::vector<std::size_t>;
    CHECK(enter_in_their_rings(demo::Simulation(0, 42, demo::Scenario::rush_hour), 4.5) == Groups{10, 6});
    const kinetra::Aabb wide{{-18, -8}, {18, 8}};
    demo::SceneLayout layout;
    layout.rules = {wave(1, 0, 7, wide)};
    CHECK(enter_in_their_rings(demo::Simulation(layout, 42, "Wide"), 1.5) == Groups{7});
    layout.walls = {demo::Wall::box({-17, 0}, {2, 9})};
    CHECK(enter_in_their_rings(demo::Simulation(layout, 42, "A wall in it"), 1.5) == Groups{7});
}

TEST_CASE("a small and a large group at one entrance show the ring of the sooner one (#911)") {
    const auto shown = [](const kinetra::Aabb &area, float small, float large) {
        demo::SceneLayout layout;
        layout.rules = {wave(small, 0, 1, area), wave(large, 0, 12, area)};
        return demo::entrance_rings(demo::Simulation(layout, 42, "One entrance"));
    };
    const kinetra::Aabb narrow{{-20, -8}, {-16, -4}}, wide{{-20, -8}, {20, 8}};
    for (const bool small_first : {true, false}) {
        CAPTURE(small_first);
        const float small = small_first ? 2.f : 3.f, large = small_first ? 3.f : 2.f;
        const auto one = shown(narrow, small, large);
        REQUIRE(one.size() == 1);
        CHECK(one.front().agents == (small_first ? 1u : 12u));
        const auto apart = shown(wide, small, large);
        REQUIRE(apart.size() == 2);
        CHECK(distance(apart[0].at, apart[1].at) >= 2 * demo::EntranceRing::radius);
    }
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

TEST_CASE("a group's color goes by its place among the groups, and the ninth starts over (#911)") {
    demo::SceneLayout layout;
    layout.walls = {demo::Wall::box({15, 0}, {1, 1})};
    layout.walls.back().name = "door";
    const kinetra::Aabb area{{-20, -8}, {-16, -4}};
    for (int group = 0; group < 9; ++group) {
        layout.rules.push_back(wave(10, 0, 1, area));
        if (group % 3 == 1)
            layout.rules.push_back({.at = 1, .open = demo::OpenPlan{"door", 2}});
    }
    const demo::Application application(42, layout, "Nine groups");
    const auto &rules = application.simulation().rules();
    constexpr auto colors = kinetra::ui::default_theme().colors.categories;
    std::size_t group = 0;
    for (std::size_t rule = 0; rule < rules.rules().size(); ++rule) {
        if (rules.rules()[rule].open)
            continue;
        CAPTURE(group);
        const auto color = demo::group_color(rules, rule);
        const auto expected = colors[group % 8];
        CHECK(color.r == expected.r);
        CHECK(color.g == expected.g);
        CHECK(color.b == expected.b);
        ++group;
    }
    CHECK(group == 9);
}

TEST_CASE("a ring only runs out, from five seconds before its group until the group is in (#911)") {
    demo::SceneLayout layout;
    layout.rules = {wave(6, 8, 2, {{-20, -8}, {-16, -4}})};
    layout.rules.front().times = 2;
    layout.rules.front().enter.leave = false;
    demo::Application application(42, layout, "Two times");
    auto camera = demo::testing::session_camera();
    constexpr int rate = 120;
    REQUIRE(rate * demo::testing::frame_seconds == doctest::Approx(1));
    for (int ticks = 0; ticks < 20 * rate; ++ticks) {
        CAPTURE(ticks);
        const auto rings = demo::entrance_rings(application.simulation());
        const auto inside = application.simulation().rules().travellers().size();
        const int next = ticks <= 6 * rate ? 6 * rate : 14 * rate;
        const int left = next - ticks;
        REQUIRE(inside == (ticks > 14 * rate ? 4u : ticks > 6 * rate ? 2u : 0u));
        if (left < 0 || left > 5 * rate + 1)
            REQUIRE(rings.empty());
        else if (left < 5 * rate) {
            REQUIRE(rings.size() == 1);
            REQUIRE(std::abs(rings.front().left - float(left) / (5 * rate)) < 0.001f);
        }
        application.advance(demo::testing::frame_seconds, {}, camera);
    }
}

TEST_CASE("a ring hides only behind a sooner one that shows, and not at a diameter apart (#911)") {
    const auto entrance = [](float x) { return kinetra::Aabb{{x - 1, -8}, {x + 1, -4}}; };
    const auto shown = [](const std::vector<demo::RulePlan> &rules) {
        demo::SceneLayout layout;
        layout.rules = rules;
        const demo::Application application(42, layout, "Entrances");
        std::vector<std::size_t> agents;
        for (const auto &ring : demo::entrance_rings(application.simulation()))
            agents.push_back(ring.agents);
        std::ranges::sort(agents);
        return agents;
    };
    CHECK(shown({wave(4, 0, 1, entrance(-4)), wave(3, 0, 2, entrance(-2)), wave(2, 0, 3, entrance(0))}) ==
          std::vector<std::size_t>{1, 3});
    CHECK(shown({wave(4, 0, 1, entrance(-3)), wave(3, 0, 2, entrance(0))}) == std::vector<std::size_t>{1, 2});
    CHECK(shown({wave(4, 0, 1, entrance(-2.75f)), wave(3, 0, 2, entrance(0))}) ==
          std::vector<std::size_t>{2});
}

TEST_CASE("a run restored in the middle of a countdown shows the same rings and colors (#911)") {
    demo::Application application(0, 42, demo::Scenario::rush_hour);
    play(application, 8);
    std::stringstream stored;
    application.simulation().store(stored);
    const auto again = demo::Simulation::restored(stored);
    const auto before = demo::entrance_rings(application.simulation());
    const auto after = demo::entrance_rings(again);
    REQUIRE(before.size() == 2);
    REQUIRE(after.size() == before.size());
    for (std::size_t i = 0; i < before.size(); ++i) {
        CHECK(after[i].at == before[i].at);
        CHECK(after[i].left == before[i].left);
        CHECK(after[i].agents == before[i].agents);
        CHECK(after[i].color.r == before[i].color.r);
        CHECK(after[i].color.g == before[i].color.g);
        CHECK(after[i].color.b == before[i].color.b);
    }
}

namespace {
struct Watched {
    std::shared_ptr<kinetra_lab::GuideMemory> memory = std::make_shared<kinetra_lab::GuideMemory>();
    std::unique_ptr<demo::Session> session;
    kinetra::Camera2D camera = demo::testing::session_camera();
    SyntheticInput input;

    explicit Watched(kinetra::SceneView view, const demo::SceneLayout &layout) {
        memory->view = view;
        session = demo::create_session(42, layout, "Watched", memory);
        session->run_every_due_tick();
    }
    const demo::Simulation &simulation() const { return session->application().simulation(); }
    std::string card(kinetra::Vec2 pixel) const {
        const auto *entry = kinetra::ui::explained_at(session->explained(), pixel,
                                                      kinetra::SceneCamera{camera, memory->view});
        return entry ? entry->card : "";
    }
    bool shows_around(kinetra::Vec2 pixel, kinetra::BodyHandle body) const {
        const kinetra::SceneCamera eye{camera, memory->view};
        return eye.view().mode == kinetra::ViewMode::flat ||
               std::ranges::all_of(std::array<kinetra::Vec2, 4>{{{4, 0}, {-4, 0}, {0, 4}, {0, -4}}},
                                   [&](kinetra::Vec2 off) {
                                       return demo::pointed_at(simulation(), eye, pixel + off).body == body;
                                   });
    }
};
}

TEST_CASE("an agent in or behind an open door has the group's card, in every view (#911)") {
    demo::SceneLayout layout;
    layout.player = {-12, -8};
    layout.walls = {demo::Wall::box({0, 0}, {2.25f, 0.35f})};
    layout.walls.back().name = "door";
    layout.rules = {{.at = 0.25f, .open = demo::OpenPlan{"door", 20}},
                    {.at = 0.5f, .enter = {.agents = 6, .area = {{-2, -5}, {2, -2}}, .stops = {{0, 9}}}}};
    for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(name);
        Watched watched(view, layout);
        run(*watched.session, watched.input, watched.camera, 40);
        std::map<std::string, int> cards;
        for (int step = 0; step < 40; ++step) {
            run(*watched.session, watched.input, watched.camera, 5);
            const auto &door = watched.simulation().rules().doors().front();
            REQUIRE(door.open);
            for (const auto &traveller : watched.simulation().rules().travellers()) {
                const auto at = watched.simulation().bodies().body(traveller.body).position;
                if (std::abs(at.x - door.body.position.x) > door.body.half_extents.x || std::abs(at.y) > 1.5f)
                    continue;
                for (float height = 0.2f; height < 1; height += 0.2f) {
                    const auto pixel =
                        kinetra_lab::testing::pixel_at(watched.camera, watched.memory->view, at, height);
                    if (watched.shows_around(pixel, traveller.body))
                        ++cards[watched.card(pixel)];
                }
            }
        }
        CHECK(cards["demo.object.group"] > 20);
        CHECK(cards["demo.object.door"] == 0);
    }
}

TEST_CASE("the shut door, the walls, the ring and the player in Rush Hour each have their card (#911)") {
    for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(name);
        Watched watched(view, demo::builtin_layout(demo::Scenario::rush_hour));
        run(*watched.session, watched.input, watched.camera, 30);
        const auto &simulation = watched.simulation();
        const auto &door = simulation.rules().doors().front();
        const auto card = [&](kinetra::Vec2 at, float height) {
            return watched.card(
                kinetra_lab::testing::pixel_at(watched.camera, watched.memory->view, at, height));
        };
        REQUIRE_FALSE(door.open);
        const float wall = demo::height_of(door.body, false);
        CHECK(card(door.body.position, wall) == "demo.object.door");
        CHECK(card({-0.25f, 0}, wall) == "demo.object.obstacle");
        const auto rings = demo::entrance_rings(simulation);
        REQUIRE_FALSE(rings.empty());
        for (const auto &ring : rings) {
            CHECK(card(ring.at, 0) == "demo.object.entrance");
            CHECK(card(ring.at + kinetra::Vec2{1.7f, 0}, 0) != "demo.object.entrance");
        }
        const auto &player = simulation.bodies().body(simulation.bodies().player());
        CHECK(card(player.position, demo::height_of(player, true)) == "demo.object.player");
    }
}
