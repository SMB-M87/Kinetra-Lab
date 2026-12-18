// Graphics integration tests for the bundled launcher: the real Lab sessions, created
// through launcher::applications(), with an OpenGL context. They need
// KINETRA_TEST_GRAPHICS; only one Runtime exists at a time, so every case owns its own.
#include "demo/presentation/session.h"
#include "dotio/presentation/session.h"
#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/presentation/session.h"
#include "evo/school/founders.h"
#include "i4sim/blueprint/blueprint.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "launcher/alone.h"
#include "launcher/applications.h"
#include "launcher/school_wait.h"
#include <SDL2/SDL.h>
#include <glad/glad.h>
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/font.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

using namespace kinetra;
namespace {
using launcher::Variant;

/// Number of showcase scenes, the first cards of i4sim's blueprint screen.
std::size_t showcase_scenes() {
    const auto cards = i4sim::catalog_cards(i4sim::default_blueprint_directory());
    return static_cast<std::size_t>(
        std::count_if(cards.begin(), cards.end(), [](const auto &card) { return card.showcase; }));
}

/// Creates the session of `variant` exactly as the launcher does, including the camera reset.
std::unique_ptr<Session> start(Variant variant, Camera2D &camera,
                               std::size_t difficulty = dotio::default_difficulty) {
    const launcher::Options options{0, 42, difficulty};
    auto registrations = launcher::applications(options);
    const auto selection = launcher::selection(variant, options);
    // Evo's first start sends the founders to school; the test takes the world they found.
    return launcher::schooled(registrations.at(selection.application).create(camera, selection.configuration),
                              camera);
}

/// The state summary of a Lab session; every launcher registration creates one.
std::string status(Session &session) {
    return dynamic_cast<kinetra_lab::Session &>(session).status();
}

bool paused(Session &session) {
    return status(session).find("PAUSED") != std::string::npos;
}

/// One pixel at a logical window position of the frame the last end() read back; the case
/// must have called reader().read_back(true).
std::array<std::uint8_t, 4> pixel(const Runtime &runtime, Vec2 point) {
    const auto &frame = runtime.reader().frame();
    return frame.pixel(int(point.x * float(frame.width) / runtime.camera.viewport.x),
                       int(point.y * float(frame.height) / runtime.camera.viewport.y));
}

/// The color channels of the frame the last end() read back in `box` (logical pixels), row by
/// row; the case must have called reader().read_back(true).
std::vector<std::uint8_t> pixels(const Runtime &runtime, Aabb box) {
    const auto &frame = runtime.reader().frame();
    const float sx = float(frame.width) / runtime.camera.viewport.x,
                sy = float(frame.height) / runtime.camera.viewport.y;
    std::vector<std::uint8_t> channels;
    for (int y = std::max(0, int(box.min.y * sy)); y < std::min(frame.height, int(std::ceil(box.max.y * sy)));
         ++y)
        for (int x = std::max(0, int(box.min.x * sx));
             x < std::min(frame.width, int(std::ceil(box.max.x * sx))); ++x) {
            const auto pixel = frame.pixel(x, y);
            channels.insert(channels.end(), pixel.begin(), pixel.begin() + 3);
        }
    return channels;
}

/// The pixels of the frame in `box` (logical pixels) within `tolerance` of `color` on every
/// channel. Text is antialiased, so tests look for its ink in the area a text covers
/// instead of at one pixel (as Kinetra's runtime tests do).
int inked(const Runtime &runtime, Aabb box, Color color, int tolerance = 48) {
    const auto channels = pixels(runtime, box);
    int count = 0;
    for (std::size_t i = 0; i + 2 < channels.size(); i += 3) {
        const auto near = [&](std::size_t channel, float value) {
            return std::abs(int(channels[i + channel]) - int(std::lround(value * 255))) <= tolerance;
        };
        count += near(0, color.r) && near(1, color.g) && near(2, color.b);
    }
    return count;
}

/// The frame of a click at `point` from `input`: the pointer moves there and the left button
/// goes down and up.
Input click_at(SyntheticInput &input, Vec2 point) {
    return input.move_to(point).click().next_frame();
}

/// The action rows `variant`'s settings panel adds after MY DATA's: Dotio's RESET HUD.
std::size_t actions_of(Variant variant) {
    return variant == Variant::dotio ? dotio::settings_action_rows : 0;
}

/// A panel with the same rows as a Lab session's, used to find its rows and buttons and to
/// mirror which help sections are open.
struct PanelLayout {
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    SettingsOverlay overlay;
    Camera2D camera;
    /// The mirror's own input, which takes the clicks the session's panel gets.
    SyntheticInput mirror_input;
    /// `actions` action rows the lab adds after MY DATA's, which a test has none of: Dotio's
    /// RESET HUD (dotio::settings_action_rows).
    std::size_t actions;
    explicit PanelLayout(std::size_t sim_lines, Vec2 viewport, std::size_t action_rows = 0)
        : overlay(
              kinetra_lab::settings_rows(statistics, debug, frame_times, accessibility, sound,
                                         std::vector<std::string>(sim_lines, "LINE"), {"LINE"},
                                         std::vector<kinetra::ActionRow>(action_rows, {"ACTION", [] {}}))),
          actions(action_rows) {
        camera.viewport = viewport;
        overlay.update(mirror_input.tap(Key::control).next_frame(), camera);
    }
    PanelLayout(const PanelLayout &) = delete;
    PanelLayout &operator=(const PanelLayout &) = delete;
    /// The click at `point` from `input`, as the session's panel receives it; the mirror
    /// applies it too.
    Input click(SyntheticInput &input, Vec2 point) {
        overlay.update(click_at(mirror_input, point), camera);
        return click_at(input, point);
    }
    /// A click on the row labelled `label` (kinetra_lab::settings_row).
    Input click_row(SyntheticInput &input, std::string_view label) {
        return click(input, overlay.row_point(camera.viewport, kinetra_lab::settings_row(label, actions)));
    }
    /// A click on the action button whose center is at panel x `x`.
    Input click_action(SyntheticInput &input, float x) {
        return click(input, overlay.screen_point(camera.viewport, {x, overlay.actions_y() + 3}));
    }
};

/// A tap of Ctrl, which opens or closes the settings panel.
Input settings_key(SyntheticInput &input) {
    return input.tap(Key::control).next_frame();
}

/// Shift+Ctrl, which shows or hides the debug menu and switches Debug Mode on.
Input debug_keys(SyntheticInput &input) {
    return input.tap(Key::shift).tap(Key::control).next_frame();
}

/// The debug menu where sessions place it (SettingsOverlay::update_debug); its row points do
/// not depend on its rows.
DebugMenu placed_menu() {
    DebugMenu menu;
    menu.screen_origin = SettingsOverlay::debug_menu_origin;
    return menu;
}

/// The rows of the debug menu of `session`, a Lab session, as it lists them now.
std::vector<DebugRowLabel> menu_rows(Session &session) {
    return dynamic_cast<kinetra_lab::Session &>(session).debug_rows();
}

/// A click on the debug-menu row labelled `label` of `session`, where a click runs its
/// action: on its label, or at panel x `x`, such as a stepper button. Throws, naming the
/// rows, when no row has the label or it lies below the window.
Input menu_click(SyntheticInput &input, const Runtime &runtime, Session &session, std::string_view label,
                 std::optional<float> x = std::nullopt) {
    return click_at(input,
                    kinetra_lab::debug_row_point(runtime.camera.viewport, menu_rows(session), label, x));
}

/// A row of a debug menu with its index, counted from 0 below the menu's heading.
struct IndexedRow {
    std::size_t index;
    DebugRowLabel row;
};

/// The rows of the open section `heading` of `session`'s debug menu: those after its heading
/// up to the next row at depth 0. Fails the test when no row has the label.
std::vector<IndexedRow> section_rows(Session &session, std::string_view heading) {
    const auto rows = menu_rows(session);
    std::vector<IndexedRow> section;
    for (auto index = kinetra_lab::debug_row(rows, heading) + 1; index < rows.size() && rows[index].depth > 0;
         ++index)
        section.push_back({index, rows[index]});
    return section;
}

/// Whether the check box of debug-menu row `row` at nesting level `depth` is drawn as on:
/// a filled box in the "on" color; a box that is off shows the panel through its middle.
bool checked(const Runtime &runtime, std::size_t row, int depth) {
    const auto point = placed_menu().screen_point(
        runtime.camera.viewport, {DebugMenu::label_left(depth) - DebugMenu::mark_width + 2.5f,
                                  DebugMenu::row_top(row) + DebugMenu::text_top + 3.5f});
    REQUIRE_MESSAGE(point.y < runtime.camera.viewport.y, "debug-menu row " << row << " is below the window");
    const auto color = pixel(runtime, point);
    return color[1] > 180 && color[0] < 140;
}

/// Whether the check box of the debug-menu row labelled `label` of `session` is drawn as on.
bool checked(const Runtime &runtime, Session &session, std::string_view label) {
    const auto rows = menu_rows(session);
    const auto row = kinetra_lab::debug_row(rows, label);
    return checked(runtime, row, rows[row].depth);
}
} // namespace

