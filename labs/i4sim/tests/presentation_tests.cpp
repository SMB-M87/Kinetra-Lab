#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/control/view_control.h"
#include "i4sim/controller.h"
#include "i4sim/presentation/detail/blueprint_screen.h"
#include "i4sim/presentation/detail/compare_view.h"
#include "i4sim/presentation/detail/disruption_view.h"
#include "i4sim/presentation/detail/feedback.h"
#include "i4sim/presentation/detail/hud.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/end_report.h"
#include "i4sim/presentation/floor_files.h"
#include "i4sim/presentation/session.h"
#include "i4sim/presentation/theme.h"
#include "i4sim/simulation/run_report.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/showcase.h"
#include "i4sim/testing/two_cell_lane.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/route.h"
#include "kinetra_lab/testing/explain_session.h"
#include "kinetra_lab/testing/scene_views.h"
#include "kinetra_lab/testing/temporary_path.h"

#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/error_view.h>
#include <kinetra/runtime/font.h>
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
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

using namespace kinetra;

namespace {
using CreateSession = std::unique_ptr<kinetra_lab::Session> (*)(std::uint32_t, const std::filesystem::path &,
                                                                const std::optional<std::filesystem::path> &,
                                                                bool, unsigned,
                                                                std::shared_ptr<kinetra_lab::GuideMemory>);
static_assert(std::is_same_v<decltype(&i4sim::create_session), CreateSession>);

std::filesystem::path without_scenario(std::string_view name, const std::filesystem::path &directory) {
    std::ifstream in(i4sim::test::showcase_blueprint(name));
    const std::string json{std::istreambuf_iterator<char>(in), {}};
    const auto key = json.find("\"scenario\"");
    REQUIRE_MESSAGE(key != std::string::npos, "Showcase blueprint lacks its scenario section");
    const auto section = json.rfind(',', key);
    std::filesystem::create_directories(directory);
    const auto file = directory / (std::string(name) + ".json");
    std::ofstream(file) << json.substr(0, section) << "\n}\n";
    return file;
}

Vec2 row_point(kinetra_lab::Session &session, Vec2 viewport, std::string_view label,
               std::optional<float> x = std::nullopt) {
    return kinetra_lab::debug_row_point(viewport, session.debug_rows(), label, x);
}

const SettingsOverlay &settings_mirror() {
    static bool statistics{}, debug{}, frame_times{};
    static kinetra::Accessibility accessibility;
    static kinetra::SoundSettings sound;
    static kinetra::ViewSettings view;
    static const SettingsOverlay mirror(kinetra_lab::settings_rows(statistics, debug, frame_times,
                                                                   accessibility, sound, {"LINE"}, {"LINE"},
                                                                   {}, kinetra::view_row(view)));
    return mirror;
}

Vec2 settings_action(Vec2 viewport, float x) {
    const auto &mirror = settings_mirror();
    return mirror.screen_point(viewport, {x, mirror.actions_y() + 3});
}

DebugMenu placed_menu() {
    DebugMenu menu;
    menu.screen_origin = SettingsOverlay::debug_menu_origin;
    return menu;
}

Input click_at(SyntheticInput &input, Vec2 point) {
    return input.move_to(point).click().next_frame();
}

Input shift_click_at(SyntheticInput &input, Vec2 point) {
    const auto frame = input.press(Key::shift).move_to(point).click().next_frame();
    input.release(Key::shift);
    return frame;
}

struct RightButtonFrames {
    bool delivered{true};
    bool unfocused{};
    bool press_edge{}, press_down{};
    bool hold_edge{}, hold_down{};
    bool release_down{true};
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

RightButtonFrames focused_right_button_frames(Runtime &runtime, int attempts = 5) {
    auto frames = right_button_frames(runtime);
    for (int attempt = 1; frames.unfocused && attempt < attempts; ++attempt)
        frames = right_button_frames(runtime);
    return frames;
}

void click_in_settings(kinetra_lab::Session &session, SyntheticInput &input, Camera2D &camera, Vec2 point) {
    session.advance(0, input.tap(Key::control).next_frame(), camera);
    session.advance(0, click_at(input, point), camera);
}

constexpr std::size_t before_the_floors = 2;

std::size_t showcase_scenes() {
    const auto cards = i4sim::catalog_cards(i4sim::default_blueprint_directory());
    return static_cast<std::size_t>(
        std::count_if(cards.begin(), cards.end(), [](const auto &card) { return card.showcase; }));
}

Input open_card(kinetra_lab::Session &session, SyntheticInput &input, Camera2D &camera,
                std::size_t blueprint) {
    constexpr std::size_t page = kinetra::MenuLayout::page_size;
    const std::size_t card = before_the_floors + blueprint;
    const kinetra::MenuLayout shelf(camera.viewport, 2 * page);
    session.advance(0, input.next_frame(), camera);
    for (std::size_t turned = 0; turned < card / page; ++turned)
        session.advance(0, click_at(input, shelf.next_page.center()), camera);
    session.advance(0, input.move_to(shelf.card(card % page).center()).next_frame(), camera);
    return input.tap(Key::enter).next_frame();
}

Vec2 blueprint_button(Vec2 viewport, FooterButton button) {
    const MenuLayout layout(viewport, before_the_floors +
                                          i4sim::catalog_cards(i4sim::default_blueprint_directory()).size());
    return (button == FooterButton::launcher ? layout.launcher_button : layout.exit_button).center();
}

bool shows_color(std::array<std::uint8_t, 4> pixel, kinetra::Color color) {
    const auto near = [](std::uint8_t channel, float wanted) {
        const float difference = static_cast<float>(channel) - wanted * 255;
        return difference > -25 && difference < 25;
    };
    return near(pixel[0], color.r) && near(pixel[1], color.g) && near(pixel[2], color.b);
}
}

TEST_CASE("the HUD's selection and description sit above the lines the status strip covers (#1173)") {
    const auto none = i4sim::hud_lines(0);
    CHECK(none.inspection == 1);
    CHECK(none.description == 3);
    const auto strip = i4sim::hud_lines(4);
    CHECK(strip.inspection == 5);
    CHECK(strip.description == 7);
    CHECK_THROWS_AS(i4sim::hud_lines(-1), std::invalid_argument);
}

TEST_CASE("an all-caps message becomes a sentence-case title and detail for the message card (#1173)") {
    const auto rejected = i4sim::hud_message("GOAL REJECTED: CELL BLOCKED");
    CHECK(rejected.title == "Goal rejected");
    CHECK(rejected.detail == "Cell blocked");
    const auto plain = i4sim::hud_message("NO ROUTE");
    CHECK(plain.title == "No route");
    CHECK(plain.detail.empty());
    const auto mixed = i4sim::hud_message("/home/Op/blueprint.json: the floor cannot hold it");
    CHECK(mixed.title == "/home/Op/blueprint.json");
    CHECK(mixed.detail == "the floor cannot hold it");
}

TEST_CASE("a load error shows in a panel over the blueprint menu that its X closes") {
    const auto directory = kinetra_lab::testing::unique_temporary_path("i4sim-error-panel-test");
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
    CHECK_FALSE(error_panel::lines(message, camera.viewport).empty());

    const auto panel = error_panel::bounds(message, camera.viewport);
    session->advance(0, click_at(input, {(panel.min.x + panel.max.x) / 2, (panel.min.y + panel.max.y) / 2}),
                     camera);
    CHECK_MESSAGE(session->status() == prefix + message, "a click on the text keeps the message");

    const auto close = error_panel::close_bounds(message, camera.viewport);
    session->advance(0, click_at(input, (close.min + close.max) / 2), camera);
    CHECK(session->status() == "Loadscreen");
    std::filesystem::remove_all(directory);
}

TEST_CASE("the page without blueprints shows its error on a card inside the window, under its keys (#1237)") {
    const auto theme = kinetra::ui::default_theme();
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 720}, Vec2{1920, 1080}}) {
        CAPTURE(viewport.x);
        const auto card =
            i4sim::load_error_card(theme, viewport, "No JSON blueprints found in /home/op/floors");
        REQUIRE(card.lines.size() >= 2);
        CHECK(card.lines.front().title);
        CHECK(card.card.left() >= 0);
        CHECK(card.card.right() <= viewport.x);
        CHECK(card.card.top() >= hud::margin + hud::line_height);
        CHECK(card.card.bottom() <= viewport.y);
    }
}

TEST_CASE(
    "the page without blueprints keeps a long error inside its card and the card inside the window (#1237)") {
    const auto theme = kinetra::ui::default_theme();
    const std::string path = "/home/operator/" + std::string(120, 'a') + "/floors/first_floor.json";
    for (const Vec2 viewport :
         {Vec2{360, 640}, Vec2{390, 844}, Vec2{640, 360}, Vec2{844, 390}, Vec2{1280, 720}})
        for (const std::string &message : {path + ": the floor cannot hold it", std::string(600, 'b'),
                                           std::string("one\ntwo"), std::string{}}) {
            CAPTURE(viewport.x);
            CAPTURE(message);
            const auto layout = i4sim::load_error_card(theme, viewport, message);
            const float scale = i4sim::load_error_scale(viewport);
            REQUIRE_FALSE(layout.lines.empty());
            CHECK(layout.lines.front().title);
            CHECK(layout.card.left() >= 0);
            CHECK(layout.card.right() <= viewport.x);
            CHECK(layout.card.top() >= hud::margin + hud::line_height);
            CHECK(layout.card.bottom() <= viewport.y);
            for (const auto &line : layout.lines) {
                CAPTURE(line.text);
                CHECK(line.origin.x >= layout.card.left());
                CHECK(line.origin.x +
                          scale * kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, line.text) <=
                      layout.card.right());
                CHECK(line.origin.y + scale * kinetra::ui::text_height(theme, kinetra::ui::TextRole::body) <=
                      layout.card.bottom());
            }
        }
}

TEST_CASE("the page without blueprints draws its whole key line and no red text, on a phone and on a desktop "
          "(#1237)") {
    const auto missing = std::filesystem::temp_directory_path() / "i4sim-no-such-blueprints";
    REQUIRE_FALSE(std::filesystem::exists(missing));
    for (const auto &[width, height] : {std::pair{360, 640}, std::pair{390, 844}, std::pair{1280, 720}}) {
        CAPTURE(width);
        Runtime runtime("i4sim without blueprints", width, height);
        runtime.reader().read_back(true);
        i4sim::BlueprintScreen screen(missing);
        screen.draw(runtime, "No JSON blueprints found");
        const auto &frame = runtime.reader().frame();
        REQUIRE(frame.width == width);
        const auto background = frame.pixel(0, 0);
        int ink = 0, margin_ink = 0, red = 0;
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x) {
                const auto pixel = frame.pixel(x, y);
                if (y < int(hud::margin + hud::line_height) && pixel != background) {
                    ++ink;
                    margin_ink += x >= frame.width - 2;
                }
                red += pixel[0] > 200 && pixel[1] < 110 && pixel[2] < 110;
            }
        CHECK(ink > 100);
        CHECK(margin_ink == 0);
        CHECK(red == 0);
    }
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
    click_in_settings(
        *session, input, camera,
        settings_mirror().row_point(camera.viewport, kinetra_lab::settings_row("DEBUG MODE", 0, true)));
    session->advance(0, click_at(input, settings_action(camera.viewport, SettingsOverlay::resume_x)), camera);
    click_in_settings(*session, input, camera, settings_action(camera.viewport, SettingsOverlay::leave_x));
    CHECK_MESSAGE(session->request() == SessionRequest::none, "BLUEPRINTS stays in i4sim");
    CHECK_FALSE_MESSAGE(session->status().starts_with("Loadscreen"),
                        "the frame of the click keeps its blueprint");
    session->advance(0, input.next_frame(), camera);
    CHECK(session->status() == "Loadscreen");
    CHECK(session->request() == SessionRequest::none);

    session->advance(0, open_card(*session, input, camera, 0), camera);
    session->advance(0, input.tap(Key::enter).next_frame(), camera);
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
    session->advance(0, open_card(*session, input, runtime.camera, showcase_scenes()), runtime.camera);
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
    SyntheticInput input;
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    CHECK_MESSAGE(session->status().find("Loadscreen") != std::string::npos, "Missing loadscreen");
    const auto tap = [&](Key key) { return input.tap(key).next_frame(); };
    const auto choose = [&] { return tap(Key::enter); };
    const auto run = [&] { return tap(Key::space); };
    const auto debug_menu = [&] { return input.tap(Key::shift).tap(Key::control).next_frame(); };
    session->advance(0, open_card(*session, input, runtime.camera, showcase_scenes()), runtime.camera);
    session->advance(0, choose(), runtime.camera);
    session->render(runtime);
    CHECK_MESSAGE(session->status().find("PAUSED") != std::string::npos,
                  "Loadscreen did not load paused blueprint");
    const auto button = i4sim::start_button(runtime.camera.viewport);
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
    session->advance(0, debug_menu(), runtime.camera);
    auto click_row = [&](std::string_view label) {
        session->advance(0, click_at(input, row_point(*session, runtime.camera.viewport, label)),
                         runtime.camera);
    };
    auto click_step = [&](std::string_view label, bool up = true) {
        const float x =
            (up ? DebugMenu::increase_left : DebugMenu::decrease_left) + DebugMenu::stepper_width / 2;
        session->advance(0, click_at(input, row_point(*session, runtime.camera.viewport, label, x)),
                         runtime.camera);
    };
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
    click_row("LAYERS");
    CHECK_MESSAGE(menu_pixels(contact_red) > 50, "The CONTACT SHAPES row has no color swatch");
    CHECK_MESSAGE(menu_pixels(route_violet) == 0, "PATHS lists its parts while it is off");
    click_row("PATHS");
    CHECK_MESSAGE(menu_pixels(route_violet) > 50, "PATHS does not list ROUTES with its swatch");
    click_row("PATHS");
    click_row("LAYERS");
    click_row("SIMULATION");
    click_row("TRAFFIC");
    click_row("PARKING TRAFFIC");
    click_row("MOTION");
    auto statistics_pixels = [&] {
        session->render(runtime);
        const auto &rgba = runtime.reader().frame().rgba;
        return std::vector<std::uint8_t>(rgba.end() - std::ptrdiff_t{640} * 40 * 4, rgba.end());
    };
    const auto before_motion = statistics_pixels();
    click_step("SPEED");
    CHECK_MESSAGE(statistics_pixels() != before_motion, "Running Motion edit did not update statistics");
    click_step("SPEED", false);
    CHECK_MESSAGE(statistics_pixels() == before_motion, "Inverse Motion edit did not restore speed");
    click_row("PROFILE");
    click_row("ORIGINAL");
    CHECK_MESSAGE(statistics_pixels() != before_motion, "Original profile still shows avoidance limits");
    click_row("PROFILE");
    click_row("RECIPROCAL");
    CHECK_MESSAGE(statistics_pixels() == before_motion, "Profile list did not restore Reciprocal");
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
    click_row("PREDICTIVE PASS");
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
    const auto repaired_catalog = kinetra_lab::testing::unique_temporary_path("i4sim-catalog-recovery");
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
    session->advance(0, input.next_frame(), runtime.camera);
    session->advance(
        0,
        input
            .move_to(
                MenuLayout(runtime.camera.viewport, before_the_floors + 1).card(before_the_floors).center())
            .next_frame(),
        runtime.camera);
    session->advance(0, choose(), runtime.camera);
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
    click_row("ORIGINAL");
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
    click_row("PLANNER");
    click_row("OFF");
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
    click_row("PLANNER");
    click_row("OFF");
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
    click_row("PLANNER");
    click_row("OFF");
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
    session = i4sim::create_session(42, i4sim::default_blueprint_directory(), std::nullopt, false, 200,
                                    std::make_shared<kinetra_lab::GuideMemory>());
    input = SyntheticInput{};
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    session->advance(0, open_card(*session, input, runtime.camera, 0), runtime.camera);
    session->advance(0, choose(), runtime.camera);
    CHECK_MESSAGE(session->status() == "Single-lane corridor | RUNNING",
                  "Showcase scene did not load running");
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
    CHECK_MESSAGE((blue > 50 && session->status() == "Single-lane corridor | RUNNING"),
                  "Showcase scene did not run with its corridor traffic");
    session->advance(0, tap(Key::r), runtime.camera);
    before = world_pixels();
    CHECK_MESSAGE(before == at_load, "R did not restart the scene");
    CHECK_MESSAGE(session->status() == "Single-lane corridor | RUNNING", "R paused the scene");
    run_frames(30);
    CHECK_MESSAGE(world_pixels() != before, "R did not re-send the scene's goals");

    session = i4sim::create_session();
    input = SyntheticInput{};
    session->advance(0, input.next_frame(), runtime.camera);
    session->advance(0, open_card(*session, input, runtime.camera, 1), runtime.camera);
    session->advance(0, choose(), runtime.camera);
    REQUIRE_MESSAGE(session->status() == "Corridor retreat recovery | RUNNING",
                    "Restarting scene did not load");
    const auto run_ticks = [&](int ticks) {
        for (int frame = 0; frame < ticks / 50; ++frame)
            session->advance(0.25, input.next_frame(), runtime.camera);
    };
    run_ticks(3000);
    before = world_pixels();
    run_ticks(200);
    CHECK_MESSAGE(world_pixels() != before, "Restarting scene did not start again after its pause");
    CHECK_MESSAGE(session->status() == "Corridor retreat recovery | RUNNING", "A restart paused the scene");
    std::filesystem::remove_all(repaired_catalog);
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
    runtime.camera.pixels_per_unit =
        50 / std::min(movers.front().body.half_extents.x, movers.front().body.half_extents.y);
    for (const auto point : crossings) {
        CAPTURE(point.x);
        CAPTURE(point.y);
        runtime.camera.position = kinetra::flip_y(point);
        runtime.begin(i4sim::world_background);
        i4sim::draw_world(runtime, simulation, layers, std::nullopt);
        runtime.end();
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
        return std::abs(pixel[0] - 64) < 20 && std::abs(pixel[1] - 102) < 20 && std::abs(pixel[2] - 153) < 20;
    };
    const auto &motion = simulation.motion_settings();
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
    runtime.camera.pixels_per_unit =
        50 / std::min(movers.front().body.half_extents.x, movers.front().body.half_extents.y);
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
                covered = covered || detection_color(runtime.reader().frame().pixel(320 + dx, 240 + dy));
        CHECK_MESSAGE(!covered, "A detection range covers a mover it crosses");
    }
}

