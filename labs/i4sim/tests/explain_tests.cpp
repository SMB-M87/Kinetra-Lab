#include "../src/cards.h"
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/compare.h"
#include "i4sim/control/picking.h"
#include "i4sim/controller.h"
#include "i4sim/presentation/detail/compare_view.h"
#include "i4sim/presentation/detail/hud.h"
#include "i4sim/presentation/session.h"
#include "i4sim/simulation/event_log_entry.h"
#include "i4sim/simulation/run_report.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/testing/device_words.h"
#include "kinetra_lab/testing/scene_views.h"
#include "kinetra_lab/testing/touch_session.h"

#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using kinetra::Key;
using kinetra::MouseButton;
using kinetra::SyntheticInput;
using kinetra::Vec2;

constexpr Vec2 help_button{kinetra::SettingsOverlay::settings_button_right + 12, 12};

const std::filesystem::path catalog{KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR};

kinetra::Camera2D window() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    return camera;
}

std::size_t unexplained(const kinetra_lab::Session &session) {
    const auto missing = kinetra::ui::unexplained(session.explained(), session.cards());
    for (const auto &entry : missing)
        MESSAGE("no card for '" << entry.card << "' at " << entry.rect.corner.x << ","
                                << entry.rect.corner.y);
    return missing.size();
}

std::size_t count_shown(const kinetra_lab::Session &session, std::string_view card) {
    std::size_t count = 0;
    for (const auto &entry : session.explained().entries())
        count += !entry.world && entry.card == card ? std::size_t{1} : std::size_t{0};
    return count;
}

bool shows(const kinetra_lab::Session &session, std::string_view card) {
    for (const auto &entry : session.explained().entries())
        if (entry.card == card)
            return true;
    return false;
}

void run(kinetra_lab::Session &session, SyntheticInput &input, kinetra::Camera2D &camera, int frames = 3) {
    for (int frame = 0; frame < frames; ++frame)
        session.advance(1.0 / 60, input.next_frame(), camera);
}

void click_card(kinetra_lab::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
                std::string_view card, std::size_t nth = 0) {
    std::optional<Vec2> center;
    std::size_t seen = 0;
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card && seen++ == nth) {
            center = entry.rect.center();
            break;
        }
    INFO(card);
    REQUIRE(center.has_value());
    input.move_to(*center).click();
    run(session, input, camera, 1);
    input.move_to({640, 790});
    run(session, input, camera, 1);
}

std::optional<Vec2> world_point(const kinetra_lab::Session &session, const kinetra::Camera2D &camera,
                                std::string_view prefix) {
    const auto &registry = session.explained();
    for (const auto &entry : registry.entries()) {
        if (!entry.world || !entry.card.starts_with(prefix))
            continue;
        Vec2 sum{};
        const auto points = registry.core(entry);
        for (const auto point : points)
            sum = sum + point;
        const auto screen = camera.world_to_screen(sum / float(points.size()));
        if (screen.x > 500 && screen.x < camera.viewport.x - 20 && screen.y > 60 &&
            screen.y < camera.viewport.y - 120 &&
            !i4sim::start_button(camera.viewport).overlaps({screen, screen}))
            return screen;
    }
    return std::nullopt;
}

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

void toggle_debug_mode(kinetra_lab::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
                       kinetra::Vec2 rest) {
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    kinetra::ViewSettings view;
    const kinetra::SettingsOverlay mirror(kinetra_lab::settings_rows(statistics, debug, frame_times,
                                                                     accessibility, sound, {}, {}, {},
                                                                     kinetra::view_row(view)),
                                          &debug);
    input.tap(kinetra::Key::control);
    run(session, input, camera, 1);
    input.move_to(mirror.row_point(camera.viewport, kinetra_lab::settings_row("DEBUG MODE", 0, true)))
        .click();
    run(session, input, camera, 1);
    input.tap(kinetra::Key::control);
    run(session, input, camera, 1);
    input.move_to(rest);
    run(session, input, camera, 1);
}
}

TEST_CASE("the blueprint screen shows nothing without an explain card") {
    auto session = i4sim::create_session(42, catalog);
    auto camera = window();
    SyntheticInput input;
    run(*session, input, camera);
    CHECK(shows(*session, "i4sim.screen.scene"));
    CHECK(shows(*session, "i4sim.screen.launcher"));
    CHECK(shows(*session, "i4sim.screen.exit"));
    CHECK(unexplained(*session) == 0);
    for (const Key key : kinetra_lab::steering_keys) {
        input.tap(key);
        run(*session, input, camera);
    }
    CHECK_MESSAGE(shows(*session, "i4sim.screen.scene"), "no arrow key and no gamepad button turns the page");
    CHECK_FALSE(shows(*session, "i4sim.screen.blueprint"));
    const auto shelf = kinetra::MenuLayout(camera.viewport, 2 * kinetra::MenuLayout::page_size);
    input.move_to(shelf.previous_page.center()).click();
    run(*session, input, camera);
    CHECK(shows(*session, "i4sim.screen.blueprint"));
    CHECK_FALSE(shows(*session, "i4sim.screen.scene"));
    CHECK(unexplained(*session) == 0);
}