TEST_CASE("the debug toolbar button shows beside settings only in debug mode") {
    Runtime runtime("Debug toolbar", 160, 120);
    runtime.reader().read_back(true);
    runtime.poll(false);
    bool debug = true;
    SettingsOverlay overlay({}, &debug);
    // The buttons are drawn three pixels inside their cells: SETTINGS to x 64, DEBUG to 112.
    const auto button = [&](float x) {
        runtime.begin({0, 0, 0});
        overlay.draw(runtime);
        runtime.end();
        const auto color = pixel(runtime, {x, 5.5f});
        return color[2] > 40;
    };
    CHECK_MESSAGE(button(10.5f), "SETTINGS button missing");
    CHECK_MESSAGE(button(105.5f), "DEBUG button missing in debug mode");
    debug = false;
    CHECK_MESSAGE(button(10.5f), "SETTINGS button missing outside debug mode");
    CHECK_MESSAGE(!button(105.5f), "DEBUG button shows outside debug mode");
}

TEST_CASE("demo and i4sim start with their default debug layers on") {
    // Tall enough for i4sim's LAYERS section with every part listed but those of AIDS (27 menu rows).
    Runtime runtime("Default debug views", 640, 800);
    runtime.reader().read_back(true);
    runtime.poll(false);
    for (auto variant : {Variant::demo, Variant::i4sim}) {
        CAPTURE(static_cast<int>(variant));
        auto session = start(variant, runtime.camera);
        SyntheticInput input;
        if (variant == Variant::i4sim) {
            // The showcase scenes come first; the first blueprint is the card after them.
            for (std::size_t scene = 0; scene < showcase_scenes(); ++scene)
                session->advance(0, input.tap(Key::right).next_frame(), runtime.camera);
            session->advance(0, input.tap(Key::enter).next_frame(), runtime.camera);
        }
        session->advance(0, debug_keys(input), runtime.camera);
        session->advance(0, menu_click(input, runtime, *session, "LAYERS"), runtime.camera);
        session->advance(0, input.move_to({600, 780}).next_frame(), runtime.camera);
        session->render(runtime);
        const auto layers = section_rows(*session, "LAYERS");
        if (variant == Variant::demo) {
            // VELOCITY, FORCES and AIDS (their parts show only while they are on), PATHS,
            // COLLISION SHAPES, ACTIVE AGENTS, HOME RANGE and SHOWCASE, of which only VELOCITY
            // and PATHS start on.
            REQUIRE(layers.size() == 8);
            for (const auto &[index, row] : layers) {
                CAPTURE(row.label);
                CHECK_MESSAGE(checked(runtime, index, row.depth) ==
                                  (row.label == "VELOCITY" || row.label == "PATHS"),
                              "a debug layer did not start as the Demo's defaults say");
            }
            session->advance(0, menu_click(input, runtime, *session, "SIMULATION"), runtime.camera);
            session->render(runtime);
            CHECK_MESSAGE(!checked(runtime, *session, "GHOST CAMERA"), "Demo started with the ghost camera");
            // The statistics line's start, on HUD line 1.
            const Vec2 statistics{hud::margin, hud::line_top(runtime.camera.viewport, 1)};
            CHECK_MESSAGE(inked(runtime, {statistics, statistics + Vec2{60, 7} * hud::text_scale},
                                hud::statistics_color) > 20,
                          "Demo statistics did not start enabled");
        } else {
            // The nine layers (depth 1) with their parts (depth 2): PATHS has three, FORCES five,
            // BORDERS two, and AIDS shows its parts only while it is on. Every one starts on but
            // HEATMAP, AIDS and CONTACT SHAPES.
            REQUIRE(layers.size() == 19);
            for (const auto &[index, row] : layers) {
                CAPTURE(row.label);
                const bool off =
                    row.label == "HEATMAP" || row.label == "AIDS" || row.label == "CONTACT SHAPES";
                CHECK_MESSAGE(checked(runtime, index, row.depth) == !off,
                              "a debug layer or part did not start as i4sim's defaults say");
            }
        }
    }
}

TEST_CASE("escape does not close a lab window") {
    Runtime runtime("Launcher integration", 160, 120);
    SDL_Event escape{};
    escape.type = SDL_KEYDOWN;
    escape.key.keysym.sym = SDLK_ESCAPE;
    REQUIRE(SDL_PushEvent(&escape) == 1);
    CHECK((runtime.poll(false) && runtime.input().hit(Key::escape)));
    auto session = start(Variant::demo, runtime.camera);
    CHECK_FALSE(session->close_on_escape());
}

