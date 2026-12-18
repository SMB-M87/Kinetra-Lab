// Window-free tests of i4sim's explain cards (labs/i4sim/docs/cards.md): the
// blueprint screen and a running blueprint, with every layer, section and traffic policy on,
// a mover and a producer inspected and the settings panel open, show nothing without a card;
// a first start shows neither a tour nor a hint strip.
#include "../src/cards.h"
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/controller.h"
#include "i4sim/presentation/session.h"
#include "i4sim/simulation/event_log_entry.h"
#include "i4sim/simulation/simulation.h"
#include "kinetra_lab/settings.h"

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
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using kinetra::Key;
using kinetra::MouseButton;
using kinetra::SyntheticInput;
using kinetra::Vec2;

/// The center of the `?` button, in the toolbar's help cell right of SETTINGS.
constexpr Vec2 help_button{kinetra::SettingsOverlay::settings_button_right + 12, 12};

const std::filesystem::path catalog{KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR};

kinetra::Camera2D window() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    return camera;
}

/// Every element the last frame of `session` showed without a card of i4sim's.
std::size_t unexplained(const kinetra_lab::Session &session) {
    const auto missing = kinetra::ui::unexplained(session.explained(), session.cards());
    for (const auto &entry : missing)
        MESSAGE("no card for '" << entry.card << "' at " << entry.rect.corner.x << ","
                                << entry.rect.corner.y);
    return missing.size();
}

/// How many screen elements, not world objects, of the last frame of `session` carry `card`:
/// a debug menu row has one.
std::size_t count_shown(const kinetra_lab::Session &session, std::string_view card) {
    std::size_t count = 0;
    for (const auto &entry : session.explained().entries())
        count += !entry.world && entry.card == card ? std::size_t{1} : std::size_t{0};
    return count;
}

/// Whether the last frame of `session` showed an element, or a world object, with `card`.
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

/// Clicks the `nth` screen element with `card` in the last frame of `session`, then moves the
/// pointer away.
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

/// Where on screen the first world object with a card starting with `prefix` lies, away from
/// the debug menu on the left and the RUN button; none when there is none.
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
        // Not under the RUN button in the middle of the screen, which takes a click itself.
        if (screen.x > 500 && screen.x < camera.viewport.x - 20 && screen.y > 60 &&
            screen.y < camera.viewport.y - 120 &&
            !i4sim::start_button(camera.viewport).overlaps({screen, screen}))
            return screen;
    }
    return std::nullopt;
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
void toggle_debug_mode(kinetra_lab::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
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

TEST_CASE("the blueprint screen shows nothing without an explain card") {
    auto session = i4sim::create_session(42, catalog);
    auto camera = window();
    SyntheticInput input;
    run(*session, input, camera);
    // The first page: showcase scenes, which come first.
    CHECK(shows(*session, "i4sim.screen.scene"));
    CHECK(shows(*session, "i4sim.screen.launcher"));
    CHECK(shows(*session, "i4sim.screen.exit"));
    CHECK(unexplained(*session) == 0);
    // Left from the first card wraps to the last page, of blueprints.
    input.tap(Key::left);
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

    // The debug menu, then every section in turn.
    if (!shows(*session, "i4sim.menu.panel")) {
        input.press(Key::shift).tap(Key::control);
        run(*session, input, camera, 1);
        input.release(Key::shift);
        run(*session, input, camera, 1);
    }
    REQUIRE(shows(*session, "i4sim.menu.panel"));
    // Each section with one of its rows, which shows while it is open.
    for (const auto &[section, row] : {std::pair{"i4sim.menu.simulation", "i4sim.menu.running"},
                                       std::pair{"i4sim.menu.motion", "i4sim.menu.speed"},
                                       std::pair{"i4sim.menu.systems", "i4sim.menu.prepare_routes"},
                                       std::pair{"i4sim.menu.layers", "i4sim.layer.grid"}}) {
        if (!shows(*session, row))
            click_card(*session, input, camera, section);
        CHECK_MESSAGE(shows(*session, row), row);
        CHECK(unexplained(*session) == 0);
    }
    // Every layer on, with its parts: HEATMAP and CONTACT SHAPES start off.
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

    // Every traffic policy on, and Reciprocal, so every counter of the HUD shows.
    click_card(*session, input, camera, "i4sim.menu.motion");
    click_card(*session, input, camera, "i4sim.menu.profile");
    CHECK(unexplained(*session) == 0);
    // The list after its heading: IMPROVED, ORIGINAL, RVO, RECIPROCAL.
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

    // A mover inspected, a producer inspected and blocked.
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

    // The frame-time graph and the settings panel.
    input.move_to({640, 790}).tap(Key::control);
    run(*session, input, camera);
    REQUIRE(shows(*session, "i4sim.settings.panel"));
    // The `?` button hides with the toolbar while the panel is open (#936).
    CHECK_FALSE(shows(*session, "i4sim.hud.help"));
    CHECK(shows(*session, "i4sim.settings.statistics"));
    CHECK(unexplained(*session) == 0);
}

/// The rectangle of the first screen element with `card` in the last frame of `session`.
std::optional<kinetra::ui::Rect> rect_of(const kinetra_lab::Session &session, std::string_view card) {
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card)
            return entry.rect;
    return std::nullopt;
}