TEST_CASE("a mover's seek arrow goes over the movers it crosses") {
    Runtime runtime("i4sim arrows over movers", 640, 480);
    runtime.reader().read_back(true);
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    simulation.diagnose_forces(true);
    simulation.run();
    auto layers = i4sim::ViewLayers::none();
    layers.toggle(i4sim::Layer::forces);
    layers.toggle(i4sim::Layer::seek_force);
    const auto &movers = simulation.fleet().movers;
    runtime.camera.pixels_per_unit =
        20 / std::min(movers.front().body.half_extents.x, movers.front().body.half_extents.y);
    const auto shown = [&](const i4sim::Mover &mover) {
        return lerp(mover.previous_position, mover.body.position, float(simulation.interpolation()));
    };
    const auto seek_color = [](std::array<std::uint8_t, 4> pixel) {
        return shows_color(pixel, i4sim::force_color::seek);
    };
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
    runtime.camera.pixels_per_unit = 50 / inner;
    const auto shown = [&](const i4sim::Mover &mover) {
        return lerp(mover.previous_position, mover.body.position, float(simulation.interpolation()));
    };
    const auto route_color = [](std::array<std::uint8_t, 4> pixel) {
        return shows_color(pixel, i4sim::target_color::route);
    };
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
    CHECK(reference == doctest::Approx(simulation.blueprint().mover_max_extent));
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
        runtime.camera.pixels_per_unit = pixels / half;
        CHECK_MESSAGE(velocity_color(pixel_at(velocity * 0.7f, velocity_only)),
                      "The velocity arrow does not reach its share of SPEED");
        CHECK_MESSAGE(!velocity_color(pixel_at(velocity * 1.15f, velocity_only)),
                      "The velocity arrow is longer than its share of SPEED");
        CHECK_MESSAGE(!velocity_color(pixel_at(velocity * 0.7f, result_only)),
                      "The velocity shows while its layer is off");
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
    runtime.camera.pixels_per_unit = 150 / reference;
    const std::size_t selected = 0;
    const auto center = lerp(movers[selected].previous_position, movers[selected].body.position,
                             float(simulation.interpolation()));
    runtime.camera.position = kinetra::flip_y(center);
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
    CHECK_MESSAGE(brighter(ring(velocity, selected), ring(velocity, std::nullopt)) >= 10,
                  "No ring at the limit around the selected mover with VELOCITY on");
    CHECK_MESSAGE(brighter(ring(forces, selected), ring(forces, std::nullopt)) >= 10,
                  "No ring at the limit around the selected mover with FORCES on");
    CHECK_MESSAGE(brighter(ring(i4sim::ViewLayers::none(), selected),
                           ring(i4sim::ViewLayers::none(), std::nullopt)) == 0,
                  "The ring shows without VELOCITY or FORCES");
}

namespace {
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
}

TEST_CASE("the aids of a mover draw its encounter, wanted velocity, trail and sensing") {
    Runtime runtime("i4sim aids", 640, 480);
    runtime.reader().read_back(true);
    const auto environment = i4sim::load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    i4sim::Simulation simulation(environment, 42);
    simulation.run();
    simulation.record_aids(kinetra::AidedBodies::all);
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
    const std::array drawn{i4sim::Layer::encounter, i4sim::Layer::wanted, i4sim::Layer::trail,
                           i4sim::Layer::sensing};
    const auto counts = [&](const i4sim::ViewLayers &shown) {
        runtime.begin(i4sim::world_background);
        i4sim::draw_world(runtime, simulation, shown, aided,
                          [&](std::size_t i) { return i == *aided ? &trail : nullptr; });
        runtime.end();
        std::array<int, drawn.size()> result{};
        for (std::size_t i = 0; i < drawn.size(); ++i)
            result[i] = pixels_of(runtime, *i4sim::layer_color(drawn[i]));
        return result;
    };
    const auto without = counts(i4sim::ViewLayers::none());
    auto layers = i4sim::ViewLayers::none();
    layers.toggle(i4sim::Layer::aids);
    for (std::size_t i = 0; i < drawn.size(); ++i) {
        CAPTURE(i);
        auto alone = i4sim::ViewLayers::none();
        alone.toggle(i4sim::Layer::aids);
        alone.toggle(drawn[i]);
        CHECK_MESSAGE(counts(alone)[i] > without[i] + 30, "the layer drawn alone adds too few pixels");
        layers.toggle(drawn[i]);
    }
    layers.toggle(i4sim::Layer::encounter);
    CHECK(counts(layers)[0] <= without[0]);
}

namespace {
std::vector<kinetra::ui::Rect> explained(Vec2 viewport, const i4sim::Simulation &simulation,
                                         const i4sim::HudContent &content, std::string_view prefix) {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    kinetra::ui::FrameState state;
    const auto theme = kinetra::ui::default_theme();
    kinetra::ui::Frame frame(none, theme, 1.0f, state, nullptr);
    i4sim::explain_hud(frame, viewport, simulation, content);
    std::vector<kinetra::ui::Rect> rects;
    for (const auto &entry : frame.explained().entries())
        if (std::string_view(entry.card).starts_with(prefix))
            rects.push_back(entry.rect);
    return rects;
}
}

TEST_CASE("while touch is the device, the HUD fits the width and a long message wraps onto a taller card "
          "inside the room") {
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
        CHECK_MESSAGE(controls.states().empty(), "restart lives in the debug menu, not in a touch button");
        const float room_left = 0, room_right = viewport.x;
        const auto touch = i4sim::hud_place(viewport, simulation, content);
        CHECK(touch.left >= room_left);
        CHECK(touch.left + touch.width * touch.scale <= room_right + 0.01f);
        CHECK(touch.scale > 0);
        CHECK(touch.scale <= hud::text_scale);

        content.statistics = false;
        const auto bare = i4sim::hud_place(viewport, simulation, content);
        CHECK(bare.left == doctest::Approx(room_left + hud::margin));
        CHECK(bare.left + bare.width * bare.scale == doctest::Approx(room_right - hud::margin));

        content.message = "NO ROUTE";
        const auto short_cards = explained(viewport, simulation, content, "i4sim.hud.message");
        REQUIRE(short_cards.size() == 1);
        content.message = "/home/operator/blueprints/hall-3/line-a/4320x2400-with-a-long-name.json: "
                          "the blueprint names a producer whose processing place lies outside the floor, "
                          "so the floor cannot hold it and the blueprint does not load until it is moved";
        const auto cards = explained(viewport, simulation, content, "i4sim.hud.message");
        REQUIRE(cards.size() == 1);
        const auto card = cards.front();
        CHECK(card.left() >= room_left);
        CHECK(card.right() <= room_right);
        CHECK(card.bottom() <= viewport.y);
        CHECK(card.size.x == short_cards.front().size.x);
        CHECK_MESSAGE(card.size.y > short_cards.front().size.y, "the long message takes more lines");
    }
}

TEST_CASE("i4sim's touch HUD keeps its start when a statistic grows by a digit (#1156)") {
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 800}, Vec2{1920, 1080}}) {
        CAPTURE(viewport.x);
        auto controls = i4sim::touch_controls();
        i4sim::FactoryActions touched;
        touched.device = Device::touch;
        touched.read = true;
        controls.read(SyntheticInput{}.next_frame(), i4sim::bindings(), touched, viewport);
        REQUIRE(controls.shown());
        i4sim::HudContent content;
        content.controls = &controls;
        content.measured_ups = 9;
        const auto narrow = i4sim::hud_place(viewport, simulation, content);
        content.measured_ups = 1e12;
        const auto wide = i4sim::hud_place(viewport, simulation, content);
        CHECK(wide.left == narrow.left);
    }
}

TEST_CASE("i4sim's touch HUD starts a margin past the left edge and ends a margin before the right edge "
          "at every statistic and selection (#1156)") {
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    for (const Vec2 viewport : {Vec2{360, 640}, Vec2{390, 844}, Vec2{844, 390}, Vec2{1920, 1080}}) {
        CAPTURE(viewport.x);
        auto controls = i4sim::touch_controls();
        i4sim::FactoryActions touched;
        touched.device = Device::touch;
        touched.read = true;
        controls.read(SyntheticInput{}.next_frame(), i4sim::bindings(), touched, viewport);
        REQUIRE(controls.shown());
        const float room_right = viewport.x;
        for (const bool selected : {false, true})
            for (const double ups : {0.0, 9.0, 99.0, 9999.0, 1e6, 1e12}) {
                CAPTURE(selected);
                CAPTURE(ups);
                i4sim::HudContent content;
                content.controls = &controls;
                content.measured_ups = ups;
                if (selected)
                    content.selected_producer = 0;
                const auto place = i4sim::hud_place(viewport, simulation, content);
                CHECK(place.left == doctest::Approx(hud::margin));
                CHECK(place.left + place.width * place.scale == doctest::Approx(room_right - hud::margin));
                CHECK(place.scale > 0);
                CHECK(place.scale <= hud::text_scale);
            }
    }
}

TEST_CASE("i4sim's keyboard HUD keeps its margin, scale and width whatever the statistics show (#1156)") {
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    const Vec2 viewport{1280, 800};
    auto controls = i4sim::touch_controls();
    controls.read(SyntheticInput{}.next_frame(), i4sim::bindings(), {}, viewport);
    REQUIRE_FALSE(controls.shown());
    for (const double ups : {9.0, 1e12}) {
        i4sim::HudContent content;
        content.controls = &controls;
        content.measured_ups = ups;
        const auto place = i4sim::hud_place(viewport, simulation, content);
        CHECK(place.left == hud::margin);
        CHECK(place.scale == hud::text_scale);
        CHECK(place.width == hud::line_width(viewport.x));
    }
}

namespace {
struct Showcase {
    explicit Showcase(std::string_view name)
        : simulation(i4sim::load_blueprint(i4sim::test::showcase_blueprint(name)), 42) {
        const auto scenario = i4sim::load_scenario(i4sim::test::showcase_blueprint(name));
        REQUIRE(scenario);
        description = scenario->description;
    }
    i4sim::HudContent content() const {
        i4sim::HudContent shown;
        shown.description = description;
        return shown;
    }
    i4sim::Simulation simulation;
    std::string description;
};
}

TEST_CASE("a showcase's description wraps inside a narrow window and stays on one line in a wide one "
          "(#1292)") {
    const Showcase showcase("h-crossing");
    const auto &simulation = showcase.simulation;
    const auto content = showcase.content();
    for (const auto &[viewport, wraps] :
         {std::pair{Vec2{360, 640}, true}, std::pair{Vec2{390, 844}, true}, std::pair{Vec2{1280, 720}, false},
          std::pair{Vec2{1920, 1080}, false}})
        for (const bool statistics : {true, false}) {
            CAPTURE(viewport.x);
            CAPTURE(statistics);
            auto shown = content;
            shown.statistics = statistics;
            const auto place = i4sim::hud_place(viewport, simulation, shown);
            CHECK(place.scale == hud::text_scale);
            const auto lines = i4sim::description_lines(viewport, place, shown, i4sim::hud_lines(0));
            CHECK((lines.size() > 1) == wraps);
            std::string read;
            float widest = 0;
            for (const auto &line : lines) {
                read += (read.empty() ? "" : " ") + line;
                widest = std::max(widest, kinetra::text_width(line) * place.scale);
            }
            CHECK(read == shown.description);
            CHECK(place.left + widest <= viewport.x - hud::margin);

            const auto cards = explained(viewport, simulation, shown, "i4sim.hud.description");
            REQUIRE(cards.size() == 1);
            const auto card = cards.front();
            CHECK(card.left() == place.left);
            CHECK(card.size.x == doctest::Approx(widest));
            CHECK(card.size.y == doctest::Approx(float(lines.size()) * hud::line_height));
            CHECK(card.top() >= SettingsOverlay::toolbar_height);
            for (const auto &below : explained(viewport, simulation, shown, "i4sim.hud."))
                if (below.top() != card.top())
                    CHECK(below.top() >= card.bottom());
        }
}

TEST_CASE("the wrapped description stays above the selected producer's line (#1292)") {
    const i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    i4sim::HudContent content;
    content.description = "H crossing: four movers swap diagonal corners without path planning.";
    content.selected_producer = 0;
    const Vec2 viewport{390, 844};
    const auto description = explained(viewport, simulation, content, "i4sim.hud.description");
    const auto producer = explained(viewport, simulation, content, "i4sim.hud.producer");
    REQUIRE(description.size() == 1);
    REQUIRE(producer.size() == 1);
    CHECK(description.front().size.y > hud::line_height);
    CHECK(description.front().bottom() <= producer.front().top());
}

TEST_CASE("a description too long for the window ends in a mark under the toolbar (#1292)") {
    const Showcase showcase("h-crossing");
    const auto &simulation = showcase.simulation;
    std::string text;
    for (int i = 0; i < 400; ++i)
        text += "mover ";
    i4sim::HudContent content;
    content.description = text;
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        const auto place = i4sim::hud_place(viewport, simulation, content);
        const auto lines = i4sim::description_lines(viewport, place, content, i4sim::hud_lines(4));
        REQUIRE(lines.size() > 1);
        CHECK(lines.back().ends_with(hud::cut_mark));
        const auto cards = explained(viewport, simulation, content, "i4sim.hud.description");
        REQUIRE(cards.size() == 1);
        CHECK(cards.front().top() >= SettingsOverlay::toolbar_height);
        CHECK(cards.front().top() < SettingsOverlay::toolbar_height + hud::line_height);
    }
    const Vec2 sliver{2 * hud::margin, 844};
    CHECK(explained(sliver, simulation, content, "i4sim.hud.description").empty());
}

TEST_CASE("the touch HUD keeps the description on one scaled line (#1292)") {
    const Showcase showcase("h-crossing");
    const auto &simulation = showcase.simulation;
    for (const Vec2 viewport : {Vec2{360, 640}, Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 720}}) {
        CAPTURE(viewport.x);
        auto controls = i4sim::touch_controls();
        i4sim::FactoryActions touched;
        touched.device = Device::touch;
        touched.read = true;
        controls.read(SyntheticInput{}.next_frame(), i4sim::bindings(), touched, viewport);
        REQUIRE(controls.shown());
        auto content = showcase.content();
        content.controls = &controls;
        const auto place = i4sim::hud_place(viewport, simulation, content);
        const auto lines = i4sim::description_lines(viewport, place, content, i4sim::hud_lines(4));
        REQUIRE(lines.size() == 1);
        CHECK(lines.front() == content.description);
        CHECK(place.left + kinetra::text_width(lines.front()) * place.scale <=
              viewport.x - hud::margin + 0.01f);
    }
}

TEST_CASE("the description's ink fills every line of its explain area and none falls outside (#1292)") {
    const Showcase showcase("h-crossing");
    const auto &simulation = showcase.simulation;
    const auto content = showcase.content();
    auto without = content;
    without.description = {};
    constexpr float fringe = 2;
    for (const auto &[width, height] : {std::pair{390, 844}, std::pair{1280, 720}}) {
        CAPTURE(width);
        Runtime runtime("i4sim description", width, height);
        runtime.reader().read_back(true);
        const auto drawn = [&](const i4sim::HudContent &shown) {
            runtime.begin(i4sim::world_background);
            i4sim::draw_hud(runtime, simulation, shown);
            runtime.end();
            return runtime.reader().frame();
        };
        const auto bare = drawn(without);
        const auto frame = drawn(content);
        REQUIRE(frame.width == width);
        const auto cards = explained(runtime.camera.viewport, simulation, content, "i4sim.hud.description");
        REQUIRE(cards.size() == 1);
        const auto card = cards.front();
        std::vector<int> ink(static_cast<std::size_t>(std::lround(card.size.y / hud::line_height)));
        int outside = 0;
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x) {
                if (frame.pixel(x, y) == bare.pixel(x, y))
                    continue;
                const Vec2 at = Vec2{float(x) + 0.5f, float(y) + 0.5f} - card.corner;
                if (at.x > -fringe && at.x < card.size.x + fringe && at.y > -fringe && at.y < card.size.y)
                    ++ink[static_cast<std::size_t>(std::max(0.f, at.y) / hud::line_height)];
                else
                    ++outside;
            }
        CHECK(outside == 0);
        for (const int line : ink)
            CHECK(line > 50);
    }
}