TEST_CASE("settings pause toggle and navigate in demo and dotio") {
    Runtime runtime("Settings integration", 160, 120);
    runtime.poll(false);
    for (auto variant : {Variant::demo, Variant::dotio}) {
        CAPTURE(static_cast<int>(variant));
        auto session = start(variant, runtime.camera);
        const float initial_zoom = runtime.camera.pixels_per_unit;
        SyntheticInput input;
        // Space is the shared pause key (#728), a debug control (#939): Demo starts in debug
        // mode and holds its time with it; Dotio starts without and ignores it.
        session->advance(0, input.tap(Key::space).next_frame(), runtime.camera);
        CHECK_MESSAGE(paused(*session) == (variant == Variant::demo), "Space acts in debug mode only");
        if (paused(*session))
            session->advance(0, input.tap(Key::space).next_frame(), runtime.camera);
        CHECK_MESSAGE(!paused(*session), "Space did not play again");
        session->advance(0, input.scroll(2).next_frame(), runtime.camera);
        CHECK_MESSAGE((variant == Variant::demo ? runtime.camera.pixels_per_unit > initial_zoom
                                                : runtime.camera.pixels_per_unit == initial_zoom),
                      "Demo debug must start enabled; Dotio debug must remain opt-in");
        session->advance(0, settings_key(input), runtime.camera);
        CHECK_MESSAGE(paused(*session), "settings did not pause");
        session->render(runtime);
        PanelLayout layout(variant == Variant::dotio ? 4 : 5, runtime.camera.viewport, actions_of(variant));
        const float zoom_in_panel = runtime.camera.pixels_per_unit;
        session->advance(0, input.scroll(2).next_frame(), runtime.camera);
        CHECK_MESSAGE(runtime.camera.pixels_per_unit == zoom_in_panel, "the wheel zoomed behind the panel");
        session->advance(0, layout.click_row(input, "STATISTICS"), runtime.camera);
        if (variant == Variant::dotio)
            session->advance(0, layout.click_row(input, "DEBUG MODE"), runtime.camera);
        session->advance(0, layout.click_row(input, "SIM CONTROLS"), runtime.camera);
        session->advance(0, layout.click_row(input, "DEBUG CONTROLS"), runtime.camera);
        session->render(runtime);
        session->advance(0, layout.click_row(input, "DEBUG CONTROLS"), runtime.camera);
        session->advance(0, layout.click_row(input, "SIM CONTROLS"), runtime.camera);
        session->render(runtime);
        session->advance(0, layout.click_action(input, SettingsOverlay::resume_x), runtime.camera);
        CHECK_MESSAGE(!paused(*session), "resume did not unpause");
        const float zoom = runtime.camera.pixels_per_unit;
        session->advance(0, input.scroll(1).next_frame(), runtime.camera);
        CHECK_MESSAGE(runtime.camera.pixels_per_unit > zoom, "debug wheel unavailable");
        // The DEBUG button, right of the guide's `?` button.
        session->advance(0, click_at(input, {110, 12}), runtime.camera);
        session->render(runtime);
        session->advance(0, input.tap(Key::m).next_frame(), runtime.camera);
        CHECK_MESSAGE(session->request() == SessionRequest::none, "M returns to the menu");
        session->advance(0, settings_key(input), runtime.camera);
        PanelLayout reopened(variant == Variant::dotio ? 4 : 5, runtime.camera.viewport, actions_of(variant));
        session->advance(0, reopened.click_action(input, SettingsOverlay::exit_x), runtime.camera);
        CHECK_MESSAGE(session->request() == SessionRequest::exit, "settings EXIT did not ask for exit");
        session->advance(0, reopened.click_action(input, SettingsOverlay::leave_x), runtime.camera);
        CHECK_MESSAGE(session->request() == SessionRequest::configurations,
                      "the settings panel's first button did not ask for the configuration page");
        CHECK(glGetError() == GL_NO_ERROR);
    }
}

TEST_CASE("the FPS row follows the window and switches its pacing") {
    Runtime runtime("Frame rate", 160, 120);
    runtime.poll(false);
    auto session = start(Variant::demo, runtime.camera);
    SyntheticInput input;
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    const auto before = runtime.pacer().pacing();
    // A click on FPS's label moves from VSYNC to the limit and from the limit to UNCAPPED; the
    // session passes the choice on when it draws.
    session->advance(0, debug_keys(input), runtime.camera);
    session->advance(0, menu_click(input, runtime, *session, "FPS"), runtime.camera);
    session->render(runtime);
    const auto after = runtime.pacer().pacing();
    if (before == FramePacing::vsync)
        CHECK_MESSAGE(after != FramePacing::uncapped, "one click skipped the limit");
    else
        CHECK_MESSAGE(after == FramePacing::uncapped, "the limit stayed on");
    // The choice belongs to the window: the next session starts from it.
    session.reset();
    session = start(Variant::dotio, runtime.camera);
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    CHECK_MESSAGE(runtime.pacer().pacing() == after, "a new session changed the pacing");
}

TEST_CASE("every launch creates a clean session with its own camera") {
    Runtime runtime("Launcher integration", 160, 120);
    runtime.poll(false);
    auto session = start(Variant::demo, runtime.camera);
    CHECK(session->title() == "Demo");
    SyntheticInput input;
    session->advance(0, settings_key(input), runtime.camera);
    CHECK_MESSAGE(paused(*session), "Demo session did not load its bindings");
    session->render(runtime);
    session.reset();
    session = start(Variant::dotio, runtime.camera);
    session->advance(0, input.next_frame(), runtime.camera);
    CHECK_MESSAGE((session->title() == "Dotio" && !paused(*session) && runtime.camera.pixels_per_unit == 25),
                  "variant switch leaked pause or camera state");
    session->render(runtime);
    session.reset();
    session = start(Variant::demo, runtime.camera);
    CHECK_MESSAGE((!paused(*session) && runtime.camera.pixels_per_unit == 17),
                  "returning to Demo did not create a clean session");
    session.reset();
    const auto names = dotio::difficulty_names();
    for (std::size_t difficulty = 0; difficulty < names.size(); ++difficulty) {
        CAPTURE(difficulty);
        session.reset();
        session = start(Variant::dotio, runtime.camera, difficulty);
        CHECK_MESSAGE(status(*session).find(names[difficulty]) != std::string::npos,
                      "the launcher lost the difficulty when creating Dotio");
    }
    session.reset();
    session = start(Variant::i4sim, runtime.camera);
    CHECK(session->title() == "i4sim");
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    CHECK_MESSAGE(status(*session).find("Loadscreen") != std::string::npos,
                  "i4sim skipped its blueprint screen");
    // Past the showcase scenes to the first blueprint, and choose it.
    for (std::size_t scene = 0; scene < showcase_scenes(); ++scene)
        session->advance(0, input.tap(Key::right).next_frame(), runtime.camera);
    session->advance(0, input.tap(Key::enter).next_frame(), runtime.camera);
    session->render(runtime);
    CHECK_MESSAGE(paused(*session), "the factory blueprint did not start paused");
    session.reset();
    {
        // A card of i4sim's page starts its scene without the blueprint screen.
        const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
        const auto &i4sim_lab = registrations.at(std::size_t(Variant::i4sim));
        REQUIRE(i4sim_lab.choice.entries.size() > 1);
        session = i4sim_lab.create(runtime.camera, *i4sim_lab.choice.entries.front().configuration);
        session->advance(0, input.next_frame(), runtime.camera);
        CHECK_MESSAGE(status(*session).find("RUNNING") != std::string::npos,
                      "the card of i4sim's first scene did not load it running");
        session.reset();
    }
    session = start(Variant::demo, runtime.camera);
    CHECK_MESSAGE((runtime.camera.pixels_per_unit == 17 && !paused(*session)),
                  "factory state leaked into Demo");
}

