#include "../src/cards.h"
#include "dotio/application.h"
#include "dotio/debug/menu.h"
#include "dotio/difficulty.h"
#include "dotio/presentation/presentation.h"
#include "dotio/presentation/session.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/testing/explain_session.h"
#include "kinetra_lab/testing/menu_ids.h"
#include "kinetra_lab/testing/touch_session.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/debug_steer.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using kinetra::SyntheticInput;
using kinetra::Vec2;
using kinetra_lab::testing::check_place;
using kinetra_lab::testing::check_toolbar;
using kinetra_lab::testing::click_card;
using kinetra_lab::testing::count_shown;
using kinetra_lab::testing::overlap;
using kinetra_lab::testing::rect_of;
using kinetra_lab::testing::run;
using kinetra_lab::testing::shows;
using kinetra_lab::testing::unexplained;

constexpr Vec2 rest{900, 300};

kinetra::Camera2D window() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = dotio::initial_zoom;
    return camera;
}

bool inspect_nearest(dotio::Application &application) {
    const auto player = application.simulation().get_player().body.position;
    const dotio::Enemy *nearest = nullptr;
    for (const auto &enemy : application.simulation().get_enemies())
        if (enemy.is_active && (!nearest || kinetra::length(enemy.body.position - player) <
                                                kinetra::length(nearest->body.position - player)))
            nearest = &enemy;
    if (nearest)
        application.select_enemy(dotio::to_world(nearest->body.position));
    return application.selected_enemy() != nullptr;
}

}

TEST_CASE("each difficulty shows nothing without an explain card" * doctest::test_suite("long")) {
    for (std::size_t difficulty = 0; difficulty < dotio::difficulty_names().size(); ++difficulty) {
        INFO(dotio::difficulty_names()[difficulty]);
        auto session = dotio::create_session(42, difficulty, std::make_shared<kinetra_lab::GuideMemory>());
        auto &application = session->application();
        application.simulation().set_after_death(dotio::AfterDeath::restart);
        auto camera = window();
        SyntheticInput input;
        input.move_to(rest);
        run(*session, input, camera, 600);
        CHECK(unexplained(*session) == 0);
        CHECK(shows(*session, "dotio.object.player"));
        CHECK(shows(*session, "dotio.object.wall"));
        CHECK(shows(*session, "dotio.hud.health"));

        application.debug = true;
        run(*session, input, camera, 1);
        click_card(*session, input, camera, "dotio.settings.debug_button", rest);
        application.statistics = application.frame_times = true;
        for (std::size_t layer = 0; layer < dotio::layer_count; ++layer)
            application.layers.select(static_cast<dotio::Layer>(layer));
        for (const std::string_view section :
             {"dotio.menu.simulation", "dotio.menu.layers", "dotio.menu.enemies", "dotio.menu.spawning",
              "dotio.menu.systems"}) {
            INFO(section);
            if (count_shown(*session, section) > 0 && section != "dotio.menu.simulation")
                click_card(*session, input, camera, section, rest);
            run(*session, input, camera);
            CHECK(unexplained(*session) == 0);
            if (section == "dotio.menu.layers")
                CHECK(shows(*session, "dotio.layer.hiding_hits"));
            if (section == "dotio.menu.systems")
                CHECK(shows(*session, "dotio.menu.clamp_player"));
        }
        CHECK(shows(*session, "dotio.hud.population"));
        CHECK(shows(*session, "dotio.hud.rates"));
        CHECK(shows(*session, "dotio.hud.frame_times"));

        REQUIRE(inspect_nearest(application));
        run(*session, input, camera);
        CHECK(shows(*session, "dotio.inspector.panel"));
        CHECK(shows(*session, "dotio.inspector.close"));
        CHECK(unexplained(*session) == 0);
        application.ghost = true;
        run(*session, input, camera);
        CHECK(unexplained(*session) == 0);

        click_card(*session, input, camera, "dotio.settings.settings_button", rest);
        CHECK(shows(*session, "dotio.settings.panel"));
        CHECK(shows(*session, "dotio.settings.difficulty"));
        CHECK_FALSE(shows(*session, "dotio.hud.help"));
        CHECK(unexplained(*session) == 0);
    }
}