TEST_CASE("a running blueprint shows nothing without an explain card") {
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", true, 200,
                                         std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    SyntheticInput input;
    input.move_to({640, 790});
    run(*session, input, camera);
    CHECK(shows(*session, "i4sim.object.floor"));
    CHECK(shows(*session, "i4sim.object.mover"));
    CHECK(shows(*session, "i4sim.object.producer"));
    CHECK(shows(*session, "i4sim.object.processing"));
    CHECK(shows(*session, "i4sim.hud.time"));
    CHECK(shows(*session, "i4sim.hud.help"));
    CHECK(unexplained(*session) == 0);

    if (!shows(*session, "i4sim.menu.panel")) {
        input.press(Key::shift).tap(Key::control);
        run(*session, input, camera, 1);
        input.release(Key::shift);
        run(*session, input, camera, 1);
    }
    REQUIRE(shows(*session, "i4sim.menu.panel"));
    for (const auto &[section, row] : {std::pair{"i4sim.menu.simulation", "i4sim.menu.running"},
                                       std::pair{"i4sim.menu.motion", "i4sim.menu.speed"},
                                       std::pair{"i4sim.menu.systems", "i4sim.menu.prepare_routes"},
                                       std::pair{"i4sim.menu.layers", "i4sim.layer.grid"}}) {
        if (!shows(*session, row))
            click_card(*session, input, camera, section);
        CHECK_MESSAGE(shows(*session, row), row);
        CHECK(unexplained(*session) == 0);
    }
    REQUIRE(shows(*session, "i4sim.layer.grid"));
    click_card(*session, input, camera, "i4sim.layer.heatmap");
    click_card(*session, input, camera, "i4sim.layer.contact_shapes");
    if (!shows(*session, "i4sim.layer.encounter"))
        click_card(*session, input, camera, "i4sim.layer.aids");
    CHECK(shows(*session, "i4sim.layer.routes"));
    CHECK(shows(*session, "i4sim.layer.seek"));
    CHECK(shows(*session, "i4sim.layer.encounter"));
    CHECK(shows(*session, "i4sim.layer.walls"));
    CHECK(unexplained(*session) == 0);

    click_card(*session, input, camera, "i4sim.menu.motion");
    click_card(*session, input, camera, "i4sim.menu.profile");
    CHECK(unexplained(*session) == 0);
    click_card(*session, input, camera, "i4sim.menu.profile", 4);
    click_card(*session, input, camera, "i4sim.menu.planner");
    CHECK(unexplained(*session) == 0);
    click_card(*session, input, camera, "i4sim.menu.planner");
    click_card(*session, input, camera, "i4sim.menu.traffic");
    for (const std::string_view policy : {"i4sim.menu.corridor_traffic", "i4sim.menu.junction_traffic",
                                          "i4sim.menu.parking_traffic", "i4sim.menu.predictive_pass"})
        click_card(*session, input, camera, policy);
    for (const std::string_view counter :
         {"i4sim.hud.pass", "i4sim.hud.retreat", "i4sim.hud.avoid_limit", "i4sim.hud.park_wait",
          "i4sim.hud.cross_wait", "i4sim.hud.lane_wait", "i4sim.hud.exit"})
        CHECK_MESSAGE(shows(*session, counter), counter);
    CHECK(unexplained(*session) == 0);

    const auto mover = world_point(*session, camera, "i4sim.object.mover");
    REQUIRE(mover.has_value());
    input.move_to(*mover).click();
    run(*session, input, camera);
    CHECK(shows(*session, "i4sim.inspector.panel"));
    CHECK(shows(*session, "i4sim.inspector.lock"));
    const auto producer = world_point(*session, camera, "i4sim.object.producer");
    REQUIRE(producer.has_value());
    input.move_to(*producer).click(MouseButton::right);
    run(*session, input, camera);
    CHECK(shows(*session, "i4sim.hud.producer"));
    CHECK(unexplained(*session) == 0);

    input.move_to({640, 790}).tap(Key::control);
    run(*session, input, camera);
    REQUIRE(shows(*session, "i4sim.settings.panel"));
    CHECK_FALSE(shows(*session, "i4sim.hud.help"));
    CHECK(shows(*session, "i4sim.settings.statistics"));
    CHECK(unexplained(*session) == 0);
}

std::optional<kinetra::ui::Rect> rect_of(const kinetra_lab::Session &session, std::string_view card) {
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card)
            return entry.rect;
    return std::nullopt;
}

TEST_CASE("a first start shows neither a tour nor a hint strip once the blueprint runs (#938)") {
    const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", false, 200, guide);
    auto camera = window();
    SyntheticInput input;
    input.move_to({640, 790});
    run(*session, input, camera);
    REQUIRE(shows(*session, "i4sim.hud.run"));
    input.tap(Key::space);
    run(*session, input, camera, 30);
    CHECK_FALSE(shows(*session, "i4sim.hud.run"));
    CHECK(shows(*session, "i4sim.hud.help"));
    CHECK_FALSE(shows(*session, "i4sim.hud.hints"));
    CHECK(count_shown(*session, "i4sim.object.floor") == 0);
    CHECK_FALSE(shows(*session, "i4sim.menu.panel"));
    CHECK(unexplained(*session) == 0);
    input.move_to(help_button).click();
    run(*session, input, camera, 1);
    input.move_to({640, 790});
    run(*session, input, camera);
    CHECK(count_shown(*session, "i4sim.object.floor") <= 1);
    CHECK_FALSE(shows(*session, "i4sim.menu.panel"));
    CHECK(unexplained(*session) == 0);
}

