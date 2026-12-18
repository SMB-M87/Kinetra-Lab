// Session tests for blueprint-screen messages and their error panel, the HUD's line layout, the mover
// inspector, and the rendered controls and traffic overlays, and world-view tests for routes and
// detection ranges drawn under the movers they cross, seek arrows over them, and for a route
// that starts over its mover. CTest labels the suite `graphics`.
//
// Set I4SIM_CAPTURE=<file.ppm> to save the frame after the Motion checks.
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/controller.h"
#include "i4sim/presentation/detail/hud.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/session.h"
#include "i4sim/presentation/theme.h"
#include "i4sim/testing/showcase.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/route.h"

#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/error_view.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/view/synthetic_input.h>

#include <SDL2/SDL.h>
#include <doctest/doctest.h>
#include <glad/glad.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

using namespace kinetra;

namespace {
using CreateSession = std::unique_ptr<kinetra_lab::Session> (*)(std::uint32_t, const std::filesystem::path &,
                                                                const std::optional<std::filesystem::path> &,
                                                                bool, unsigned,
                                                                std::shared_ptr<kinetra_lab::GuideMemory>);
static_assert(std::is_same_v<decltype(&i4sim::create_session), CreateSession>);

/// Writes the showcase blueprint `name` without its scenario section into `directory`, so
/// the test builds the scene through the debug menu and mouse goals instead. The section is
/// the last property of every showcase file.
std::filesystem::path without_scenario(std::string_view name, const std::filesystem::path &directory) {
    std::ifstream in(i4sim::test::showcase_blueprint(name));
    const std::string json{std::istreambuf_iterator<char>(in), {}};
    // Cut at the comma before the key, so the result is valid JSON with any line endings.
    const auto key = json.find("\"scenario\"");
    REQUIRE_MESSAGE(key != std::string::npos, "Showcase blueprint lacks its scenario section");
    const auto section = json.rfind(',', key);
    std::filesystem::create_directories(directory);
    const auto file = directory / (std::string(name) + ".json");
    std::ofstream(file) << json.substr(0, section) << "\n}\n";
    return file;
}

/// Where a click acts on the debug-menu row labelled `label` of `session`, as the session
/// lists its rows now (kinetra_lab::Session::debug_rows), with the menu where sessions place
/// it: on its label, or at panel x `x`. Throws, naming the rows, when no row has the label or
/// it lies below the window (kinetra_lab::debug_row_point).
Vec2 row_point(kinetra_lab::Session &session, Vec2 viewport, std::string_view label,
               std::optional<float> x = std::nullopt) {
    return kinetra_lab::debug_row_point(viewport, session.debug_rows(), label, x);
}

/// A settings panel with the same Lab rows as a session's, its help collapsed as the
/// session's panel opens: the tests find the session's rows and buttons through it, so they
/// follow the shared layout.
const SettingsOverlay &settings_mirror() {
    static bool statistics{}, debug{}, frame_times{};
    static kinetra::Accessibility accessibility;
    static kinetra::SoundSettings sound;
    static const SettingsOverlay mirror(
        kinetra_lab::settings_rows(statistics, debug, frame_times, accessibility, sound, {"LINE"}, {"LINE"}));
    return mirror;
}

/// The settings panel's action row, at the button centered on panel x `x`.
Vec2 settings_action(Vec2 viewport, float x) {
    const auto &mirror = settings_mirror();
    return mirror.screen_point(viewport, {x, mirror.actions_y() + 3});
}

/// The debug menu where sessions place it (SettingsOverlay::update_debug); its row points do
/// not depend on its rows.
DebugMenu placed_menu() {
    DebugMenu menu;
    menu.screen_origin = SettingsOverlay::debug_menu_origin;
    return menu;
}

/// The frame of a click at `point` from `input`: the pointer moves there and the left button
/// goes down and up.
Input click_at(SyntheticInput &input, Vec2 point) {
    return input.move_to(point).click().next_frame();
}

/// The frame of a Shift-click at `point` from `input`, the gesture that sends the selected
/// mover there; Shift goes down before the click and up after it.
Input shift_click_at(SyntheticInput &input, Vec2 point) {
    const auto frame = input.press(Key::shift).move_to(point).click().next_frame();
    input.release(Key::shift);
    return frame;
}

/// What the window reports while the right button goes down, stays down one frame without
/// events and comes up: SDL events pushed into the real window, read back through
/// Runtime::poll.
struct RightButtonFrames {
    bool delivered{true};            ///< SDL took every event, and every poll kept the window open.
    bool unfocused{};                ///< A poll after the press reported a focus loss (Input::focus_lost).
    bool press_edge{}, press_down{}; ///< right_clicked and right_mouse_down in the press frame.
    bool hold_edge{}, hold_down{};   ///< The same in the frame after it.
    bool release_down{true};         ///< right_mouse_down after the release.
};

RightButtonFrames right_button_frames(Runtime &runtime) {
    RightButtonFrames frames;
    const auto poll = [&]() -> const Input & {
        frames.delivered = runtime.poll(false) && frames.delivered;
        frames.unfocused = runtime.input().focus_lost || frames.unfocused;
        return runtime.input();
    };
    const auto push = [&](Uint32 type) {
        SDL_Event event{};
        event.type = type;
        event.button.button = SDL_BUTTON_RIGHT;
        frames.delivered = SDL_PushEvent(&event) == 1 && frames.delivered;
    };
    // Events already queued, a focus change among them, go before the press and count for
    // nothing.
    poll();
    frames.unfocused = false;
    push(SDL_MOUSEBUTTONDOWN);
    const Input &press = poll();
    frames.press_edge = press.right_clicked;
    frames.press_down = press.right_mouse_down;
    const Input &hold = poll();
    frames.hold_edge = hold.right_clicked;
    frames.hold_down = hold.right_mouse_down;
    push(SDL_MOUSEBUTTONUP);
    frames.release_down = poll().right_mouse_down;
    return frames;
}

/// The right button through the real window, in a sequence the window kept its focus in.
/// The Windows job opens real windows (no offscreen video driver) and runs the graphics tests
/// in parallel, so another test's window can take the focus at any moment; the window then
/// lets go of every button, as it should (Window::poll), and that sequence says nothing about
/// the right button. Such a sequence is run again, at most `attempts` times in all.
RightButtonFrames focused_right_button_frames(Runtime &runtime, int attempts = 5) {
    auto frames = right_button_frames(runtime);
    for (int attempt = 1; frames.unfocused && attempt < attempts; ++attempt)
        frames = right_button_frames(runtime);
    return frames;
}

/// Opens the settings panel with Ctrl and clicks `point` in it.
void click_in_settings(kinetra_lab::Session &session, SyntheticInput &input, Camera2D &camera, Vec2 point) {
    session.advance(0, input.tap(Key::control).next_frame(), camera);
    session.advance(0, click_at(input, point), camera);
}

/// Number of showcase scenes, the first cards of the blueprint screen.
std::size_t showcase_scenes() {
    const auto cards = i4sim::catalog_cards(i4sim::default_blueprint_directory());
    return static_cast<std::size_t>(
        std::count_if(cards.begin(), cards.end(), [](const auto &card) { return card.showcase; }));
}

/// Window position of `button` in the top bar of the blueprint screen for the default catalog,
/// located through the layout of a menu with as many cards.
Vec2 blueprint_button(Vec2 viewport, FooterButton button) {
    const MenuLayout layout(viewport, i4sim::catalog_cards(i4sim::default_blueprint_directory()).size());
    return (button == FooterButton::launcher ? layout.launcher_button : layout.exit_button).center();
}

/// Whether `pixel` shows `color`, within 25 of 255 per channel.
bool shows_color(std::array<std::uint8_t, 4> pixel, kinetra::Color color) {
    const auto near = [](std::uint8_t channel, float wanted) {
        const float difference = static_cast<float>(channel) - wanted * 255;
        return difference > -25 && difference < 25;
    };
    return near(pixel[0], color.r) && near(pixel[1], color.g) && near(pixel[2], color.b);
}
} // namespace

TEST_CASE("the HUD message sits directly above the statistics and pushes the text above it up") {
    const auto none = i4sim::hud_lines(0);
    CHECK_MESSAGE(none.message == 3, "lines 1 and 2 stay the statistics', shown or hidden");
    CHECK(none.inspection == 3);
    CHECK(none.description == 5);
    const auto two = i4sim::hud_lines(2);
    CHECK(two.message == 3);
    CHECK(two.inspection == 5);
    CHECK(two.description == 7);
    CHECK_THROWS_AS(i4sim::hud_lines(-1), std::invalid_argument);
}