TEST_CASE("a first start shows neither a tour nor a hint strip, and the world runs (#938)") {
    auto session =
        dotio::create_session(42, dotio::default_difficulty, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 120);
    CHECK(shows(*session, "dotio.hud.help"));
    CHECK_FALSE(shows(*session, "dotio.hud.hints"));
    CHECK_FALSE(shows(*session, "dotio.menu.panel"));
    CHECK_FALSE(application.paused());
    CHECK(unexplained(*session) == 0);
    click_card(*session, input, camera, "dotio.hud.help", rest);
    run(*session, input, camera, 60);
    CHECK_FALSE(application.paused());
    CHECK_FALSE(shows(*session, "dotio.menu.panel"));
    CHECK(unexplained(*session) == 0);
}

TEST_CASE("the touch sticks have cards, clear the HUD and outlast the settings panel") {
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{800, 400}, Vec2{360, 640}}) {
        INFO(viewport.x);
        auto session = dotio::create_session(42, dotio::default_difficulty);
        auto &application = session->application();
        application.debug = application.statistics = true;
        kinetra::Camera2D camera;
        camera.viewport = viewport;
        camera.pixels_per_unit = dotio::initial_zoom;
        SyntheticInput input;
        input.move_to({viewport.x / 2, viewport.y / 2});
        run(*session, input, camera);
        CHECK_FALSE(shows(*session, "dotio.hud.move_stick"));
        input.touch_tap(1, {viewport.x / 2, viewport.y / 3});
        run(*session, input, camera);
        CHECK(session->device() == kinetra::Device::touch);
        CHECK(unexplained(*session) == 0);
        const auto move = rect_of(*session, "dotio.hud.move_stick");
        const auto fire = rect_of(*session, "dotio.hud.fire_stick");
        REQUIRE(move.has_value());
        REQUIRE(fire.has_value());
        for (const std::string_view line : {"dotio.hud.health", "dotio.hud.mana", "dotio.hud.bullet_speed",
                                            "dotio.hud.rates", "dotio.hud.population"}) {
            INFO(line);
            if (const auto shown = rect_of(*session, line)) {
                CHECK_FALSE(overlap(*move, *shown));
                CHECK_FALSE(overlap(*fire, *shown));
            }
        }

        const auto tap = [&](std::string_view card) {
            const auto button = rect_of(*session, card);
            INFO(card);
            REQUIRE(button.has_value());
            input.touch_tap(2, button->center());
            run(*session, input, camera);
        };
        tap("dotio.settings.settings_button");
        REQUIRE(shows(*session, "dotio.settings.panel"));
        tap("dotio.settings.resume");
        REQUIRE_FALSE(shows(*session, "dotio.settings.panel"));
        CHECK(session->device() == kinetra::Device::touch);
        REQUIRE(shows(*session, "dotio.hud.fire_stick"));
        auto &player = application.simulation().get_player();
        player.cooldown = 0;
        player.mana = player.max_mana;
        input.touch_down(3, fire->center());
        run(*session, input, camera, 1);
        input.touch_move(3, fire->center() - Vec2{0, fire->size.y / 2});
        run(*session, input, camera, 1);
        CHECK_MESSAGE(player.cooldown > 0, "the FIRE stick must fire after the settings panel");
        input.touch_up(3);
        run(*session, input, camera, 1);
    }
}

TEST_CASE("Dotio's touch cards lie on the sticks, also under a finger beside them, and the bars stand in the "
          "middle between them (#1275)") {
    struct Screen {
        Vec2 viewport;
        float scale;
    };
    for (const auto &[viewport, scale] :
         {Screen{{1280, 800}, 1.5f}, Screen{{800, 400}, 1}, Screen{{360, 640}, 0.9f}}) {
        CAPTURE(viewport.x);
        auto session = dotio::create_session(42, dotio::default_difficulty);
        session->application().debug = session->application().statistics = true;
        auto camera = window();
        camera.viewport = viewport;
        kinetra_lab::testing::TouchSession touch{*session, camera};
        touch.show_controls();
        const float stick = 96 * scale, edge = 24 * scale;
        const float top = viewport.y - edge - stick;
        const auto check_sticks = [&] {
            check_place(*session, "dotio.hud.move_stick", {{edge, top}, {stick, stick}});
            check_place(*session, "dotio.hud.fire_stick", {{viewport.x - edge - stick, top}, {stick, stick}});
        };
        check_sticks();
        const auto health = rect_of(*session, "dotio.hud.health");
        REQUIRE(health.has_value());
        const float grip = dotio::hud_grip_size(viewport);
        CHECK(health->center().x == doctest::Approx((viewport.x + grip) / 2));
        CHECK(health->left() - grip >= edge + stick);
        CHECK(health->right() <= viewport.x - edge - stick);
        for (const std::string_view line : {"dotio.hud.rates", "dotio.hud.population"}) {
            CAPTURE(line);
            const auto shown = rect_of(*session, line);
            REQUIRE(shown.has_value());
            CHECK(shown->bottom() <= top - 10);
        }
        touch.input.touch_down(5, Vec2{edge + stick, top});
        touch.frames(1);
        check_sticks();
        touch.input.touch_up(5);
        touch.frames(1);
    }
}