TEST_CASE("no card and no settings row of i4sim names WASD, the arrow keys, a gamepad or a stick (#1075)") {
    const auto cards = i4sim::i4sim_cards();
    for (const auto &card : cards.cards())
        for (const auto &text : kinetra_lab::testing::texts_of(card)) {
            INFO(card.id << ": " << text);
            CHECK(kinetra_lab::testing::device_words(text).empty());
        }
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    kinetra::ViewSettings view;
    const auto rows = i4sim::settings_panel_rows(statistics, debug, frame_times, accessibility, sound, {},
                                                 kinetra::view_row(view));
    const auto texts = kinetra_lab::testing::texts_of(rows);
    CHECK(std::find(texts.begin(), texts.end(), "SIM CONTROLS") != texts.end());
    for (const auto &text : texts) {
        INFO(text);
        CHECK(kinetra_lab::testing::device_words(text).empty());
    }
}

TEST_CASE("every row of the debug menu has an explain card") {
    const auto cards = i4sim::i4sim_cards();
    const auto check = [&cards](const std::vector<kinetra::DebugEntry> &rows) {
        for (const auto &row : rows) {
            INFO(row.label);
            CHECK(cards.contains(row.card));
        }
    };
    i4sim::FactoryController controller(42, false, 200);
    REQUIRE(controller.load(catalog / "3840x2400.json"));
    for (const std::string_view section : {"SIMULATION", "LAYERS", "MOTION", "TRAFFIC", "SYSTEMS"}) {
        for (const auto &row : controller.menu())
            if (row.label == section && row.depth == 0 && !row.active())
                row.action();
        for (const auto &row : controller.menu())
            if (section == "LAYERS" && row.depth == 1 && row.active && !row.active())
                row.action();
        const auto rows = controller.menu();
        check(rows);
        for (const auto &row : rows)
            if (row.kind == kinetra::DebugEntryKind::group && row.depth > 0) {
                row.action();
                check(controller.menu());
                row.action();
            }
    }
}

TEST_CASE("on touch i4sim shows no loose button and its HUD text stays on screen") {
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{844, 390}, Vec2{390, 844}}) {
        INFO(viewport.x);
        auto session = i4sim::create_session(42, catalog, catalog / "showcase" / "corridor-passing.json",
                                             true, 200, std::make_shared<kinetra_lab::GuideMemory>());
        kinetra::Camera2D camera;
        camera.viewport = viewport;
        SyntheticInput input;
        input.move_to({viewport.x / 2, 30});
        input.touch_tap(1, {viewport.x / 2, 30});
        run(*session, input, camera);
        CHECK(session->device() == kinetra::Device::touch);
        CHECK(unexplained(*session) == 0);
        CHECK(kinetra_lab::testing::shown_areas(i4sim::touch_controls(), viewport).empty());
        CHECK_FALSE(shows(*session, "i4sim.hud.move_stick"));
        const std::string_view text[]{"i4sim.hud.time", "i4sim.hud.running", "i4sim.hud.description"};
        for (const auto &entry : session->explained().entries())
            if (!entry.world && std::ranges::find(text, entry.card) != std::end(text)) {
                INFO(entry.card);
                CHECK(entry.rect.corner.x >= 0);
                CHECK(entry.rect.corner.x + entry.rect.size.x <= viewport.x);
            }
        REQUIRE(rect_of(*session, "i4sim.hud.description").has_value());
    }
}