namespace {
/// The world of an Evo `session`: the session itself, or once its founders left school the
/// world a launcher::SchoolWait hands over to, waited for frame by frame without time passing.
Session &evo_world(Session &session, Camera2D &camera) {
    auto *wait = dynamic_cast<launcher::SchoolWait *>(&session);
    if (!wait)
        return session;
    SyntheticInput input;
    while (!wait->world()) {
        REQUIRE(wait->request() == kinetra::SessionRequest::none);
        wait->advance(0, input.next_frame(), camera);
    }
    return *wait->world();
}

/// The status of Evo's `session` once it lived `seconds`.
std::string evo_status_after(std::unique_ptr<Session> session, int seconds, Camera2D &camera) {
    auto &world = evo_world(*session, camera);
    // Every tick a second owes, whatever the machine's pace.
    dynamic_cast<kinetra_lab::Session &>(world).run_every_due_tick();
    SyntheticInput input;
    for (int second = 0; second < seconds; ++second)
        world.advance(1, input.next_frame(), camera);
    return status(world);
}
} // namespace

TEST_CASE("Evo starts Ada's line at once, from a stored graduate, as the world the program measures") {
    using launcher::EvoHabitat;
    Runtime runtime("Launcher integration", 160, 120);
    runtime.poll(false);
    constexpr std::uint32_t seed = 42;
    const auto registrations = launcher::applications({0, seed, dotio::default_difficulty});
    const auto &registration = registrations.at(static_cast<std::size_t>(Variant::evo));
    auto session = registration.create(runtime.camera, static_cast<std::size_t>(EvoHabitat::one_line));
    // No school: the founder is compiled in, so no wait shows, on the web either (#1032).
    REQUIRE(dynamic_cast<launcher::SchoolWait *>(session.get()) == nullptr);
    const auto &application = dynamic_cast<evo::Session &>(*session).application();
    CHECK(application.seed() == seed);
    CHECK(application.one_line());
    CHECK(evo::configuration_of(application.world().settings()) == evo::Configuration::one_line);
    CHECK_FALSE(application.tool_available(evo::HandTool::hunters));
    // The world `kinetra_evo --graduates --settle --one-founder` founds on the seed.
    const evo::World measured(evo::one_line_settings(), seed, evo::graduate_founders(evo::stored_schools()));
    const auto &world = application.world();
    REQUIRE(world.creatures().size() == 1);
    REQUIRE(measured.creatures().size() == 1);
    CHECK(world.creatures().front().position == measured.creatures().front().position);
    CHECK(world.creatures().front().brain.genome() == measured.creatures().front().brain.genome());
    CHECK(world.food().size() == measured.food().size());
    CHECK(world.settings().food_per_second == measured.settings().food_per_second);
}

TEST_CASE("Evo starts each launcher configuration with its schooled tribes and its selected settings") {
    using launcher::EvoHabitat;
    Runtime runtime("Launcher integration", 160, 120);
    runtime.poll(false);
    // One list of registrations, as one run of the launcher holds: the founders go to school
    // at the first start, and every later start takes them from the registration.
    constexpr std::uint32_t seed = 42;
    const auto registrations = launcher::applications({0, seed, dotio::default_difficulty});
    const auto &registration = registrations.at(static_cast<std::size_t>(Variant::evo));
    struct Row {
        EvoHabitat row;
        evo::Habitat habitat;
        bool hunters;
        bool tools{};
        bool settling{};
    };
    for (const auto &[row, habitat, hunters, tools, settling] :
         {Row{EvoHabitat::meadow, evo::Habitat::meadow, false},
          Row{EvoHabitat::meadow_with_hunters, evo::Habitat::meadow, true},
          Row{EvoHabitat::maze, evo::Habitat::maze, false},
          Row{EvoHabitat::maze_with_hunters, evo::Habitat::maze, true},
          Row{EvoHabitat::rift, evo::Habitat::rift, false},
          Row{EvoHabitat::rift_with_tools, evo::Habitat::rift, false, true},
          Row{EvoHabitat::meadow_with_camps, evo::Habitat::meadow, true, false, true},
          Row{EvoHabitat::open_world, evo::Habitat::open, false, false, true},
          Row{EvoHabitat::settlers, evo::Habitat::meadow, false, false, true}}) {
        CAPTURE(static_cast<int>(row));
        runtime.camera.position = {40, -7};
        auto session = registration.create(runtime.camera, static_cast<std::size_t>(row));
        CHECK(session->title() == "Evo");
        CHECK_MESSAGE((runtime.camera.position.x == 0 && runtime.camera.position.y == 0),
                      "the start kept the camera of what ran before");
        // The first start of a seed shows the founders at school, then their world. The hunters'
        // pupil goes with the first, as every habitat's hand releases hunters (#694).
        const bool schooled = dynamic_cast<launcher::SchoolWait *>(session.get()) != nullptr;
        CHECK(schooled == (row == EvoHabitat::meadow || row == EvoHabitat::settlers));
        if (schooled)
            session->render(runtime);
        auto &world = evo_world(*session, runtime.camera);
        const auto &application = dynamic_cast<evo::Session &>(world).application();
        // The open world is the world of the release: its own seed, whatever the launcher's,
        // and it goes on from where the release stored it.
        // The settlers are the release film's run, on its seed.
        const bool release = row == EvoHabitat::open_world;
        // Every habitat's hand has the seed's hunters' pupil for HUNTERS; the release's stored
        // world goes to no school, and its hand has the hunter stored with it (#910).
        CHECK(application.tool_available(evo::HandTool::hunters));
        if (release)
            CHECK(application.hunter_founder()->brain.genome() ==
                  evo::stored_open_world_hunter().brain.genome());
        CHECK(application.seed() == (release                       ? evo::open_world_seed
                                     : row == EvoHabitat::settlers ? launcher::evo_settlers_seed
                                                                   : seed));
        CHECK(evo::configuration_of(application.world().settings()) == static_cast<evo::Configuration>(row));
        CHECK((application.world().ticks() > 0) == release);
        CHECK(application.world().settings().habitat == habitat);
        CHECK(application.world().settings().tools == tools);
        CHECK(application.world().settings().settling == settling);
        CHECK(application.world().settings().experience_rate ==
              (tools ? evo::experience_learning_rate : 0.f));
        CHECK(application.world().rift_gate().has_value() == (habitat == evo::Habitat::rift));
        CHECK((application.world().open_terrain() != nullptr) == (habitat == evo::Habitat::open));
        CHECK(application.world().work_sites().has_value() == tools);
        CHECK(application.world().stones().empty() == !tools);
        const auto count = evo::census(application.world());
        // A pupil of Demo's, of Dotio's and of i4sim's AI each founded a tribe; in the world
        // of the release the graduates of each habitat's school did, and each still lives.
        REQUIRE(count.tribes.size() == (release ? evo::habitats.size() : 3));
        for (const auto living : count.tribes)
            CHECK(living > 0);
        CHECK(count.hunters == (hunters ? static_cast<std::size_t>(evo::school::default_hunters) : 0));
        SyntheticInput input;
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
    }
    CHECK_THROWS_AS(registration.create(runtime.camera, launcher::evo_habitat_count), std::out_of_range);

    // The world of the release is the stored open world, which settles and has the founders
    // of the stored schools' graduates.
    const auto stored = evo::stored_open_world();
    CHECK(stored.settings().settling);
    CHECK(std::ranges::equal(stored.founders(), evo::graduate_founders(evo::stored_schools()),
                             [](const evo::Founder &one, const evo::Founder &other) {
                                 return one.tribe == other.tribe &&
                                        one.brain.genome() == other.brain.genome();
                             }));
    const auto released = evo_status_after(evo::create_session(stored), 5, runtime.camera);
    CHECK(evo_status_after(
              registration.create(runtime.camera, static_cast<std::size_t>(EvoHabitat::open_world)), 5,
              runtime.camera) == released);

    // The row's meadow is the one of the same seed with every school and Demo's pupil as the
    // hunters' founder, also when the founders come from an earlier start.
    const auto hunted_maze = static_cast<std::size_t>(EvoHabitat::maze_with_hunters);
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::maze;
    settings.hunters = evo::school::default_hunters;
    settings.movement = evo::default_movement;
    const auto by_hand = evo_status_after(
        evo::create_session(
            seed, evo::school::founders(seed, evo::school::Schools::all, evo::school::HunterSchool::demo),
            settings),
        5, runtime.camera);
    CHECK(by_hand.find("tick 0 ") == std::string::npos);
    for (int start = 0; start < 2; ++start)
        CHECK(evo_status_after(registration.create(runtime.camera, hunted_maze), 5, runtime.camera) ==
              by_hand);

    // The settlers are `kinetra_evo --seed 1 --settle`: seed 1's founders of every school, no
    // hunters, settling, whatever the launcher's seed.
    evo::WorldSettings film;
    film.settling = true;
    film.movement = evo::default_movement;
    const auto film_seed = launcher::evo_settlers_seed;
    CHECK(
        evo_status_after(registration.create(runtime.camera, static_cast<std::size_t>(EvoHabitat::settlers)),
                         5, runtime.camera) ==
        evo_status_after(
            evo::create_session(film_seed, evo::school::grazer_founders(film_seed, evo::school::Schools::all),
                                film),
            5, runtime.camera));
}