TEST_CASE("a load error shows in a panel over the blueprint menu that its X closes") {
    // A folder of its own per run, as the catalog-recovery case below makes.
    const auto directory = std::filesystem::temp_directory_path() /
                           ("i4sim-error-panel-test-" +
                            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(directory);
    const auto broken = directory / "broken.json";
    std::ofstream(broken) << "{ \"name\": ";
    auto session = i4sim::create_session(42, i4sim::default_blueprint_directory(), broken);
    Camera2D camera;
    camera.viewport = {1280, 720};
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    const std::string prefix = "Loadscreen | ";
    REQUIRE(session->status().starts_with(prefix));
    const auto message = session->status().substr(prefix.size());
    // The blueprint menu keeps no region clear of its panel (kinetra::LaunchMenu::draw()).
    CHECK_FALSE(error_panel::lines(message, camera.viewport).empty());

    const auto panel = error_panel::bounds(message, camera.viewport);
    // Only a click off the X: no control lies below the panel's center, so this checks that
    // the message stays. Kinetra's launcher tests cover the panel's capture.
    session->advance(0, click_at(input, {(panel.min.x + panel.max.x) / 2, (panel.min.y + panel.max.y) / 2}),
                     camera);
    CHECK_MESSAGE(session->status() == prefix + message, "a click on the text keeps the message");

    const auto close = error_panel::close_bounds(message, camera.viewport);
    session->advance(0, click_at(input, (close.min + close.max) / 2), camera);
    CHECK(session->status() == "Loadscreen");
    std::filesystem::remove_all(directory);
}

TEST_CASE("a rejected goal expires on the blueprint screen") {
    auto session = i4sim::create_session(42, i4sim::default_blueprint_directory(),
                                         i4sim::test::showcase_blueprint("corridor-passing"));
    Camera2D camera;
    camera.viewport = {1280, 800};
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);

    input.move_to(camera.world_to_screen({300, -700}));
    session->advance(0, input.click(MouseButton::right).next_frame(), camera);
    session->advance(0, shift_click_at(input, camera.world_to_screen({1300, -700})), camera);

    click_in_settings(*session, input, camera, settings_action(camera.viewport, SettingsOverlay::leave_x));
    session->advance(0, input.next_frame(), camera);
    REQUIRE(session->status().starts_with("Loadscreen | GOAL REJECTED"));

    session->advance(3.9, input.next_frame(), camera);
    CHECK(session->status().starts_with("Loadscreen | GOAL REJECTED"));
    session->advance(0.2, input.next_frame(), camera);
    CHECK(session->status() == "Loadscreen");
}

TEST_CASE("BLUEPRINTS in the settings panel closes the blueprint, and the next one stays") {
    auto session = i4sim::create_session(42, i4sim::default_blueprint_directory(),
                                         i4sim::test::showcase_blueprint("corridor-passing"));
    Camera2D camera;
    camera.viewport = {1280, 800};
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    REQUIRE_FALSE(session->status().starts_with("Loadscreen"));
    // The button is the settings panel's, so it works with the debug mode off.
    click_in_settings(*session, input, camera,
                      settings_mirror().row_point(camera.viewport, kinetra_lab::settings_row("DEBUG MODE")));
    session->advance(0, click_at(input, settings_action(camera.viewport, SettingsOverlay::resume_x)), camera);
    click_in_settings(*session, input, camera, settings_action(camera.viewport, SettingsOverlay::leave_x));
    CHECK_MESSAGE(session->request() == SessionRequest::none, "BLUEPRINTS stays in i4sim");
    CHECK_FALSE_MESSAGE(session->status().starts_with("Loadscreen"),
                        "the frame of the click keeps its blueprint");
    session->advance(0, input.next_frame(), camera);
    CHECK(session->status() == "Loadscreen");
    CHECK(session->request() == SessionRequest::none);

    session->advance(0, input.tap(Key::enter).next_frame(), camera); // the first scene
    session->advance(0, input.next_frame(), camera);
    session->advance(0, input.next_frame(), camera);
    CHECK_MESSAGE(!session->status().starts_with("Loadscreen"), "the request closed the next blueprint too");
    CHECK(session->request() == SessionRequest::none);
}

TEST_CASE("LAUNCHER and EXIT of the blueprint screen leave for the launcher and end the program") {
    Camera2D camera;
    camera.viewport = {1280, 800};
    auto session = i4sim::create_session(42, i4sim::default_blueprint_directory());
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    REQUIRE(session->status() == "Loadscreen");
    session->advance(0, click_at(input, blueprint_button(camera.viewport, FooterButton::launcher)), camera);
    CHECK(session->request() == SessionRequest::menu);
    auto exit = i4sim::create_session(42, i4sim::default_blueprint_directory());
    SyntheticInput exit_input;
    exit->advance(0, exit_input.next_frame(), camera);
    exit->advance(0, click_at(exit_input, blueprint_button(camera.viewport, FooterButton::exit)), camera);
    CHECK(exit->request() == SessionRequest::exit);
}

TEST_CASE("the mover inspector and debug pause work together") {
    Runtime runtime("i4sim inspector", 1280, 800);
    runtime.reader().read_back(true);
    auto session = i4sim::create_session(42, i4sim::default_blueprint_directory(),
                                         i4sim::test::showcase_blueprint("corridor-passing"));
    session->render(runtime);
    SyntheticInput input;
    session->advance(0, input.tap(Key::shift).tap(Key::control).next_frame(), runtime.camera);
    const auto click = [&](Vec2 point, bool shift = false) {
        session->advance(0, shift ? shift_click_at(input, point) : click_at(input, point), runtime.camera);
    };
    // The inspector's title bar: pixels of its color left of the close button. Its text and
    // the LOCKED check cover some of them, by how wide the font draws them, so the test
    // counts the bar's pixels in an area instead of probing one.
    const auto title_visible = [&] {
        session->render(runtime);
        const auto &frame = runtime.reader().frame();
        const auto title = overlay::title_color;
        int bar = 0;
        for (int y = 8; y < 30; ++y)
            for (int x = 1200; x < 1250; ++x) {
                const auto rgb = frame.pixel(x, y);
                bar += std::abs(float(rgb[0]) - title.r * 255) < 2 &&
                       std::abs(float(rgb[1]) - title.g * 255) < 2 &&
                       std::abs(float(rgb[2]) - title.b * 255) < 2;
            }
        return bar > 100;
    };
    click(runtime.camera.world_to_screen({300, -700}));
    CHECK(title_visible());
    const float zoom_before_scroll = runtime.camera.pixels_per_unit;
    session->advance(0, input.move_to({1220, 70}).scroll(-3).next_frame(), runtime.camera);
    CHECK(runtime.camera.pixels_per_unit == zoom_before_scroll);
    click(runtime.camera.world_to_screen({1900, -700}));
    CHECK(title_visible());
    click(runtime.camera.world_to_screen({1300, -700}), true);
    CHECK(title_visible());
    const auto running = row_point(*session, runtime.camera.viewport, "RUNNING");
    // A showcase scene loads running.
    click(running);
    CHECK(session->status().ends_with("PAUSED"));
    click(running);
    CHECK(session->status().ends_with("RUNNING"));
    CHECK(title_visible());
    click({1260, 20});
    session->render(runtime);
    CHECK_FALSE(title_visible());
}

TEST_CASE("the inspector and frame graph fit alongside debug in a narrow window") {
    Runtime runtime("Narrow inspector", 320, 240);
    runtime.reader().read_back(true);
    DebugMenu menu;
    menu.visible = true;
    menu.screen_origin = SettingsOverlay::debug_menu_origin;
    bool running = true;
    const auto entries = std::array{debug_check("RUNNING", running)};
    InspectorView view;
    const InspectorSnapshot snapshot{
        "MOVER 0", {{"MOTION", {{"LONG VALUE", std::string(100, 'A')}, {"LAST", "0 MM/S"}}}}};
    FrameTimes times;
    for (std::size_t i = 0; i < FrameTimes::capacity; ++i)
        times.record(0.01);
    const auto viewport = runtime.camera.viewport;
    const auto area = kinetra::inspector_area(menu, viewport, true, kinetra_lab::statistics_space);
    const auto box = view.bounds(snapshot, area);
    const float scale = kinetra::inspector_graph_scale(menu, viewport);
    REQUIRE(scale < 1);
    REQUIRE(box.min.x >= area.min.x);
    runtime.begin({0, 0, 0});
    menu.draw(runtime, entries);
    kinetra::draw_inspector(runtime, menu, &view, &snapshot, &times, kinetra_lab::statistics_space);
    runtime.end();
    const float green_y = box.max.y + 12 + (FrameTimeGraph::height - 4) * scale;
    const auto pixel = runtime.reader().frame().pixel(295, static_cast<int>(std::ceil(green_y)));
    CHECK((pixel[0] < 120 && pixel[1] > 180 && pixel[2] < 140));
    SyntheticInput input;
    const auto click = click_at(input, menu.row_point(viewport, 0));
    CHECK_FALSE(view.update(click, snapshot, area).captured);
    CHECK(menu.update(click, viewport, entries));
    CHECK_FALSE(running);
    CHECK(view.update(click_at(input, {box.max.x - 12, box.min.y + 12}), snapshot, area).close);
}