TEST_CASE(
    "i4sim's UPS meter sits under the UPS number and fills to the share of the set rate reached (#1172)") {
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    simulation.updates_per_second(1000);
    for (const bool touch : {false, true})
        for (const Vec2 viewport : {Vec2{390, 844}, Vec2{1280, 720}, Vec2{1920, 1080}}) {
            CAPTURE(touch);
            CAPTURE(viewport.x);
            auto controls = i4sim::touch_controls();
            i4sim::FactoryActions read;
            read.device = touch ? Device::touch : Device::keyboard;
            read.read = true;
            controls.read(SyntheticInput{}.next_frame(), i4sim::bindings(), read, viewport);
            REQUIRE(controls.shown() == touch);
            i4sim::HudContent content;
            content.controls = &controls;
            for (const auto &[ups, share] : {std::pair{0.0, 0.f}, std::pair{140.0, 0.14f},
                                             std::pair{1000.0, 1.f}, std::pair{1e6, 1.f}}) {
                CAPTURE(ups);
                content.measured_ups = ups;
                const auto meter = i4sim::ups_meter(viewport, simulation, content);
                REQUIRE(meter);
                const auto place = i4sim::hud_place(viewport, simulation, content);
                const std::string number = std::to_string(std::llround(ups)) + " / 1000";
                CHECK(meter->track.size.x == doctest::Approx(kinetra::text_width(number) * place.scale));
                CHECK(meter->track.size.y >= 2);
                CHECK(meter->filled == doctest::Approx(meter->track.size.x * share));
                CHECK(meter->track.corner.x > place.left);
                CHECK(meter->track.right() <= viewport.x);
                CHECK(meter->track.corner.y > viewport.y / 2);
                CHECK(meter->track.bottom() <= viewport.y - hud::margin);
            }
            content.statistics = false;
            CHECK_FALSE(i4sim::ups_meter(viewport, simulation, content));
        }
}

namespace {
kinetra::ui::Rect ups_card_rect(Vec2 viewport, const i4sim::Simulation &simulation,
                                const i4sim::HudContent &content) {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    kinetra::ui::FrameState state;
    const auto theme = kinetra::ui::default_theme();
    kinetra::ui::Frame frame(none, theme, 1.0f, state, nullptr);
    i4sim::explain_hud(frame, viewport, simulation, content);
    for (const auto &entry : frame.explained().entries())
        if (entry.card == "i4sim.hud.ups")
            return entry.rect;
    FAIL("the HUD explains no UPS counter");
    return {};
}

i4sim::HudContent hud_for(Device device, Vec2 viewport,
                          kinetra::ui::TouchControls<i4sim::FactoryAction> &controls) {
    i4sim::FactoryActions read;
    read.device = device;
    read.read = true;
    controls.read(SyntheticInput{}.next_frame(), i4sim::bindings(), read, viewport);
    i4sim::HudContent content;
    content.controls = &controls;
    return content;
}
}

TEST_CASE(
    "i4sim's message shows on a card under the toolbar, inside the window, until it has faded (#1173)") {
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}, Vec2{1920, 1080}})
        for (const double age : {0.0, 3.5, 10.0}) {
            CAPTURE(viewport.x);
            CAPTURE(age);
            auto controls = i4sim::touch_controls();
            auto content = hud_for(Device::keyboard, viewport, controls);
            content.message = "GOAL REJECTED: CELL BLOCKED";
            content.message_age = age;
            kinetra::SyntheticInput synthetic;
            const auto none = synthetic.next_frame();
            kinetra::ui::FrameState state;
            const auto theme = kinetra::ui::default_theme();
            kinetra::ui::Frame frame(none, theme, 1.0f, state, nullptr);
            i4sim::explain_hud(frame, viewport, simulation, content);
            std::optional<kinetra::ui::Rect> card;
            for (const auto &entry : frame.explained().entries())
                if (entry.card == "i4sim.hud.message")
                    card = entry.rect;
            CHECK(card.has_value() == (age < 4));
            if (!card)
                continue;
            CHECK(card->top() >= kinetra::SettingsOverlay::toolbar_height);
            CHECK(card->left() >= 0);
            CHECK(card->right() <= viewport.x);
            CHECK(card->center().x == doctest::Approx(viewport.x / 2).epsilon(0.01));
            CHECK(card->bottom() < viewport.y / 2);
        }
}

namespace {
bool overlap(const kinetra::ui::Rect &a, const kinetra::ui::Rect &b) {
    return a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom();
}
}

namespace {
struct DescriptionArea {
    kinetra::ui::Rect rect;
    std::vector<std::string> lines;
    std::string read;
};

DescriptionArea description_area(Vec2 viewport, const i4sim::Simulation &simulation,
                                 const i4sim::HudContent &content) {
    const auto cards = explained(viewport, simulation, content, "i4sim.hud.description");
    REQUIRE(cards.size() == 1);
    DescriptionArea area{cards.front(), {}, {}};
    i4sim::HudLines above;
    above.description = static_cast<int>(
        std::lround((viewport.y - (area.rect.bottom() - hud::line_height)) / hud::line_height));
    area.lines =
        i4sim::description_lines(viewport, i4sim::hud_place(viewport, simulation, content), content, above);
    for (const auto &line : area.lines)
        area.read += (area.read.empty() ? "" : " ") + line;
    return area;
}
}

TEST_CASE("every shipped showcase's description reads whole in a small window, clear of the toolbar "
          "and the statistics (#1292)") {
    std::size_t showcases = 0;
    for (const auto &card : i4sim::catalog_cards(i4sim::default_blueprint_directory())) {
        if (!card.showcase)
            continue;
        ++showcases;
        CAPTURE(card.name);
        i4sim::Simulation simulation(i4sim::load_blueprint(card.path), 42);
        const auto scenario = i4sim::load_scenario(card.path);
        REQUIRE(scenario);
        REQUIRE_FALSE(scenario->description.empty());
        i4sim::apply_scenario(*scenario, simulation);
        for (const Vec2 viewport : {Vec2{320, 568}, Vec2{360, 640}, Vec2{390, 844}, Vec2{480, 360}}) {
            CAPTURE(viewport.x);
            auto controls = i4sim::touch_controls();
            auto content = hud_for(Device::keyboard, viewport, controls);
            REQUIRE_FALSE(controls.shown());
            content.description = scenario->description;
            const auto area = description_area(viewport, simulation, content);
            CHECK(area.read == scenario->description);
            CHECK(area.rect.size.y == doctest::Approx(float(area.lines.size()) * hud::line_height));
            CHECK(area.rect.left() >= hud::margin);
            CHECK(area.rect.right() <= viewport.x - hud::margin);
            CHECK(area.rect.top() >= SettingsOverlay::toolbar_height);
            for (const auto &item : explained(viewport, simulation, content, "i4sim.hud."))
                if (item.corner != area.rect.corner)
                    CHECK_FALSE(overlap(area.rect, item));
        }
    }
    CHECK(showcases > 0);
}

TEST_CASE("the description wraps exactly when one line no longer fits between the margins (#1292)") {
    const Showcase showcase("h-crossing");
    const float whole = kinetra::text_width(showcase.description) * hud::text_scale + 2 * hud::margin;
    const float fits = std::ceil(whole);
    for (const float width : {fits + 1, fits}) {
        CAPTURE(width);
        const auto area = description_area({width, 720}, showcase.simulation, showcase.content());
        CHECK(area.lines == std::vector<std::string>{showcase.description});
    }
    std::size_t before = 1;
    for (float width = fits - 1; width >= 200; width -= 1) {
        CAPTURE(width);
        const auto area = description_area({width, 720}, showcase.simulation, showcase.content());
        REQUIRE(area.lines.size() > 1);
        REQUIRE(area.lines.size() >= before);
        REQUIRE(area.read == showcase.description);
        REQUIRE(area.rect.right() <= width - hud::margin);
        before = area.lines.size();
    }
}

TEST_CASE("a wrapped description's lowest line stays where a one-line description stands (#1292)") {
    const i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    const Showcase showcase("h-crossing");
    for (const Vec2 viewport : {Vec2{320, 568}, Vec2{390, 844}, Vec2{480, 360}})
        for (const bool statistics : {true, false})
            for (const bool selected : {true, false}) {
                CAPTURE(viewport.x);
                CAPTURE(statistics);
                CAPTURE(selected);
                auto content = showcase.content();
                content.statistics = statistics;
                if (selected)
                    content.selected_producer = 0;
                const auto wrapped = description_area(viewport, simulation, content);
                REQUIRE(wrapped.lines.size() > 1);
                content.description = "One line.";
                const auto single = description_area(viewport, simulation, content);
                REQUIRE(single.lines.size() == 1);
                CHECK(wrapped.rect.left() == single.rect.left());
                CHECK(wrapped.rect.bottom() == doctest::Approx(single.rect.bottom()));
            }
}

TEST_CASE("the description goes to one line while touch is the device and wraps again after it (#1292)") {
    const Showcase showcase("h-crossing");
    const Vec2 viewport{390, 844};
    auto controls = i4sim::touch_controls();
    std::vector<std::size_t> counts;
    for (const Device device : {Device::keyboard, Device::touch, Device::keyboard}) {
        auto content = hud_for(device, viewport, controls);
        content.description = showcase.description;
        const auto area = description_area(viewport, showcase.simulation, content);
        CHECK(area.read == showcase.description);
        counts.push_back(area.lines.size());
    }
    CHECK(counts.front() > 1);
    CHECK(counts[1] == 1);
    CHECK(counts.back() == counts.front());
}

TEST_CASE("an overlong description keeps under the toolbar at every height, and one marked line is left "
          "where there is no room (#1292)") {
    const Showcase showcase("h-crossing");
    std::string text;
    for (int i = 0; i < 400; ++i)
        text += "mover ";
    i4sim::HudContent content;
    content.description = text;
    std::size_t before = 1;
    for (float height = 60; height <= 900; height += 7) {
        CAPTURE(height);
        const Vec2 viewport{390, height};
        const auto area = description_area(viewport, showcase.simulation, content);
        REQUIRE_FALSE(area.lines.empty());
        CHECK(area.lines.back().ends_with(hud::cut_mark));
        CHECK(area.rect.size.y == doctest::Approx(float(area.lines.size()) * hud::line_height));
        CHECK(area.rect.right() <= viewport.x - hud::margin);
        CHECK(area.lines.size() >= before);
        if (area.lines.size() > 1)
            CHECK(area.rect.top() >= SettingsOverlay::toolbar_height);
        before = area.lines.size();
    }
    CHECK(before > 1);
}

TEST_CASE("after a disruption, i4sim's message card lies clear of the recovery panel, inside the window "
          "(#1173)") {
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::test::fixture_blueprint("disruption-environment")), 1);
    i4sim::apply_scenario(*i4sim::load_scenario(i4sim::test::fixture_blueprint("disruption-environment")),
                          simulation);
    simulation.run();
    while (simulation.time() < 25)
        simulation.tick();
    for (const Device device : {Device::keyboard, Device::touch})
        for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}, Vec2{1920, 1080}}) {
            CAPTURE(viewport.x);
            CAPTURE(device == Device::touch);
            const auto panel = i4sim::recovery_panel(kinetra::ui::default_theme(), viewport, simulation);
            REQUIRE(panel);
            auto controls = i4sim::touch_controls();
            auto content = hud_for(device, viewport, controls);
            content.message = "GOAL REJECTED: CELL BLOCKED";
            content.avoid = panel->rect;
            const auto cards = explained(viewport, simulation, content, "i4sim.hud.message");
            REQUIRE(cards.size() == 1);
            const auto card = cards.front();
            CHECK_FALSE(overlap(card, panel->rect));
            CHECK(card.top() >= kinetra::SettingsOverlay::toolbar_height);
            CHECK(card.left() >= 0);
            CHECK(card.right() <= viewport.x);
            CHECK(card.bottom() <= viewport.y);
        }
}

TEST_CASE("on a phone, i4sim's status strip keeps its full text size and wraps its rows onto more lines "
          "(#1173)") {
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    for (const Vec2 viewport : {Vec2{360, 640}, Vec2{390, 844}}) {
        CAPTURE(viewport.x);
        auto controls = i4sim::touch_controls();
        auto content = hud_for(Device::touch, viewport, controls);
        REQUIRE(controls.shown());
        content.measured_ups = 201;
        const auto place = i4sim::hud_place(viewport, simulation, content);
        CHECK(place.scale == hud::text_scale);
        std::vector<float> tops;
        for (const auto &item : explained(viewport, simulation, content, "i4sim.hud.")) {
            CHECK(item.left() >= 0);
            CHECK(item.right() <= viewport.x);
            if (std::find(tops.begin(), tops.end(), item.top()) == tops.end())
                tops.push_back(item.top());
        }
        CHECK_MESSAGE(tops.size() > 2, "two rows of counters wrap onto more than two lines");
    }
}

TEST_CASE("i4sim's UPS meter spans exactly the reached/set digits of the UPS counter, not its name, "
          "wherever the counters before it end (#1172)") {
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    simulation.updates_per_second(60);
    for (const double elapsed : {0.0, 12.5})
        for (const Device device : {Device::keyboard, Device::touch})
            for (const Vec2 viewport : {Vec2{360, 640}, Vec2{390, 844}, Vec2{1920, 1080}}) {
                CAPTURE(elapsed);
                CAPTURE(viewport.x);
                CAPTURE(device == Device::touch);
                if (elapsed > 0 && simulation.time() == 0)
                    simulation.advance(elapsed);
                auto controls = i4sim::touch_controls();
                auto content = hud_for(device, viewport, controls);
                content.measured_ups = 45;
                const auto place = i4sim::hud_place(viewport, simulation, content);
                const auto card = ups_card_rect(viewport, simulation, content);
                const auto meter = i4sim::ups_meter(viewport, simulation, content);
                REQUIRE(meter);
                const float digits = kinetra::text_width("45 / 60") * place.scale;
                CHECK(meter->track.right() == doctest::Approx(card.right()));
                CHECK(meter->track.corner.x == doctest::Approx(card.right() - digits));
                CHECK(meter->track.corner.x ==
                      doctest::Approx(card.corner.x + kinetra::text_width("UPS ") * place.scale));
            }
}

TEST_CASE("i4sim's UPS meter is 2 units high, 3 px on desktop, and starts 2 units under the digits' cap "
          "height (#1172)") {
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    for (const Device device : {Device::keyboard, Device::touch})
        for (const Vec2 viewport : {Vec2{360, 640}, Vec2{844, 390}, Vec2{1920, 1080}}) {
            CAPTURE(viewport.x);
            CAPTURE(device == Device::touch);
            auto controls = i4sim::touch_controls();
            auto content = hud_for(device, viewport, controls);
            content.measured_ups = 30;
            const auto place = i4sim::hud_place(viewport, simulation, content);
            const auto meter = i4sim::ups_meter(viewport, simulation, content);
            REQUIRE(meter);
            if (device == Device::keyboard)
                CHECK(meter->track.size.y == doctest::Approx(3));
            CHECK(meter->track.size.y == doctest::Approx(std::max(2.f, 2 * place.scale)));
            const float top = ups_card_rect(viewport, simulation, content).top();
            CHECK(meter->track.corner.y ==
                  doctest::Approx(top + (kinetra::font::cap_height + 2) * place.scale));
            CHECK(meter->track.corner.y >= top + kinetra::font::cap_height * place.scale);
        }
}

TEST_CASE("i4sim's UPS meter fills to the share of whatever rate is set, empty below zero and short of "
          "full just under the rate (#1172)") {
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / "4320x2400.json"), 42);
    const Vec2 viewport{1280, 720};
    i4sim::HudContent content;
    struct Case {
        unsigned set;
        double reached;
        float share;
    };
    for (const Case each : {Case{60, 30, 0.5f}, Case{60, 60, 1.f}, Case{60, 59.4, 0.99f}, Case{60, -5, 0.f},
                            Case{1, 0.25, 0.25f}, Case{i4sim::most_updates_per_second, 250000, 0.25f},
                            Case{i4sim::most_updates_per_second, 2e6, 1.f}}) {
        CAPTURE(each.set);
        CAPTURE(each.reached);
        simulation.updates_per_second(each.set);
        REQUIRE(simulation.updates_per_second() == each.set);
        content.measured_ups = each.reached;
        const auto meter = i4sim::ups_meter(viewport, simulation, content);
        REQUIRE(meter);
        CHECK(meter->filled == doctest::Approx(meter->track.size.x * each.share));
        CHECK(meter->filled >= 0);
        CHECK(meter->filled <= meter->track.size.x);
        if (each.share < 1)
            CHECK(meter->filled < meter->track.size.x);
    }
}