TEST_CASE("Dotio's frame graph has its card under the inspector with room for the statistics, and back in "
          "the corner while the settings hide the inspector (#1275)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &application = session->application();
    auto camera = window();
    camera.viewport = {1280, 300};
    SyntheticInput input;
    input.move_to({640, 150});
    run(*session, input, camera);
    CHECK_FALSE(shows(*session, "dotio.hud.frame_times"));
    application.debug = application.frame_times = true;
    run(*session, input, camera);
    check_place(*session, "dotio.hud.frame_times", {{1024, 4}, {248, 92}});

    application.simulation().set_after_death(dotio::AfterDeath::restart);
    for (int second = 0; second < 10 && !inspect_nearest(application); ++second)
        run(*session, input, camera, 60);
    REQUIRE(application.selected_enemy());
    run(*session, input, camera, 1);
    const auto inspector = rect_of(*session, "dotio.inspector.panel");
    REQUIRE(inspector.has_value());
    CHECK(shows(*session, "dotio.inspector.close"));
    CHECK(shows(*session, "dotio.inspector.lock"));
    check_place(*session, "dotio.hud.frame_times", {{1024, inspector->bottom() + 8}, {248, 92}});
    CHECK(rect_of(*session, "dotio.hud.frame_times")->bottom() <= 300 - kinetra_lab::statistics_space);

    click_card(*session, input, camera, "dotio.settings.settings_button", {640, 150});
    REQUIRE(shows(*session, "dotio.settings.panel"));
    CHECK_FALSE(shows(*session, "dotio.inspector.panel"));
    check_place(*session, "dotio.hud.frame_times", {{1024, 4}, {248, 92}});
}

TEST_CASE("the keys move Dotio's player and a gamepad button reaches Dotio, unlike Evo and i4sim (#1075)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    input.touch_tap(1, rest);
    run(*session, input, camera);
    REQUIRE(session->device() == kinetra::Device::touch);
    input.tap(kinetra::Key::pad_a);
    run(*session, input, camera);
    CHECK_MESSAGE(session->device() == kinetra::Device::keyboard,
                  "a gamepad button hides the touch controls");
    for (const kinetra::Key key : {kinetra::Key::d, kinetra::Key::right}) {
        INFO(static_cast<int>(key));
        const auto start = application.simulation().get_player().body.position;
        input.press(key);
        run(*session, input, camera, 30);
        input.release(key);
        run(*session, input, camera, 1);
        CHECK(application.simulation().get_player().body.position.x > start.x);
    }
}

