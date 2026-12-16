// Window-free tests of Dotio's explain cards (labs/dotio/docs/cards.md): each
// difficulty, with every layer on, each section of the debug menu open, an enemy inspected, the
// ghost camera and the settings panel open, shows nothing without a card; a seeded run shows
// every AI state's card; the tour starts only from `?`, pauses the world while it shows and
// runs it on at its end and at Skip, and leaves the debug mode and its layers as it found them;
// every row of the debug menu has a card.
#include "../src/cards.h"
#include "dotio/application.h"
#include "dotio/debug/menu.h"
#include "dotio/difficulty.h"
#include "dotio/presentation/session.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>

#include <doctest/doctest.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace {
using kinetra::Key;
using kinetra::SyntheticInput;
using kinetra::Vec2;

/// The center of the `?` button, right of the toolbar's time controls.
constexpr Vec2 help_button{kinetra::SettingsOverlay::time_controls_right + 12, 12};
/// Where the pointer rests between clicks: over the world, away from the panels.
constexpr Vec2 rest{900, 300};

kinetra::Camera2D window() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = dotio::initial_zoom;
    return camera;
}

/// A guide memory whose hints already went, so none covers what a test clicks.
std::shared_ptr<kinetra_lab::GuideMemory> quiet_guide() {
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    guide->hints.gone = {"play", "explain", "inspect", "states", "difficulty"};
    return guide;
}

/// Every element the last frame of `session` showed without a card of Dotio's.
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
    input.move_to(rest);
    run(session, input, camera, 1);
}

/// Selects the active enemy nearest the player for the inspector; false when none is active.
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

/// The rectangle of the first screen element with `card` in the last frame of `session`.
std::optional<kinetra::ui::Rect> rect_of(const kinetra_lab::Session &session, std::string_view card) {
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card)
            return entry.rect;
    return std::nullopt;
}

bool overlap(const kinetra::ui::Rect &a, const kinetra::ui::Rect &b) {
    return a.corner.x < b.corner.x + b.size.x && b.corner.x < a.corner.x + a.size.x &&
           a.corner.y < b.corner.y + b.size.y && b.corner.y < a.corner.y + a.size.y;
}

/// The tour's steps, as the session lists them.
constexpr std::string_view tour[]{
    "dotio.layer.ai_states",     "dotio.layer.paths",   "dotio.menu.strength",     "dotio.layer.forces",
    "dotio.layer.active_agents", "dotio.menu.spawning", "dotio.layer.hiding_hits", "dotio.inspector.panel"};

/// The screen elements registered with the tour step on `card`: the last two are Next (or
/// DONE) and Skip.
std::vector<Vec2> step_elements(const kinetra_lab::Session &session, std::string_view card) {
    std::vector<Vec2> step;
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card)
            step.push_back(entry.rect.center());
    return step;
}

/// Presses the tour's button `from_end` places from the end on the step on `card`: 2 is Next,
/// 1 is Skip.
void press_tour(kinetra_lab::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
                std::string_view card, std::size_t from_end) {
    const auto step = step_elements(session, card);
    INFO(card);
    REQUIRE(step.size() >= 2);
    input.move_to(step[step.size() - from_end]).click();
    run(session, input, camera, 1);
    input.move_to(rest);
    run(session, input, camera, 1);
}
} // namespace