TEST_CASE("i4sim clicks for a press its settings toolbar takes, not for one on the world") {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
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

    auto quiet_guided =
        i4sim::create_session(42, i4sim::default_blueprint_directory(),
                              i4sim::test::showcase_blueprint("corridor-passing"), false, 200, quiet_memory);
    kinetra::SyntheticInput quiet_guide_input;
    quiet_guided->advance(0, quiet_guide_input.next_frame(), camera);
    quiet_guided->advance(
        0, quiet_guide_input.move_to(kinetra_lab::Guide::help_rect().center()).click().next_frame(), camera);
    CHECK_MESSAGE(quiet_guided->sounds().empty(), "UI sounds off play no click for the guide's `?`");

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

namespace {

bool shows_card(const kinetra_lab::Session &session, std::string_view card) {
    const auto &entries = session.explained().entries();
    return std::ranges::any_of(entries,
                               [&](const kinetra::ui::ExplainEntry &entry) { return entry.card == card; });
}

std::unique_ptr<kinetra_lab::Session>
running_factory(const std::string &blueprint, unsigned ups = 200,
                const std::shared_ptr<kinetra_lab::GuideMemory> &guide = nullptr) {
    return i4sim::create_session(42, i4sim::default_blueprint_directory(),
                                 i4sim::default_blueprint_directory() / blueprint, true, ups, guide);
}

}

TEST_CASE("a moment's ring is drawn at its mover, grows in motion and stands still in calm") {
    Runtime runtime("i4sim feedback ring", 640, 480);
    runtime.reader().read_back(true);
    i4sim::Simulation simulation(i4sim::load_blueprint(i4sim::test::showcase_blueprint("corridor-passing")));
    const auto &mover = simulation.fleet().movers.at(0);
    const float radius = length(mover.body.half_extents);
    runtime.camera.pixels_per_unit = 50 / radius;
    runtime.camera.position = kinetra::flip_y(mover.body.position);
    using Pixels = std::vector<std::array<std::uint8_t, 4>>;
    const auto drawn = [&](const i4sim::Feedback &feedback) {
        runtime.begin(i4sim::world_background);
        i4sim::draw_world(runtime, simulation, i4sim::ViewLayers::none(), std::nullopt);
        i4sim::draw_feedback(runtime, simulation, feedback);
        runtime.end();
        const auto &frame = runtime.reader().frame();
        Pixels pixels;
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x)
                pixels.push_back(frame.pixel(x, y));
        return pixels;
    };
    for (const bool calm : {false, true}) {
        CAPTURE(calm);
        auto theme = runtime.theme();
        theme.motion = calm ? kinetra::ui::calm_motion : kinetra::ui::Motion{};
        runtime.set_theme(theme);
        for (const bool failed : {true, false}) {
            CAPTURE(failed);
            i4sim::Feedback feedback;
            feedback.advance(0, simulation, 1);
            simulation.toggle_mover(0);
            feedback.advance(0, simulation, 1);
            const auto without = drawn({});
            const auto extent = [&](const Pixels &shown) {
                float nearest = 1000, farthest = 0;
                for (std::size_t i = 0; i < shown.size(); ++i)
                    if (shown[i] != without[i]) {
                        const std::size_t column = i % 640, row = i / 640;
                        const Vec2 at{float(column) + 0.5f, float(row) + 0.5f};
                        const float distance = length(at - Vec2{320, 240});
                        nearest = std::min(nearest, distance);
                        farthest = std::max(farthest, distance);
                    }
                return Vec2{nearest, farthest};
            };
            const auto first = drawn(feedback);
            const Vec2 start = extent(first);
            CHECK(start.x > 45);
            CHECK(start.y < 65);
            const int side = 240 * 640 + 320;
            CHECK(std::ranges::any_of(std::span(first).subspan(side + 45, 20), [&](const auto &pixel) {
                return shows_color(pixel,
                                   failed ? i4sim::feedback_color::blocked : i4sim::feedback_color::freed);
            }));
            feedback.advance(kinetra::feedback_tight.pulse_seconds / 3, simulation, 1);
            const auto later = drawn(feedback);
            if (calm)
                CHECK((later == first));
            else
                CHECK(extent(later).x > start.x + 10);
            feedback.advance(1, simulation, 1);
            CHECK((drawn(feedback) == without));
        }
    }
}

TEST_CASE("the ring of a finished order is drawn in its own color and follows its mover between ticks") {
    Runtime runtime("i4sim order ring", 640, 480);
    runtime.reader().read_back(true);
    auto theme = runtime.theme();
    theme.motion = kinetra::ui::calm_motion;
    runtime.set_theme(theme);
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::test::blueprint_directory() / "1680x960+.json"));
    simulation.run();
    i4sim::Feedback feedback;
    feedback.advance(0, simulation, 1);
    while (simulation.ticks() < 60000 && simulation.production().completed_products().empty()) {
        simulation.tick();
        feedback.advance(1, simulation, 1);
    }
    REQUIRE(simulation.production().completed_products().size() == 1);
    REQUIRE(simulation.production().completed_products().front().mover);
    const auto &mover =
        simulation.fleet().movers.at(*simulation.production().completed_products().front().mover);
    const Vec2 finished_at = mover.body.position;
    const float radius = length(mover.body.half_extents);
    runtime.camera.pixels_per_unit = 200 / radius;
    const float scale = runtime.camera.pixels_per_unit;
    const auto shown_at = [&] {
        return kinetra::lerp(mover.previous_position, mover.body.position, float(simulation.interpolation()));
    };
    const double tick = 1.0 / simulation.updates_per_second();
    simulation.advance(tick / 4);
    for (int step = 0; step < 400 && (length(shown_at() - finished_at) * scale < 40 ||
                                      length(shown_at() - mover.body.position) * scale < 2);
         ++step) {
        simulation.advance(tick);
        feedback.advance(0, simulation, 1);
    }
    REQUIRE(length(shown_at() - finished_at) * scale >= 40);
    REQUIRE(length(shown_at() - mover.body.position) * scale >= 2);
    runtime.camera.position = kinetra::flip_y(shown_at());
    const auto drawn = [&](const i4sim::Feedback &rings) {
        runtime.begin(i4sim::world_background);
        i4sim::draw_feedback(runtime, simulation, rings);
        runtime.end();
        const auto &frame = runtime.reader().frame();
        Vec2 least{1000, 1000}, most{};
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x)
                if (shows_color(frame.pixel(x, y), i4sim::feedback_color::order_done)) {
                    least = {std::min(least.x, float(x)), std::min(least.y, float(y))};
                    most = {std::max(most.x, float(x) + 1), std::max(most.y, float(y) + 1)};
                }
        return std::pair{least, most};
    };
    CHECK(drawn({}).second.x == 0);
    const auto [least, most] = drawn(feedback);
    CHECK(most.x - least.x > 400);
    CHECK(length((least + most) * 0.5f - Vec2{320, 240}) < 1);
}

TEST_CASE("the end report names the run and shows its numbers, its throughput beside the busiest places") {
    i4sim::RunReport report;
    report.blueprint = "1680x960-";
    report.seconds = 1800;
    report.time_cap = 3600;
    report.steps_per_second = 200;
    report.completed = 40;
    report.collisions = 3;
    report.stall_count = 2;
    report.waiting_share = 0.25;
    report.throughput = {.bin_seconds = 60, .finished = {1, 4, 2}};
    report.presence = {.width = 4, .height = 2, .cell_size = {100, 100}, .ticks = {0, 1, 2, 3, 4, 5, 6, 7}};
    report.movers = {{"M1", 120, 0, 10}, {"M2", 300, 5, 20}};
    report.stalls = {{.mover = 1,
                      .started = 2000,
                      .ticks = 400,
                      .started_seconds = 10,
                      .seconds = 2,
                      .ongoing = true,
                      .near = "Kuka_1"}};

    auto screen = i4sim::end_report_screen(report);
    CHECK(screen.title == "REPORT SO FAR");
    CHECK(screen.badge == "PAUSED");
    CHECK(screen.action == "CONTINUE");
    CHECK(screen.subtitle == "1680x960- · 0:30:00 of 1:00:00 simulated");
    CHECK(screen.card == i4sim::report_screen_card);
    REQUIRE(screen.sections.size() == 4);
    const auto &figures = std::get<kinetra::ui::EndFigures>(screen.sections[0]).figures;
    const auto value = [&](std::string_view label) {
        const auto found =
            std::ranges::find_if(figures, [&](const auto &figure) { return figure.label == label; });
        REQUIRE(found != figures.end());
        return found->value;
    };
    CHECK(value("FINISHED") == "40");
    CHECK(value("PER HOUR") == "80");
    CHECK(value("CONTACTS") == "3");
    CHECK(value("STALLS") == "2");
    CHECK(value("LONGEST STALL") == "2 s");
    CHECK(value("WAITING") == "25 %");
    const auto &series = std::get<kinetra::ui::EndSeries>(screen.sections[1]);
    CHECK(series.label == "THROUGHPUT · FINISHED PER 1 MIN");
    CHECK(series.samples == std::vector<float>{1, 4, 2});
    CHECK(series.high == 4);
    REQUIRE(series.view);
    CHECK(series.view->aspect == doctest::Approx(2));
    const auto &movers = std::get<kinetra::ui::EndNotes>(screen.sections[2]).lines;
    REQUIRE(movers.size() == 3);
    CHECK(movers[1].starts_with("M2"));
    const auto &stalls = std::get<kinetra::ui::EndNotes>(screen.sections[3]).lines;
    REQUIRE(stalls.size() == 2);
    CHECK(stalls[1] == "0:00:10  M2 near Kuka_1 · 2 s, still on");

    report.finished = true;
    screen = i4sim::end_report_screen(report);
    CHECK(screen.title == "RUN COMPLETE");
    CHECK(screen.badge == "TIME CAP");
    CHECK(screen.action == "CLOSE");
    CHECK(i4sim::clock_text(3725) == "1:02:05");
    CHECK(i4sim::clock_text(-1) == "0:00:00");
}

TEST_CASE("the end report says under its title when the floor changed, and nothing without a change (#492)") {
    i4sim::RunReport report;
    report.blueprint = "MY FLOOR 1";
    report.seconds = 300;
    report.time_cap = 18000;
    const std::string plain = "MY FLOOR 1 · 0:05:00 of 5:00:00 simulated";
    CHECK(i4sim::end_report_screen(report).subtitle == plain);
    struct Changes {
        std::vector<double> at;
        std::string_view line;
    };
    for (const auto &changes :
         {Changes{{42.9}, "Floor changed at 0:42."}, Changes{{0.4}, "Floor changed at 0:00."},
          Changes{{754}, "Floor changed at 12:34."}, Changes{{3599.9}, "Floor changed at 59:59."},
          Changes{{3600}, "Floor changed at 1:00:00."},
          Changes{{42, 190}, "Floor changed 2 times, last at 3:10."},
          Changes{{42, 190, 36065}, "Floor changed 3 times, last at 10:01:05."}}) {
        report.floor_changed_at = changes.at;
        for (const bool finished : {false, true}) {
            report.finished = finished;
            const auto subtitle = i4sim::end_report_screen(report).subtitle;
            CHECK(subtitle.substr(subtitle.find('\n') + 1) == changes.line);
            CHECK(subtitle.substr(0, subtitle.find('\n')) ==
                  (finished ? "MY FLOOR 1 · 0:05:00 simulated" : plain));
        }
    }
}

TEST_CASE("a stall line of the end report says why the mover stood still and who blocked it, and calls the "
          "cause of a stall that is still on its first (#1150)") {
    using i4sim::StallReason;
    struct Cause {
        StallReason reason;
        std::optional<std::size_t> blocker;
        std::string_view ended, ongoing;
    };
    constexpr std::size_t no_mover = 2;
    for (const auto &cause :
         {Cause{StallReason::stationary_blocker, 0, " · blocked by M4", " · first blocked by M4"},
          Cause{StallReason::stationary_blocker, std::nullopt, " · blocked", " · first blocked"},
          Cause{StallReason::stationary_blocker, no_mover, " · blocked", " · first blocked"},
          Cause{StallReason::opposing_mover, 0, " · head-on with M4", " · first head-on with M4"},
          Cause{StallReason::opposing_mover, std::nullopt, " · head-on", " · first head-on"},
          Cause{StallReason::pushed_back, 0, " · pushed back by M4", " · first pushed back by M4"},
          Cause{StallReason::pushed_back, std::nullopt, " · pushed back", " · first pushed back"},
          Cause{StallReason::oscillating, std::nullopt, " · back and forth", " · back and forth"},
          Cause{StallReason::unknown, std::nullopt, "", ""}})
        for (const bool ongoing : {false, true}) {
            CAPTURE(i4sim::name(cause.reason));
            CAPTURE(cause.ended);
            CAPTURE(ongoing);
            i4sim::RunReport report;
            report.movers = {{"M4", 0, 0, 0}, {"M2", 0, 0, 0}};
            report.stalls = {{.mover = 1,
                              .started_seconds = 10,
                              .seconds = 2,
                              .ongoing = ongoing,
                              .reason = cause.reason,
                              .blocker = cause.blocker,
                              .near = "Kuka_1"}};
            const auto screen = i4sim::end_report_screen(report);
            const auto &lines = std::get<kinetra::ui::EndNotes>(screen.sections[3]).lines;
            REQUIRE(lines.size() == 2);
            CHECK(lines[1] ==
                  "0:00:10  M2 near Kuka_1 · 2 s" +
                      (ongoing ? ", still on" + std::string(cause.ongoing) : std::string(cause.ended)));
        }
}

namespace {
i4sim::RunReport stalled_report(std::size_t long_stalls) {
    i4sim::RunReport report;
    report.seconds = 1800;
    report.throughput = {.bin_seconds = 60, .finished = {1, 4, 2}};
    report.presence = {.width = 4, .height = 2, .cell_size = {100, 100}, .ticks = {0, 1, 2, 3, 4, 5, 6, 7}};
    for (std::size_t i = 0; i < 4; ++i) {
        report.movers.push_back({"APM4230_1" + std::to_string(i), 120, 0, 10});
        const bool wide = i < long_stalls;
        report.stalls.push_back(
            {.mover = i,
             .started_seconds = 600,
             .seconds = wide ? 100. : 1.,
             .ongoing = wide,
             .reason = wide ? i4sim::StallReason::pushed_back : i4sim::StallReason::unknown,
             .blocker = wide ? std::optional{3 - i} : std::nullopt,
             .near = "Staubli_12"});
    }
    return report;
}

struct FittedReport {
    kinetra::ui::EndScreen screen;
    kinetra::ui::EndScreenLayout layout;
    std::string stall;
};

FittedReport fitted_report(const i4sim::RunReport &report, Vec2 size) {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = i4sim::theme();
    kinetra::ui::FrameState state;
    const kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(size), state, nullptr);
    FittedReport fitted;
    fitted.screen = i4sim::fitted_report_screen(frame, {{0, 0}, size}, report);
    fitted.layout = kinetra::ui::end_screen_layout(frame, {{0, 0}, size}, fitted.screen);
    fitted.stall = std::get<kinetra::ui::EndNotes>(fitted.screen.sections.at(3)).lines.at(1);
    return fitted;
}

std::vector<std::string> stall_lines(const kinetra::ui::EndScreen &screen) {
    return std::get<kinetra::ui::EndNotes>(screen.sections.at(3)).lines;
}

kinetra::ui::EndScreenLayout report_layout(const kinetra::ui::EndScreen &screen, Vec2 size) {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = i4sim::theme();
    kinetra::ui::FrameState state;
    const kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(size), state, nullptr);
    return kinetra::ui::end_screen_layout(frame, {{0, 0}, size}, screen);
}

std::ptrdiff_t sections_shown(const kinetra::ui::EndScreenLayout &layout) {
    return std::ranges::count_if(layout.sections, [](const auto &section) { return section.size.y > 0; });
}
}

TEST_CASE("the end report keeps every section, and the reasons of its stalls, on a phone and a desktop with "
          "four long stalls (#1150)") {
    auto report = stalled_report(4);
    for (int i = 0; i < 4; ++i) {
        auto &disruption = report.disruptions.emplace_back();
        disruption.target = "APM4230_1";
        disruption.start_seconds = 20;
    }
    for (const Vec2 size : {Vec2{390, 844}, Vec2{1280, 720}}) {
        CAPTURE(size.x);
        const auto [screen, layout, stall] = fitted_report(report, size);
        CHECK(stall.ends_with(" · first pushed back by APM4230_13"));
        REQUIRE(layout.sections.size() == 5);
        for (const auto &section : layout.sections) {
            CHECK(section.size.y > 0);
            CHECK(section.left() >= 0);
            CHECK(section.right() <= size.x);
            CHECK(section.bottom() <= layout.action.top());
        }
        CHECK(layout.action.bottom() <= size.y);
    }
}

TEST_CASE("the line about a changed floor is one line at every width, and pushes no section off a phone or a "
          "desktop (#492)") {
    auto report = stalled_report(4);
    report.blueprint = "MY FLOOR 1";
    report.disruptions.emplace_back().target = "APM4230_1";
    const auto subtitle_height = [&](Vec2 size) {
        return fitted_report(report, size).layout.subtitle.size.y;
    };
    for (const Vec2 size : {Vec2{320, 844}, Vec2{390, 844}, Vec2{1280, 720}}) {
        CAPTURE(size.x);
        report.floor_changed_at.clear();
        const float plain = subtitle_height(size);
        const auto sections = sections_shown(fitted_report(report, size).layout);
        REQUIRE(plain > 0);
        for (const std::size_t count : {1u, 2u, 100u}) {
            CAPTURE(count);
            report.floor_changed_at.assign(count, 36065);
            CHECK(subtitle_height(size) == doctest::Approx(2 * plain));
            const auto layout = fitted_report(report, size).layout;
            if (size.x > 320)
                CHECK(sections_shown(layout) == sections);
            CHECK(layout.action.bottom() <= size.y);
        }
    }
}