bool overlap(const kinetra::ui::Rect &a, const kinetra::ui::Rect &b) {
    return a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom();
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
    // `?` turns explain mode on and starts nothing else.
    input.move_to(help_button).click();
    run(*session, input, camera, 1);
    input.move_to({640, 790});
    run(*session, input, camera);
    // At most the card explain mode shows, never a tour's step with its buttons.
    CHECK(count_shown(*session, "i4sim.object.floor") <= 1);
    CHECK_FALSE(shows(*session, "i4sim.menu.panel"));
    CHECK(unexplained(*session) == 0);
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
        // Every layer on, so its parts list too.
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

TEST_CASE("the touch controls have cards and keep clear of the HUD's text") {
    // A large, a phone-landscape and a portrait window, with a scene's description.
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{844, 390}, Vec2{390, 844}}) {
        INFO(viewport.x);
        auto session = i4sim::create_session(42, catalog, catalog / "showcase" / "corridor-passing.json",
                                             true, 200, std::make_shared<kinetra_lab::GuideMemory>());
        kinetra::Camera2D camera;
        camera.viewport = viewport;
        SyntheticInput input;
        // The mouse rests away from the origin, where an empty frame would put the pointer.
        input.move_to({viewport.x / 2, 30});
        run(*session, input, camera);
        CHECK_FALSE(shows(*session, "i4sim.hud.move_stick"));
        // A first touch shows the controls from the next frame.
        input.touch_tap(1, {viewport.x / 2, 30});
        run(*session, input, camera);
        CHECK(session->device() == kinetra::Device::touch);
        CHECK(unexplained(*session) == 0);
        const std::string_view text[]{"i4sim.hud.time", "i4sim.hud.running", "i4sim.hud.description"};
        for (const std::string_view control : {"i4sim.hud.move_stick", "i4sim.hud.restart_button"}) {
            INFO(control);
            const auto shown = rect_of(*session, control);
            REQUIRE(shown.has_value());
            for (const auto &entry : session->explained().entries())
                if (!entry.world && std::ranges::find(text, entry.card) != std::end(text)) {
                    INFO(entry.card);
                    CHECK_FALSE(overlap(*shown, entry.rect));
                    // The HUD's own text stays on screen.
                    CHECK(entry.rect.corner.x >= 0);
                    CHECK(entry.rect.corner.x + entry.rect.size.x <= viewport.x);
                }
        }
        REQUIRE(rect_of(*session, "i4sim.hud.description").has_value());
        // A key hides them again.
        input.tap(Key::w);
        run(*session, input, camera);
        CHECK_FALSE(shows(*session, "i4sim.hud.move_stick"));
    }
}

TEST_CASE("the move stick pans, and the restart button restarts") {
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", true, 200,
                                         std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    SyntheticInput input;
    input.move_to({640, 30});
    input.touch_tap(1, {640, 30});
    run(*session, input, camera);
    const auto stick = rect_of(*session, "i4sim.hud.move_stick");
    const auto restart = rect_of(*session, "i4sim.hud.restart_button");
    REQUIRE(stick.has_value());
    REQUIRE(restart.has_value());
    const auto press = [&](Vec2 at) {
        input.touch_down(2, at);
        run(*session, input, camera, 1);
        input.touch_up(2);
        run(*session, input, camera, 1);
    };
    REQUIRE(session->status().ends_with("| RUNNING"));

    SUBCASE("the move stick pans the camera") {
        const auto start = camera.position;
        input.touch_down(2, stick->center());
        run(*session, input, camera, 1);
        input.touch_move(2, stick->center() + Vec2{stick->size.x / 2, 0});
        run(*session, input, camera, 30);
        input.touch_up(2);
        run(*session, input, camera, 1);
        CHECK_MESSAGE(camera.position.x > start.x, "the stick pushed right must pan right");
        CHECK(session->device() == kinetra::Device::touch);
    }
    SUBCASE("the toolbar holds no pause button") {
        CHECK_FALSE(rect_of(*session, "i4sim.settings.pause_button").has_value());
    }
    SUBCASE("the restart button restarts the blueprint, which awaits its start") {
        run(*session, input, camera, 30);
        press(restart->center());
        CHECK(session->status().ends_with("| PAUSED"));
        CHECK(shows(*session, "i4sim.hud.run"));
    }
}

TEST_CASE("a tap on the debug menu or the inspector reaches nothing, and a tap beside them selects") {
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", false, 200,
                                         std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    SyntheticInput input;
    input.move_to({640, 790});
    run(*session, input, camera);
    // The world position of a producer, which a tap selects: the HUD then shows its line.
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
    // Moves the camera so that the producer lies at screen point `at`, then taps there.
    const auto tap_producer_at = [&](Vec2 at) {
        const Vec2 off = camera.world_to_screen(*producer) - at;
        camera.position.x += off.x / camera.pixels_per_unit;
        camera.position.y -= off.y / camera.pixels_per_unit;
        input.touch_tap(1, at);
        run(*session, input, camera, 2);
    };

    // The debug menu, through its keys.
    input.tap(Key::shift).tap(Key::control);
    run(*session, input, camera, 2);
    const auto menu = rect_of(*session, "i4sim.menu.panel");
    REQUIRE(menu.has_value());
    tap_producer_at(menu->center());
    CHECK_FALSE_MESSAGE(shows(*session, "i4sim.hud.producer"), "a tap on the debug menu must not select");
    tap_producer_at({menu->corner.x / 2, camera.viewport.y / 2});
    CHECK_MESSAGE(shows(*session, "i4sim.hud.producer"), "a tap beside the debug menu still selects");

    // The inspector, of a mover selected by a click; with the menu closed it sits top right.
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
    // A showcase scene whose movers form passing plans within seconds.
    const auto blueprint = catalog / "showcase" / "predictive-passing.json";
    // The run without a window: one tick at a time, every event with the tick it was recorded at.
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
    // Several ticks per frame at 200 updates a second, about 2000 in all.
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
