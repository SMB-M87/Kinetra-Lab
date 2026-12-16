// Window-free tests of i4sim's explain cards (labs/i4sim/docs/cards.md): the
// blueprint screen and a running blueprint, with every layer, section and traffic policy on,
// a mover and a producer inspected and the settings panel open, show nothing without a card;
// the tour starts once the first blueprint runs, shows what each step is about, and leaves the
// debug mode as it found it.
#include "../src/cards.h"
#include "i4sim/controller.h"
#include "i4sim/presentation/session.h"
#include "kinetra_lab/settings.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>

#include <doctest/doctest.h>

#include <algorithm>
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

/// The center of the `?` button, right of the toolbar's time controls.
constexpr Vec2 help_button{kinetra::SettingsOverlay::time_controls_right + 12, 12};

const std::filesystem::path catalog{KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR};

kinetra::Camera2D window() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    return camera;
}

/// A guide memory whose tour and hints already went, so neither covers what a test clicks.
std::shared_ptr<kinetra_lab::GuideMemory> quiet_guide() {
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    guide->tour_due = false;
    guide->hints.gone = {"explain", "select", "debug", "traffic"};
    return guide;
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
/// a debug menu row has one, a tour step on that card adds its card and buttons.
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

/// Presses Next on the tour step on `card`: the element registered just before Skip, the last
/// one with that card.
void next_step(kinetra_lab::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
               std::string_view card) {
    std::vector<Vec2> step;
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card)
            step.push_back(entry.rect.center());
    INFO(card);
    REQUIRE(step.size() >= 2);
    input.move_to(step[step.size() - 2]).click();
    run(session, input, camera, 1);
    input.move_to({640, 790});
    run(session, input, camera, 1);
}

/// The tour's steps, as the session lists them, and how many screen elements each shows with
/// its card besides the tour's own: the row, counter or panel it outlines.
struct Step {
    std::string_view card;
    std::size_t outlined;
};
constexpr Step tour[]{{"i4sim.object.floor", 0},    {"i4sim.layer.paths", 1},
                      {"i4sim.layer.heatmap", 1},   {"i4sim.layer.forces", 1},
                      {"i4sim.layer.aids", 1},      {"i4sim.layer.borders", 1},
                      {"i4sim.menu.traffic", 1},    {"i4sim.menu.predictive_pass", 1},
                      {"i4sim.inspector.panel", 1}, {"i4sim.hud.contacts", 1}};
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
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", true, 200, quiet_guide());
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

TEST_CASE("the hint strip stays clear of every HUD line") {
    // Each blueprint with its tour gone and its hints still showing, in a large and a small
    // window: a scene's description, and a producer inspected on a factory floor.
    for (const auto &[blueprint, line] :
         {std::pair{catalog / "showcase" / "corridor-passing.json", "i4sim.hud.description"},
          std::pair{catalog / "3840x2400.json", "i4sim.hud.producer"}})
        for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{640, 400}}) {
            const std::string where = std::string(line) + " at " + std::to_string(int(viewport.x));
            INFO(where);
            auto guide = std::make_shared<kinetra_lab::GuideMemory>();
            guide->tour_due = false;
            auto session = i4sim::create_session(42, catalog, blueprint, true, 200, guide);
            kinetra::Camera2D camera;
            camera.viewport = viewport;
            SyntheticInput input;
            input.move_to({viewport.x / 2, 30});
            run(*session, input, camera);
            if (const auto producer = world_point(*session, camera, "i4sim.object.producer")) {
                input.move_to(*producer).click(MouseButton::right);
                run(*session, input, camera);
                input.move_to({viewport.x / 2, 30});
                run(*session, input, camera);
            }
            const auto hints = rect_of(*session, "i4sim.hud.hints");
            const auto shown = rect_of(*session, line);
            REQUIRE(hints.has_value());
            REQUIRE(shown.has_value());
            CHECK_FALSE(overlap(*hints, *shown));
            for (const std::string_view statistics : {"i4sim.hud.time", "i4sim.hud.running"})
                if (const auto counter = rect_of(*session, statistics))
                    CHECK_FALSE(overlap(*hints, *counter));
        }
}

TEST_CASE("the tour starts once the first blueprint runs and shows what each step is about") {
    const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", false, 200, guide);
    auto camera = window();
    SyntheticInput input;
    input.move_to({640, 790});
    run(*session, input, camera);
    // Paused behind RUN: no tour yet.
    CHECK(shows(*session, "i4sim.hud.run"));
    CHECK(count_shown(*session, tour[0].card) == 0);
    CHECK(guide->tour_due);
    input.tap(Key::space);
    run(*session, input, camera);
    CHECK_FALSE(guide->tour_due);
    for (const auto &step : tour) {
        INFO(step.card);
        CHECK(count_shown(*session, step.card) > step.outlined);
        CHECK(unexplained(*session) == 0);
        if (step.card == "i4sim.layer.paths")
            CHECK(shows(*session, "i4sim.layer.routes"));
        if (step.card == "i4sim.layer.borders")
            CHECK(shows(*session, "i4sim.layer.traffic_zones"));
        if (step.card == "i4sim.menu.traffic")
            CHECK(shows(*session, "i4sim.menu.junction_traffic"));
        next_step(*session, input, camera, step.card);
    }
    // DONE ended the tour and took the last step's view back: the debug menu is closed again.
    CHECK(count_shown(*session, "i4sim.hud.contacts") <= 1);
    CHECK_FALSE(shows(*session, "i4sim.menu.panel"));

    // The run's next i4sim session does not start it again.
    auto again = i4sim::create_session(42, catalog, catalog / "3840x2400.json", true, 200, guide);
    run(*again, input, camera);
    CHECK(count_shown(*again, tour[0].card) == 0);
}