TEST_CASE(
    "under the longest floor name the line about a changed floor adds one line, and every section stays, "
    "also on a low window (#492)") {
    for (const Vec2 size : {Vec2{320, 568}, Vec2{320, 844}, Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 720}})
        for (const std::size_t long_stalls : {0u, 4u}) {
            CAPTURE(size.x);
            CAPTURE(size.y);
            CAPTURE(long_stalls);
            auto report = stalled_report(long_stalls);
            report.finished = true;
            const float line = fitted_report(report, size).layout.subtitle.size.y;
            REQUIRE(line > 0);
            report.finished = false;
            report.blueprint = std::string(i4sim::longest_floor_name, 'W');
            report.seconds = 36100;
            report.time_cap = 360000;
            const auto plain = fitted_report(report, size);
            report.floor_changed_at = {42, 36065};
            const auto changed = fitted_report(report, size);
            CHECK(changed.screen.subtitle ==
                  plain.screen.subtitle + "\nFloor changed 2 times, last at 10:01:05.");
            CHECK(changed.layout.subtitle.size.y == doctest::Approx(plain.layout.subtitle.size.y + line));
            CHECK(sections_shown(changed.layout) == 4);
            CHECK(changed.layout.action.bottom() <= size.y);
        }
}

TEST_CASE("the end report says that no mover stalled only when none did, also after a deletion") {
    i4sim::RunReport report;
    CHECK(stall_lines(i4sim::end_report_screen(report)) ==
          std::vector<std::string>{"STALLS · 0, LONGEST FIRST", "No stall so far."});
    report.stall_count = 2;
    CHECK(stall_lines(i4sim::end_report_screen(report)) ==
          std::vector<std::string>{"STALLS · 2, LONGEST FIRST", "Only deleted movers have stalled."});
}

TEST_CASE("on a small phone the end report leaves out the reasons of long stalls, not the stalls (#1150)") {
    for (const std::size_t long_stalls : {3u, 4u}) {
        CAPTURE(long_stalls);
        const auto [screen, layout, stall] = fitted_report(stalled_report(long_stalls), {360, 640});
        CHECK(stall == "0:10:00  APM4230_10 near Staubli_12 · 0:01:40, still on");
        REQUIRE(layout.sections.size() == 4);
        CHECK(layout.sections[3].size.y > 0);
        CHECK(layout.sections[3].bottom() <= layout.action.top());
    }
    CHECK_MESSAGE(
        fitted_report(stalled_report(1), {360, 640}).stall.ends_with(" · first pushed back by APM4230_13"),
        "the reasons stay where they fit");
}

TEST_CASE(
    "each stall line names its own reason and blocker, also the last mover, for the four listed (#1150)") {
    using i4sim::StallReason;
    i4sim::RunReport report;
    report.movers = {{"A", 0, 0, 0}, {"B", 0, 0, 0}, {"C", 0, 0, 0}};
    report.stall_count = 5;
    report.stalls = {
        {.mover = 0, .seconds = 9, .reason = StallReason::pushed_back, .blocker = 2},
        {.mover = 1, .seconds = 8, .reason = StallReason::oscillating},
        {.mover = 2, .seconds = 7, .ongoing = true, .reason = StallReason::opposing_mover, .blocker = 1},
        {.mover = 2, .seconds = 6, .reason = StallReason::stationary_blocker, .blocker = 0},
        {.mover = 1, .seconds = 5, .reason = StallReason::stationary_blocker, .blocker = 0}};
    CHECK(stall_lines(i4sim::end_report_screen(report)) ==
          std::vector<std::string>{"STALLS · 5, LONGEST FIRST", "0:00:00  A · 9 s · pushed back by C",
                                   "0:00:00  B · 8 s · back and forth",
                                   "0:00:00  C · 7 s, still on · first head-on with B",
                                   "0:00:00  C · 6 s · blocked by A"});
}

TEST_CASE(
    "the report of a run names the broken mover in the way, and both movers of a head-on stall (#1150)") {
    i4sim::Simulation simulation(i4sim::load_blueprint(i4sim::test::showcase_blueprint("corridor-passing")));
    simulation.set_workload(false);
    simulation.configure_motion(i4sim::test::with_plain_reciprocal());
    REQUIRE(simulation.move_to(0, {1900, 700}));
    std::vector<std::string> causes;
    SUBCASE("a broken mover on the goal") {
        simulation.toggle_mover(1);
        causes = {"APM4220_west first blocked by APM4220_east"};
    }
    SUBCASE("two movers nose to nose") {
        REQUIRE(simulation.move_to(1, {300, 700}));
        causes = {"APM4220_east first head-on with APM4220_west",
                  "APM4220_west first head-on with APM4220_east"};
    }
    simulation.run();
    for (int tick = 0; tick < 3000; ++tick)
        simulation.tick();
    std::vector<std::string> shown;
    const auto lines = stall_lines(i4sim::end_report_screen(i4sim::run_report(simulation)));
    for (std::size_t i = 1; i < lines.size(); ++i) {
        CAPTURE(lines[i]);
        const std::string separator = " · ";
        const auto mover = lines[i].find("  ") + 2;
        const auto cause = lines[i].rfind(separator) + separator.size();
        CHECK(lines[i].find(", still on" + separator) != std::string::npos);
        shown.push_back(lines[i].substr(mover, lines[i].find(separator) - mover) + " " +
                        lines[i].substr(cause));
    }
    std::ranges::sort(shown);
    CHECK(shown == causes);
}

TEST_CASE(
    "with path planning off the report of a run names the broken mover in the way, and both movers of a "
    "head-on stall in a lane of two cells (#1150)") {
    i4sim::Simulation simulation(i4sim::load_blueprint(i4sim::test::showcase_blueprint("corridor-passing")));
    simulation.set_workload(false);
    simulation.configure_motion(i4sim::test::with_planner_off());
    REQUIRE(simulation.move_to(0, {1900, 700}));
    std::vector<std::string> causes;
    SUBCASE("a broken mover on the goal") {
        simulation.toggle_mover(1);
        causes = {"APM4220_west first blocked by APM4220_east"};
    }
    SUBCASE("two movers nose to nose") {
        simulation = i4sim::test::swapping_in_a_two_cell_lane(i4sim::test::with_planner_off());
        causes = {"east first head-on with west", "west first head-on with east"};
    }
    simulation.run();
    for (int tick = 0; tick < 3000; ++tick)
        simulation.tick();
    std::vector<std::string> shown;
    const auto lines = stall_lines(i4sim::end_report_screen(i4sim::run_report(simulation)));
    for (std::size_t i = 1; i < lines.size(); ++i) {
        CAPTURE(lines[i]);
        const std::string separator = " · ";
        const auto mover = lines[i].find("  ") + 2;
        const auto cause = lines[i].rfind(separator) + separator.size();
        CHECK(lines[i].find(", still on" + separator) != std::string::npos);
        shown.push_back(lines[i].substr(mover, lines[i].find(separator) - mover) + " " +
                        lines[i].substr(cause));
    }
    std::ranges::sort(shown);
    CHECK(shown == causes);
}

TEST_CASE("at every window size the reasons push no section off the end report, and show where they fit "
          "(#1150)") {
    int with_reasons = 0, without_reasons = 0, only_disruptions_at_stake = 0;
    for (const bool disrupted : {false, true})
        for (std::size_t long_stalls = 1; long_stalls <= 4; ++long_stalls) {
            auto report = stalled_report(long_stalls);
            if (disrupted)
                report.disruptions.emplace_back().target = "APM4230_1";
            const auto full = i4sim::end_report_screen(report);
            const auto brief = i4sim::end_report_screen(report, false);
            for (const float width : {320.f, 360.f, 390.f, 480.f, 800.f, 1280.f})
                for (float height = 480; height <= 1000; height += 10) {
                    const Vec2 size{width, height};
                    const auto possible = sections_shown(report_layout(brief, size));
                    const auto reasoned = sections_shown(report_layout(full, size));
                    const auto fitted = fitted_report(report, size);
                    CAPTURE(size.x);
                    CAPTURE(size.y);
                    CAPTURE(long_stalls);
                    CAPTURE(disrupted);
                    CHECK(sections_shown(fitted.layout) == possible);
                    CHECK(stall_lines(fitted.screen) == stall_lines(reasoned == possible ? full : brief));
                    ++(reasoned == possible ? with_reasons : without_reasons);
                    only_disruptions_at_stake += disrupted && possible == 5 && reasoned == 4;
                }
        }
    CHECK(with_reasons > 0);
    CHECK(without_reasons > 0);
    CHECK_MESSAGE(only_disruptions_at_stake > 0, "a size where the reasons would cost the disruptions alone");
}

TEST_CASE("P opens the report so far over a paused run, and P closes it so the run goes on") {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    auto session = running_factory("1680x960+.json");
    kinetra::SyntheticInput input;
    for (int i = 0; i < 3; ++i)
        session->advance(0.1, input.next_frame(), camera);
    CHECK(shows_card(*session, i4sim::report_button_card));
    CHECK_FALSE(shows_card(*session, i4sim::report_screen_card));
    CHECK(session->status().ends_with("RUNNING"));

    session->advance(0.1, input.tap(kinetra::Key::p).next_frame(), camera);
    CHECK(shows_card(*session, i4sim::report_screen_card));
    session->advance(0.1, input.next_frame(), camera);
    CHECK(session->status().ends_with("PAUSED"));
    session->advance(0.1, input.tap(kinetra::Key::p).next_frame(), camera);
    CHECK_MESSAGE(shows_card(*session, i4sim::report_screen_card), "the report holds for its lock first");

    session->advance(0.6, input.next_frame(), camera);
    session->advance(0.1, input.tap(kinetra::Key::p).next_frame(), camera);
    session->advance(0.1, input.next_frame(), camera);
    CHECK_FALSE(shows_card(*session, i4sim::report_screen_card));
    CHECK(session->status().ends_with("RUNNING"));
}

TEST_CASE("the REPORT button opens the report by mouse and by touch, and the world does not take the press") {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    const auto button = i4sim::report_button_rect().center();

    auto clicked = running_factory("1680x960+.json");
    kinetra::SyntheticInput mouse;
    clicked->advance(0.1, mouse.next_frame(), camera);
    clicked->advance(0.1, mouse.move_to(button).click().next_frame(), camera);
    clicked->advance(0.1, mouse.next_frame(), camera);
    CHECK(shows_card(*clicked, i4sim::report_screen_card));

    auto touched = running_factory("1680x960+.json");
    kinetra::SyntheticInput finger;
    touched->advance(0.1, finger.next_frame(), camera);
    touched->advance(0.1, finger.touch_tap(1, button).next_frame(), camera);
    touched->advance(0.1, finger.next_frame(), camera);
    CHECK(shows_card(*touched, i4sim::report_screen_card));
    touched->advance(0.6, finger.next_frame(), camera);
    touched->advance(0.1, finger.touch_tap(2, {640, 760}).next_frame(), camera);
    touched->advance(0.1, finger.next_frame(), camera);
    CHECK_MESSAGE(!shows_card(*touched, i4sim::report_screen_card), "a tap after the lock continues");
}

TEST_CASE(
    "a click and a tap on GIF over the end report each save one GIF, and the report stays open (#498)") {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    guide->gif = std::make_shared<kinetra_lab::GifPress>();
    auto session =
        i4sim::create_session(42, i4sim::default_blueprint_directory(),
                              i4sim::default_blueprint_directory() / "1680x960+.json", true, 200, guide);
    kinetra::SyntheticInput input;
    session->advance(0.1, input.next_frame(), camera);
    session->advance(0.1, input.tap(kinetra::Key::p).next_frame(), camera);
    session->advance(0.6, input.next_frame(), camera);
    session->advance(0.1, input.next_frame(), camera);
    REQUIRE(shows_card(*session, i4sim::report_screen_card));
    const auto gif = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown).center();
    session->advance(0.1, input.move_to(gif).click().next_frame(), camera);
    CHECK(guide->gif->take());
    session->advance(0.1, input.next_frame(), camera);
    CHECK(shows_card(*session, i4sim::report_screen_card));
    session->advance(0.1, input.touch_tap(1, gif).next_frame(), camera);
    CHECK(guide->gif->take());
    session->advance(0.1, input.next_frame(), camera);
    CHECK(shows_card(*session, i4sim::report_screen_card));
    session->advance(0.1, input.touch_down(2, gif).next_frame(), camera);
    session->advance(0.1, input.next_frame(), camera);
    session->advance(0.1, input.touch_up(2).next_frame(), camera);
    CHECK(guide->gif->take());
    session->advance(0.1, input.next_frame(), camera);
    CHECK(shows_card(*session, i4sim::report_screen_card));
    session->advance(0.1, input.touch_tap(3, {640, 760}).next_frame(), camera);
    session->advance(0.1, input.next_frame(), camera);
    CHECK_FALSE(guide->gif->take());
    CHECK_FALSE_MESSAGE(shows_card(*session, i4sim::report_screen_card), "a tap elsewhere still continues");
}

TEST_CASE("a press on `?` above the run report opens explain mode and leaves the report open") {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    const auto help = kinetra_lab::Guide::help_rect();
    const kinetra::Vec2 below{help.center().x, kinetra::SettingsOverlay::toolbar_height + 6};
    REQUIRE(kinetra_lab::Guide::on_help(below, kinetra::Device::touch));
    for (const auto &[touch, at] :
         {std::pair{false, help.center()}, std::pair{true, help.center()}, std::pair{true, below}}) {
        CAPTURE(touch);
        CAPTURE(at.y);
        auto session = running_factory("1680x960+.json");
        kinetra::SyntheticInput input;
        int finger = 0;
        const auto press = [&, by_touch = touch](kinetra::Vec2 point) {
            if (by_touch)
                input.touch_tap(++finger, point);
            else
                input.move_to(point).click();
            session->advance(0.1, input.next_frame(), camera);
            session->advance(0.1, input.next_frame(), camera);
        };
        session->advance(0.1, input.next_frame(), camera);
        press(i4sim::report_button_rect().center());
        REQUIRE(shows_card(*session, i4sim::report_screen_card));
        session->advance(0.6, input.next_frame(), camera);
        press(at);
        CHECK(session->explaining());
        CHECK(shows_card(*session, i4sim::report_screen_card));
        press({640, 760});
        CHECK_MESSAGE(shows_card(*session, i4sim::report_screen_card), "a press that reads a card");
        press(at);
        CHECK_FALSE(session->explaining());
        CHECK(shows_card(*session, i4sim::report_screen_card));
        press({640, 760});
        CHECK_FALSE(shows_card(*session, i4sim::report_screen_card));
    }
}

namespace {
struct OpenReport {
    explicit OpenReport(bool debug = true, const std::shared_ptr<kinetra_lab::GuideMemory> &guide = nullptr)
        : session(running_factory("1680x960+.json", 200, guide)) {
        camera.viewport = {1280, 800};
        frames(1);
        if (!debug)
            kinetra_lab::testing::toggle_debug_mode(*session, input, camera, {640, 760}, true);
        const auto gif = guide ? kinetra_lab::gif_button_for(guide->gif) : kinetra::GifButton::hidden;
        input.move_to(i4sim::report_button_rect(gif).center()).click();
        frames(2);
        REQUIRE(open());
        frames(6);
        REQUIRE(open());
    }
    void frames(int count) {
        for (int frame = 0; frame < count; ++frame) {
            auto now = input.next_frame();
            now.density = density;
            session->advance(0.1, now, camera);
        }
    }
    void tap(kinetra::Vec2 at) {
        input.touch_tap(++finger, at);
        frames(2);
    }
    bool open() const { return shows_card(*session, i4sim::report_screen_card); }

    std::unique_ptr<kinetra_lab::Session> session;
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
    int finger{};
    float density{1};
};
}

TEST_CASE("a finger that just misses a toolbar button leaves the run report open, with a key down and on a "
          "dense screen (#731)") {
    for (const float density : {1.f, 2.f}) {
        const float y =
            kinetra::SettingsOverlay::toolbar_height / 2 + density * kinetra::min_touch_target / 2 - 2;
        for (const float x : {20.f, kinetra_lab::Guide::help_rect().center().x, 112.f})
            for (const bool key : {false, true}) {
                CAPTURE(density);
                CAPTURE(x);
                CAPTURE(key);
                OpenReport report;
                report.density = density;
                const auto aimed =
                    kinetra::SettingsOverlay::toolbar_at({x, y}, kinetra::Device::touch, density);
                REQUIRE(aimed);
                if (key)
                    report.input.press(kinetra::Key::d);
                report.tap({x, y});
                CHECK(report.open());
                CHECK(report.session->explaining() == (aimed == kinetra::ToolbarButton::help));
            }
    }
}

TEST_CASE("a click just below the toolbar and a tap below its touch targets close the run report (#731)") {
    for (const float x : {20.f, kinetra_lab::Guide::help_rect().center().x, 112.f}) {
        CAPTURE(x);
        OpenReport clicked;
        clicked.input.move_to({x, kinetra::SettingsOverlay::toolbar_height + 1}).click();
        clicked.frames(2);
        CHECK_FALSE(clicked.open());
        OpenReport tapped;
        tapped.tap({x, kinetra::SettingsOverlay::toolbar_height / 2 + kinetra::min_touch_target / 2 + 2});
        CHECK_FALSE(tapped.open());
    }
}