TEST_CASE("a drag pans by mouse and by touch, no key or gamepad does, and the menu's restart row restarts") {
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", true, 200,
                                         std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    SyntheticInput input;
    input.move_to({640, 30});
    input.touch_tap(1, {640, 30});
    run(*session, input, camera);
    CHECK_FALSE(shows(*session, "i4sim.hud.move_stick"));
    const Vec2 floor{640, 400};
    const auto press = [&](Vec2 at) {
        input.touch_down(2, at);
        run(*session, input, camera, 1);
        input.touch_up(2);
        run(*session, input, camera, 1);
    };
    REQUIRE(session->status().ends_with("| RUNNING"));

    SUBCASE("a finger dragged left pans right") {
        const auto start = camera.position;
        input.touch_down(2, floor);
        run(*session, input, camera, 1);
        input.touch_move(2, floor - Vec2{80, 0});
        run(*session, input, camera, 1);
        input.touch_up(2);
        run(*session, input, camera, 1);
        CHECK(camera.position.x > start.x);
        CHECK(session->device() == kinetra::Device::touch);
    }
    SUBCASE("the mouse dragged left pans right, and a still click pans nothing") {
        input.move_to(floor);
        run(*session, input, camera, 1);
        const auto start = camera.position;
        input.click();
        run(*session, input, camera, 1);
        CHECK(camera.position == start);
        input.press_button(MouseButton::left);
        run(*session, input, camera, 1);
        input.move_to(floor - Vec2{80, 0});
        run(*session, input, camera, 1);
        input.release_button(MouseButton::left);
        run(*session, input, camera, 1);
        CHECK(camera.position.x > start.x);
    }
    SUBCASE("no arrow key, WASD or gamepad button pans the camera") {
        const auto start = camera.position;
        REQUIRE(session->device() == kinetra::Device::touch);
        for (const Key key : kinetra_lab::steering_keys) {
            input.press(key);
            run(*session, input, camera, 10);
            input.release(key);
            run(*session, input, camera, 1);
        }
        CHECK(camera.position == start);
        CHECK_MESSAGE(session->device() == kinetra::Device::touch,
                      "no such key reaches i4sim, so none hides the controls");
    }
    SUBCASE("the toolbar holds no pause button") {
        CHECK_FALSE(rect_of(*session, "i4sim.settings.pause_button").has_value());
    }
    SUBCASE("a tap on RESTART FLOOR restarts the blueprint, which awaits its start") {
        run(*session, input, camera, 30);
        input.tap(Key::shift).tap(Key::control);
        run(*session, input, camera, 2);
        press(kinetra_lab::debug_row_point(camera.viewport, session->debug_rows(), "RESTART FLOOR"));
        CHECK(session->status().ends_with("| PAUSED"));
        CHECK(shows(*session, "i4sim.hud.run"));
    }
}

TEST_CASE("while two runs are compared, RESTART FLOOR restarts both, RUN starts both, and every card points "
          "at what is drawn") {
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{844, 390}, Vec2{390, 844}}) {
        INFO(viewport.x);
        auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", true, 200,
                                             std::make_shared<kinetra_lab::GuideMemory>());
        kinetra::Camera2D camera;
        camera.viewport = viewport;
        SyntheticInput input;
        input.move_to({viewport.x / 2, 30});
        input.touch_tap(1, {viewport.x / 2, viewport.y / 2});
        run(*session, input, camera);
        input.touch_tap(4, i4sim::compare_button_rect().center());
        run(*session, input, camera, 1);
        input.touch_tap(5, i4sim::chooser_layout(viewport).start.center());
        run(*session, input, camera, 30);
        REQUIRE(session->status().find(" | COMPARE ") != std::string::npos);
        CHECK(unexplained(*session) == 0);
        CHECK(shows(*session, "i4sim.compare.view"));
        CHECK(shows(*session, "i4sim.compare.button"));
        CHECK_FALSE(shows(*session, "i4sim.hud.time"));
        CHECK_FALSE(shows(*session, "i4sim.hud.description"));
        input.tap(Key::shift).tap(Key::control);
        run(*session, input, camera, 2);
        input.touch_tap(2, kinetra_lab::debug_row_point(viewport, session->debug_rows(), "RESTART FLOOR"));
        run(*session, input, camera, 1);
        CHECK(session->status().find(" | PAUSED | COMPARE ") != std::string::npos);
        input.tap(Key::shift).tap(Key::control);
        run(*session, input, camera, 2);
        const auto start = rect_of(*session, "i4sim.hud.run");
        REQUIRE(start.has_value());
        input.touch_tap(3, start->center());
        run(*session, input, camera, 10);
        CHECK(session->status().find(" | RUNNING | COMPARE ") != std::string::npos);
        input.touch_tap(6, i4sim::compare_button_rect().center());
        run(*session, input, camera, 1);
        CHECK(session->status().find(" | COMPARE ") == std::string::npos);
        CHECK(session->status().ends_with("| RUNNING"));
    }
}

TEST_CASE("a tap on the debug menu or the inspector reaches nothing, and a tap beside them selects") {
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", false, 200,
                                         std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    SyntheticInput input;
    input.move_to({640, 790});
    run(*session, input, camera);
    std::optional<Vec2> producer;
    for (const auto &entry : session->explained().entries())
        if (entry.world && entry.card == "i4sim.object.producer") {
            Vec2 sum{};
            const auto points = session->explained().core(entry);
            for (const auto point : points)
                sum = sum + point;
            producer = sum / float(points.size());
            break;
        }
    REQUIRE(producer.has_value());
    const auto tap_producer_at = [&](Vec2 at) {
        const Vec2 off = camera.world_to_screen(*producer) - at;
        camera.position.x += off.x / camera.pixels_per_unit;
        camera.position.y -= off.y / camera.pixels_per_unit;
        input.touch_tap(1, at);
        run(*session, input, camera, 2);
    };

    input.tap(Key::shift).tap(Key::control);
    run(*session, input, camera, 2);
    const auto menu = rect_of(*session, "i4sim.menu.panel");
    REQUIRE(menu.has_value());
    tap_producer_at(menu->center());
    CHECK_FALSE_MESSAGE(shows(*session, "i4sim.hud.producer"), "a tap on the debug menu must not select");
    tap_producer_at({menu->corner.x / 2, camera.viewport.y / 2});
    CHECK_MESSAGE(shows(*session, "i4sim.hud.producer"), "a tap beside the debug menu still selects");

    input.tap(Key::shift).tap(Key::control);
    run(*session, input, camera, 2);
    REQUIRE_FALSE(shows(*session, "i4sim.menu.panel"));
    input.move_to({640, 790}).click(MouseButton::left);
    run(*session, input, camera, 1);
    REQUIRE_FALSE(shows(*session, "i4sim.hud.producer"));
    const auto mover = world_point(*session, camera, "i4sim.object.mover");
    REQUIRE(mover.has_value());
    input.move_to(*mover).click();
    run(*session, input, camera, 1);
    input.move_to({640, 790});
    run(*session, input, camera, 1);
    const auto inspector = rect_of(*session, "i4sim.inspector.panel");
    REQUIRE(inspector.has_value());
    tap_producer_at(inspector->center());
    CHECK_FALSE_MESSAGE(shows(*session, "i4sim.hud.producer"), "a tap on the inspector must not select");
    CHECK(shows(*session, "i4sim.inspector.panel"));
}