TEST_CASE("the founders' school wait draws while they learn, and Escape goes back to the page") {
    using launcher::SchoolWait;
    Runtime runtime("Launcher integration", 160, 120);
    runtime.poll(false);
    std::atomic<bool> released{false};
    bool founded = false;
    // A school that waits for the test, so the wait is seen before and after its pupil leaves.
    SchoolWait wait(
        [&](const evo::school::Graduated &graduated) {
            while (!released.load())
                std::this_thread::yield();
            graduated({"Demo", false, 0, {}});
            return std::vector<evo::Founder>{};
        },
        1, "Demo teaches them.",
        [&](const std::vector<evo::Founder> &) {
            founded = true;
            return std::unique_ptr<Session>{};
        });
    SyntheticInput input;
    wait.advance(0.5, input.next_frame(), runtime.camera);
    wait.render(runtime);
    CHECK(wait.title() == "Evo");
    CHECK_FALSE(wait.close_on_escape());
    CHECK(wait.world() == nullptr);
    wait.advance(0, input.tap(Key::escape).next_frame(), runtime.camera);
    CHECK(wait.request() == kinetra::SessionRequest::configurations);
    released = true;
    CHECK_FALSE(founded);

    // Before a pupil leaves school the bound of the build shows; then the pace of those so far.
    CHECK(SchoolWait::seconds_left(0, 0, 3) >= 5);
    CHECK(SchoolWait::seconds_left(2, 1, 3) == 4);
    CHECK(SchoolWait::seconds_left(3, 3, 3) == 0);
    // A bound the first pupil outlasts grows instead of promising a second.
    CHECK(SchoolWait::seconds_left(130, 0, 3) > 1);

    // A program that films frames waits for the world instead of drawing the wait.
    auto schooling = std::make_unique<SchoolWait>(
        [](const evo::school::Graduated &graduated) {
            graduated({"Demo", false, 0, {}});
            return std::vector<evo::Founder>{};
        },
        1, "Demo teaches them.",
        [&](const std::vector<evo::Founder> &) { return start(Variant::demo, runtime.camera); });
    CHECK(launcher::shown(schooling.get()) == schooling.get());
    schooling->finish(runtime.camera);
    REQUIRE(schooling->world() != nullptr);
    CHECK(launcher::shown(schooling.get()) == schooling->world());
    auto *world = schooling->world();
    const auto demo = launcher::schooled(std::move(schooling), runtime.camera);
    CHECK(demo.get() == world);
    CHECK(dynamic_cast<demo::Session *>(demo.get()) != nullptr);
}

TEST_CASE("the i4sim blueprint screen asks for the menu on escape") {
    Runtime runtime("Launcher integration", 160, 120);
    runtime.poll(false);
    auto session = start(Variant::i4sim, runtime.camera);
    SyntheticInput input;
    session->advance(0, input.next_frame(), runtime.camera);
    session->advance(0, input.tap(Key::escape).next_frame(), runtime.camera);
    CHECK(session->request() == SessionRequest::menu);
}