TEST_CASE("DEBUG above the run report opens no menu behind it, and its place closes the report while DEBUG "
          "is not drawn (#731)") {
    const kinetra::Vec2 at{112, kinetra::SettingsOverlay::toolbar_height / 2};
    const kinetra::Vec2 beside{640, 760};
    for (const bool touch : {false, true}) {
        CAPTURE(touch);
        const auto press = [touch](OpenReport &report, kinetra::Vec2 point) {
            if (touch) {
                report.tap(point);
            } else {
                report.input.move_to(point).click();
                report.frames(2);
            }
        };
        OpenReport report;
        press(report, at);
        CHECK(report.open());
        press(report, beside);
        CHECK_FALSE(report.open());
        CHECK_FALSE(shows_card(*report.session, "i4sim.menu.panel"));
        press(report, at);
        CHECK_MESSAGE(shows_card(*report.session, "i4sim.menu.panel"), "DEBUG reacts without the report");

        OpenReport hidden(false);
        press(hidden, at);
        CHECK_FALSE(hidden.open());
    }
}

TEST_CASE("beside GIF, DEBUG above the run report keeps its presses at its moved place, and only while it is "
          "drawn (#498, #731)") {
    const auto at = kinetra::SettingsOverlay::debug_cell(kinetra::GifButton::shown).center();
    for (const bool debug : {false, true})
        for (const bool touch : {false, true}) {
            CAPTURE(debug);
            CAPTURE(touch);
            auto guide = std::make_shared<kinetra_lab::GuideMemory>();
            guide->gif = std::make_shared<kinetra_lab::GifPress>();
            OpenReport report(debug, guide);
            if (touch) {
                report.tap(at);
            } else {
                report.input.move_to(at).click();
                report.frames(2);
            }
            CHECK(report.open() == debug);
            CHECK_FALSE(shows_card(*report.session, "i4sim.menu.panel"));
            CHECK_FALSE(guide->gif->take());
        }
}

TEST_CASE("a tap that just misses GIF with a key down and a drag off it leave the run report open "
          "(#498, #731)") {
    const auto gif = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown).center();
    const kinetra::Vec2 beside{640, 760};
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    guide->gif = std::make_shared<kinetra_lab::GifPress>();
    OpenReport report(true, guide);
    report.input.press(kinetra::Key::d);
    report.tap({gif.x, gif.y + kinetra::min_touch_target / 2 - 2});
    CHECK(guide->gif->take());
    CHECK(report.open());
    report.input.release(kinetra::Key::d);
    report.input.touch_down(9, gif);
    report.frames(1);
    report.input.touch_move(9, beside);
    report.frames(1);
    report.input.touch_up(9);
    report.frames(2);
    CHECK_FALSE(guide->gif->take());
    CHECK(report.open());
    report.input.move_to(gif).press_button(kinetra::MouseButton::left);
    report.frames(1);
    report.input.move_to(beside);
    report.frames(1);
    report.input.release_button(kinetra::MouseButton::left);
    report.frames(2);
    CHECK(guide->gif->take());
    CHECK(report.open());
}

TEST_CASE("SHIFT with CTRL opens no debug menu behind the run report (#731)") {
    OpenReport report;
    report.input.tap(kinetra::Key::shift).tap(kinetra::Key::control);
    report.frames(2);
    CHECK(report.open());
    report.input.move_to({640, 760}).click();
    report.frames(2);
    REQUIRE_FALSE(report.open());
    CHECK_FALSE(shows_card(*report.session, "i4sim.menu.panel"));
}

TEST_CASE("no key closes the run report while explain mode is open, and each does after it (#731)") {
    for (const kinetra::Key key :
         {kinetra::Key::p, kinetra::Key::escape, kinetra::Key::space, kinetra::Key::enter}) {
        CAPTURE(static_cast<int>(key));
        OpenReport report;
        const auto request = report.session->request();
        report.tap(kinetra_lab::Guide::help_rect().center());
        REQUIRE(report.session->explaining());
        report.input.tap(key);
        report.frames(2);
        CHECK(report.open());
        CHECK(report.session->request() == request);
        report.tap(kinetra_lab::Guide::help_rect().center());
        REQUIRE_FALSE(report.session->explaining());
        CHECK(report.open());
        report.input.tap(key);
        report.frames(2);
        CHECK_FALSE(report.open());
        CHECK(report.session->request() == request);
    }
}

TEST_CASE("a run that reaches its time cap opens RUN COMPLETE by itself, once") {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    auto session = running_factory("1680x960-.json", 100000);
    kinetra::SyntheticInput input;
    int frames = 0;
    while (!shows_card(*session, i4sim::report_screen_card) && frames++ < 2000)
        session->advance(0.25, input.next_frame(), camera);
    REQUIRE(shows_card(*session, i4sim::report_screen_card));
    CHECK(session->status().ends_with("PAUSED"));

    session->advance(0.6, input.next_frame(), camera);
    session->advance(0.1, input.tap(kinetra::Key::enter).next_frame(), camera);
    session->advance(0.1, input.next_frame(), camera);
    CHECK_FALSE(shows_card(*session, i4sim::report_screen_card));
    session->advance(0.1, input.next_frame(), camera);
    CHECK_MESSAGE(!shows_card(*session, i4sim::report_screen_card),
                  "a closed report stays closed at the cap");

    session->advance(0.1, input.tap(kinetra::Key::p).next_frame(), camera);
    CHECK_MESSAGE(shows_card(*session, i4sim::report_screen_card), "P reopens it after the cap");
}

namespace {

std::optional<kinetra::ui::Rect> card_rect(const kinetra_lab::Session &session, std::string_view card) {
    for (const auto &entry : session.explained().entries())
        if (entry.card == card)
            return entry.rect;
    return std::nullopt;
}

std::unique_ptr<kinetra_lab::Session> corridor_session() {
    return i4sim::create_session(42, i4sim::default_blueprint_directory(),
                                 i4sim::test::showcase_blueprint("corridor-passing"));
}

bool inside(kinetra::ui::Rect rect, Vec2 viewport) {
    return rect.left() >= 0 && rect.top() >= 0 && rect.right() <= viewport.x && rect.bottom() <= viewport.y;
}

}

TEST_CASE("the session's report shows the reasons of its stalls, and leaves them out once the window shrinks "
          "(#1150)") {
    const auto file = std::filesystem::temp_directory_path() / "kinetra-i4sim-report-stalls.json";
    {
        std::ifstream in(i4sim::test::showcase_blueprint("corridor-passing"));
        std::string json{std::istreambuf_iterator<char>(in), {}};
        const auto replace_all = [&](std::string_view from, std::string_view to) {
            REQUIRE(json.find(from) != std::string::npos);
            for (auto at = json.find(from); at != std::string::npos; at = json.find(from, at + to.size()))
                json.replace(at, from.size(), to);
        };
        replace_all("\"corridorTraffic\": true", "\"corridorTraffic\": false");
        replace_all("\"west\"", "\"westbound_10\"");
        replace_all("\"east\"", "\"eastbound_10\"");
        std::ofstream(file) << json;
    }
    i4sim::Simulation simulation(i4sim::load_blueprint(file), 42);
    const auto scenario = i4sim::load_scenario(file);
    REQUIRE(scenario);
    i4sim::apply_scenario(*scenario, simulation);
    simulation.run();
    for (int tick = 0; tick < 3000; ++tick)
        simulation.tick();
    const auto report = i4sim::run_report(simulation);
    REQUIRE(report.stalls.size() == 2);

    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    auto session = i4sim::create_session(42, i4sim::default_blueprint_directory(), file, true, 200);
    session->run_every_due_tick();
    Runtime runtime("i4sim stalls in the report", 640, 480);
    session->render(runtime);
    SyntheticInput input;
    for (int frame = 0; frame < 60; ++frame)
        session->advance(0.25, input.next_frame(), camera);
    session->advance(0, input.tap(Key::p).next_frame(), camera);
    const auto full = i4sim::end_report_screen(report);
    const auto brief = i4sim::end_report_screen(report, false);
    int with_reasons = 0, without_reasons = 0;
    for (float height = 1000; height >= 480; height -= 5) {
        CAPTURE(height);
        camera.viewport = {360, height};
        session->advance(0, input.next_frame(), camera);
        const auto card = card_rect(*session, i4sim::report_screen_card);
        REQUIRE(card);
        const auto reasoned = report_layout(full, camera.viewport);
        const auto plain = report_layout(brief, camera.viewport);
        const bool fits = sections_shown(reasoned) == sections_shown(plain);
        CHECK(*card == (fits ? reasoned : plain).card);
        if (reasoned.card.size != plain.card.size)
            ++(fits ? with_reasons : without_reasons);
    }
    CHECK(with_reasons > 0);
    CHECK(without_reasons > 0);
}

TEST_CASE("with path planning off the session's report shows the reasons of its stalls in a lane of two "
          "cells, and leaves them out once the window shrinks (#1150)") {
    const auto file =
        kinetra_lab::testing::unique_temporary_path("kinetra-i4sim-report-stalls-lane", ".json");
    std::ofstream(file) << R"({
  "name": "A lane of two cells",
  "timeCap": 18000,
  "dimension": {"x": 400, "y": 200},
  "cellsize": {"x": 200, "y": 200},
  "moverMaxExtent": 155,
  "producerMaxQueue": 2,
  "movers": [
    {"id": "westbound_10", "model": "APM4220", "position": {"x": 43.5, "y": 43.5}},
    {"id": "eastbound_10", "model": "APM4220", "position": {"x": 243.5, "y": 43.5}}
  ],
  "producers": [],
  "forbiddenZones": [],
  "scenario": {
    "description": "Two movers swap their places in a lane that has no room to pass.",
    "motion": {"profile": "reciprocal", "pathPlanning": false},
    "workload": false,
    "repeat": "shuttle",
    "goals": [
      {"mover": "westbound_10", "position": {"x": 300, "y": 100}},
      {"mover": "eastbound_10", "position": {"x": 100, "y": 100}}
    ]
  }
})";
    i4sim::Simulation simulation(i4sim::load_blueprint(file), 42);
    const auto scenario = i4sim::load_scenario(file);
    REQUIRE(scenario);
    i4sim::apply_scenario(*scenario, simulation);
    simulation.run();
    for (int tick = 0; tick < 3000; ++tick)
        simulation.tick();
    const auto report = i4sim::run_report(simulation);
    REQUIRE(report.stalls.size() == 2);

    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    auto session = i4sim::create_session(42, i4sim::default_blueprint_directory(), file, true, 200);
    session->run_every_due_tick();
    Runtime runtime("i4sim stalls in the report", 640, 480);
    session->render(runtime);
    SyntheticInput input;
    for (int frame = 0; frame < 60; ++frame)
        session->advance(0.25, input.next_frame(), camera);
    session->advance(0, input.tap(Key::p).next_frame(), camera);
    const auto full = i4sim::end_report_screen(report);
    const auto brief = i4sim::end_report_screen(report, false);
    int with_reasons = 0, without_reasons = 0;
    for (float height = 1000; height >= 480; height -= 5) {
        CAPTURE(height);
        camera.viewport = {360, height};
        session->advance(0, input.next_frame(), camera);
        const auto card = card_rect(*session, i4sim::report_screen_card);
        REQUIRE(card);
        const auto reasoned = report_layout(full, camera.viewport);
        const auto plain = report_layout(brief, camera.viewport);
        const bool fits = sections_shown(reasoned) == sections_shown(plain);
        CHECK(*card == (fits ? reasoned : plain).card);
        if (reasoned.card.size != plain.card.size)
            ++(fits ? with_reasons : without_reasons);
    }
    CHECK(with_reasons > 0);
    CHECK(without_reasons > 0);
    std::filesystem::remove(file);
}

TEST_CASE("a selected mover gets a chip that breaks it by a click, and the click stays off the world") {
    Camera2D camera;
    camera.viewport = {1280, 800};
    auto session = corridor_session();
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    CHECK_FALSE(card_rect(*session, i4sim::disruption_chip_card));
    session->advance(0, click_at(input, camera.world_to_screen({300, -700})), camera);
    session->advance(0, input.next_frame(), camera);
    const auto chip = card_rect(*session, i4sim::disruption_chip_card);
    REQUIRE(chip);
    CHECK(inside(*chip, camera.viewport));
    CHECK_FALSE(card_rect(*session, i4sim::recovery_panel_card));

    session->advance(0, click_at(input, chip->center()), camera);
    session->advance(0, input.next_frame(), camera);
    CHECK(card_rect(*session, i4sim::recovery_panel_card));
    CHECK_MESSAGE(card_rect(*session, i4sim::disruption_chip_card),
                  "the mover stays selected under the chip");
}

TEST_CASE("B breaks the selected mover, and does nothing without a selection") {
    Camera2D camera;
    camera.viewport = {1280, 800};
    auto session = corridor_session();
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    session->advance(0, input.tap(Key::b).next_frame(), camera);
    session->advance(0, input.next_frame(), camera);
    CHECK_FALSE(card_rect(*session, i4sim::recovery_panel_card));
    session->advance(0, click_at(input, camera.world_to_screen({300, -700})), camera);
    session->advance(0, input.tap(Key::b).next_frame(), camera);
    session->advance(0, input.next_frame(), camera);
    CHECK(card_rect(*session, i4sim::recovery_panel_card));
}

TEST_CASE(
    "on a phone a tap selects a mover, the chip is a finger high and inside the screen, and a tap breaks") {
    Camera2D camera;
    camera.viewport = {390, 844};
    auto session = corridor_session();
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    session->advance(0, input.touch_tap(1, camera.world_to_screen({300, -700})).next_frame(), camera);
    session->advance(0, input.next_frame(), camera);
    const auto chip = card_rect(*session, i4sim::disruption_chip_card);
    REQUIRE(chip);
    CHECK(chip->size.y >= kinetra::min_touch_target);
    CHECK(inside(*chip, camera.viewport));
    session->advance(0, input.touch_tap(2, chip->center()).next_frame(), camera);
    session->advance(0, input.next_frame(), camera);
    const auto panel = card_rect(*session, i4sim::recovery_panel_card);
    REQUIRE(panel);
    CHECK(inside(*panel, camera.viewport));
    const auto after = card_rect(*session, i4sim::disruption_chip_card);
    REQUIRE(after);
    CHECK_FALSE((after->left() < panel->right() && panel->left() < after->right() &&
                 after->top() < panel->bottom() && panel->top() < after->bottom()));
}

TEST_CASE("under an open chooser a tap on the chip breaks nothing") {
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 800}}) {
        INFO(viewport.x);
        Camera2D camera;
        camera.viewport = viewport;
        auto session = corridor_session();
        SyntheticInput input;
        session->advance(0, input.next_frame(), camera);
        session->advance(0, input.touch_tap(1, camera.world_to_screen({300, -700})).next_frame(), camera);
        session->advance(0, input.next_frame(), camera);
        const auto chip = card_rect(*session, i4sim::disruption_chip_card);
        REQUIRE(chip);
        session->advance(0, input.touch_tap(2, i4sim::compare_button_rect().center()).next_frame(), camera);
        REQUIRE(session->status().ends_with(" | CHOOSING"));
        const bool covered = i4sim::chooser_layout(viewport).panel.contains(chip->center());
        session->advance(0, input.touch_tap(3, chip->center()).next_frame(), camera);
        session->advance(0, input.next_frame(), camera);
        CHECK_FALSE(card_rect(*session, i4sim::recovery_panel_card));
        CHECK(session->status().ends_with(" | CHOOSING") == covered);
    }
}

TEST_CASE("leaving to the blueprint screen ends a comparison, and the next blueprint opens as a single run") {
    Camera2D camera;
    camera.viewport = {1280, 800};
    auto session = corridor_session();
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    session->advance(0, input.tap(Key::c).next_frame(), camera);
    session->advance(0, input.tap(Key::enter).next_frame(), camera);
    REQUIRE(session->status().find(" | COMPARE ") != std::string::npos);
    CHECK_FALSE(card_rect(*session, i4sim::report_button_card));
    click_in_settings(*session, input, camera, settings_action(camera.viewport, SettingsOverlay::leave_x));
    session->advance(0, input.next_frame(), camera);
    REQUIRE(session->status() == "Loadscreen");
    session->advance(0, open_card(*session, input, camera, 0), camera);
    session->advance(0, input.tap(Key::enter).next_frame(), camera);
    session->advance(0, input.next_frame(), camera);
    session->advance(0, input.next_frame(), camera);
    REQUIRE_FALSE(session->status().starts_with("Loadscreen"));
    CHECK(session->status().find(" | COMPARE ") == std::string::npos);
    CHECK(card_rect(*session, i4sim::report_button_card));
}

TEST_CASE("the chip shows its key off a touch screen only, and names what it will do") {
    using i4sim::Disruption;
    using i4sim::DisruptionKind;
    CHECK(i4sim::disruption_chip_label({DisruptionKind::mover_failure, 0, true}, kinetra::Device::mouse) ==
          "B  BREAK");
    CHECK(i4sim::disruption_chip_label({DisruptionKind::mover_failure, 0, false},
                                       kinetra::Device::keyboard) == "B  REPAIR");
    CHECK(i4sim::disruption_chip_label({DisruptionKind::producer_stop, 0, true}, kinetra::Device::touch) ==
          "STOP");
    CHECK(i4sim::disruption_chip_label({DisruptionKind::producer_stop, 0, false}, kinetra::Device::touch) ==
          "START");
}