TEST_CASE("a drag pans by where it began: one from the inspector pans nothing, and one from the floor keeps "
          "the grabbed point under the pointer across the inspector (#1075)") {
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", false, 200,
                                         std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    SyntheticInput input;
    input.move_to({640, 790});
    run(*session, input, camera);
    const auto mover = world_point(*session, camera, "i4sim.object.mover");
    REQUIRE(mover.has_value());
    input.move_to(*mover).click();
    run(*session, input, camera, 1);
    input.move_to({640, 790});
    run(*session, input, camera, 1);
    const auto inspector = rect_of(*session, "i4sim.inspector.panel");
    REQUIRE(inspector.has_value());
    const Vec2 inside = inspector->center();
    const Vec2 floor{inspector->left() - 160, inside.y};
    REQUIRE_FALSE(inspector->contains(floor));
    const Vec2 step = (inside - floor) / 4;

    SUBCASE("a finger from the inspector onto the floor leaves the camera still") {
        const auto start = camera.position;
        input.touch_down(2, inside);
        run(*session, input, camera, 1);
        for (int moved = 1; moved <= 4; ++moved) {
            input.touch_move(2, inside - step * float(moved));
            run(*session, input, camera, 1);
        }
        CHECK(camera.position == start);
        input.touch_up(2);
        run(*session, input, camera, 1);
        CHECK(camera.position == start);
        CHECK(shows(*session, "i4sim.inspector.panel"));
    }
    SUBCASE("the mouse from the inspector onto the floor leaves the camera still") {
        const auto start = camera.position;
        input.move_to(inside).press_button(MouseButton::left);
        run(*session, input, camera, 1);
        for (int moved = 1; moved <= 4; ++moved) {
            input.move_to(inside - step * float(moved));
            run(*session, input, camera, 1);
        }
        input.release_button(MouseButton::left);
        run(*session, input, camera, 1);
        CHECK(camera.position == start);
    }
    SUBCASE("a mouse drag from the floor across the inspector keeps the grabbed point under the pointer") {
        input.move_to(floor);
        run(*session, input, camera, 1);
        const Vec2 grabbed = camera.screen_to_world(floor);
        input.press_button(MouseButton::left);
        run(*session, input, camera, 1);
        for (int moved = 1; moved <= 4; ++moved) {
            const Vec2 at = floor + step * float(moved);
            input.move_to(at);
            run(*session, input, camera, 1);
            const std::string where = inspector->contains(at) ? "over the inspector" : "over the floor";
            INFO("step " << moved << ", " << where);
            CHECK(camera.screen_to_world(at).x == doctest::Approx(grabbed.x));
            CHECK(camera.screen_to_world(at).y == doctest::Approx(grabbed.y));
        }
        input.release_button(MouseButton::left);
        run(*session, input, camera, 1);
    }
    SUBCASE("a finger from the floor across the inspector keeps the grabbed point under it") {
        const Vec2 grabbed = camera.screen_to_world(floor);
        input.touch_down(2, floor);
        run(*session, input, camera, 1);
        for (int moved = 1; moved <= 4; ++moved) {
            const Vec2 at = floor + step * float(moved);
            input.touch_move(2, at);
            run(*session, input, camera, 1);
            const std::string where = inspector->contains(at) ? "over the inspector" : "over the floor";
            INFO("step " << moved << ", " << where);
            CHECK(camera.screen_to_world(at).x == doctest::Approx(grabbed.x));
            CHECK(camera.screen_to_world(at).y == doctest::Approx(grabbed.y));
        }
        input.touch_up(2);
        run(*session, input, camera, 1);
    }
}

TEST_CASE("i4sim's toolbar holds SETTINGS and ?, and DEBUG beside ? in debug mode only (#939)") {
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", true, 200,
                                         std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    constexpr Vec2 rest{640, 790};
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    const std::vector<std::string> two{"i4sim.settings.settings_button", "i4sim.hud.help"},
        three{"i4sim.settings.settings_button", "i4sim.hud.help", "i4sim.settings.debug_button"};
    {
        INFO("i4sim starts in debug mode: three buttons");
        check_toolbar(*session, three);
    }
    toggle_debug_mode(*session, input, camera, rest);
    {
        INFO("DEBUG MODE off: two buttons");
        check_toolbar(*session, two);
        CHECK(unexplained(*session) == 0);
    }
}