TEST_CASE("the debug shortcut opens the menu in dotio and demo and its rows reach the application") {
    Runtime runtime("Debug integration", 640, 480);
    runtime.reader().read_back(true);
    runtime.poll(false);
    SyntheticInput input;
    {
        auto session = start(Variant::dotio, runtime.camera);
        session->advance(0, input.next_frame(), runtime.camera);
        CHECK_MESSAGE(status(*session).find("DEBUG") == std::string::npos, "Dotio debug must be opt-in");
        // Shift+Ctrl switches Debug Mode on and shows the menu, without the settings panel.
        session->advance(0, debug_keys(input), runtime.camera);
        CHECK_MESSAGE(status(*session).find("DEBUG") != std::string::npos,
                      "the debug shortcut did not switch Debug Mode on");
        CHECK_MESSAGE(!paused(*session), "the debug shortcut opened the settings panel");
        // RUNNING pauses and resumes.
        session->advance(0, menu_click(input, runtime, *session, "RUNNING"), runtime.camera);
        CHECK_MESSAGE(paused(*session), "RUNNING did not pause Dotio");
        session->advance(0, menu_click(input, runtime, *session, "RUNNING"), runtime.camera);
        CHECK_MESSAGE(!paused(*session), "RUNNING did not resume Dotio");
        // LAYERS opens the layers; click each but AIDS. FORCES adds its four parts, which start
        // on and are left so; PATHS adds its four, which start off. The panel consumes the
        // click, so none of these clicks shoots.
        session->advance(0, menu_click(input, runtime, *session, "LAYERS"), runtime.camera);
        for (const auto label : {"VELOCITY", "FORCES", "PATHS", "WANDER", "PURSUE", "KAMIKAZE", "RECOVERY",
                                 "COLLISION SHAPES", "ACTIVE AGENTS", "AI STATES", "HIDING HITS"})
            session->advance(0, menu_click(input, runtime, *session, label), runtime.camera);
        session->render(runtime);
        const auto layers = section_rows(*session, "LAYERS");
        REQUIRE(layers.size() == 16);
        for (const auto &[index, row] : layers) {
            CAPTURE(row.label);
            CHECK_MESSAGE(checked(runtime, index, row.depth) == (row.label != "AIDS"),
                          "a Dotio layer row is not as clicked");
        }
        // ZOOM, a row of SIMULATION, with its [-] button.
        session->advance(0, menu_click(input, runtime, *session, "SIMULATION"), runtime.camera);
        const float zoom = runtime.camera.pixels_per_unit;
        session->advance(0,
                         menu_click(input, runtime, *session, "ZOOM",
                                    DebugMenu::decrease_left + DebugMenu::stepper_width / 2),
                         runtime.camera);
        CHECK_MESSAGE(runtime.camera.pixels_per_unit < zoom, "the ZOOM row did not zoom out");
        session->advance(0, menu_click(input, runtime, *session, "GHOST CAMERA"), runtime.camera);
        CHECK_MESSAGE(status(*session).find("GHOST") != std::string::npos, "GHOST CAMERA did not detach");
        // SYSTEMS opens its rows and closes SIMULATION.
        CHECK(status(*session).find("systems off") == std::string::npos);
        session->advance(0, menu_click(input, runtime, *session, "SYSTEMS"), runtime.camera);
        session->advance(0, menu_click(input, runtime, *session, "MOVE ENEMIES"), runtime.camera);
        CHECK_MESSAGE(status(*session).find("systems off: MOVE ENEMIES") != std::string::npos,
                      "the MOVE ENEMIES row did not switch the system off");
        session->render(runtime);
        CHECK(glGetError() == GL_NO_ERROR);
    }
    auto session = start(Variant::demo, runtime.camera);
    session->advance(0, input.next_frame(), runtime.camera);
    session->advance(0, debug_keys(input), runtime.camera);
    session->advance(0, menu_click(input, runtime, *session, "RUNNING"), runtime.camera);
    CHECK_MESSAGE(paused(*session), "RUNNING did not pause the Demo");
    session->advance(0, menu_click(input, runtime, *session, "RUNNING"), runtime.camera);
    CHECK_MESSAGE(!paused(*session), "RUNNING did not resume the Demo");
    const float zoom = runtime.camera.pixels_per_unit;
    session->advance(
        0,
        menu_click(input, runtime, *session, "ZOOM", DebugMenu::increase_left + DebugMenu::stepper_width / 2),
        runtime.camera);
    CHECK_MESSAGE(runtime.camera.pixels_per_unit > zoom, "the ZOOM row did not zoom in");
    session->advance(0, menu_click(input, runtime, *session, "GHOST CAMERA"), runtime.camera);
    session->advance(0.05, input.press(Key::right).next_frame(), runtime.camera);
    CHECK_MESSAGE(
        (runtime.camera.position.x > 0 && status(*session).find("camera FREE") != std::string::npos),
        "Demo debug Ghost did not route arrow input to the camera");
    input.release(Key::right);
    // SYSTEMS opens its rows and closes SIMULATION.
    CHECK(status(*session).find("systems off") == std::string::npos);
    session->advance(0, menu_click(input, runtime, *session, "SYSTEMS"), runtime.camera);
    session->advance(0, menu_click(input, runtime, *session, "STEER AGENTS"), runtime.camera);
    CHECK_MESSAGE(status(*session).find("systems off: STEER AGENTS") != std::string::npos,
                  "the STEER AGENTS row did not switch the system off");
    session->advance(0, debug_keys(input), runtime.camera);
    session->advance(0, click_at(input, runtime.camera.viewport / 2), runtime.camera);
    CHECK_MESSAGE(status(*session).find("teleported") != std::string::npos,
                  "Demo Ghost click failed to teleport into free space");
    session->render(runtime);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("SCENARIOS in demo, DIFFICULTY in dotio and HABITATS in evo ask for the launcher's configuration "
          "page") {
    Runtime runtime("Configuration buttons", 640, 480);
    runtime.reader().read_back(true);
    runtime.poll(false);
    struct Button {
        Variant variant;
        std::string_view label;
        /// Help lines of the application's SIM CONTROLS section.
        std::size_t sim_lines;
    };
    for (const auto &[variant, label, sim_lines] :
         {Button{Variant::demo, "SCENARIOS", 5}, Button{Variant::dotio, "DIFFICULTY", 4},
          Button{Variant::evo, "HABITATS", 5}}) {
        CAPTURE(label);
        auto session = start(variant, runtime.camera);
        SyntheticInput input;
        session->advance(0, input.next_frame(), runtime.camera);
        const auto rows = dynamic_cast<kinetra_lab::Session &>(*session).debug_rows();
        CHECK_MESSAGE(std::ranges::find(rows, label, &kinetra::DebugRowLabel::label) == rows.end(),
                      "the button is still a row of the debug menu");
        // The button is the settings panel's, so it works with the debug mode off; Demo
        // starts with it on.
        session->advance(0, settings_key(input), runtime.camera);
        PanelLayout layout(sim_lines, runtime.camera.viewport, actions_of(variant));
        if (variant == Variant::demo)
            session->advance(0, layout.click_row(input, "DEBUG MODE"), runtime.camera);
        session->render(runtime);
        // The label is drawn on the button: ink where its text goes, and not the default
        // LAUNCHER, which the layout's own panel draws for comparison. Antialiased text is
        // compared by area, not by one pixel.
        const auto text_area = [&](float width) {
            const Vec2 top_left{SettingsOverlay::leave_x - width / 2, layout.overlay.actions_y()};
            return Aabb{layout.overlay.screen_point(runtime.camera.viewport, top_left),
                        layout.overlay.screen_point(runtime.camera.viewport, top_left + Vec2{width, 7})};
        };
        CHECK_MESSAGE(inked(runtime, text_area(text_width(label)), overlay::text_color) > 20,
                      "the button does not show its label");
        const auto button = text_area(std::max(text_width(label), text_width("LAUNCHER")));
        const auto with_label = pixels(runtime, button);
        runtime.begin({0, 0, 0});
        layout.overlay.draw(runtime);
        runtime.end();
        const auto with_launcher = pixels(runtime, button);
        std::size_t different = 0;
        for (std::size_t i = 0; i < with_label.size(); ++i)
            different += std::abs(int(with_label[i]) - int(with_launcher[i])) > 60;
        CHECK_MESSAGE(different > 20, "the button shows LAUNCHER, not its label");
        CHECK(session->request() == SessionRequest::none);
        session->advance(0, layout.click_action(input, SettingsOverlay::leave_x), runtime.camera);
        CHECK_MESSAGE(session->request() == SessionRequest::configurations,
                      "the button did not ask for the configuration page");
    }
}

TEST_CASE("every session reports the rows of its debug menu") {
    Runtime runtime("Debug rows", 640, 480);
    runtime.poll(false);
    for (auto variant : {Variant::demo, Variant::dotio, Variant::i4sim}) {
        CAPTURE(static_cast<int>(variant));
        auto session = start(variant, runtime.camera);
        auto &lab_session = dynamic_cast<kinetra_lab::Session &>(*session);
        SyntheticInput input;
        session->advance(0, input.next_frame(), runtime.camera);
        if (variant == Variant::i4sim) {
            CHECK_MESSAGE(lab_session.debug_rows().empty(), "the blueprint screen has no debug menu");
            // Past the showcase scenes to the first blueprint.
            for (std::size_t scene = 0; scene < showcase_scenes(); ++scene)
                session->advance(0, input.tap(Key::right).next_frame(), runtime.camera);
            session->advance(0, input.tap(Key::enter).next_frame(), runtime.camera);
        }
        // The rows are there whether the menu shows or not, with SIMULATION open at the start.
        auto rows = lab_session.debug_rows();
        REQUIRE(rows.size() > 8);
        CHECK((rows[0].label == "SIMULATION" && rows[0].depth == 0));
        CHECK((rows[1].label == "RUNNING" && rows[1].depth == 1));
        CHECK((rows[3].label == "UPS" && rows[4].label == "FPS"));
        CHECK((rows[6].label == "ZOOM" && rows[6].depth == 1));
        CHECK(rows[8].label == "LAYERS");
        // A click on a heading changes them: LAYERS opens and SIMULATION closes.
        session->advance(0, debug_keys(input), runtime.camera);
        session->advance(0, menu_click(input, runtime, *session, "LAYERS"), runtime.camera);
        rows = lab_session.debug_rows();
        REQUIRE(rows.size() > 2);
        CHECK(rows[1].label == "LAYERS");
        CHECK_MESSAGE(rows[2].depth == 1, "the rows of the open section follow its heading");
    }
}

TEST_CASE("SAVE AS FILE, then Demo's page: the saved scene is there and runs (#919)") {
    Runtime runtime("Saved scene", 640, 480);
    runtime.poll(false);
    launcher::Options options{12, 42, dotio::default_difficulty};
    options.scene_files = true;
    constexpr auto demo = std::size_t(Variant::demo);
    SessionHost host(launcher::applications(options));
    LaunchMenu menu(host.choices());
    // A scene card under MY SCENES whose configuration is named `name`, as the menu shows it.
    const auto my_scene = [&](const std::string &name) -> std::optional<std::size_t> {
        const auto choice = host.choices()[demo];
        const auto mine =
            std::ranges::find(choice.entries, std::string(launcher::my_scenes_row), &LaunchEntry::name);
        REQUIRE(mine != choice.entries.end());
        for (const auto &card : mine->entries)
            if (card.configuration && choice.configurations.at(*card.configuration) == name)
                return card.configuration;
        return std::nullopt;
    };
    REQUIRE_FALSE(my_scene("CROSSING"));
    const auto configurations = host.choices()[demo].configurations;
    const auto save =
        std::ranges::find(configurations, std::string(launcher::save_as_file_row) + " CROSSING");
    REQUIRE(save != configurations.end());
    const auto save_index = std::size_t(save - configurations.begin());

    // The notice of SAVE AS FILE draws, and Enter leaves it for Demo's page, which lists the scene.
    SyntheticInput input;
    host.start({demo, save_index}, runtime.camera);
    CHECK(host.step(0, input.next_frame(), runtime.camera, menu) == SessionStep::running);
    host.session()->render(runtime);
    CHECK(host.step(0, input.tap(Key::enter).next_frame(), runtime.camera, menu) == SessionStep::menu);
    menu.update(input.next_frame(), runtime.camera.viewport);
    runtime.begin();
    menu.draw(runtime);
    runtime.end();
    const auto saved = my_scene("CROSSING");
    REQUIRE(saved);
    host.start({demo, *saved}, runtime.camera);
    for (int frame = 0; frame < 10; ++frame) {
        CHECK(host.step(1.0 / 60, input.next_frame(), runtime.camera, menu) == SessionStep::running);
        host.session()->render(runtime);
    }
    CHECK(host.session()->title().find("CROSSING") != std::string::npos);
}

TEST_CASE("lab bindings keep m and escape inside the running session") {
    Runtime runtime("Launcher bindings", 160, 120);
    struct LoopSession final : kinetra_lab::Session {
        int &updates, &destroyed;
        LoopSession(int &u, int &d) : updates(u), destroyed(d) {}
        ~LoopSession() override { ++destroyed; }
        void advance(double elapsed, const Input &input, Camera2D &) override {
            if (updates == 0)
                CHECK_MESSAGE((elapsed == 0 && !input.hit(Key::enter)),
                              "launcher selection leaked into the session");
            ++updates;
        }
        void render(Runtime &r) override {
            r.begin();
            r.end();
            SDL_Event event{};
            event.type = SDL_KEYDOWN;
            event.key.keysym.sym = updates % 2 ? SDLK_m : SDLK_ESCAPE;
            REQUIRE(SDL_PushEvent(&event) == 1);
        }
        std::string title() override { return "LOOP TEST"; }
        std::string status() override { return {}; }
    };
    int updates = 0, destroyed = 0;
    SDL_Event enter{};
    enter.type = SDL_KEYDOWN;
    enter.key.keysym.sym = SDLK_RETURN;
    REQUIRE(SDL_PushEvent(&enter) == 1);
    const int frames = run_launcher(
        runtime,
        {{{"REGISTERED", "TEST", {}, 0},
          [&](Camera2D &, std::size_t) { return std::make_unique<LoopSession>(updates, destroyed); }}},
        std::nullopt, 4, launcher::bindings);
    CHECK(frames == 4);
    CHECK_MESSAGE(updates == 4, "M or Escape left the session");
    CHECK(destroyed == 1);
}

namespace {
/// A lab's first session as its direct executable builds it, played by a script instead of the
/// window: it opens the settings panel and presses the panel's first button (SCENARIOS,
/// DIFFICULTY or HABITATS), or presses Escape on i4sim's blueprint screen, the way a user
/// opens the lab's menu. `asked` is set when the lab asks its host for its menu or its
/// configurations.
class OpensItsMenu final : public Session {
    std::unique_ptr<Session> lab_;
    Variant variant_;
    bool &asked_;
    SyntheticInput input_;
    PanelLayout layout_;
    int frame_{};

  public:
    OpensItsMenu(std::unique_ptr<Session> lab, Variant variant, std::size_t sim_lines, Vec2 viewport,
                 bool &asked)
        : lab_(std::move(lab)), variant_(variant), asked_(asked),
          layout_(sim_lines, viewport, actions_of(variant)) {}
    OpensItsMenu(const OpensItsMenu &) = delete;
    OpensItsMenu &operator=(const OpensItsMenu &) = delete;
    void advance(double, const Input &, Camera2D &camera) override {
        const auto step = frame_++;
        if (step == 0)
            lab_->advance(0, input_.next_frame(), camera);
        else if (variant_ == Variant::i4sim)
            lab_->advance(0, input_.tap(Key::escape).next_frame(), camera);
        else if (step == 1)
            lab_->advance(0, settings_key(input_), camera);
        else
            lab_->advance(0, layout_.click_action(input_, SettingsOverlay::leave_x), camera);
        const auto asked = lab_->request();
        asked_ = asked_ || asked == SessionRequest::menu || asked == SessionRequest::configurations;
    }
    void render(Runtime &runtime) override { lab_->render(runtime); }
    std::string title() override { return lab_->title(); }
    SessionRequest request() const override { return lab_->request(); }
    bool close_on_escape() const override { return lab_->close_on_escape(); }
};
} // namespace

TEST_CASE("each lab started alone opens its own menu instead of ending the program") {
    // SMB-M87/Kinetra-Lab#777: a direct executable ran its session with run_session, which ends
    // on the first button of the settings panel; the window closed as if it had crashed.
    Runtime runtime("Alone", 640, 480);
    runtime.poll(false);
    struct Lab {
        Variant variant;
        /// Help lines of the lab's SIM CONTROLS section.
        std::size_t sim_lines;
    };
    constexpr int frame_limit = 12;
    for (const auto &[variant, sim_lines] :
         {Lab{Variant::demo, 4}, Lab{Variant::dotio, 3}, Lab{Variant::i4sim, 0}, Lab{Variant::evo, 8}}) {
        CAPTURE(static_cast<int>(variant));
        const launcher::Options options{0, 42, dotio::default_difficulty};
        bool asked = false;
        auto first = std::make_unique<OpensItsMenu>(start(variant, runtime.camera), variant, sim_lines,
                                                    runtime.camera.viewport, asked);
        const int frames = launcher::run_alone(runtime, variant, options, std::move(first), frame_limit);
        CHECK_MESSAGE(asked, "the lab's session never asked for its menu");
        CHECK_MESSAGE(frames == frame_limit, "the run ended when the lab asked for its menu");
        const char *title = SDL_GetWindowTitle(SDL_GL_GetCurrentWindow());
        REQUIRE(title != nullptr);
        CHECK_MESSAGE(std::string_view(title) == launcher_window_title, "the window does not show the menu");
    }
}

TEST_CASE("a lab started alone is the only entry of its menu, and starts fresh from it") {
    Runtime runtime("Alone registration", 160, 120);
    for (const auto variant : {Variant::demo, Variant::dotio, Variant::i4sim, Variant::evo}) {
        CAPTURE(static_cast<int>(variant));
        const launcher::Options options{0, 42, dotio::default_difficulty};
        const auto all = launcher::applications(options);
        auto &camera = runtime.camera;
        auto first = start(variant, camera);
        const auto *const handed = first.get();
        auto alone = launcher::alone(variant, options, std::move(first));
        REQUIRE(alone.size() == 1);
        CHECK(alone[0].choice.name == all.at(static_cast<std::size_t>(variant)).choice.name);
        // The first start returns the executable's own session; a later one a new session.
        CHECK(alone[0].create(camera, 0).get() == handed);
        if (variant != Variant::evo) // Evo's next start sends its founders to school again.
            CHECK(alone[0].create(camera, 0).get() != nullptr);
    }
    CHECK_THROWS_AS(launcher::alone(Variant::demo, {}, nullptr), std::invalid_argument);
}

TEST_CASE("every start of a lab started alone shares the executable's helper memory") {
    // The first session is the executable's, built with the memory it puts in the options; a
    // later start from the lab's menu must use the same one, or its CALM MODE and SOUND differ.
    Runtime runtime("Alone guide", 160, 120);
    const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    const launcher::Options options{.seed = 42,
                                    .dotio_difficulty = dotio::default_difficulty,
                                    .demo_scenario = static_cast<std::size_t>(demo::Scenario::terrain),
                                    .guide = guide};
    auto alone =
        launcher::alone(Variant::demo, options, demo::create_session(0, 42, demo::Scenario::terrain, guide));
    // Each session keeps the memory it was started with: a start that holds the executable's
    // one adds a holder of it.
    const auto first = alone[0].create(runtime.camera, options.demo_scenario);
    REQUIRE(first);
    const auto held = guide.use_count();
    const auto later = alone[0].create(runtime.camera, static_cast<std::size_t>(demo::Scenario::gravity));
    REQUIRE(later);
    CHECK_MESSAGE(guide.use_count() == held + 1, "a later start has a helper memory of its own");
}

TEST_CASE("a preview renders without touching the run's audio") {
    Runtime runtime("Launcher preview", 320, 180);
    runtime.poll(false);
    // The menu's audio as a person set it, unlike the run's SOUND (on, volume 0.3) the labs carry.
    runtime.audio().apply({.on = true, .volume = 0.5f});
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    SyntheticInput input;
    for (const auto variant : {Variant::demo, Variant::dotio, Variant::i4sim}) {
        CAPTURE(static_cast<int>(variant));
        const auto &registration = registrations.at(static_cast<std::size_t>(variant));
        auto preview = registration.preview(runtime.camera, 1);
        REQUIRE(preview);
        for (int frame = 0; frame < 3; ++frame) {
            preview->advance(1.0 / 60.0, input.next_frame(), runtime.camera);
            preview->render(runtime);
        }
        CHECK(runtime.audio().settings().volume == 0.5f);
        CHECK(runtime.audio().error().empty());
        CHECK_FALSE(runtime.audio().available());
    }
    // The session itself applies the run's SOUND, which the check above would catch.
    auto session = registrations.at(static_cast<std::size_t>(Variant::demo)).create(runtime.camera, 1);
    session->advance(1.0 / 60.0, input.next_frame(), runtime.camera);
    session->render(runtime);
    CHECK(runtime.audio().settings().volume == 0.3f);
}