namespace {
i4sim::Simulation corridor_simulation() {
    return i4sim::Simulation(i4sim::load_blueprint(i4sim::test::showcase_blueprint("corridor-passing")), 42);
}

std::vector<int> quiet_aisles(const i4sim::Simulation &s) {
    const auto &floor = s.floor_plan();
    const float clearance = 2 * std::max(s.blueprint().cell_size.x, s.blueprint().cell_size.y);
    const auto near = [&](Vec2 a, Vec2 b) {
        return std::abs(a.x - b.x) < clearance && std::abs(a.y - b.y) < clearance;
    };
    std::vector<int> found;
    for (int cell = 0; cell < floor.grid().width() * floor.grid().height(); ++cell) {
        if (!floor.aisle_origin(cell))
            continue;
        const Vec2 at = floor.grid().center(cell);
        bool quiet = true;
        for (const auto &mover : s.fleet().movers)
            quiet = quiet && !near(at, mover.body.position);
        for (const auto &producer : s.production().producers())
            quiet = quiet && !near(at, producer.definition.position) &&
                    !near(at, producer.definition.processing_position);
        for (const int other : found)
            for (const int taken : floor.aisle_cells(other))
                quiet = quiet && !near(at, floor.grid().center(taken));
        if (quiet)
            found.push_back(cell);
    }
    return found;
}

Vec2 cell_on_screen(const i4sim::Simulation &s, const Camera2D &camera, int cell) {
    return camera.world_to_screen(kinetra::flip_y(s.floor_plan().grid().center(cell)));
}

std::size_t chip_count(const kinetra_lab::Session &session) {
    return std::size_t(std::ranges::count_if(session.explained().entries(), [](const auto &entry) {
        return entry.card == i4sim::disruption_chip_card;
    }));
}

void tap(kinetra_lab::Session &session, SyntheticInput &input, Camera2D &camera, Vec2 at,
         std::int64_t finger) {
    session.advance(0, input.touch_tap(finger, at).next_frame(), camera);
    session.advance(0, input.next_frame(), camera);
}
}

TEST_CASE("the chip names an aisle and a rush order, with B and U off a touch screen only") {
    using i4sim::DisruptionKind;
    CHECK(i4sim::disruption_chip_label({DisruptionKind::aisle_block, 7, true}, kinetra::Device::mouse) ==
          "B  BLOCK AISLE");
    CHECK(i4sim::disruption_chip_label({DisruptionKind::aisle_block, 7, false}, kinetra::Device::keyboard) ==
          "B  OPEN AISLE");
    CHECK(i4sim::disruption_chip_label({DisruptionKind::rush_order, 3, true}, kinetra::Device::mouse) ==
          "U  RUSH");
    CHECK(i4sim::disruption_chip_label({DisruptionKind::aisle_block, 7, true}, kinetra::Device::touch) ==
          "BLOCK AISLE");
    CHECK(i4sim::disruption_chip_label({DisruptionKind::rush_order, 3, true}, kinetra::Device::touch) ==
          "RUSH");
}

TEST_CASE("two chips stack at one width without overlapping, a finger high each") {
    const auto s = corridor_simulation();
    Camera2D camera;
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 800}}) {
        INFO(viewport.x);
        camera.viewport = viewport;
        camera.position = kinetra::flip_y(s.blueprint().dimension / 2);
        camera.pixels_per_unit =
            std::min(viewport.x / s.blueprint().dimension.x, viewport.y / s.blueprint().dimension.y);
        const std::array next{i4sim::Disruption{i4sim::DisruptionKind::mover_failure, 0, true},
                              i4sim::Disruption{i4sim::DisruptionKind::rush_order, 0, true}};
        const auto chips =
            i4sim::place_disruption_chips(s, next, camera, kinetra::Device::touch, 1, 120, std::nullopt);
        REQUIRE(chips.size() == 2);
        CHECK(chips[0].rect.size == chips[1].rect.size);
        CHECK(chips[0].rect.size.y >= kinetra::min_touch_target);
        CHECK(chips[1].rect.top() >= chips[0].rect.bottom());
        CHECK(inside(chips[0].rect, viewport));
        CHECK(inside(chips[1].rect, viewport));
        CHECK(chips[1].label == "RUSH");
    }
}

TEST_CASE("a tap on free floor picks an aisle, its chip closes it, and the next floor tap only clears") {
    const auto s = corridor_simulation();
    const auto aisles = quiet_aisles(s);
    REQUIRE(aisles.size() >= 2);
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 800}}) {
        INFO(viewport.x);
        Camera2D camera;
        camera.viewport = viewport;
        auto session = corridor_session();
        SyntheticInput input;
        session->advance(0, input.next_frame(), camera);
        REQUIRE(chip_count(*session) == 0);
        tap(*session, input, camera, cell_on_screen(s, camera, aisles[0]), 1);
        REQUIRE(chip_count(*session) == 1);
        const auto chip = card_rect(*session, i4sim::disruption_chip_card);
        REQUIRE(chip);
        CHECK(chip->size.y >= kinetra::min_touch_target);
        CHECK(inside(*chip, viewport));
        tap(*session, input, camera, chip->center(), 2);
        CHECK(card_rect(*session, i4sim::recovery_panel_card));
        CHECK(card_rect(*session, "i4sim.object.closed_aisle"));
        REQUIRE_MESSAGE(chip_count(*session) == 1, "the aisle stays selected, its chip now opens it");

        tap(*session, input, camera, cell_on_screen(s, camera, aisles[1]), 3);
        CHECK_MESSAGE(chip_count(*session) == 0, "the first tap on the floor clears the selection");
        tap(*session, input, camera, cell_on_screen(s, camera, aisles[1]), 4);
        CHECK_MESSAGE(chip_count(*session) == 1, "the next one picks the aisle under it");
        CHECK(card_rect(*session, "i4sim.object.closed_aisle"));
    }
}

TEST_CASE("with a mover selected a floor tap picks no aisle, and a shift-click still sends the mover") {
    const auto s = corridor_simulation();
    const auto aisles = quiet_aisles(s);
    REQUIRE_FALSE(aisles.empty());
    Camera2D camera;
    camera.viewport = {1280, 800};
    auto session = corridor_session();
    session->run_every_due_tick();
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    session->advance(0, click_at(input, camera.world_to_screen({300, -700})), camera);
    session->advance(0, input.next_frame(), camera);
    const auto mover_chip = card_rect(*session, i4sim::disruption_chip_card);
    REQUIRE(mover_chip);
    session->advance(0, click_at(input, cell_on_screen(s, camera, aisles[0])), camera);
    session->advance(0, input.next_frame(), camera);
    CHECK_MESSAGE(card_rect(*session, i4sim::disruption_chip_card) == mover_chip,
                  "the mover keeps its chip; the tap picked no aisle");
    const Vec2 aisle = kinetra::flip_y(s.floor_plan().grid().center(aisles[0]));
    const auto mover_on_aisle = [&] {
        const auto &explained = session->explained();
        return std::ranges::any_of(explained.entries(), [&](const auto &entry) {
            if (!std::string_view(entry.card).starts_with("i4sim.object.mover"))
                return false;
            const auto corners = explained.core(entry);
            return kinetra::Aabb{corners[0], corners[2]}.overlaps({aisle, aisle});
        });
    };
    REQUIRE_FALSE(mover_on_aisle());
    session->advance(0, shift_click_at(input, cell_on_screen(s, camera, aisles[0])), camera);
    session->advance(0, input.next_frame(), camera);
    CHECK_MESSAGE(chip_count(*session) == 1, "the mover is still the one selected, with its one chip");
    int frames = 0;
    while (!mover_on_aisle() && frames++ < 200)
        session->advance(0.05, input.next_frame(), camera);
    CHECK_MESSAGE(mover_on_aisle(), "the order takes the mover off its corridor, onto the aisle");
}

namespace {
std::vector<bool> movers_on(const kinetra_lab::Session &session, Vec2 world) {
    std::vector<bool> on;
    const auto &explained = session.explained();
    for (const auto &entry : explained.entries()) {
        if (!std::string_view(entry.card).starts_with("i4sim.object.mover"))
            continue;
        const auto corners = explained.core(entry);
        on.push_back(kinetra::Aabb{corners[0], corners[2]}.overlaps({world, world}));
    }
    return on;
}

std::vector<bool> aisles_closed_on(const kinetra_lab::Session &session, Vec2 world) {
    std::vector<bool> on;
    const auto &explained = session.explained();
    for (const auto &entry : explained.entries()) {
        if (entry.card != "i4sim.object.closed_aisle")
            continue;
        const auto corners = explained.core(entry);
        on.push_back(kinetra::Aabb{corners[0], corners[2]}.overlaps({world, world}));
    }
    return on;
}
}

TEST_CASE("while comparing a tap on side A picks an aisle, its chip lies on A and closes it, and "
          "the comparison goes on") {
    const auto s = corridor_simulation();
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 800}}) {
        INFO(viewport.x);
        Camera2D camera;
        camera.viewport = viewport;
        auto session = corridor_session();
        SyntheticInput input;
        session->advance(0, input.next_frame(), camera);
        tap(*session, input, camera, i4sim::compare_button_rect().center(), 1);
        session->advance(0, input.tap(Key::enter).next_frame(), camera);
        session->advance(0, input.next_frame(), camera);
        REQUIRE(session->status().find(" | COMPARE ") != std::string::npos);
        const auto side = kinetra_lab::side_by_side(i4sim::compare_area(viewport));
        Camera2D half;
        half.viewport = side.a.size;
        SyntheticInput none;
        corridor_session()->advance(0, none.next_frame(), half);
        std::optional<Vec2> on_a;
        Vec2 tapped;
        for (const int cell : quiet_aisles(s)) {
            const Vec2 at = cell_on_screen(s, half, cell) + side.a.corner;
            if (kinetra::ui::inset(side.a, 40).contains(at)) {
                on_a = at;
                tapped = kinetra::flip_y(s.floor_plan().grid().center(cell));
                break;
            }
        }
        REQUIRE(on_a);
        tap(*session, input, camera, *on_a, 2);
        const auto chip = card_rect(*session, i4sim::disruption_chip_card);
        REQUIRE(chip);
        CHECK(chip->size.y >= kinetra::min_touch_target);
        CHECK(side.a.contains(chip->corner));
        CHECK(side.a.contains(chip->corner + chip->size - Vec2{1, 1}));
        tap(*session, input, camera, chip->center(), 3);
        for (int frame = 0; frame < 4; ++frame)
            session->advance(1.0 / 60, input.next_frame(), camera);
        CHECK(session->status().find(" | COMPARE ") != std::string::npos);
        tap(*session, input, camera, i4sim::compare_button_rect().center(), 4);
        REQUIRE(session->status().find(" | COMPARE ") == std::string::npos);
        CHECK_MESSAGE(aisles_closed_on(*session, tapped) == std::vector<bool>{true},
                      "the single view after the comparison shows the tapped aisle closed, and no other");
    }
}

TEST_CASE("a plain click on the floor sends no mover, and a shift-click sends the selected one alone") {
    const auto file = std::filesystem::temp_directory_path() / "kinetra-i4sim-shift-click.json";
    {
        std::ifstream in(i4sim::test::showcase_blueprint("corridor-passing"));
        std::string json{std::istreambuf_iterator<char>(in), {}};
        const std::string_view off = "\"pathPlanning\": false";
        REQUIRE(json.find(off) != std::string::npos);
        std::ofstream(file) << json.replace(json.find(off), off.size(), "\"pathPlanning\": true");
    }
    const auto s = corridor_simulation();
    const auto aisles = quiet_aisles(s);
    REQUIRE_FALSE(aisles.empty());
    const std::size_t count = s.fleet().movers.size();
    REQUIRE(count > 1);
    const Vec2 aisle = kinetra::flip_y(s.floor_plan().grid().center(aisles[0]));
    const std::vector<bool> none(count, false);
    for (std::size_t selected = 0; selected < count; ++selected) {
        CAPTURE(selected);
        Camera2D camera;
        camera.viewport = {1280, 800};
        auto session = i4sim::create_session(42, i4sim::default_blueprint_directory(), file);
        session->run_every_due_tick();
        SyntheticInput input;
        session->advance(0, input.next_frame(), camera);
        const Vec2 mover = kinetra::flip_y(s.fleet().movers[selected].body.position);
        session->advance(0, click_at(input, camera.world_to_screen(mover)), camera);
        session->advance(0, input.next_frame(), camera);
        REQUIRE(chip_count(*session) == 1);

        session->advance(0, click_at(input, cell_on_screen(s, camera, aisles[0])), camera);
        bool sent = false;
        for (int frame = 0; frame < 200; ++frame) {
            session->advance(0.05, input.next_frame(), camera);
            sent = sent || movers_on(*session, aisle) != none;
        }
        CHECK_FALSE(sent);

        session->advance(0, shift_click_at(input, cell_on_screen(s, camera, aisles[0])), camera);
        for (int frame = 0; frame < 400 && movers_on(*session, aisle) == none; ++frame)
            session->advance(0.05, input.next_frame(), camera);
        std::vector<bool> only_selected = none;
        only_selected[selected] = true;
        CHECK(movers_on(*session, aisle) == only_selected);
    }
}

TEST_CASE("while comparing, the chip closes the tapped aisle alone, and a second tap on it opens the aisle") {
    const auto s = corridor_simulation();
    const Vec2 viewport{1280, 800};
    const auto side = kinetra_lab::side_by_side(i4sim::compare_area(viewport));
    Camera2D half;
    half.viewport = side.a.size;
    SyntheticInput none;
    corridor_session()->advance(0, none.next_frame(), half);
    std::vector<int> cells;
    for (const int cell : quiet_aisles(s))
        if (kinetra::ui::inset(side.a, 10).contains(cell_on_screen(s, half, cell) + side.a.corner))
            cells.push_back(cell);
    REQUIRE(cells.size() >= 2);
    for (const int cell : {cells.front(), cells.back()})
        for (const bool reopened : {false, true}) {
            CAPTURE(cell);
            CAPTURE(reopened);
            Camera2D camera;
            camera.viewport = viewport;
            auto session = corridor_session();
            SyntheticInput input;
            session->advance(0, input.next_frame(), camera);
            tap(*session, input, camera, i4sim::compare_button_rect().center(), 1);
            session->advance(0, input.tap(Key::enter).next_frame(), camera);
            session->advance(0, input.next_frame(), camera);
            REQUIRE(session->status().find(" | COMPARE ") != std::string::npos);
            tap(*session, input, camera, cell_on_screen(s, half, cell) + side.a.corner, 2);
            for (int press = 0; press < (reopened ? 2 : 1); ++press) {
                const auto chip = card_rect(*session, i4sim::disruption_chip_card);
                REQUIRE(chip);
                tap(*session, input, camera, chip->center(), 3 + press);
            }
            tap(*session, input, camera, i4sim::compare_button_rect().center(), 5);
            REQUIRE(session->status().find(" | COMPARE ") == std::string::npos);
            const Vec2 tapped = kinetra::flip_y(s.floor_plan().grid().center(cell));
            CHECK(aisles_closed_on(*session, tapped) ==
                  (reopened ? std::vector<bool>{} : std::vector<bool>{true}));
        }
}

TEST_CASE("breaking a mover in a session draws its ring, and one broken while comparing draws none after") {
    Runtime runtime("i4sim session ring", 1280, 800);
    runtime.reader().read_back(true);
    auto &camera = runtime.camera;
    const auto simulation = corridor_simulation();
    const auto &body = simulation.fleet().movers.at(0).body;
    const Vec2 world = kinetra::flip_y(body.position);
    const auto ring_pixels = [&](kinetra_lab::Session &session) {
        session.render(runtime);
        const auto &frame = runtime.reader().frame();
        const Vec2 center = camera.world_to_screen(world);
        const float radius = length(body.half_extents) * camera.pixels_per_unit;
        const Vec2 half = body.half_extents * camera.pixels_per_unit + Vec2{3, 3};
        int count = 0;
        for (int y = int(center.y - radius) - 6; y < int(center.y + radius) + 6; ++y)
            for (int x = int(center.x - radius) - 6; x < int(center.x + radius) + 6; ++x) {
                const Vec2 offset = Vec2{float(x) + 0.5f, float(y) + 0.5f} - center;
                const bool on_body = std::abs(offset.x) < half.x && std::abs(offset.y) < half.y;
                count += !on_body && shows_color(frame.pixel(x, y), i4sim::feedback_color::blocked);
            }
        return count;
    };
    auto session = corridor_session();
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    CHECK(ring_pixels(*session) == 0);
    session->advance(0, click_at(input, camera.world_to_screen(world)), camera);
    session->advance(0, input.tap(Key::b).next_frame(), camera);
    CHECK(ring_pixels(*session) > 40);
    session->advance(1, input.next_frame(), camera);
    session->advance(0, input.next_frame(), camera);
    CHECK(ring_pixels(*session) == 0);

    session = corridor_session();
    session->advance(0, input.next_frame(), camera);
    session->render(runtime);
    session->advance(0, input.tap(Key::c).next_frame(), camera);
    session->advance(0, input.tap(Key::enter).next_frame(), camera);
    session->advance(0, input.next_frame(), camera);
    REQUIRE(session->status().find(" | COMPARE ") != std::string::npos);
    session->render(runtime);
    const auto side = kinetra_lab::side_by_side(i4sim::compare_area(camera.viewport)).a;
    Camera2D half = camera;
    half.viewport = side.size;
    i4sim::ViewControl view;
    view.fit_later();
    view.update_camera(half, simulation.blueprint().dimension);
    session->advance(0, click_at(input, half.world_to_screen(world) + side.corner), camera);
    session->advance(0, input.next_frame(), camera);
    REQUIRE(card_rect(*session, i4sim::disruption_chip_card));
    session->advance(0, input.tap(Key::b).next_frame(), camera);
    session->advance(0, input.tap(Key::c).next_frame(), camera);
    session->advance(0, input.next_frame(), camera);
    REQUIRE(session->status().find(" | COMPARE ") == std::string::npos);
    CHECK(ring_pixels(*session) == 0);
}