TEST_CASE("a seeded run shows the card of every AI state" * doctest::test_suite("long")) {
    auto session = dotio::create_session(42, 0, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    application.debug = true;
    application.invulnerable = true;
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    const std::set<std::string_view> states{"dotio.state.wander", "dotio.state.attack", "dotio.state.pursue",
                                            "dotio.state.recover", "dotio.state.kamikaze"};
    std::set<std::string_view> seen;
    for (int frame = 0; frame < 60 * 240 && seen.size() < states.size(); ++frame) {
        run(*session, input, camera, 1);
        for (const auto &entry : session->explained().entries())
            if (entry.world && states.contains(entry.card))
                seen.insert(*states.find(entry.card));
    }
    for (const auto card : states) {
        INFO(card);
        CHECK(seen.contains(card));
    }
}

TEST_CASE("every row of the debug menu has an explain card") {
    const auto cards = dotio::dotio_cards();
    const auto check = [&cards](const std::vector<kinetra::DebugEntry> &rows) {
        for (const auto &row : rows) {
            INFO(row.label);
            CHECK(cards.contains(row.card));
        }
    };
    dotio::Application application(42, dotio::Difficulty::medium);
    for (std::size_t layer = 0; layer < dotio::layer_count; ++layer)
        application.layers.select(static_cast<dotio::Layer>(layer));
    for (const std::string_view section : {"SIMULATION", "LAYERS", "ENEMIES", "SPAWNING", "SYSTEMS"}) {
        for (const auto &row : application.debug_entries())
            if (row.label == section && row.depth == 0 && !row.active())
                row.action();
        const auto rows = application.debug_entries();
        check(rows);
        for (const auto &row : rows)
            if (row.kind == kinetra::DebugEntryKind::group && row.depth > 0) {
                row.action();
                check(application.debug_entries());
                row.action();
            }
    }
}

TEST_CASE("in every state of the debug menu a row has a card, and a label that Dotio's sections share gets "
          "its own section's card (#1277)") {
    dotio::Application application(42);
    const auto menu = kinetra_lab::testing::menu_ids([&] { return application.debug_entries(); });
    for (const auto &problem : menu.problems)
        FAIL_CHECK(problem);
    CHECK(menu.cards.size() > 30);
    for (const auto &missing : kinetra_lab::testing::rows_without_card(menu, dotio::dotio_cards()))
        FAIL_CHECK(missing);
    using RowCard = std::pair<std::string_view, std::string_view>;
    for (const auto &[row, card] : {RowCard{"dotio.layers.paths.wander", "dotio.layer.wander"},
                                    {"dotio.enemies.wander", "dotio.menu.wander"},
                                    {"dotio.layers.forces.passing", "dotio.layer.passing"},
                                    {"dotio.enemies.passing", "dotio.menu.passing"}}) {
        CAPTURE(row);
        const auto found = menu.cards.find(std::string(row));
        REQUIRE(found != menu.cards.end());
        CHECK(found->second == card);
    }
}

TEST_CASE("Dotio's toolbar holds SETTINGS and ?, and DEBUG beside ? in debug mode only (#939)") {
    auto session = dotio::create_session(42, 0, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    const std::vector<std::string> two{"dotio.settings.settings_button", "dotio.hud.help"},
        three{"dotio.settings.settings_button", "dotio.hud.help", "dotio.settings.debug_button"};
    {
        INFO("Dotio starts without debug mode: two buttons");
        REQUIRE_FALSE(application.debug);
        check_toolbar(*session, two);
    }
    application.debug = true;
    run(*session, input, camera, 1);
    {
        INFO("debug mode on: three buttons");
        check_toolbar(*session, three);
        CHECK(unexplained(*session) == 0);
    }
}

TEST_CASE("Space, T and V change nothing in Dotio's time with debug mode off, and hold it with debug mode "
          "on (#939)") {
    auto session = dotio::create_session(42, 0, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    auto &time = application.time();
    REQUIRE_FALSE(application.debug);
    REQUIRE_FALSE(time.paused());

    INFO("debug mode off: no key reaches the time");
    for (const kinetra::Key key : {kinetra::Key::space, kinetra::Key::t, kinetra::Key::v}) {
        CAPTURE(static_cast<int>(key));
        input.tap(key);
        run(*session, input, camera, 1);
        CHECK_FALSE(time.paused());
        CHECK_FALSE(time.step_pending());
        CHECK(time.speed() == 1.0);
    }

    INFO("debug mode on: the same keys pause, step and slow down");
    application.debug = true;
    input.tap(kinetra::Key::space);
    run(*session, input, camera, 1);
    CHECK(time.paused());
    input.tap(kinetra::Key::v);
    run(*session, input, camera, 1);
    CHECK(time.speed() == 0.5);
    input.tap(kinetra::Key::space);
    run(*session, input, camera, 1);
    CHECK_FALSE(time.paused());
    input.tap(kinetra::Key::t);
    run(*session, input, camera, 1);
    CHECK_MESSAGE(time.paused(), "one tick leaves the run paused");
}

TEST_CASE("explain mode shows the HUD's grips, its opacity buttons and RESET HUD with their cards (#943)") {
    auto camera = window();
    auto session = dotio::create_session(42, dotio::default_difficulty);
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    for (const auto card : {"dotio.hud.map_grip", "dotio.hud.bars_grip", "dotio.hud.map_opacity",
                            "dotio.hud.bars_opacity", "dotio.hud.map_minimize"}) {
        INFO(card);
        CHECK(count_shown(*session, card) == 1);
        CHECK(session->cards().find(card) != nullptr);
    }
    CHECK(unexplained(*session) == 0);
    const auto grip = rect_of(*session, "dotio.hud.bars_grip"),
               fade = rect_of(*session, "dotio.hud.bars_opacity");
    REQUIRE(grip.has_value());
    REQUIRE(fade.has_value());
    CHECK_FALSE(overlap(*grip, *fade));
    CHECK_FALSE(
        overlap(*rect_of(*session, "dotio.hud.map_opacity"), *rect_of(*session, "dotio.hud.map_minimize")));

    input.tap(kinetra::Key::control);
    run(*session, input, camera);
    CHECK(count_shown(*session, "dotio.settings.reset_hud") >= 1);
    CHECK(count_shown(*session, "dotio.hud.map_grip") == 0);
    CHECK(unexplained(*session) == 0);
}

TEST_CASE(
    "a switch through the debug menu in a window is a swap record at the tick and frame it takes effect "
    "before (#424)") {
    kinetra::Log log(kinetra::LogLevel::trace);
    const auto &ring = log.add_sink<kinetra::RingLogSink>(100);
    auto session = dotio::create_session(42, 0, std::make_shared<kinetra_lab::GuideMemory>());
    session->attach_log(&log);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    std::uint64_t ticks = 0, frames = 0;
    const auto frame = [&] {
        session->advance(1.0 / 60, input.next_frame(), camera);
        ticks += application.ticks_run();
        ++frames;
    };
    for (int at = 0; at < 30; ++at)
        frame();
    REQUIRE(ticks > 0);
    application.debug = true;
    frame();
    const auto card = rect_of(*session, "dotio.settings.debug_button");
    REQUIRE(card.has_value());
    input.move_to(card->center()).click();
    frame();
    input.move_to(rest);
    frame();
    const auto click = [&](std::string_view label) {
        input.move_to(kinetra_lab::debug_row_point(camera.viewport, session->debug_rows(), label)).click();
        frame();
    };
    click(kinetra::systems_section);
    for (const auto &record : ring.records())
        CHECK_MESSAGE(record.category != kinetra::swap_category, "opening a section is no swap");
    const auto tick_before = ticks, frame_before = frames;
    click("MOVE ENEMIES");
    std::vector<kinetra::LogRecord> swaps;
    for (const auto &record : ring.records())
        if (record.category == kinetra::swap_category)
            swaps.push_back(record);
    REQUIRE(swaps.size() == 1);
    const auto &swap = swaps.front();
    CHECK(swap.message == "swap");
    CHECK(swap.time == kinetra::LogTime{tick_before, frame_before});
    REQUIRE(swap.fields.size() == 5);
    CHECK(swap.fields[0] == kinetra::LogField("id", std::string("dotio.systems.move_enemies")));
    CHECK(swap.fields[1] == kinetra::LogField("label", std::string("MOVE ENEMIES")));
    CHECK(swap.fields[2] == kinetra::LogField("op", std::string("action")));
    CHECK(swap.fields[3] == kinetra::LogField("old", true));
    CHECK(swap.fields[4] == kinetra::LogField("new", false));
}

namespace {
kinetra::Camera2D dotio_camera(Vec2 viewport) {
    kinetra::Camera2D camera;
    camera.viewport = viewport;
    camera.pixels_per_unit = dotio::initial_zoom;
    return camera;
}
}

TEST_CASE("on a phone Dotio's explain card keeps clear of its touch sticks wherever the finger rests" *
          doctest::test_suite("long")) {
    auto session =
        dotio::create_session(42, dotio::default_difficulty, std::make_shared<kinetra_lab::GuideMemory>());
    kinetra_lab::testing::TouchSession touch{*session, dotio_camera({844, 390})};
    touch.show_controls();
    const auto areas = kinetra_lab::testing::shown_areas(dotio::touch_controls(), touch.camera.viewport);
    REQUIRE(areas.size() == 2);
    touch.tap_help();
    REQUIRE(session->explaining());
    const auto sweep = kinetra_lab::testing::sweep_explain_cards(touch, areas);
    CHECK(sweep.shown > 0);
    for (const Vec2 point : sweep.covering)
        FAIL_CHECK("the card covers a stick with the finger at " << point.x << "," << point.y);
}

TEST_CASE("Dotio hides its touch sticks for digits typed into its debug menu") {
    auto session =
        dotio::create_session(42, dotio::default_difficulty, std::make_shared<kinetra_lab::GuideMemory>());
    kinetra_lab::testing::TouchSession touch{*session, dotio_camera({1280, 800})};
    touch.show_controls();
    REQUIRE(touch.shows("dotio.hud.move_stick"));
    const auto seen = kinetra_lab::testing::type_digit_on_debug_row(touch, "dotio.hud.move_stick");
    REQUIRE_MESSAGE(seen.shown_with_finger, "the sticks show while a finger rests on the menu");
    CHECK_FALSE_MESSAGE(seen.shown_after_digit, "a digit the debug menu kept still hides them");
}