TEST_CASE("a SYSTEMS row switches a motion system off, and the summary names it only meanwhile") {
    Runtime runtime("i4sim systems", 640, 480);
    runtime.reader().read_back(true);
    auto session = i4sim::create_session();
    SyntheticInput input;
    session->advance(0, input.next_frame(), runtime.camera);
    for (std::size_t scene = 0; scene < showcase_scenes(); ++scene) // past the scenes to the first blueprint
        session->advance(0, input.tap(Key::right).next_frame(), runtime.camera);
    session->advance(0, input.tap(Key::enter).next_frame(), runtime.camera);
    const auto ordinary = session->status();
    REQUIRE(ordinary.ends_with("PAUSED"));
    session->advance(0, input.tap(Key::shift).tap(Key::control).next_frame(), runtime.camera);
    session->render(runtime);
    const auto click_row = [&](std::string_view label) {
        session->advance(0, click_at(input, row_point(*session, runtime.camera.viewport, label)),
                         runtime.camera);
    };
    click_row("SYSTEMS");
    click_row("RESOLVE CONTACTS");
    CHECK(session->status() == ordinary + " | systems off: RESOLVE CONTACTS");
    click_row("PREPARE ROUTES");
    CHECK(session->status() == ordinary + " | systems off: PREPARE ROUTES, RESOLVE CONTACTS");
    click_row("PREPARE ROUTES");
    click_row("RESOLVE CONTACTS");
    CHECK(session->status() == ordinary);
    session->render(runtime);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("the session renders its overlays and handles input and catalog recovery") {
    Runtime runtime("i4sim presentation", 640, 480);
    runtime.reader().read_back(true);
    auto session = i4sim::create_session();
    // Each session gets its own device, which starts with the pointer at the origin and
    // nothing down: a pointer left on the blueprint screen would hover a row.
    SyntheticInput input;
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    CHECK_MESSAGE(session->status().find("Loadscreen") != std::string::npos, "Missing loadscreen");
    const auto tap = [&](Key key) { return input.tap(key).next_frame(); };
    const auto choose = [&] { return tap(Key::enter); };
    const auto run = [&] { return tap(Key::space); };
    const auto debug_menu = [&] { return input.tap(Key::shift).tap(Key::control).next_frame(); };
    for (std::size_t scene = 0; scene < showcase_scenes(); ++scene) // past the scenes to the first blueprint
        session->advance(0, tap(Key::right), runtime.camera);
    session->advance(0, choose(), runtime.camera);
    session->render(runtime);
    CHECK_MESSAGE(session->status().find("PAUSED") != std::string::npos,
                  "Loadscreen did not load paused blueprint");
    // The RUN button: its outline in i4sim's accent (its theme) on the left edge of its box, until a
    // click on it starts the blueprint.
    const auto button = i4sim::start_button(runtime.camera.viewport);
    // Pans the camera until none of the world `points` lies under the RUN button, which sits
    // in the middle of the screen, so that clicks on them select and give goals.
    const auto clear_of_run_button = [&](std::initializer_list<Vec2> points) {
        const auto under_button = [&] {
            return std::ranges::any_of(points, [&](Vec2 point) {
                const auto at = runtime.camera.world_to_screen(point);
                return button.overlaps({at, at});
            });
        };
        for (int step = 0; step < 20 && under_button(); ++step)
            runtime.camera.position.y += 20 / runtime.camera.pixels_per_unit;
        REQUIRE_FALSE(under_button());
    };
    const auto button_outline = [&] {
        session->render(runtime);
        const auto pixel =
            runtime.reader().frame().pixel(int(button.min.x), int((button.min.y + button.max.y) / 2));
        const auto accent = i4sim::theme().colors.accent;
        return std::abs(pixel[0] - accent.r * 255) < 2 && std::abs(pixel[1] - accent.g * 255) < 2 &&
               std::abs(pixel[2] - accent.b * 255) < 2;
    };
    CHECK_MESSAGE(button_outline(), "A paused blueprint did not show its RUN button");
    session->advance(0, click_at(input, (button.min + button.max) / 2), runtime.camera);
    CHECK_MESSAGE(session->status().find("RUNNING") != std::string::npos, "The RUN button did not start");
    CHECK_MESSAGE(!button_outline(), "The RUN button stayed after the start");
    for (Key key : {Key::one, Key::two, Key::three, Key::four, Key::five, Key::six})
        session->advance(1.0 / 60, tap(key), runtime.camera);
    session->render(runtime);
    CHECK_MESSAGE(session->status().find("RUNNING") != std::string::npos, "Pause control failed");
    // Shift+Ctrl opens and closes the debug menu.
    session->advance(0, debug_menu(), runtime.camera);
    // A click on the menu row labelled `label`, where it runs the row's action.
    auto click_row = [&](std::string_view label) {
        session->advance(0, click_at(input, row_point(*session, runtime.camera.viewport, label)),
                         runtime.camera);
    };
    // A click on the [+] button of the menu row labelled `label`, or with `up` false on its
    // [-] button.
    auto click_step = [&](std::string_view label, bool up = true) {
        const float x =
            (up ? DebugMenu::increase_left : DebugMenu::decrease_left) + DebugMenu::stepper_width / 2;
        session->advance(0, click_at(input, row_point(*session, runtime.camera.viewport, label, x)),
                         runtime.camera);
    };
    // Pixels inside the debug menu panel that match `color`, in the 16 rows below its heading.
    auto menu_pixels = [&](auto color) {
        session->render(runtime);
        const auto &frame = runtime.reader().frame();
        const auto menu = placed_menu();
        const auto top_left = menu.screen_point(runtime.camera.viewport, {0, 0});
        const auto bottom_right =
            menu.screen_point(runtime.camera.viewport, {DebugMenu::panel_width, DebugMenu::row_top(16)});
        const int left = int(top_left.x), top = int(top_left.y), right = int(bottom_right.x),
                  bottom = int(bottom_right.y);
        unsigned count = 0;
        for (int y = top; y < bottom; ++y)
            for (int x = left; x < right; ++x) {
                const auto pixel = frame.pixel(x, y);
                count += color(pixel[0], pixel[1], pixel[2]);
            }
        return count;
    };
    const auto contact_red = [](int r, int g, int b) { return r > 240 && g < 20 && b < 20; };
    const auto route_violet = [](int r, int g, int b) {
        return shows_color(
            {static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(g), static_cast<std::uint8_t>(b), 255},
            i4sim::target_color::route);
    };
    // The keys above turned PATHS off: its parts are not listed until it is on again.
    click_row("LAYERS");
    CHECK_MESSAGE(menu_pixels(contact_red) > 50, "The CONTACT SHAPES row has no color swatch");
    CHECK_MESSAGE(menu_pixels(route_violet) == 0, "PATHS lists its parts while it is off");
    click_row("PATHS");
    CHECK_MESSAGE(menu_pixels(route_violet) > 50, "PATHS does not list ROUTES with its swatch");
    click_row("PATHS");
    click_row("LAYERS");
    click_row("SIMULATION");
    click_row("MOTION");
    // The bottom 40 rows, where the statistics lines are.
    auto statistics_pixels = [&] {
        session->render(runtime);
        const auto &rgba = runtime.reader().frame().rgba;
        return std::vector<std::uint8_t>(rgba.end() - std::ptrdiff_t{640} * 40 * 4, rgba.end());
    };
    const auto before_motion = statistics_pixels();
    click_step("SPEED"); // Speed + must apply while running.
    CHECK_MESSAGE(statistics_pixels() != before_motion, "Running Motion edit did not update statistics");
    click_step("SPEED", false); // Speed - restores the initial speed.
    CHECK_MESSAGE(statistics_pixels() == before_motion, "Inverse Motion edit did not restore speed");
    click_row("PROFILE");
    click_row("RECIPROCAL");
    CHECK_MESSAGE(statistics_pixels() != before_motion, "Reciprocal profile did not expose avoidance limits");
    click_row("PROFILE");
    click_row("IMPROVED");
    CHECK_MESSAGE(statistics_pixels() == before_motion, "Profile list did not restore Improved");
    click_row("TRAFFIC");
    click_row("PARKING TRAFFIC");
    CHECK_MESSAGE(statistics_pixels() != before_motion, "Parking traffic did not expose wait statistics");
    click_row("PARKING TRAFFIC");
    CHECK_MESSAGE(statistics_pixels() == before_motion,
                  "Parking traffic did not restore disabled statistics");
    click_row("JUNCTION TRAFFIC");
    CHECK_MESSAGE(statistics_pixels() != before_motion, "Junction traffic did not expose wait statistics");
    click_row("JUNCTION TRAFFIC");
    CHECK_MESSAGE(statistics_pixels() == before_motion, "Junction traffic did not clear disabled statistics");
    click_row("CORRIDOR TRAFFIC");
    CHECK_MESSAGE(statistics_pixels() != before_motion, "Corridor traffic did not expose wait statistics");
    click_row("CORRIDOR TRAFFIC");
    CHECK_MESSAGE(statistics_pixels() == before_motion, "Corridor traffic did not clear disabled statistics");
    click_row("PREDICTIVE PASS"); // Predictive passing is an explicit scene policy.
    CHECK_MESSAGE(statistics_pixels() != before_motion, "Passing toggle did not update statistics");
    click_row("PREDICTIVE PASS");
    CHECK_MESSAGE(statistics_pixels() == before_motion, "Passing toggle did not restore disabled statistics");
    for (const auto label : {"CORRIDOR TRAFFIC", "JUNCTION TRAFFIC", "PARKING TRAFFIC", "PREDICTIVE PASS"}) {
        click_row(label);
        CHECK_MESSAGE(session->status().find("RUNNING") != std::string::npos,
                      "Traffic edit did not preserve running state");
    }
    click_row("MOTION");
    for (const auto label : {"SPEED", "FORCE", "HORIZON"}) {
        click_step(label);
        CHECK_MESSAGE(session->status().find("RUNNING") != std::string::npos,
                      "Motion edit did not preserve running state");
    }
    session->advance(0, run(), runtime.camera);
    click_row("PROFILE");
    click_row("ORIGINAL");
    CHECK_MESSAGE(session->status().find("PAUSED") != std::string::npos,
                  "Motion edit resumed a paused simulation");
    session->advance(0, run(), runtime.camera);
    session->advance(0, debug_menu(), runtime.camera);
    const auto right = focused_right_button_frames(runtime);
    CHECK_MESSAGE(!right.unfocused, "The window lost the focus in every right-button sequence");
    CHECK_MESSAGE(right.delivered, "The right-button events did not reach an open window");
    CHECK_MESSAGE(right.press_edge, "Right click was not exposed");
    CHECK_MESSAGE(right.press_down, "Right button was not held");
    CHECK_MESSAGE(!right.hold_edge, "Right click was not frame-scoped");
    CHECK_MESSAGE(right.hold_down, "Right button was not held in the next frame");
    CHECK_MESSAGE(!right.release_down, "Right button did not release");
    if (const char *capture = std::getenv("I4SIM_CAPTURE")) {
        const auto &frame = runtime.reader().frame();
        std::ofstream file(capture, std::ios::binary);
        file << "P6\n" << frame.width << " " << frame.height << "\n255\n";
        for (std::size_t pixel = 0; pixel < frame.rgba.size(); pixel += 4)
            file.write(reinterpret_cast<const char *>(frame.rgba.data() + pixel), 3);
    }
    CHECK_MESSAGE(glGetError() == GL_NO_ERROR, "i4sim rendering produced OpenGL error");
    session->advance(0, tap(Key::control), runtime.camera);
    CHECK_MESSAGE(session->status().find("PAUSED") != std::string::npos,
                  "Settings did not suspend simulation");
    session->advance(1, input.tap(Key::space).move_to({1, 479}).click().next_frame(), runtime.camera);
    CHECK_MESSAGE(session->status().find("PAUSED") != std::string::npos,
                  "Modal settings leaked simulation input");
    session->advance(0, tap(Key::control), runtime.camera);
    CHECK_MESSAGE(session->status().find("RUNNING") != std::string::npos,
                  "Settings did not restore running state");
    session->advance(0, tap(Key::control), runtime.camera);
    session->render(runtime);
    // Centered modal settings, default collapsed help: BLUEPRINTS, then the blueprint
    // screen's LAUNCHER.
    session->advance(0, click_at(input, settings_action(runtime.camera.viewport, SettingsOverlay::leave_x)),
                     runtime.camera);
    session->advance(0, input.next_frame(), runtime.camera);
    CHECK_MESSAGE(session->status() == "Loadscreen", "BLUEPRINTS did not return to the blueprint screen");
    session->render(runtime);
    session->advance(0, click_at(input, blueprint_button(runtime.camera.viewport, FooterButton::launcher)),
                     runtime.camera);
    CHECK_MESSAGE(session->request() == SessionRequest::menu, "Cannot return to launcher");
    session = i4sim::create_session(42, i4sim::default_blueprint_directory(),
                                    i4sim::default_blueprint_directory() / "missing.json");
    input = SyntheticInput{};
    session->render(runtime);
    CHECK_MESSAGE(session->status().find("Loadscreen") != std::string::npos,
                  "Failed load left a partial simulation");
    const auto repaired_catalog =
        std::filesystem::temp_directory_path() /
        ("i4sim-catalog-recovery-" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    session = i4sim::create_session(42, repaired_catalog);
    input = SyntheticInput{};
    CHECK_MESSAGE(session->status().find(repaired_catalog.string()) != std::string::npos,
                  "Missing catalog error does not identify its directory");
    session->render(runtime);
    std::filesystem::create_directories(repaired_catalog);
    std::filesystem::copy_file(i4sim::test::fixture_blueprint("test-environment"),
                               repaired_catalog / "factory.json");
    session->advance(0, choose(), runtime.camera);
    CHECK_MESSAGE(session->status() == "Loadscreen", "Enter did not rediscover a repaired catalog");
    session->advance(0, choose(), runtime.camera);
    CHECK_MESSAGE(session->status().find("PAUSED") != std::string::npos,
                  "Repaired catalog did not load its blueprint");
    session->render(runtime);
    CHECK_MESSAGE(glGetError() == GL_NO_ERROR, "Catalog recovery rendering produced an OpenGL error");
    const auto crossing_file = without_scenario("junction-crossing", repaired_catalog / "manual");
    session = i4sim::create_session(42, repaired_catalog, crossing_file);
    input = SyntheticInput{};
    session->render(runtime);
    session->advance(0, debug_menu(), runtime.camera);
    click_row("MOTION");
    click_row("PROFILE");
    click_row("RECIPROCAL");
    click_row("TRAFFIC");
    click_row("JUNCTION TRAFFIC");
    session->advance(0, debug_menu(), runtime.camera);
    session->advance(0, tap(Key::g), runtime.camera);
    clear_of_run_button({Vec2{300, -700}, Vec2{700, -300}, Vec2{1100, -700}, Vec2{700, -1100}});
    for (int i = 0; i < 2; ++i) {
        session->advance(
            0, click_at(input, runtime.camera.world_to_screen(i == 0 ? Vec2{300, -700} : Vec2{700, -300})),
            runtime.camera);
        session->advance(0,
                         shift_click_at(input, runtime.camera.world_to_screen(i == 0 ? Vec2{1100, -700}
                                                                                     : Vec2{700, -1100})),
                         runtime.camera);
    }
    session->advance(0, run(), runtime.camera);
    for (int frame = 0; frame < 60; ++frame) {
        session->advance(0.02, input.next_frame(), runtime.camera);
        session->render(runtime);
    }
    auto crossing_pixels = runtime.reader().frame().rgba;
    unsigned cyan = 0, lime = 0;
    for (std::size_t i = 0; i < crossing_pixels.size(); i += 4) {
        if (crossing_pixels[i] < 30 && crossing_pixels[i + 1] > 180 && crossing_pixels[i + 2] > 240)
            ++cyan;
        if (crossing_pixels[i] > 120 && crossing_pixels[i] < 180 && crossing_pixels[i + 1] > 235 &&
            crossing_pixels[i + 2] < 30)
            ++lime;
    }
    CHECK_MESSAGE((lime > 30 && cyan > 100 && session->status().find("RUNNING") != std::string::npos &&
                   glGetError() == GL_NO_ERROR),
                  "Actual crossing/zone rendering failed");
    const auto corridor_file = without_scenario("corridor-passing", repaired_catalog / "manual");
    session = i4sim::create_session(42, repaired_catalog, corridor_file);
    input = SyntheticInput{};
    session->render(runtime);
    session->advance(0, debug_menu(), runtime.camera);
    click_row("MOTION");
    click_row("PROFILE");
    click_row("RECIPROCAL");
    click_row("TRAFFIC");
    click_row("CORRIDOR TRAFFIC");
    session->advance(0, debug_menu(), runtime.camera);
    session->advance(0, tap(Key::g), runtime.camera);
    clear_of_run_button({Vec2{300, -700}, Vec2{1900, -700}});
    for (int i = 0; i < 2; ++i) {
        session->advance(
            0, click_at(input, runtime.camera.world_to_screen(i == 0 ? Vec2{300, -700} : Vec2{1900, -700})),
            runtime.camera);
        session->advance(0,
                         shift_click_at(input, runtime.camera.world_to_screen(i == 0 ? Vec2{1900, -700}
                                                                                     : Vec2{300, -700})),
                         runtime.camera);
    }
    session->advance(0, run(), runtime.camera);
    for (int frame = 0; frame < 60; ++frame) {
        session->advance(0.02, input.next_frame(), runtime.camera);
        session->render(runtime);
    }
    crossing_pixels = runtime.reader().frame().rgba;
    unsigned blue = 0;
    lime = 0;
    for (std::size_t i = 0; i < crossing_pixels.size(); i += 4) {
        if (crossing_pixels[i] > 30 && crossing_pixels[i] < 80 && crossing_pixels[i + 1] > 90 &&
            crossing_pixels[i + 1] < 160 && crossing_pixels[i + 2] > 240)
            ++blue;
        if (crossing_pixels[i] > 120 && crossing_pixels[i] < 180 && crossing_pixels[i + 1] > 235 &&
            crossing_pixels[i + 2] < 30)
            ++lime;
    }
    CHECK_MESSAGE((blue > 50 && lime > 30 && glGetError() == GL_NO_ERROR),
                  "Actual corridor admission/exit rendering failed");
    const auto recovery_file = without_scenario("corridor-recovery", repaired_catalog / "manual");
    session = i4sim::create_session(42, repaired_catalog, recovery_file);
    input = SyntheticInput{};
    session->render(runtime);
    session->advance(0, debug_menu(), runtime.camera);
    click_row("MOTION");
    click_row("PROFILE");
    click_row("RECIPROCAL");
    click_row("TRAFFIC");
    click_row("CORRIDOR TRAFFIC");
    session->advance(0, debug_menu(), runtime.camera);
    session->advance(0, tap(Key::g), runtime.camera);
    clear_of_run_button({Vec2{1000, -700}, Vec2{1200, -700}, Vec2{1900, -700}, Vec2{300, -700}});
    for (int i = 0; i < 2; ++i) {
        session->advance(
            0, click_at(input, runtime.camera.world_to_screen(i == 0 ? Vec2{1000, -700} : Vec2{1200, -700})),
            runtime.camera);
        session->advance(0,
                         shift_click_at(input, runtime.camera.world_to_screen(i == 0 ? Vec2{1900, -700}
                                                                                     : Vec2{300, -700})),
                         runtime.camera);
    }
    session->advance(0, run(), runtime.camera);
    for (int frame = 0; frame < 110; ++frame) {
        session->advance(0.02, input.next_frame(), runtime.camera);
        session->render(runtime);
    }
    crossing_pixels = runtime.reader().frame().rgba;
    unsigned retreat_pixels = 0;
    for (std::size_t i = 0; i < crossing_pixels.size(); i += 4)
        if (shows_color({crossing_pixels[i], crossing_pixels[i + 1], crossing_pixels[i + 2], 255},
                        i4sim::target_color::retreat))
            ++retreat_pixels;
    // The arrow is a velocity's, a shaft a twenty-fifth of a mover extent wide: about a pixel
    // at this zoom, along a few dozen pixels, part of them under movers.
    CHECK_MESSAGE((retreat_pixels > 8 && glGetError() == GL_NO_ERROR),
                  "Actual corridor retreat rendering failed");
    const auto passing_file = without_scenario("predictive-passing", repaired_catalog / "manual");
    session = i4sim::create_session(42, repaired_catalog, passing_file);
    input = SyntheticInput{};
    session->render(runtime);
    session->advance(0, debug_menu(), runtime.camera);
    click_row("MOTION");
    click_row("PROFILE");
    click_row("RECIPROCAL");
    click_row("PLANNER"); // Plain A* keeps this controlled encounter head-on.
    click_row("A*");
    click_row("TRAFFIC");
    click_row("PREDICTIVE PASS");
    session->advance(0, debug_menu(), runtime.camera);
    session->advance(0, tap(Key::g), runtime.camera);
    for (int i = 0; i < 2; ++i) {
        session->advance(
            0, click_at(input, runtime.camera.world_to_screen(i == 0 ? Vec2{500, -800} : Vec2{1900, -800})),
            runtime.camera);
        session->advance(0,
                         shift_click_at(input, runtime.camera.world_to_screen(i == 0 ? Vec2{1900, -800}
                                                                                     : Vec2{500, -800})),
                         runtime.camera);
    }
    session->advance(0, run(), runtime.camera);
    unsigned passing_pixels = 0;
    for (int frame = 0; frame < 180 && passing_pixels <= 20; ++frame) {
        session->advance(0.02, input.next_frame(), runtime.camera);
        session->render(runtime);
        crossing_pixels = runtime.reader().frame().rgba;
        passing_pixels = 0;
        for (std::size_t i = 0; i < crossing_pixels.size(); i += 4)
            if (shows_color({crossing_pixels[i], crossing_pixels[i + 1], crossing_pixels[i + 2], 255},
                            i4sim::target_color::passing))
                ++passing_pixels;
    }
    CHECK_MESSAGE((passing_pixels > 20 && glGetError() == GL_NO_ERROR),
                  "Actual predictive passing rendering failed");
    // Showcase: the first loadscreen cards are scenes that load with their setup; R must give the
    // first picture.
    session = i4sim::create_session(42, i4sim::default_blueprint_directory(), std::nullopt, false, 200,
                                    std::make_shared<kinetra_lab::GuideMemory>());
    input = SyntheticInput{};
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    session->advance(0, choose(), runtime.camera); // first scene, alphabetically corridor-passing
    CHECK_MESSAGE(session->status() == "Single-lane corridor | RUNNING",
                  "Showcase scene did not load running");
    // The world area between the toolbar and the statistics lines; without a workload, only
    // the scenario's goals can move anything there: rows 80 to 359.
    auto world_pixels = [&] {
        session->render(runtime);
        const auto &rgba = runtime.reader().frame().rgba;
        return std::vector<std::uint8_t>(rgba.begin() + std::ptrdiff_t{80} * 640 * 4,
                                         rgba.begin() + std::ptrdiff_t{360} * 640 * 4);
    };
    auto run_frames = [&](int frames) {
        for (int frame = 0; frame < frames; ++frame) {
            session->advance(0.02, input.next_frame(), runtime.camera);
            session->render(runtime);
        }
    };
    const auto at_load = world_pixels();
    auto before = at_load;
    run_frames(30);
    CHECK_MESSAGE(world_pixels() != before, "Showcase scene movers did not move to their goals");
    run_frames(30);
    crossing_pixels = runtime.reader().frame().rgba;
    blue = 0;
    for (std::size_t i = 0; i < crossing_pixels.size(); i += 4)
        if (crossing_pixels[i] > 30 && crossing_pixels[i] < 80 && crossing_pixels[i + 1] > 90 &&
            crossing_pixels[i + 1] < 160 && crossing_pixels[i + 2] > 240)
            ++blue;
    // The scene's corridor traffic draws the same admission overlay as the clicked setup above.
    CHECK_MESSAGE((blue > 50 && session->status() == "Single-lane corridor | RUNNING"),
                  "Showcase scene did not run with its corridor traffic");
    session->advance(0, tap(Key::r), runtime.camera);
    before = world_pixels();
    CHECK_MESSAGE(before == at_load, "R did not restart the scene");
    CHECK_MESSAGE(session->status() == "Single-lane corridor | RUNNING", "R paused the scene");
    run_frames(30);
    CHECK_MESSAGE(world_pixels() != before, "R did not re-send the scene's goals");

    // A restarting scene (corridor-recovery, the second scene) starts again by itself once its
    // movers have stood still for the pause. They settle near tick 2200 and the scene restarts
    // at tick 2600, so around tick 3000 they move again; without a restart they stand still.
    session = i4sim::create_session();
    input = SyntheticInput{};
    session->advance(0, input.next_frame(), runtime.camera);
    session->advance(0, tap(Key::right), runtime.camera);
    session->advance(0, choose(), runtime.camera);
    REQUIRE_MESSAGE(session->status() == "Corridor retreat recovery | RUNNING",
                    "Restarting scene did not load");
    const auto run_ticks = [&](int ticks) {
        // 0.25 s holds exactly 50 ticks at the default 200 ticks per second.
        for (int frame = 0; frame < ticks / 50; ++frame)
            session->advance(0.25, input.next_frame(), runtime.camera);
    };
    run_ticks(3000);
    before = world_pixels();
    run_ticks(200);
    CHECK_MESSAGE(world_pixels() != before, "Restarting scene did not start again after its pause");
    CHECK_MESSAGE(session->status() == "Corridor retreat recovery | RUNNING", "A restart paused the scene");
}

TEST_CASE("a mover's route passes under the movers it crosses") {
    Runtime runtime("i4sim routes under movers", 640, 480);
    runtime.reader().read_back(true);
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    simulation.run();
    auto layers = i4sim::ViewLayers::none();
    layers.toggle(i4sim::Layer::paths);
    layers.toggle(i4sim::Layer::routes);
    const auto shown = [&](const i4sim::Mover &mover) {
        return lerp(mover.previous_position, mover.body.position, float(simulation.interpolation()));
    };
    const auto route_color = [](std::array<std::uint8_t, 4> pixel) {
        return shows_color(pixel, i4sim::target_color::route);
    };
    // Points (factory space) where a route crosses the middle of a mover listed before its own,
    // which the old drawing order covered, clear of the crossed mover's own route start;
    // searched after every 50 ticks until one turns up.
    std::vector<Vec2> crossings;
    const auto &movers = simulation.fleet().movers;
    for (int batch = 0; batch < 200 && crossings.empty(); ++batch) {
        for (int tick = 0; tick < 50; ++tick)
            simulation.tick();
        for (std::size_t index = 0; index < movers.size(); ++index) {
            const auto &crossed = movers[index];
            const auto center = shown(crossed);
            const auto half = crossed.body.half_extents;
            const auto own =
                kinetra::polyline_within(center, crossed.route.route(), std::min(half.x, half.y));
            for (std::size_t later = index + 1; later < movers.size(); ++later) {
                const auto &mover = movers[later];
                Vec2 from = shown(mover);
                for (const auto waypoint : mover.route.route()) {
                    const auto segment = waypoint - from;
                    const float squared = dot(segment, segment);
                    const auto point =
                        from +
                        segment *
                            (squared > 0 ? std::clamp(dot(center - from, segment) / squared, 0.f, 1.f) : 0.f);
                    float clearance = std::numeric_limits<float>::max();
                    for (std::size_t i = 1; i < own.size(); ++i)
                        clearance = std::min(clearance, distance_to_segment(point, own[i - 1], own[i]));
                    if (std::abs(point.x - center.x) < 0.6f * half.x &&
                        std::abs(point.y - center.y) < 0.6f * half.y &&
                        clearance > 0.3f * std::min(half.x, half.y))
                        crossings.push_back(point);
                    from = waypoint;
                }
            }
        }
    }
    REQUIRE_MESSAGE(!crossings.empty(), "No route crossed another mover");
    // The smaller half extent of a mover spans 50 screen pixels.
    runtime.camera.pixels_per_unit =
        50 / std::min(movers.front().body.half_extents.x, movers.front().body.half_extents.y);
    for (const auto point : crossings) {
        CAPTURE(point.x);
        CAPTURE(point.y);
        runtime.camera.position = kinetra::flip_y(point);
        runtime.begin(i4sim::world_background);
        i4sim::draw_world(runtime, simulation, layers, std::nullopt);
        runtime.end();
        // The crossing point sits at the center of the view.
        CHECK_MESSAGE(!route_color(runtime.reader().frame().pixel(320, 240)),
                      "A route covers a mover it crosses");
    }
}

TEST_CASE("a mover's detection range passes under the movers it crosses") {
    Runtime runtime("i4sim detection under movers", 640, 480);
    runtime.reader().read_back(true);
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    simulation.run();
    auto layers = i4sim::ViewLayers::none();
    layers.toggle(i4sim::Layer::detection);
    const auto shown = [&](const i4sim::Mover &mover) {
        return lerp(mover.previous_position, mover.body.position, float(simulation.interpolation()));
    };
    const auto detection_color = [](std::array<std::uint8_t, 4> pixel) {
        // The detection color, {0.25, 0.4, 0.6}.
        return std::abs(pixel[0] - 64) < 20 && std::abs(pixel[1] - 102) < 20 && std::abs(pixel[2] - 153) < 20;
    };
    const auto &motion = simulation.motion_settings();
    // Points (factory space) where the detection circle of a mover passes through the middle of
    // a mover listed before it, which the old drawing order covered.
    std::vector<Vec2> crossings;
    const auto &movers = simulation.fleet().movers;
    for (int batch = 0; batch < 200 && crossings.empty(); ++batch) {
        for (int tick = 0; tick < 50; ++tick)
            simulation.tick();
        for (std::size_t index = 0; index < movers.size(); ++index) {
            const auto center = shown(movers[index]);
            const auto half = movers[index].body.half_extents;
            for (std::size_t later = index + 1; later < movers.size(); ++later) {
                const auto origin = shown(movers[later]);
                const float range =
                    length(movers[later].body.half_extents) + speed_per_step(motion) * horizon_steps(motion);
                if (length(center - origin) == 0)
                    continue;
                const auto point = origin + normalized(center - origin) * range;
                if (std::abs(point.x - center.x) < 0.6f * half.x &&
                    std::abs(point.y - center.y) < 0.6f * half.y)
                    crossings.push_back(point);
            }
        }
    }
    REQUIRE_MESSAGE(!crossings.empty(), "No detection range crossed another mover");
    // The smaller half extent of a mover spans 50 screen pixels.
    runtime.camera.pixels_per_unit =
        50 / std::min(movers.front().body.half_extents.x, movers.front().body.half_extents.y);
    for (const auto point : crossings) {
        CAPTURE(point.x);
        CAPTURE(point.y);
        runtime.camera.position = kinetra::flip_y(point);
        runtime.begin(i4sim::world_background);
        i4sim::draw_world(runtime, simulation, layers, std::nullopt);
        runtime.end();
        // The crossing sits at the center of the view; the thin circle may miss that one pixel.
        bool covered = false;
        for (int dy = -2; dy <= 2; ++dy)
            for (int dx = -2; dx <= 2; ++dx)
                covered = covered || detection_color(runtime.reader().frame().pixel(320 + dx, 240 + dy));
        CHECK_MESSAGE(!covered, "A detection range covers a mover it crosses");
    }
}

TEST_CASE("a mover's seek arrow goes over the movers it crosses") {
    Runtime runtime("i4sim arrows over movers", 640, 480);
    runtime.reader().read_back(true);
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    // The seek force is a diagnostic, which a session computes while its view shows it.
    simulation.diagnose_forces(true);
    simulation.run();
    auto layers = i4sim::ViewLayers::none();
    layers.toggle(i4sim::Layer::forces);
    layers.toggle(i4sim::Layer::seek_force);
    const auto &movers = simulation.fleet().movers;
    // The smaller half extent of a mover spans 20 screen pixels; a seek force at the limit is
    // as long as the largest mover extent, so it reaches a mover next to its own.
    runtime.camera.pixels_per_unit =
        20 / std::min(movers.front().body.half_extents.x, movers.front().body.half_extents.y);
    const auto shown = [&](const i4sim::Mover &mover) {
        return lerp(mover.previous_position, mover.body.position, float(simulation.interpolation()));
    };
    const auto seek_color = [](std::array<std::uint8_t, 4> pixel) {
        return shows_color(pixel, i4sim::force_color::seek);
    };
    // The shaft of a mover's seek arrow as the force style draws it (factory space): the
    // force's share of FORCE.
    const float reference = i4sim::arrow_reference(simulation);
    const auto shaft = [&](const i4sim::Mover &mover) {
        const auto arrow = kinetra::debug_arrow(
            shown(mover),
            kinetra::arrow_vector(mover.forces.seek,
                                  i4sim::acceleration_limit_per_step(simulation.motion_settings()),
                                  reference),
            reference, runtime.camera.pixels_per_unit, kinetra::force_arrow);
        return arrow ? std::pair{arrow->start, arrow->tip} : std::pair{shown(mover), shown(mover)};
    };
    // Points (factory space) where the seek arrow of a mover crosses the middle of a mover
    // listed before it, which the old drawing order covered, clear of that mover's own arrow.
    std::vector<Vec2> crossings;
    for (int batch = 0; batch < 200 && crossings.empty(); ++batch) {
        for (int tick = 0; tick < 50; ++tick)
            simulation.tick();
        for (std::size_t index = 0; index < movers.size(); ++index) {
            const auto center = shown(movers[index]);
            const auto half = movers[index].body.half_extents;
            const auto [own_start, own_end] = shaft(movers[index]);
            for (std::size_t later = index + 1; later < movers.size(); ++later) {
                const auto [start, end] = shaft(movers[later]);
                const auto segment = end - start;
                const float squared = dot(segment, segment);
                if (squared == 0)
                    continue;
                const auto point =
                    start + segment * std::clamp(dot(center - start, segment) / squared, 0.f, 1.f);
                if (std::abs(point.x - center.x) < 0.6f * half.x &&
                    std::abs(point.y - center.y) < 0.6f * half.y &&
                    distance_to_segment(point, own_start, own_end) > 0.5f * std::min(half.x, half.y))
                    crossings.push_back(point);
            }
        }
    }
    REQUIRE_MESSAGE(!crossings.empty(), "No seek arrow crossed another mover");
    for (const auto point : crossings) {
        CAPTURE(point.x);
        CAPTURE(point.y);
        runtime.camera.position = kinetra::flip_y(point);
        runtime.begin(i4sim::world_background);
        i4sim::draw_world(runtime, simulation, layers, std::nullopt);
        runtime.end();
        bool covered = false;
        for (int dy = -2; dy <= 2; ++dy)
            for (int dx = -2; dx <= 2; ++dx)
                covered = covered || seek_color(runtime.reader().frame().pixel(320 + dx, 240 + dy));
        // A force is short: one that ended under a neighbor would not say how it ends.
        CHECK_MESSAGE(covered, "A mover covers a seek arrow that crosses it");
    }
}

TEST_CASE("a mover's route starts over the mover itself") {
    Runtime runtime("i4sim route start", 640, 480);
    runtime.reader().read_back(true);
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    simulation.run();
    auto layers = i4sim::ViewLayers::none();
    layers.toggle(i4sim::Layer::paths);
    layers.toggle(i4sim::Layer::routes);
    const auto &movers = simulation.fleet().movers;
    const float inner = std::min(movers.front().body.half_extents.x, movers.front().body.half_extents.y);
    // The smaller half extent of a mover spans 50 screen pixels.
    runtime.camera.pixels_per_unit = 50 / inner;
    const auto shown = [&](const i4sim::Mover &mover) {
        return lerp(mover.previous_position, mover.body.position, float(simulation.interpolation()));
    };
    const auto route_color = [](std::array<std::uint8_t, 4> pixel) {
        return shows_color(pixel, i4sim::target_color::route);
    };
    // A point (factory space) halfway out along the first leg of a mover's route, inside that
    // mover and clear of every other mover.
    std::optional<Vec2> start;
    for (int batch = 0; batch < 200 && !start; ++batch) {
        for (int tick = 0; tick < 50; ++tick)
            simulation.tick();
        for (const auto &mover : movers) {
            if (mover.route.route().empty() || length(mover.route.route().front() - shown(mover)) < inner)
                continue;
            const auto point =
                shown(mover) + normalized(mover.route.route().front() - shown(mover)) * (0.5f * inner);
            bool clear = true;
            for (const auto &other : movers)
                clear = clear && (&other == &mover || length(shown(other) - shown(mover)) > 4 * inner);
            if (clear) {
                start = point;
                break;
            }
        }
    }
    REQUIRE_MESSAGE(start, "No mover with a route stood clear of the others");
    runtime.camera.position = kinetra::flip_y(*start);
    runtime.begin(i4sim::world_background);
    i4sim::draw_world(runtime, simulation, layers, std::nullopt);
    runtime.end();
    bool shown_start = false;
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx)
            shown_start = shown_start || route_color(runtime.reader().frame().pixel(320 + dx, 240 + dy));
    CHECK_MESSAGE(shown_start, "A mover's route does not start over the mover");
}

TEST_CASE(
    "a mover's velocity and RESULT are arrows as long as their share of SPEED and FORCE at every zoom") {
    Runtime runtime("i4sim arrow lengths", 640, 480);
    runtime.reader().read_back(true);
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    simulation.diagnose_forces(true);
    simulation.run();
    const auto &movers = simulation.fleet().movers;
    const auto &motion = simulation.motion_settings();
    const float reference = i4sim::arrow_reference(simulation);
    const float half = std::min(movers.front().body.half_extents.x, movers.front().body.half_extents.y);
    // An arrow at its limit is two half extents long, the largest mover extent.
    CHECK(reference == doctest::Approx(simulation.blueprint().mover_max_extent));
    // A mover that gains speed along a row, so its arrows point sideways, clear of its name
    // label above it, with no other mover within two arrows of it.
    std::optional<std::size_t> found;
    for (int tick = 0; tick < 20000 && !found; ++tick) {
        simulation.tick();
        for (std::size_t i = 0; i < movers.size() && !found; ++i) {
            const auto velocity = movers[i].body.velocity, result = movers[i].forces.acceleration;
            const float speed = length(velocity), force = length(result);
            if (speed < 0.3f * i4sim::speed_per_step(motion) ||
                speed > 0.8f * i4sim::speed_per_step(motion) ||
                force < 0.3f * i4sim::acceleration_limit_per_step(motion) ||
                std::abs(velocity.x) < 0.95f * speed || std::abs(result.x) < 0.95f * force)
                continue;
            bool clear = true;
            for (std::size_t other = 0; other < movers.size(); ++other)
                clear = clear && (other == i || length(movers[other].body.position -
                                                       movers[i].body.position) > 2 * reference);
            if (clear)
                found = i;
        }
    }
    REQUIRE_MESSAGE(found, "No mover gained speed along a row clear of the others");
    const auto &mover = movers[*found];
    const auto center = lerp(mover.previous_position, mover.body.position, float(simulation.interpolation()));
    const auto velocity =
        kinetra::arrow_vector(mover.body.velocity, i4sim::speed_per_step(motion), reference);
    const auto result = kinetra::arrow_vector(mover.forces.acceleration,
                                              i4sim::acceleration_limit_per_step(motion), reference);
    CHECK(length(velocity) ==
          doctest::Approx(reference * length(mover.body.velocity) / i4sim::speed_per_step(motion)));
    // The pixel at `offset` from the mover's center (factory space), which the camera centers on.
    const auto pixel_at = [&](Vec2 offset, const i4sim::ViewLayers &layers) {
        runtime.camera.position = kinetra::flip_y(center + offset);
        runtime.begin(i4sim::world_background);
        i4sim::draw_world(runtime, simulation, layers, std::nullopt);
        runtime.end();
        return runtime.reader().frame().pixel(320, 240);
    };
    const auto velocity_color = [](std::array<std::uint8_t, 4> pixel) {
        return shows_color(pixel, i4sim::force_color::velocity);
    };
    const auto white = [](std::array<std::uint8_t, 4> pixel) {
        return pixel[0] > 230 && pixel[1] > 230 && pixel[2] > 230;
    };
    auto velocity_only = i4sim::ViewLayers::none();
    velocity_only.toggle(i4sim::Layer::velocity);
    auto result_only = i4sim::ViewLayers::none();
    result_only.toggle(i4sim::Layer::forces);
    result_only.toggle(i4sim::Layer::result_force);
    for (const float pixels : {20.f, 60.f}) {
        CAPTURE(pixels);
        // The smaller half extent of a mover spans `pixels` screen pixels.
        runtime.camera.pixels_per_unit = pixels / half;
        // The velocity is an arrow of its own layer: it shows without FORCES, covers its vector
        // and ends there.
        CHECK_MESSAGE(velocity_color(pixel_at(velocity * 0.7f, velocity_only)),
                      "The velocity arrow does not reach its share of SPEED");
        CHECK_MESSAGE(!velocity_color(pixel_at(velocity * 1.15f, velocity_only)),
                      "The velocity arrow is longer than its share of SPEED");
        CHECK_MESSAGE(!velocity_color(pixel_at(velocity * 0.7f, result_only)),
                      "The velocity shows while its layer is off");
        // RESULT is the acceleration that was applied, as its share of FORCE.
        CHECK_MESSAGE(white(pixel_at(result * 0.4f, result_only)),
                      "RESULT does not reach its share of FORCE");
        CHECK_MESSAGE(!white(pixel_at(result * 1.15f, result_only)),
                      "RESULT is longer than its share of FORCE");
        CHECK_MESSAGE(!white(pixel_at(result * 0.4f, velocity_only)), "RESULT shows while FORCES is off");
    }
}

TEST_CASE("a ring around the selected mover shows where an arrow at its limit ends") {
    Runtime runtime("i4sim limit ring", 640, 480);
    runtime.reader().read_back(true);
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    const auto &movers = simulation.fleet().movers;
    const float reference = i4sim::arrow_reference(simulation);
    // The ring's radius spans 150 screen pixels.
    runtime.camera.pixels_per_unit = 150 / reference;
    const std::size_t selected = 0;
    const auto center = lerp(movers[selected].previous_position, movers[selected].body.position,
                             float(simulation.interpolation()));
    runtime.camera.position = kinetra::flip_y(center);
    // Brightness of the frame at 16 points on a circle of the reference length around the mover.
    const auto ring = [&](const i4sim::ViewLayers &layers, std::optional<std::size_t> selection) {
        runtime.begin(i4sim::world_background);
        i4sim::draw_world(runtime, simulation, layers, selection);
        runtime.end();
        std::array<int, 16> brightness{};
        for (std::size_t i = 0; i < brightness.size(); ++i) {
            const float angle = 6.2831853f * float(i) / float(brightness.size());
            const auto pixel = runtime.reader().frame().pixel(int(std::lround(320 + 150 * std::cos(angle))),
                                                              int(std::lround(240 + 150 * std::sin(angle))));
            brightness[i] = pixel[0] + pixel[1] + pixel[2];
        }
        return brightness;
    };
    // How many of the points are clearly brighter in `with` than in `without`.
    const auto brighter = [](const std::array<int, 16> &with, const std::array<int, 16> &without) {
        int count = 0;
        for (std::size_t i = 0; i < with.size(); ++i)
            count += with[i] > without[i] + 40;
        return count;
    };
    auto velocity = i4sim::ViewLayers::none();
    velocity.toggle(i4sim::Layer::velocity);
    auto forces = i4sim::ViewLayers::none();
    forces.toggle(i4sim::Layer::forces);
    // Producers, movers and labels may lie on a few of the points; most of the ring is clear.
    CHECK_MESSAGE(brighter(ring(velocity, selected), ring(velocity, std::nullopt)) >= 10,
                  "No ring at the limit around the selected mover with VELOCITY on");
    CHECK_MESSAGE(brighter(ring(forces, selected), ring(forces, std::nullopt)) >= 10,
                  "No ring at the limit around the selected mover with FORCES on");
    // Without VELOCITY and FORCES there is no arrow to read against it.
    CHECK_MESSAGE(brighter(ring(i4sim::ViewLayers::none(), selected),
                           ring(i4sim::ViewLayers::none(), std::nullopt)) == 0,
                  "The ring shows without VELOCITY or FORCES");
}

namespace {
/// The pixels of the last frame within a small distance of `color`.
int pixels_of(const Runtime &runtime, kinetra::Color color) {
    const auto &frame = runtime.reader().frame();
    int count = 0;
    for (int y = 0; y < frame.height; ++y)
        for (int x = 0; x < frame.width; ++x) {
            const auto pixel = frame.pixel(x, y);
            const auto near = [](std::uint8_t channel, float value) {
                return std::abs(float(channel) - value * 255) <= 20;
            };
            count += near(pixel[0], color.r) && near(pixel[1], color.g) && near(pixel[2], color.b);
        }
    return count;
}
} // namespace

TEST_CASE("the aids of a mover draw its encounter, wanted velocity, trail and sensing") {
    Runtime runtime("i4sim aids", 640, 480);
    runtime.reader().read_back(true);
    const auto environment = i4sim::load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    i4sim::Simulation simulation(environment, 42);
    auto motion = simulation.motion_settings();
    motion.safety_stop = false;
    simulation.configure_motion(motion);
    simulation.run();
    simulation.record_aids(kinetra::AidedBodies::all);
    // Run until a mover's steering answers a neighbor; keep that mover's trail meanwhile.
    std::optional<std::size_t> aided;
    kinetra::Trail trail;
    for (int tick = 0; tick < 20000 && !aided; ++tick) {
        simulation.tick();
        for (std::size_t i = 0; i < simulation.fleet().movers.size() && !aided; ++i)
            if (const auto *aids = simulation.motion().aids(i); aids && aids->encounter && tick > 600)
                aided = i;
    }
    REQUIRE_MESSAGE(aided, "no mover met another");
    const auto &mover = simulation.fleet().movers[*aided];
    trail.add(0, mover.body.position - Vec2{400, 0});
    trail.add(1, mover.body.position - Vec2{200, 100});
    trail.add(2, mover.body.position);
    runtime.camera.pixels_per_unit = 0.25f;
    runtime.camera.position = kinetra::flip_y(mover.body.position);
    auto layers = i4sim::ViewLayers::none();
    for (const auto layer : {i4sim::Layer::aids, i4sim::Layer::encounter, i4sim::Layer::wanted,
                             i4sim::Layer::trail, i4sim::Layer::sensing})
        layers.toggle(layer);
    const auto colors =
        std::array{*i4sim::layer_color(i4sim::Layer::encounter), *i4sim::layer_color(i4sim::Layer::wanted),
                   *i4sim::layer_color(i4sim::Layer::trail), *i4sim::layer_color(i4sim::Layer::sensing)};
    const auto counts = [&](const i4sim::ViewLayers &shown) {
        runtime.begin(i4sim::world_background);
        i4sim::draw_world(runtime, simulation, shown, aided,
                          [&](std::size_t i) { return i == *aided ? &trail : nullptr; });
        runtime.end();
        std::array<int, 4> result{};
        for (std::size_t i = 0; i < colors.size(); ++i)
            result[i] = pixels_of(runtime, colors[i]);
        return result;
    };
    const auto with = counts(layers);
    const auto without = counts(i4sim::ViewLayers::none());
    for (std::size_t i = 0; i < colors.size(); ++i) {
        CAPTURE(i);
        CHECK(with[i] > without[i] + 30);
    }
    // A part that is off draws no more of its color than the view without aids.
    layers.toggle(i4sim::Layer::encounter);
    CHECK(counts(layers)[0] <= without[0]);
}

TEST_CASE("i4sim draws its touch controls only while touch is the device") {
    Runtime runtime("i4sim touch drawing", 640, 400);
    runtime.reader().read_back(true);
    auto session = i4sim::create_session(42, i4sim::default_blueprint_directory(),
                                         i4sim::test::showcase_blueprint("corridor-passing"));
    session->render(runtime);
    SyntheticInput input;
    input.move_to({320, 60});
    auto layout = i4sim::touch_controls();
    layout.read(SyntheticInput{}.next_frame(), i4sim::bindings(), {}, runtime.camera.viewport);
    const auto pause = layout.states()[1];
    const auto frame_at = [&](const kinetra::Input &frame_input) {
        session->advance(0, frame_input, runtime.camera);
        session->render(runtime);
        const auto pixel =
            runtime.reader().frame().pixel(int(pause.center.x + pause.radius - 2), int(pause.center.y));
        return std::array{pixel[0], pixel[1], pixel[2]};
    };
    const auto without = frame_at(input.next_frame());
    frame_at(input.touch_tap(1, {320, 60}).next_frame());
    const auto with = frame_at(input.next_frame());
    CHECK_MESSAGE(with != without, "the pause button must show while touch is the device");
    // F fits the camera, which already fits: the floor stays where it was.
    frame_at(input.tap(Key::f).next_frame());
    CHECK_MESSAGE(frame_at(input.next_frame()) == without, "a key must hide the controls");
}

TEST_CASE("while the touch controls show, the HUD lies between them and a message wraps across the room") {
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{844, 390}, Vec2{390, 844}}) {
        CAPTURE(viewport.x);
        auto controls = i4sim::touch_controls();
        controls.read(SyntheticInput{}.next_frame(), i4sim::bindings(), {}, viewport);
        REQUIRE_FALSE(controls.shown());
        i4sim::HudContent content;
        content.controls = &controls;
        const auto keys = i4sim::hud_place(viewport, simulation, content);
        CHECK(keys.left == hud::margin);
        CHECK(keys.scale == hud::text_scale);
        CHECK(keys.width == hud::line_width(viewport.x));

        i4sim::FactoryActions touched;
        touched.device = Device::touch;
        touched.read = true;
        controls.read(SyntheticInput{}.next_frame(), i4sim::bindings(), touched, viewport);
        REQUIRE(controls.shown());
        const auto stick = controls.states()[0], pause = controls.states()[1];
        const float room_left = stick.center.x + stick.radius, room_right = pause.center.x - pause.radius;
        // The RUN button, in the middle of the screen, leaves both controls free.
        const auto run = i4sim::start_button(viewport);
        for (const auto &control : {stick, pause})
            CHECK_FALSE(run.overlaps({control.center - Vec2{control.radius, control.radius},
                                      control.center + Vec2{control.radius, control.radius}}));
        const auto touch = i4sim::hud_place(viewport, simulation, content);
        CHECK(touch.left >= room_left);
        CHECK(touch.left + touch.width * touch.scale <= room_right + 0.01f);
        CHECK(touch.scale > 0);
        CHECK(touch.scale <= hud::text_scale);

        // With the statistics off and nothing else to show, a long message still starts at the
        // room's left and wraps at its right, not from the middle.
        content.statistics = false;
        content.message = "/home/operator/blueprints/hall-3/line-a/4320x2400-with-a-long-name.json: "
                          "the blueprint names a producer whose processing place lies outside the floor";
        const auto message = i4sim::hud_place(viewport, simulation, content);
        CHECK(message.left == doctest::Approx(room_left + hud::margin));
        CHECK(message.left + message.width * message.scale == doctest::Approx(room_right - hud::margin));
    }
}