TEST_CASE("each difficulty shows nothing without an explain card") {
    for (std::size_t difficulty = 0; difficulty < dotio::difficulty_names().size(); ++difficulty) {
        INFO(dotio::difficulty_names()[difficulty]);
        auto session = dotio::create_session(42, difficulty, quiet_guide());
        auto &application = session->application();
        auto camera = window();
        SyntheticInput input;
        input.move_to(rest);
        run(*session, input, camera, 600);
        CHECK(unexplained(*session) == 0);
        CHECK(shows(*session, "dotio.object.player"));
        CHECK(shows(*session, "dotio.object.wall"));
        CHECK(shows(*session, "dotio.hud.health"));

        // The debug menu, whose DEBUG button shows in Debug Mode, with every layer and its parts
        // on and the statistics shown.
        application.debug = true;
        run(*session, input, camera, 1);
        click_card(*session, input, camera, "dotio.settings.debug_button");
        application.statistics = application.frame_times = true;
        for (std::size_t layer = 0; layer < dotio::layer_count; ++layer)
            application.layers.select(static_cast<dotio::Layer>(layer));
        for (const std::string_view section :
             {"dotio.menu.simulation", "dotio.menu.layers", "dotio.menu.enemies", "dotio.menu.spawning",
              "dotio.menu.systems"}) {
            INFO(section);
            if (count_shown(*session, section) > 0 && section != "dotio.menu.simulation")
                click_card(*session, input, camera, section);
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

        // An enemy inspected, then the ghost camera.
        REQUIRE(inspect_nearest(application));
        run(*session, input, camera);
        CHECK(shows(*session, "dotio.inspector.panel"));
        CHECK(shows(*session, "dotio.inspector.close"));
        CHECK(unexplained(*session) == 0);
        application.ghost = true;
        run(*session, input, camera);
        CHECK(unexplained(*session) == 0);

        // The settings panel.
        click_card(*session, input, camera, "dotio.settings.settings_button");
        CHECK(shows(*session, "dotio.settings.panel"));
        CHECK(shows(*session, "dotio.settings.difficulty"));
        // The `?` button hides with the toolbar while the panel is open (#936).
        CHECK_FALSE(shows(*session, "dotio.hud.help"));
        CHECK(unexplained(*session) == 0);
    }
}

TEST_CASE("the hint strip stays clear of the bars and the statistics, and of the open debug menu") {
    // In Debug Mode with the statistics on, in a large, a small and a narrow window: on a narrow
    // one the statistics move above the bars.
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{640, 400}, Vec2{320, 480}}) {
        INFO(viewport.x);
        auto session = dotio::create_session(42, dotio::default_difficulty);
        session->application().debug = session->application().statistics = true;
        kinetra::Camera2D camera;
        camera.viewport = viewport;
        camera.pixels_per_unit = dotio::initial_zoom;
        SyntheticInput input;
        input.move_to({viewport.x / 2, viewport.y / 2});
        run(*session, input, camera);
        const auto hints = rect_of(*session, "dotio.hud.hints");
        REQUIRE(hints.has_value());
        for (const std::string_view line : {"dotio.hud.health", "dotio.hud.mana", "dotio.hud.bullet_speed",
                                            "dotio.hud.rates", "dotio.hud.population"}) {
            INFO(line);
            const auto shown = rect_of(*session, line);
            REQUIRE(shown.has_value());
            CHECK_FALSE(overlap(*hints, *shown));
        }
        // The open debug menu hides the strip, which would cover its lowest rows.
        click_card(*session, input, camera, "dotio.settings.debug_button");
        CHECK(shows(*session, "dotio.menu.panel"));
        CHECK_FALSE(shows(*session, "dotio.hud.hints"));
    }
}