TEST_CASE("Space and T change nothing in a running blueprint with DEBUG MODE off, and hold it with it on "
          "(#939)") {
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", true, 200,
                                         std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    constexpr Vec2 rest{640, 790};
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    REQUIRE(session->status().ends_with("| RUNNING"));

    INFO("i4sim starts in debug mode: Space pauses and plays");
    input.tap(Key::space);
    run(*session, input, camera, 1);
    CHECK(session->status().ends_with("| PAUSED"));
    input.tap(Key::space);
    run(*session, input, camera, 1);
    REQUIRE(session->status().ends_with("| RUNNING"));

    INFO("DEBUG MODE off: neither Space, nor T, nor V pauses the run");
    toggle_debug_mode(*session, input, camera, rest);
    REQUIRE(session->status().ends_with("| RUNNING"));
    for (const Key key : {Key::space, Key::t, Key::v}) {
        CAPTURE(static_cast<int>(key));
        input.tap(key);
        run(*session, input, camera, 1);
        CHECK(session->status().ends_with("| RUNNING"));
    }

    INFO("DEBUG MODE on again: T pauses after one tick");
    toggle_debug_mode(*session, input, camera, rest);
    input.tap(Key::t);
    run(*session, input, camera, 1);
    CHECK(session->status().ends_with("| PAUSED"));
}

TEST_CASE(
    "a running blueprint in a window writes each event once, at its own tick, as a run without a window "
    "does (#424)") {
    const auto blueprint = catalog / "showcase" / "predictive-passing.json";
    i4sim::Simulation reference(i4sim::load_blueprint(blueprint), 42);
    if (const auto scenario = i4sim::load_scenario(blueprint))
        i4sim::apply_scenario(*scenario, reference);
    reference.updates_per_second(200);
    reference.record_events(true);
    reference.run();
    for (int tick = 0; tick < 3000 && reference.running(); ++tick)
        reference.tick();
    const auto expected = reference.event_log().events();
    REQUIRE_FALSE(expected.empty());

    kinetra::Log log(kinetra::LogLevel::info);
    const auto &ring = log.add_sink<kinetra::RingLogSink>(100000);
    auto session = i4sim::create_session(42, catalog, blueprint, true, 200,
                                         std::make_shared<kinetra_lab::GuideMemory>());
    session->run_every_due_tick();
    session->attach_log(&log);
    auto camera = window();
    SyntheticInput input;
    input.move_to({640, 790});
    run(*session, input, camera, 600);
    std::vector<kinetra::LogRecord> events;
    for (const auto &record : ring.records())
        if (record.category == i4sim::events_category)
            events.push_back(record);
    REQUIRE_FALSE(events.empty());
    REQUIRE(events.size() <= expected.size());
    for (std::size_t at = 0; at < events.size(); ++at) {
        CAPTURE(at);
        const auto entry = i4sim::log_entry(expected[at]);
        CHECK(events[at].message == entry.message);
        CHECK(events[at].fields == entry.fields);
        CHECK(events[at].time.tick == expected[at].tick);
    }
}

TEST_CASE("the measures between the halves are the run report of each half, refreshed twice a second") {
    i4sim::BlueprintSession leader(42, true, 200);
    REQUIRE(leader.load(catalog / "showcase" / "junction-crossing.json"));
    i4sim::CompareView view;
    view.start(leader, i4sim::CompareChoice::guarantee);
    const auto agree = [&] {
        const auto a = i4sim::run_report(leader.simulation());
        const auto b = i4sim::run_report(view.run()->simulation());
        const auto &measures = view.measures();
        REQUIRE(measures.size() == 5);
        CHECK(measures[0].name == "COMPLETED");
        CHECK(measures[0].a == double(a.completed));
        CHECK(measures[0].b == double(b.completed));
        CHECK_FALSE(measures[0].lower_better);
        CHECK(measures[1].a == double(a.collisions));
        CHECK(measures[1].b == double(b.collisions));
        CHECK(measures[2].a == double(a.contact_ticks));
        CHECK(measures[2].b == double(b.contact_ticks));
        CHECK(measures[3].a == double(a.safety_stops));
        CHECK(measures[3].b == double(b.safety_stops));
        CHECK(measures[4].name == "WAITING %");
        CHECK(measures[4].a == doctest::Approx(100 * a.waiting_share));
        CHECK(measures[4].b == doctest::Approx(100 * b.waiting_share));
        for (std::size_t i = 1; i < measures.size(); ++i)
            CHECK(measures[i].lower_better);
    };
    for (int refresh = 0; refresh < 60; ++refresh) {
        for (int frame = 0; frame < 29; ++frame) {
            leader.advance(1.0 / 60);
            view.advance(leader, 1.0 / 60);
            REQUIRE(view.run()->ticks() == leader.simulation().ticks());
        }
        leader.advance(1.0 / 60);
        view.advance(leader, i4sim::compare_refresh_seconds);
        agree();
    }
    leader.restart();
    view.advance(leader, 1.0 / 60);
    CHECK(view.run()->ticks() == 0);
    agree();
}