TEST_CASE("with the debug mode off, the tour switches neither it nor its menu on") {
    // #935: the LAYERS steps turned the debug mode and their layers on.
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", false, 200,
                                         std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    SyntheticInput input;
    input.move_to({640, 790});
    run(*session, input, camera);
    REQUIRE(shows(*session, "i4sim.settings.debug_button"));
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
    input.move_to({640, 790});
    run(*session, input, camera);
    REQUIRE_FALSE(shows(*session, "i4sim.settings.debug_button"));

    input.tap(Key::space);
    run(*session, input, camera);
    for (const auto &step : tour) {
        INFO(step.card);
        REQUIRE(count_shown(*session, step.card) > 1);
        CHECK_FALSE(shows(*session, "i4sim.settings.debug_button"));
        CHECK_FALSE(shows(*session, "i4sim.menu.panel"));
        next_step(*session, input, camera, step.card);
    }
    CHECK(count_shown(*session, "i4sim.hud.contacts") <= 1);
    CHECK_FALSE(shows(*session, "i4sim.settings.debug_button"));
}

TEST_CASE("Skip in the tour ends the hints, and ? starts the tour again") {
    const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", true, 200, guide);
    auto camera = window();
    SyntheticInput input;
    input.move_to({640, 790});
    run(*session, input, camera);
    REQUIRE(count_shown(*session, tour[0].card) >= 2);
    CHECK(shows(*session, "i4sim.hud.hints"));
    // Skip is the last element registered with the step's card.
    Vec2 skip{};
    for (const auto &entry : session->explained().entries())
        if (!entry.world && entry.card == tour[0].card)
            skip = entry.rect.center();
    input.move_to(skip).click();
    run(*session, input, camera, 1);
    input.move_to({640, 790});
    run(*session, input, camera);
    CHECK(count_shown(*session, tour[0].card) == 0);
    CHECK_FALSE(shows(*session, "i4sim.hud.hints"));
    input.move_to(help_button).click();
    run(*session, input, camera, 1);
    input.move_to({640, 790});
    run(*session, input, camera);
    CHECK(count_shown(*session, tour[0].card) >= 2);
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

TEST_CASE("the touch controls have cards and keep clear of the HUD's text and the hint strip") {
    // A large, a phone-landscape and a portrait window, with a scene's description.
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{844, 390}, Vec2{390, 844}}) {
        INFO(viewport.x);
        auto guide = std::make_shared<kinetra_lab::GuideMemory>();
        guide->tour_due = false;
        auto session = i4sim::create_session(42, catalog, catalog / "showcase" / "corridor-passing.json",
                                             true, 200, guide);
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
        const std::string_view text[]{"i4sim.hud.time", "i4sim.hud.running", "i4sim.hud.description",
                                      "i4sim.hud.hints"};
        for (const std::string_view control : {"i4sim.hud.move_stick", "i4sim.hud.restart_button"}) {
            INFO(control);
            const auto shown = rect_of(*session, control);
            REQUIRE(shown.has_value());
            for (const auto &entry : session->explained().entries())
                if (!entry.world && std::ranges::find(text, entry.card) != std::end(text)) {
                    INFO(entry.card);
                    CHECK_FALSE(overlap(*shown, entry.rect));
                    // The HUD's own text stays on screen; the hint strip is the guide's.
                    if (entry.card != "i4sim.hud.hints") {
                        CHECK(entry.rect.corner.x >= 0);
                        CHECK(entry.rect.corner.x + entry.rect.size.x <= viewport.x);
                    }
                }
        }
        const auto hints = rect_of(*session, "i4sim.hud.hints");
        const auto description = rect_of(*session, "i4sim.hud.description");
        REQUIRE(hints.has_value());
        REQUIRE(description.has_value());
        CHECK_FALSE(overlap(*hints, *description));
        // A key hides them again.
        input.tap(Key::w);
        run(*session, input, camera);
        CHECK_FALSE(shows(*session, "i4sim.hud.move_stick"));
    }
}

TEST_CASE(
    "the move stick pans, the toolbar's pause button pauses on a tap, and the restart button restarts") {
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", true, 200, quiet_guide());
    auto camera = window();
    SyntheticInput input;
    input.move_to({640, 30});
    input.touch_tap(1, {640, 30});
    run(*session, input, camera);
    const auto stick = rect_of(*session, "i4sim.hud.move_stick");
    // The touch path to pausing is the toolbar's time controls, as in every lab.
    const auto pause = rect_of(*session, "i4sim.settings.pause_button");
    const auto restart = rect_of(*session, "i4sim.hud.restart_button");
    REQUIRE(stick.has_value());
    REQUIRE(pause.has_value());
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
    SUBCASE("the toolbar's pause button pauses and resumes on a tap") {
        press(pause->center());
        CHECK(session->status().ends_with("| PAUSED"));
        press(pause->center());
        CHECK(session->status().ends_with("| RUNNING"));
    }
    SUBCASE("the restart button restarts the blueprint, which awaits its start") {
        run(*session, input, camera, 30);
        press(restart->center());
        CHECK(session->status().ends_with("| PAUSED"));
        CHECK(shows(*session, "i4sim.hud.run"));
    }
}

TEST_CASE("a tap on the debug menu or the inspector reaches nothing, and a tap beside them selects") {
    auto session = i4sim::create_session(42, catalog, catalog / "3840x2400.json", false, 200, quiet_guide());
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