TEST_CASE("the touch sticks have cards, clear the HUD and outlast the settings panel") {
    // In Debug Mode with the statistics on, in a large, a phone-landscape and a portrait window.
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{800, 400}, Vec2{360, 640}}) {
        INFO(viewport.x);
        auto session = dotio::create_session(42, dotio::default_difficulty);
        auto &application = session->application();
        application.debug = application.statistics = true;
        kinetra::Camera2D camera;
        camera.viewport = viewport;
        camera.pixels_per_unit = dotio::initial_zoom;
        SyntheticInput input;
        // The mouse rests away from the origin, where an empty frame would put the pointer.
        input.move_to({viewport.x / 2, viewport.y / 2});
        run(*session, input, camera);
        CHECK_FALSE(shows(*session, "dotio.hud.move_stick"));
        // A first touch shows the sticks from the next frame.
        input.touch_tap(1, {viewport.x / 2, viewport.y / 3});
        run(*session, input, camera);
        CHECK(session->device() == kinetra::Device::touch);
        CHECK(unexplained(*session) == 0);
        const auto move = rect_of(*session, "dotio.hud.move_stick");
        const auto fire = rect_of(*session, "dotio.hud.fire_stick");
        REQUIRE(move.has_value());
        REQUIRE(fire.has_value());
        for (const std::string_view line : {"dotio.hud.health", "dotio.hud.mana", "dotio.hud.bullet_speed",
                                            "dotio.hud.rates", "dotio.hud.population", "dotio.hud.hints"}) {
            INFO(line);
            if (const auto shown = rect_of(*session, line)) {
                CHECK_FALSE(overlap(*move, *shown));
                CHECK_FALSE(overlap(*fire, *shown));
            }
        }

        // SETTINGS opened and closed by touch: the sticks still show, and the FIRE stick fires.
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

TEST_CASE("a seeded run shows the card of every AI state") {
    // Easy spawns enemies with one hit, so the kamikaze rule can fire; the player cannot die.
    auto session = dotio::create_session(42, 0, quiet_guide());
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

TEST_CASE("the tour starts only from ?, pauses the world and runs it on at its end") {
    const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    auto session = dotio::create_session(42, dotio::default_difficulty, guide);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 300);
    // A game never starts with the tour; its first hint shows.
    CHECK(count_shown(*session, tour[0]) == 0);
    CHECK(shows(*session, "dotio.hud.hints"));
    CHECK_FALSE(application.paused());

    input.move_to(help_button).click();
    run(*session, input, camera, 1);
    input.move_to(rest);
    run(*session, input, camera);
    REQUIRE(count_shown(*session, tour[0]) >= 2);
    CHECK(application.paused());
    // The time keys and the toolbar's one-tick button run nothing behind the tour (#728).
    for (const auto key : {Key::t, Key::v, Key::space}) {
        CAPTURE(static_cast<int>(key));
        input.tap(key);
        run(*session, input, camera, 1);
        CHECK(application.ticks_run() == 0);
        CHECK(application.paused());
    }
    CHECK(application.time().speed() == 1);
    input.move_to({kinetra::SettingsOverlay::step_button_right - 12, 12}).click();
    run(*session, input, camera, 1);
    input.move_to(rest);
    CHECK(application.ticks_run() == 0);
    CHECK(application.paused());
    CHECK(count_shown(*session, tour[0]) >= 2);
    // With the debug mode off, no step switches it or a layer on (#935).
    REQUIRE_FALSE(application.debug);
    const auto layers = application.layers;
    for (const auto card : tour) {
        INFO(card);
        CHECK(count_shown(*session, card) >= 2);
        CHECK(unexplained(*session) == 0);
        CHECK(application.paused());
        CHECK(application.ticks_run() == 0);
        CHECK_FALSE(application.debug);
        CHECK(application.layers == layers);
        CHECK_FALSE(shows(*session, "dotio.menu.move_speed"));
        press_tour(*session, input, camera, card, 2);
    }
    // DONE ended the tour and the world runs on.
    CHECK(count_shown(*session, tour[0]) <= 1);
    CHECK_FALSE(application.debug);
    CHECK(application.layers == layers);
    CHECK_FALSE(application.paused());
    run(*session, input, camera);
    CHECK(application.ticks_run() > 0);
}

TEST_CASE("in the debug mode a tour step shows its section and layers, and takes them back when it ends") {
    const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    auto session = dotio::create_session(42, dotio::default_difficulty, guide);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    application.debug = true;
    run(*session, input, camera);
    const auto layers = application.layers;
    REQUIRE_FALSE(layers.shows(dotio::Layer::pursue_paths));
    REQUIRE_FALSE(shows(*session, "dotio.menu.move_speed"));
    input.move_to(help_button).click();
    run(*session, input, camera, 1);
    input.move_to(rest);
    run(*session, input, camera);
    for (const auto card : tour) {
        INFO(card);
        CHECK(count_shown(*session, card) >= 2);
        CHECK(application.debug);
        // Each step shows only its own: the step before took its layers and section back.
        CHECK(application.layers.shows(dotio::Layer::pursue_paths) == (card == "dotio.layer.paths"));
        CHECK(shows(*session, "dotio.menu.move_speed") == (card == "dotio.menu.strength"));
        if (card == "dotio.menu.spawning")
            CHECK(shows(*session, "dotio.menu.active_limit"));
        press_tour(*session, input, camera, card, 2);
    }
    // DONE took the last step's changes back: the layers and the closed menu are as before.
    CHECK(count_shown(*session, tour[0]) <= 1);
    CHECK(application.debug);
    CHECK(application.layers == layers);
    CHECK(count_shown(*session, "dotio.layer.hiding_hits") == 0);
}

TEST_CASE("Skip ends the tour and the hints and runs a paused-by-tour world on") {
    const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    auto session = dotio::create_session(42, dotio::default_difficulty, guide);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    input.move_to(help_button).click();
    run(*session, input, camera, 1);
    input.move_to(rest);
    run(*session, input, camera);
    REQUIRE(count_shown(*session, tour[0]) >= 2);
    CHECK(application.paused());
    press_tour(*session, input, camera, tour[0], 1);
    run(*session, input, camera);
    CHECK(count_shown(*session, tour[0]) <= 1);
    CHECK_FALSE(shows(*session, "dotio.hud.hints"));
    CHECK_FALSE(application.paused());

    // A world the player paused stays paused after the tour.
    auto paused = dotio::create_session(42, dotio::default_difficulty, quiet_guide());
    paused->application().time().set_paused(true);
    run(*paused, input, camera);
    input.move_to(help_button).click();
    run(*paused, input, camera, 1);
    input.move_to(rest);
    run(*paused, input, camera);
    REQUIRE(count_shown(*paused, tour[0]) >= 2);
    press_tour(*paused, input, camera, tour[0], 1);
    run(*paused, input, camera);
    CHECK(paused->application().paused());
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

TEST_CASE("the play hint goes once the player has moved and shot") {
    const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    auto session = dotio::create_session(42, dotio::default_difficulty, guide);
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    input.press(Key::d);
    run(*session, input, camera);
    input.release(Key::d);
    run(*session, input, camera);
    // Moving alone is half of it.
    CHECK_FALSE(kinetra::ui::hint_gone(guide->hints, "play"));
    input.press_button(kinetra::MouseButton::left);
    run(*session, input, camera);
    input.release_button(kinetra::MouseButton::left);
    run(*session, input, camera);
    CHECK(kinetra::ui::hint_gone(guide->hints, "play"));
}