TEST_CASE("i4sim clicks for a press its settings toolbar takes, not for one on the world") {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    // UI sounds are on by default since the user chose the felt set (SoundSettings::ui,
    // SMB-M87/Kinetra-Lab#946); a run that switches them off hears no UI click.
    auto quiet_memory = std::make_shared<kinetra_lab::GuideMemory>();
    quiet_memory->sound->ui = false;
    auto quiet =
        i4sim::create_session(42, i4sim::default_blueprint_directory(),
                              i4sim::test::showcase_blueprint("corridor-passing"), false, 200, quiet_memory);
    kinetra::SyntheticInput quiet_input;
    quiet->advance(0, quiet_input.next_frame(), camera);
    quiet->advance(0,
                   quiet_input
                       .move_to({kinetra::SettingsOverlay::settings_button_right / 2,
                                 kinetra::SettingsOverlay::toolbar_height / 2})
                       .click()
                       .next_frame(),
                   camera);
    CHECK_MESSAGE(quiet->sounds().empty(), "UI sounds off play no UI click");

    auto memory = std::make_shared<kinetra_lab::GuideMemory>();
    REQUIRE_MESSAGE(memory->sound->ui, "UI sounds are on by default");
    auto session =
        i4sim::create_session(42, i4sim::default_blueprint_directory(),
                              i4sim::test::showcase_blueprint("corridor-passing"), false, 200, memory);
    kinetra::SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    session->advance(0, input.move_to({900, 500}).click().next_frame(), camera);
    CHECK_MESSAGE(session->sounds().empty(), "a click on the world plays nothing");
    const kinetra::Vec2 settings{kinetra::SettingsOverlay::settings_button_right / 2,
                                 kinetra::SettingsOverlay::toolbar_height / 2};
    session->advance(0, input.move_to(settings).click().next_frame(), camera);
    REQUIRE(session->sounds().size() == 1);
    CHECK(session->sounds()[0].effect.count == kinetra::sounds::ui::click().count);
    CHECK(session->sounds()[0].effect.tones[0].start_hz == kinetra::sounds::ui::click().tones[0].start_hz);

    // The `?` button is the guide's: the session hears it on another line, which also stays
    // silent with UI sounds off.
    auto quiet_guided =
        i4sim::create_session(42, i4sim::default_blueprint_directory(),
                              i4sim::test::showcase_blueprint("corridor-passing"), false, 200, quiet_memory);
    kinetra::SyntheticInput quiet_guide_input;
    quiet_guided->advance(0, quiet_guide_input.next_frame(), camera);
    quiet_guided->advance(
        0, quiet_guide_input.move_to(kinetra_lab::Guide::help_rect().center()).click().next_frame(), camera);
    CHECK_MESSAGE(quiet_guided->sounds().empty(), "UI sounds off play no click for the guide's `?`");

    // With UI sounds on, the default, the guide's press clicks.
    auto guided_memory = std::make_shared<kinetra_lab::GuideMemory>();
    auto guided =
        i4sim::create_session(42, i4sim::default_blueprint_directory(),
                              i4sim::test::showcase_blueprint("corridor-passing"), false, 200, guided_memory);
    kinetra::SyntheticInput guide_input;
    guided->advance(0, guide_input.next_frame(), camera);
    guided->advance(0, guide_input.move_to(kinetra_lab::Guide::help_rect().center()).click().next_frame(),
                    camera);
    REQUIRE_MESSAGE(guided->sounds().size() == 1, "a press the guide takes clicks");
    CHECK(guided->sounds()[0].effect.tones[0].start_hz == kinetra::sounds::ui::click().tones[0].start_hz);
}