TEST_CASE("a ring that still pulses when its blueprint closes is not drawn over the next blueprint") {
    Runtime runtime("i4sim closed ring", 1280, 800);
    runtime.reader().read_back(true);
    auto &camera = runtime.camera;
    const auto simulation = corridor_simulation();
    const Vec2 mover = kinetra::flip_y(simulation.fleet().movers.at(0).body.position);
    const auto blocked_pixels = [&](kinetra_lab::Session &session) {
        session.render(runtime);
        const auto &frame = runtime.reader().frame();
        int count = 0;
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x)
                count += shows_color(frame.pixel(x, y), i4sim::feedback_color::blocked);
        return count;
    };
    auto session = corridor_session();
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    const int without = blocked_pixels(*session);
    session->advance(0, click_at(input, camera.world_to_screen(mover)), camera);
    session->advance(0, input.tap(Key::b).next_frame(), camera);
    REQUIRE(blocked_pixels(*session) > without + 40);
    click_in_settings(*session, input, camera, settings_action(camera.viewport, SettingsOverlay::leave_x));
    session->advance(0, input.next_frame(), camera);
    REQUIRE(session->status() == "Loadscreen");
    session->render(runtime);
    session->advance(0, open_card(*session, input, camera, 0), camera);
    session->advance(0, input.tap(Key::enter).next_frame(), camera);
    std::vector<int> shown;
    for (int frame = 0; frame < 4; ++frame) {
        if (!session->status().starts_with("Loadscreen"))
            shown.push_back(blocked_pixels(*session));
        session->advance(0, input.next_frame(), camera);
    }
    REQUIRE(shown.size() >= 2);
    for (const int count : shown)
        CHECK(count == shown.back());
}

namespace {
void open_by_touch(kinetra_lab::Session &session, SyntheticInput &input, Camera2D &camera,
                   std::size_t scene) {
    constexpr std::size_t page = kinetra::MenuLayout::page_size;
    const std::size_t card = before_the_floors + scene;
    const kinetra::MenuLayout shelf(camera.viewport, 2 * page);
    session.advance(0, input.next_frame(), camera);
    for (std::size_t turned = 0; turned < card / page; ++turned)
        tap(session, input, camera, shelf.next_page.center(), 1);
    tap(session, input, camera, shelf.card(card % page).center(), 1);
    const auto run = card_rect(session, "i4sim.floor.run");
    REQUIRE(run);
    tap(session, input, camera, run->center(), 1);
}

void showcases_start_without_run(bool touch) {
    std::size_t showcases = 0;
    for (std::size_t scene = 0; scene <= showcase_scenes(); ++scene) {
        CAPTURE(scene);
        const bool showcase = scene < showcase_scenes();
        showcases += showcase ? 1 : 0;
        Camera2D camera;
        camera.viewport = {480, 360};
        auto session = i4sim::create_session();
        SyntheticInput input;
        if (touch) {
            open_by_touch(*session, input, camera, scene);
        } else {
            session->advance(0, open_card(*session, input, camera, scene), camera);
            session->advance(0, input.tap(Key::enter).next_frame(), camera);
        }
        const auto check = [&] {
            if (touch)
                tap(*session, input, camera, {240, 80}, 1);
            session->advance(0, input.next_frame(), camera);
            CHECK(card_rect(*session, "i4sim.hud.run").has_value() == !showcase);
            CHECK(card_rect(*session, "i4sim.hud.description").has_value() == showcase);
        };
        check();
        session->advance(0, input.tap(Key::r).next_frame(), camera);
        check();
        session->advance(0, input.tap(Key::space).next_frame(), camera);
        session->advance(0, input.tap(Key::r).next_frame(), camera);
        check();
    }
    CHECK(showcases > 0);
}
}

TEST_CASE(
    "a showcase never shows RUN beside its description with a mouse: it starts by itself, also after R") {
    showcases_start_without_run(false);
}

TEST_CASE("a showcase never shows RUN beside its description with touch: it starts by itself, also after R") {
    showcases_start_without_run(true);
}

TEST_CASE(
    "while a comparison waits for start, a tap where side A's own start button would be does not start it") {
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 800}}) {
        INFO(viewport.x);
        Camera2D camera;
        camera.viewport = viewport;
        auto session = i4sim::create_session();
        SyntheticInput input;
        session->advance(0, input.next_frame(), camera);
        session->advance(0, open_card(*session, input, camera, showcase_scenes()), camera);
        session->advance(0, input.tap(Key::enter).next_frame(), camera);
        session->advance(0, input.next_frame(), camera);
        REQUIRE(card_rect(*session, "i4sim.hud.run"));
        tap(*session, input, camera, i4sim::compare_button_rect().center(), 1);
        session->advance(0, input.tap(Key::enter).next_frame(), camera);
        session->advance(0, input.next_frame(), camera);
        REQUIRE(session->status().find(" | COMPARE ") != std::string::npos);
        REQUIRE(card_rect(*session, "i4sim.hud.run"));
        const auto side = kinetra_lab::side_by_side(i4sim::compare_area(viewport));
        const Vec2 at = side.a.corner + i4sim::start_button(side.a.size).center();
        REQUIRE_FALSE(i4sim::start_button(viewport).overlaps({at, at}));
        tap(*session, input, camera, at, 2);
        for (int frame = 0; frame < 4; ++frame)
            session->advance(1.0 / 60, input.next_frame(), camera);
        CHECK(card_rect(*session, "i4sim.hud.run"));
    }
}

TEST_CASE("the recovery panel says what failed, how the throughput compares and whether it is back") {
    i4sim::Simulation s(i4sim::load_blueprint(i4sim::test::fixture_blueprint("disruption-environment")), 1);
    CHECK(i4sim::recovery_lines(s).empty());
    i4sim::apply_scenario(*i4sim::load_scenario(i4sim::test::fixture_blueprint("disruption-environment")), s);
    s.run();
    while (s.time() < 25)
        s.tick();
    auto lines = i4sim::recovery_lines(s);
    REQUIRE(lines.size() >= 3);
    CHECK(lines[0] == "RECOVERY");
    CHECK(lines[1] == "APM4220_1 FAILED AT 0:00:20");
    while (s.time() < 130)
        s.tick();
    lines = i4sim::recovery_lines(s);
    CHECK(lines[1] == "Kuka_1 STOPPED AT 0:00:30, STARTED AT 0:00:40");
    CHECK(std::ranges::find(lines, std::string{"BACK WITHIN 0:00:30"}) != lines.end());
    const auto report = i4sim::end_report_screen(i4sim::run_report(s));
    const auto *notes = std::get_if<kinetra::ui::EndNotes>(&report.sections.back());
    REQUIRE(notes);
    REQUIRE(notes->lines.size() == 3);
    CHECK(notes->lines[0] == "DISRUPTIONS · 2, LATEST FIRST");
    CHECK(notes->lines[1] == "0:00:30  Kuka_1 stopped, started at 0:00:40 · back within 0:00:30");
    CHECK(notes->lines[2] == "0:00:20  APM4220_1 failed, repaired at 0:00:50");
}

TEST_CASE("the recovery panel and the end report name a closed aisle and a rushed order with its lead time") {
    const auto path = i4sim::test::fixture_blueprint("aisle-rush-environment");
    i4sim::Simulation s(i4sim::load_blueprint(path), 1);
    i4sim::apply_scenario(*i4sim::load_scenario(path), s);
    s.run();
    while (s.time() < 240)
        s.tick();
    const auto lines = i4sim::recovery_lines(s);
    REQUIRE(lines.size() >= 3);
    CHECK(lines[1] == "ORDER 4 RUSHED AT 0:00:25, FINISHED AT 0:01:10");
    CHECK(lines[2] == "LEAD TIME 0:01:10");
    CHECK(lines.back() == "OVERTOOK 1");
    const auto report = i4sim::end_report_screen(i4sim::run_report(s));
    const auto *notes = std::get_if<kinetra::ui::EndNotes>(&report.sections.back());
    REQUIRE(notes);
    REQUIRE(notes->lines.size() == 3);
    CHECK(notes->lines[1] == "0:00:25  ORDER 4 rushed, finished at 0:01:10 · lead 0:01:10");
    CHECK(notes->lines[2] == "0:00:20  AISLE 4,0 closed, opened at 0:00:50");
}

TEST_CASE("the recovery panel says when nothing finished before a disruption, and claims no return") {
    i4sim::Simulation s(i4sim::load_blueprint(i4sim::test::fixture_blueprint("disruption-environment")), 1);
    s.run();
    while (s.time() < 20)
        s.tick();
    s.disrupt({i4sim::DisruptionKind::mover_failure, 0, true});
    while (s.time() < 90)
        s.tick();
    const auto lines = i4sim::recovery_lines(s);
    CHECK(std::ranges::find(lines, std::string{"THROUGHPUT: NOTHING FINISHED BEFORE"}) != lines.end());
    CHECK(std::ranges::none_of(
        lines, [](const std::string &line) { return line.starts_with("BACK ") || line == "NOT BACK YET"; }));
}

TEST_CASE("on a phone a tap on ? turns explain mode on, and it stays on after the finger lifts (#1167)") {
    Runtime runtime("i4sim phone", 412, 915);
    auto session = running_factory("1680x960+.json");
    SyntheticInput input;
    const auto frame = [&] {
        REQUIRE(runtime.poll(false));
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    frame();
    input.touch_tap(1, kinetra_lab::Guide::help_rect().center());
    frame();
    CHECK(session->explaining());
    for (int i = 0; i < 10; ++i)
        frame();
    CHECK_MESSAGE(session->explaining(), "the drawn frame took the lifted finger as a second tap");
}

namespace {
std::optional<kinetra::ui::Rect> selected_mover_card(kinetra_lab::Session &session, Runtime &runtime,
                                                     SyntheticInput &input) {
    session.render(runtime);
    session.advance(0, input.next_frame(), runtime.camera);
    std::optional<Vec2> mover;
    const auto &registry = session.explained();
    for (const auto &entry : registry.entries()) {
        if (mover || !entry.world || !entry.card.starts_with("i4sim.object.mover"))
            continue;
        Vec2 sum{};
        const auto points = registry.core(entry);
        for (const auto point : points)
            sum = sum + point;
        const auto screen = runtime.camera.world_to_screen(sum / float(points.size()));
        if (screen.x > 20 && screen.x < runtime.camera.viewport.x - 380 && screen.y > 60 &&
            screen.y < runtime.camera.viewport.y - 90)
            mover = screen;
    }
    if (!mover)
        return std::nullopt;
    session.advance(0, input.touch_tap(1, *mover).next_frame(), runtime.camera);
    session.advance(0, input.next_frame(), runtime.camera);
    return card_rect(session, "i4sim.inspector.panel");
}

std::vector<std::uint8_t> card_rows(kinetra_lab::Session &session, Runtime &runtime, kinetra::ui::Rect card) {
    session.render(runtime);
    std::vector<std::uint8_t> pixels;
    const auto &frame = runtime.reader().frame();
    for (int y = int(card.top()) + 26; y < int(card.bottom()) - 2; ++y)
        for (int x = int(card.left()) + 2; x < int(card.right()) - 6; ++x)
            for (const auto channel : frame.pixel(x, y))
                pixels.push_back(channel);
    return pixels;
}

void finger_drag(kinetra_lab::Session &session, SyntheticInput &input, Camera2D &camera, Vec2 from,
                 float by) {
    session.advance(0, input.touch_down(1, from).next_frame(), camera);
    for (int step = 1; step <= 12; ++step)
        session.advance(0, input.touch_move(1, from + Vec2{0, by * float(step) / 12}).next_frame(), camera);
    session.advance(0, input.touch_up(1).next_frame(), camera);
}
}

TEST_CASE(
    "on a phone on its side a finger drag scrolls the mover inspector, leaves the camera and returns to "
    "the first line (#1170)") {
    Runtime runtime("i4sim inspector on its side", 844, 390);
    runtime.reader().read_back(true);
    auto session = corridor_session();
    SyntheticInput input;
    const auto card = selected_mover_card(*session, runtime, input);
    REQUIRE(card.has_value());

    const auto rows = [&] { return card_rows(*session, runtime, *card); };
    const auto first = rows();
    const auto camera = runtime.camera.position;
    const auto zoom = runtime.camera.pixels_per_unit;
    for (int pass = 0; pass < 3; ++pass)
        finger_drag(*session, input, runtime.camera, {card->center().x, card->bottom() - 6}, -150);
    REQUIRE_MESSAGE(rows() != first, "a drag begun on the card scrolls it to its lower groups");
    CHECK(card_rect(*session, "i4sim.inspector.panel").has_value());
    CHECK_MESSAGE(runtime.camera.position == camera, "the drag on the card panned the floor");
    CHECK(runtime.camera.pixels_per_unit == zoom);
    for (int pass = 0; pass < 3; ++pass)
        finger_drag(*session, input, runtime.camera, {card->center().x, card->top() + 30}, 150);
    CHECK_MESSAGE(rows() == first, "a finger drag down returns the card to its first line");
    CHECK(runtime.camera.position == camera);
}

TEST_CASE("the selection dot lies on the top of its mover, and a barrier stands up, in the tilted views") {
    i4sim::Simulation simulation(i4sim::load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json"),
                                 42);
    simulation.run();
    const auto &floor = simulation.floor_plan();
    const auto &grid = floor.grid();
    for (int cell = 0; cell < grid.width() * grid.height() && floor.closed_aisles().empty(); ++cell)
        if (floor.aisle_origin(cell))
            simulation.disrupt({i4sim::DisruptionKind::aisle_block, std::size_t(cell), true});
    REQUIRE_FALSE(floor.closed_aisles().empty());
    const auto barrier = i4sim::aisle_barriers(floor, floor.closed_aisles().front()).front();
    const Vec2 mover = flip_y(simulation.fleet().movers.at(0).body.position);
    const Vec2 stripe = flip_y((barrier.from + barrier.to) / 2);
    const float mover_top = i4sim::solid_height(simulation.blueprint(), i4sim::solid_share::mover),
                barrier_top = i4sim::solid_height(simulation.blueprint(), i4sim::solid_share::barrier);
    Runtime runtime("i4sim tops", 1280, 800);
    runtime.reader().read_back(true);
    runtime.poll(false);
    runtime.camera.viewport = {1280, 800};
    runtime.camera.pixels_per_unit = 1;
    for (const auto &[name, view] : kinetra_lab::testing::tilted_views) {
        CAPTURE(name);
        const auto drawn_at = [&](Vec2 place, float height) {
            runtime.camera.position = place;
            runtime.begin(i4sim::world_background);
            i4sim::draw_world(runtime, simulation, i4sim::ViewLayers::none(), 0, 1, {}, view);
            runtime.end();
            const Vec2 at = kinetra_lab::testing::pixel_at(runtime.camera, view, place, height);
            return runtime.reader().frame().pixel(int(at.x), int(at.y));
        };
        CHECK(shows_color(drawn_at(mover, mover_top), i4sim::mover_color::selection));
        CHECK_FALSE(shows_color(drawn_at(mover, 0), i4sim::mover_color::selection));
        CHECK(shows_color(drawn_at(stripe, barrier_top), i4sim::disruption_color::barrier));
    }
}

TEST_CASE("i4sim's wall lines run along the tops of the blocked cells in the tilted views") {
    const auto simulation = corridor_simulation();
    const float top = i4sim::solid_height(simulation.blueprint(), i4sim::solid_share::blocked_cell);
    const auto color = i4sim::layer_color(i4sim::Layer::walls);
    REQUIRE(color);
    auto layers = i4sim::ViewLayers::none();
    layers.toggle(i4sim::Layer::walls);
    if (i4sim::parent_layer(i4sim::Layer::walls) != i4sim::Layer::walls)
        layers.toggle(i4sim::parent_layer(i4sim::Layer::walls));
    Runtime runtime("i4sim wall lines", 1280, 800);
    runtime.reader().read_back(true);
    runtime.poll(false);
    runtime.camera.viewport = {1280, 800};
    runtime.camera.pixels_per_unit = 1;
    for (const auto &[name, view] : kinetra_lab::testing::tilted_views)
        for (const auto &border : simulation.floor_plan().borders()) {
            CAPTURE(name);
            const Vec2 middle = flip_y((border.start + border.end) / 2);
            runtime.camera.position = middle;
            runtime.begin(i4sim::world_background);
            i4sim::draw_world(runtime, simulation, layers, std::nullopt, 1, {}, view);
            runtime.end();
            const Vec2 at = kinetra_lab::testing::pixel_at(runtime.camera, view, middle, top);
            bool found = false;
            for (int y = -2; y <= 2; ++y)
                for (int x = -2; x <= 2; ++x)
                    found = found ||
                            shows_color(runtime.reader().frame().pixel(int(at.x) + x, int(at.y) + y), *color);
            CHECK(found);
        }
}