TEST_CASE("a goal rejected again while its card fades shows the card afresh for a full hold and fade "
          "(#1173)") {
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", true, 200,
                                         std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    SyntheticInput input;
    input.move_to({640, 790});
    run(*session, input, camera);
    const auto mover = world_point(*session, camera, "i4sim.object.mover");
    REQUIRE(mover.has_value());
    input.move_to(*mover).click(MouseButton::right);
    run(*session, input, camera, 1);
    const auto reject = [&] {
        input.press(Key::shift).move_to({900, 400}).click();
        run(*session, input, camera, 1);
        input.release(Key::shift).move_to({640, 790});
        run(*session, input, camera, 1);
    };
    const auto wait = [&](double seconds) {
        for (double waited = 0; waited < seconds; waited += 0.25)
            session->advance(0.25, input.next_frame(), camera);
    };
    reject();
    REQUIRE(shows(*session, "i4sim.hud.message"));
    wait(2.5);
    reject();
    REQUIRE(shows(*session, "i4sim.hud.message"));
    wait(2);
    CHECK_MESSAGE(shows(*session, "i4sim.hud.message"),
                  "two seconds after the second rejection its card still holds");
}

TEST_CASE("a message splits at its first colon and space only, and only an all-caps part changes case "
          "(#1173)") {
    const auto nested = i4sim::hud_message("GOAL REJECTED: CELL BLOCKED: AISLE 3");
    CHECK(nested.title == "Goal rejected");
    CHECK(nested.detail == "Cell blocked: aisle 3");
    const auto clock = i4sim::hud_message("CELL 3:4 BLOCKED");
    CHECK(clock.title == "Cell 3:4 blocked");
    CHECK(clock.detail.empty());
    const auto written = i4sim::hud_message("UPS must be in 1..1000");
    CHECK(written.title == "UPS must be in 1..1000");
    CHECK(written.detail.empty());
}

TEST_CASE("explain mode explains both standing barriers of a closed aisle, all over the side you see") {
    using kinetra::flip_y;
    constexpr std::string_view aisle_card = "i4sim.object.closed_aisle";
    const i4sim::Simulation plan_of(i4sim::load_blueprint(catalog / "3840x2400.json"), 42);
    const auto &plan = plan_of.floor_plan();
    const auto &grid = plan.grid();
    const float top = i4sim::solid_height(plan_of.blueprint(), i4sim::solid_share::barrier);
    for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(name);
        const auto guide = kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "i4sim");
        guide->chosen_view->mode = view.mode;
        auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", true, 200, guide);
        auto camera = window();
        SyntheticInput input;
        run(*session, input, camera, 40);
        REQUIRE(guide->view == view);
        int closed = 0, looked_at = 0;
        for (int aisle = 0; aisle < grid.width() * grid.height(); aisle += 7) {
            if (!plan.aisle_origin(aisle))
                continue;
            CAPTURE(aisle);
            input.move_to(kinetra_lab::testing::pixel_at(camera, view, flip_y(grid.center(aisle)))).click();
            run(*session, input, camera, 1);
            input.tap(i4sim::bindings()[i4sim::FactoryAction::disrupt].chords.front().front());
            run(*session, input, camera, 2);
            const auto entries = std::ranges::count(session->explained().entries(), aisle_card,
                                                    &kinetra::ui::ExplainEntry::card);
            if (entries == 0)
                continue;
            ++closed;
            const kinetra::SceneCamera eye{camera, view};
            if (view.mode == kinetra::ViewMode::flat) {
                CHECK(entries == 1);
                input.tap(i4sim::bindings()[i4sim::FactoryAction::disrupt].chords.front().front());
                run(*session, input, camera, 2);
                continue;
            }
            for (const auto &[from, to] : i4sim::aisle_barriers(plan, aisle))
                for (const float along : {0.02f, 0.25f, 0.5f, 0.75f, 0.98f})
                    for (const float height : {0.4f * top, top}) {
                        CAPTURE(from.x);
                        CAPTURE(from.y);
                        CAPTURE(along);
                        CAPTURE(height);
                        const Vec2 place = flip_y(from + (to - from) * along);
                        const Vec2 pixel = kinetra_lab::testing::pixel_at(camera, view, place, height);
                        const auto *under = kinetra::ui::explained_at(session->explained(), pixel, eye);
                        if (under && !under->world)
                            continue;
                        ++looked_at;
                        CHECK((under ? under->card : "nothing") == aisle_card);
                    }
            input.tap(i4sim::bindings()[i4sim::FactoryAction::disrupt].chords.front().front());
            run(*session, input, camera, 2);
        }
        CHECK(closed > 2);
        CHECK(looked_at >= (view.mode == kinetra::ViewMode::flat ? 0 : 18 * closed));
    }
}

TEST_CASE("F pressed right after TAB fits the floor in the view that TAB chose, not in one on the way") {
    const auto plan = i4sim::load_blueprint(catalog / "3840x2400.json");
    for (const int tabs : {1, 2})
        for (const int wait : {0, 3, 12, 40}) {
            CAPTURE(tabs);
            CAPTURE(wait);
            const auto guide =
                kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "i4sim");
            auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", false, 200, guide);
            session->run_every_due_tick();
            auto camera = window();
            SyntheticInput input;
            run(*session, input, camera);
            for (int tab = 0; tab < tabs; ++tab) {
                input.tap(Key::tab);
                run(*session, input, camera, 1);
            }
            run(*session, input, camera, wait);
            input.tap(Key::f);
            run(*session, input, camera, 60);
            const auto view = tabs == 1 ? kinetra::angled_view : kinetra::perspective_view;
            REQUIRE(guide->view == view);
            const float producer = i4sim::solid_height(plan, i4sim::solid_share::producer);
            for (const Vec2 corner :
                 {Vec2{0, 0}, Vec2{plan.dimension.x, 0}, Vec2{0, plan.dimension.y}, plan.dimension})
                for (const float height : {0.f, producer}) {
                    const Vec2 at =
                        kinetra_lab::testing::pixel_at(camera, view, kinetra::flip_y(corner), height);
                    CAPTURE(at.x);
                    CAPTURE(at.y);
                    CHECK(kinetra_lab::testing::in_window(camera, at));
                }
        }
}

TEST_CASE("the first picture and the end of a comparison fit the view that TAB chose just before") {
    enum class Fit { first_picture, comparison_ends };
    for (const Fit fit : {Fit::first_picture, Fit::comparison_ends})
        for (const int tabs : {1, 2}) {
            CAPTURE(int(fit));
            CAPTURE(tabs);
            const auto guide =
                kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "i4sim");
            auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", false, 200, guide);
            session->run_every_due_tick();
            auto camera = window();
            SyntheticInput input;
            if (fit == Fit::first_picture) {
                guide->chosen_view->mode = kinetra::view_modes.at(std::size_t(tabs) - 1);
                run(*session, input.tap(Key::tab), camera, 1);
            } else {
                input.tap(Key::c);
                run(*session, input, camera, 1);
                input.tap(Key::enter);
                run(*session, input, camera, 2);
                REQUIRE(session->status().find(" | COMPARE ") != std::string::npos);
                for (int tab = 0; tab < tabs; ++tab)
                    run(*session, input.tap(Key::tab), camera, 1);
                run(*session, input.tap(Key::c), camera, 1);
                REQUIRE(session->status().find(" | COMPARE ") == std::string::npos);
            }
            run(*session, input, camera, 60);
            REQUIRE(guide->view == (tabs == 1 ? kinetra::angled_view : kinetra::perspective_view));
            const auto shown = camera;
            run(*session, input.tap(Key::f), camera, 1);
            CHECK(shown.pixels_per_unit == doctest::Approx(camera.pixels_per_unit));
            CHECK(kinetra::distance(shown.position, camera.position) < 0.01f);
        }
}

TEST_CASE("the contact duration in the HUD keeps the seconds that passed when STEP changes") {
    for (const unsigned rate : {100u, 400u}) {
        CAPTURE(rate);
        i4sim::Blueprint blueprint;
        blueprint.name = "overlapping movers";
        blueprint.dimension = {2400, 1600};
        blueprint.cell_size = {200, 200};
        blueprint.mover_max_extent = 155;
        blueprint.producer_max_queue = 2;
        blueprint.movers = {{"APM4220_1", i4sim::Model::apm4220, {1000, 700}},
                            {"APM4220_2", i4sim::Model::apm4220, {1010, 700}}};
        i4sim::Simulation simulation(blueprint);
        simulation.set_workload(false);
        simulation.toggle_mover(0);
        simulation.toggle_mover(1);
        simulation.run();
        const auto duration = [](const i4sim::Simulation &shown) {
            const auto counters = i4sim::totals_counters(shown, 0);
            const auto found = std::ranges::find(counters, "Duration", &i4sim::HudCounter::name);
            REQUIRE(found != counters.end());
            return found->value;
        };
        REQUIRE(simulation.motion_settings().steps_per_second == 200);
        for (int tick = 0; tick < 400; ++tick)
            simulation.tick();
        REQUIRE(simulation.motion().contact_ticks() == 400);
        CHECK(duration(simulation) == "2.00 s");

        auto settings = simulation.motion_settings();
        settings.steps_per_second = rate;
        simulation.configure_motion(settings);
        CHECK(duration(simulation) == "2.00 s");
        for (unsigned tick = 0; tick < rate; ++tick)
            simulation.tick();
        REQUIRE(simulation.motion().contact_ticks() == 400 + rate);
        CHECK(duration(simulation) == "3.00 s");

        std::stringstream stored;
        i4sim::store_snapshot(stored, simulation);
        auto again = i4sim::restored_snapshot(stored);
        CHECK(duration(again) == "3.00 s");
        for (unsigned tick = 0; tick < rate; ++tick)
            again.tick();
        CHECK(duration(again) == "4.00 s");
    }
}
