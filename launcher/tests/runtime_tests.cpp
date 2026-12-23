#include "demo/input/commands.h"
#include "demo/presentation/session.h"
#include "dotio/presentation/session.h"
#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/session.h"
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/presentation/detail/floor_panel.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/testing/page_storage.h"
#include "launcher/alone.h"
#include "launcher/applications.h"
#include "launcher/attract.h"
#include "launcher/gif.h"
#include "launcher/my_data.h"
#include "launcher/notice.h"
#include "skatepark/feel.h"
#include <SDL2/SDL.h>
#include <glad/glad.h>
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/font.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

using namespace kinetra;
namespace {
using launcher::Variant;

std::size_t showcase_scenes() {
    const auto cards = i4sim::catalog_cards(i4sim::default_blueprint_directory());
    return static_cast<std::size_t>(
        std::count_if(cards.begin(), cards.end(), [](const auto &card) { return card.showcase; }));
}

Input first_blueprint(Session &session, SyntheticInput &input, Camera2D &camera) {
    constexpr std::size_t page = MenuLayout::page_size;
    const MenuLayout shelf(camera.viewport, 2 * page);
    constexpr std::size_t new_floor = 1;
    const std::size_t card = new_floor + showcase_scenes();
    for (std::size_t turned = 0; turned < card / page; ++turned)
        session.advance(0, input.move_to(shelf.next_page.center()).click().next_frame(), camera);
    session.advance(0, input.move_to(shelf.card(card % page).center()).next_frame(), camera);
    return input.tap(Key::enter).next_frame();
}

std::unique_ptr<Session> start(Variant variant, Camera2D &camera,
                               std::size_t difficulty = dotio::default_difficulty) {
    const launcher::Options options{0, 42, difficulty};
    auto registrations = launcher::applications(options);
    const auto selection = launcher::selection(variant, options);
    return registrations.at(selection.application).create(camera, selection.configuration);
}

std::string status(Session &session) {
    return dynamic_cast<kinetra_lab::Session &>(session).status();
}

bool paused(Session &session) {
    return status(session).find("PAUSED") != std::string::npos;
}

std::array<std::uint8_t, 4> pixel(const Runtime &runtime, Vec2 point) {
    const auto &frame = runtime.reader().frame();
    return frame.pixel(int(point.x * float(frame.width) / runtime.camera.viewport.x),
                       int(point.y * float(frame.height) / runtime.camera.viewport.y));
}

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

Input click_at(SyntheticInput &input, Vec2 point) {
    return input.move_to(point).click().next_frame();
}

std::size_t actions_of(Variant variant) {
    return variant == Variant::dotio ? dotio::settings_action_rows : 0;
}

bool has_view(Variant variant) {
    return variant == Variant::demo || variant == Variant::dotio || variant == Variant::i4sim ||
           variant == Variant::evo;
}

struct PanelLayout {
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    kinetra::ViewSettings view;
    std::size_t actions;
    bool with_view;
    SettingsOverlay overlay;
    Camera2D camera;
    SyntheticInput mirror_input;
    PanelLayout(std::size_t sim_lines, Vec2 viewport, Variant variant)
        : actions(actions_of(variant)), with_view(has_view(variant)),
          overlay(
              kinetra_lab::settings_rows(statistics, debug, frame_times, accessibility, sound,
                                         std::vector<std::string>(sim_lines, "LINE"), {"LINE"},
                                         std::vector<kinetra::ActionRow>(actions, {"ACTION", [] {}}),
                                         with_view ? std::optional(kinetra::view_row(view)) : std::nullopt)) {
        camera.viewport = viewport;
        overlay.update(mirror_input.tap(Key::control).next_frame(), camera);
    }
    PanelLayout(const PanelLayout &) = delete;
    PanelLayout &operator=(const PanelLayout &) = delete;
    Input click(SyntheticInput &input, Vec2 point) {
        overlay.update(click_at(mirror_input, point), camera);
        return click_at(input, point);
    }
    Input click_row(SyntheticInput &input, std::string_view label) {
        return click(
            input, overlay.row_point(camera.viewport, kinetra_lab::settings_row(label, actions, with_view)));
    }
    Input click_action(SyntheticInput &input, float x) {
        return click(input, overlay.screen_point(camera.viewport, {x, overlay.actions_y() + 3}));
    }
};

Input settings_key(SyntheticInput &input) {
    return input.tap(Key::control).next_frame();
}

Input debug_keys(SyntheticInput &input) {
    return input.tap(Key::shift).tap(Key::control).next_frame();
}

DebugMenu placed_menu() {
    DebugMenu menu;
    menu.screen_origin = SettingsOverlay::debug_menu_origin;
    return menu;
}

std::vector<DebugRowLabel> menu_rows(Session &session) {
    return dynamic_cast<kinetra_lab::Session &>(session).debug_rows();
}

Input menu_click(SyntheticInput &input, const Runtime &runtime, Session &session, std::string_view label,
                 std::optional<float> x = std::nullopt) {
    return click_at(input,
                    kinetra_lab::debug_row_point(runtime.camera.viewport, menu_rows(session), label, x));
}

struct IndexedRow {
    std::size_t index;
    DebugRowLabel row;
};

std::vector<IndexedRow> section_rows(Session &session, std::string_view heading) {
    const auto rows = menu_rows(session);
    std::vector<IndexedRow> section;
    for (auto index = kinetra_lab::debug_row(rows, heading) + 1; index < rows.size() && rows[index].depth > 0;
         ++index)
        section.push_back({index, rows[index]});
    return section;
}

bool checked(const Runtime &runtime, std::size_t row, int depth) {
    const auto point = placed_menu().screen_point(
        runtime.camera.viewport, {DebugMenu::label_left(depth) - DebugMenu::mark_width + 2.5f,
                                  DebugMenu::row_top(row) + DebugMenu::text_top + 3.5f});
    REQUIRE_MESSAGE(point.y < runtime.camera.viewport.y, "debug-menu row " << row << " is below the window");
    const auto color = pixel(runtime, point);
    return color[1] > 180 && color[0] < 140;
}

bool checked(const Runtime &runtime, Session &session, std::string_view label) {
    const auto rows = menu_rows(session);
    const auto row = kinetra_lab::debug_row(rows, label);
    return checked(runtime, row, rows[row].depth);
}
}

TEST_CASE("the debug toolbar button shows beside settings only in debug mode") {
    Runtime runtime("Debug toolbar", 160, 120);
    runtime.reader().read_back(true);
    runtime.poll(false);
    bool debug = true;
    SettingsOverlay overlay({}, &debug);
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
    Runtime runtime("Default debug views", 640, 800);
    runtime.reader().read_back(true);
    runtime.poll(false);
    for (auto variant : {Variant::demo, Variant::i4sim}) {
        CAPTURE(static_cast<int>(variant));
        auto session = start(variant, runtime.camera);
        SyntheticInput input;
        if (variant == Variant::i4sim) {
            session->advance(0, first_blueprint(*session, input, runtime.camera), runtime.camera);
            session->advance(0, input.tap(Key::enter).next_frame(), runtime.camera);
        }
        session->advance(0, debug_keys(input), runtime.camera);
        session->advance(0, menu_click(input, runtime, *session, "LAYERS"), runtime.camera);
        session->advance(0, input.move_to({600, 780}).next_frame(), runtime.camera);
        session->render(runtime);
        const auto layers = section_rows(*session, "LAYERS");
        if (variant == Variant::demo) {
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
            const Vec2 corner{hud::margin, runtime.camera.viewport.y - hud::margin};
            CHECK_MESSAGE(inked(runtime, {corner - Vec2{0, 60}, corner + Vec2{200, 0}},
                                runtime.theme().colors.bright) > 20,
                          "Demo statistics did not start enabled");
        } else {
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
        PanelLayout layout(variant == Variant::dotio ? 4 : 5, runtime.camera.viewport, variant);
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
        session->advance(0, click_at(input, {110, 12}), runtime.camera);
        session->render(runtime);
        session->advance(0, input.tap(Key::m).next_frame(), runtime.camera);
        CHECK_MESSAGE(session->request() == SessionRequest::none, "M returns to the menu");
        session->advance(0, settings_key(input), runtime.camera);
        PanelLayout reopened(variant == Variant::dotio ? 4 : 5, runtime.camera.viewport, variant);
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
    session->advance(0, debug_keys(input), runtime.camera);
    session->advance(0, menu_click(input, runtime, *session, "FPS"), runtime.camera);
    session->render(runtime);
    const auto after = runtime.pacer().pacing();
    if (before == FramePacing::vsync)
        CHECK_MESSAGE(after != FramePacing::uncapped, "one click skipped the limit");
    else
        CHECK_MESSAGE(after == FramePacing::uncapped, "the limit stayed on");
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
    session->advance(0, first_blueprint(*session, input, runtime.camera), runtime.camera);
    session->advance(0, input.tap(Key::enter).next_frame(), runtime.camera);
    session->render(runtime);
    CHECK_MESSAGE(paused(*session), "the factory blueprint did not start paused");
    session.reset();
    {
        const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
        const auto &i4sim_lab = registrations.at(std::size_t(Variant::i4sim));
        REQUIRE(i4sim_lab.choice.entries.size() > 1);
        session = i4sim_lab.create(runtime.camera, *i4sim_lab.choice.entries.at(1).configuration);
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
std::string evo_status_after(std::unique_ptr<Session> session, int seconds, Camera2D &camera) {
    dynamic_cast<kinetra_lab::Session &>(*session).run_every_due_tick();
    SyntheticInput input;
    for (int second = 0; second < seconds; ++second)
        session->advance(1, input.next_frame(), camera);
    return status(*session);
}
}

TEST_CASE("--after ages only the card the options name, and only the first time it is opened (#1204)") {
    using launcher::EvoHabitat;
    Runtime runtime("Launcher integration", 160, 120);
    runtime.poll(false);
    constexpr std::uint32_t seed = 42;
    launcher::Options options{0, seed, dotio::default_difficulty};
    options.evo_habitat = EvoHabitat::maze;
    options.evo_after = 2;
    const auto registrations = launcher::applications(options);
    const auto &registration = registrations.at(static_cast<std::size_t>(Variant::evo));
    CHECK(registration.choice.configurations.size() == launcher::evo_habitat_count);
    const auto world_of = [](kinetra::Session &session) -> const evo::World & {
        return dynamic_cast<evo::Session &>(session).application().world();
    };
    const auto river = registration.create(runtime.camera, static_cast<std::size_t>(EvoHabitat::river));
    CHECK(world_of(*river).ticks() == 0);
    const auto maze = registration.create(runtime.camera, static_cast<std::size_t>(EvoHabitat::maze));
    evo::World expected(evo::regions_settings(evo::Region::maze), seed,
                        evo::graduate_founders(evo::stored_schools()));
    const auto fresh = expected.fingerprint();
    const auto ticks = 2 * evo::ticks_per_second(expected.settings());
    for (int tick = 0; tick < ticks; ++tick)
        expected.tick();
    CHECK(world_of(*maze).ticks() == ticks);
    CHECK(world_of(*maze).fingerprint() == expected.fingerprint());
    const auto again = registration.create(runtime.camera, static_cast<std::size_t>(EvoHabitat::maze));
    CHECK(world_of(*again).fingerprint() == fresh);
}

TEST_CASE("Evo starts one line in the large world from every card, inside its own place's start (#1204)") {
    using launcher::EvoHabitat;
    Runtime runtime("Launcher integration", 160, 120);
    runtime.poll(false);
    const auto founders = evo::graduate_founders(evo::stored_schools());
    for (const std::uint32_t seed : {0U, 1U, 42U, 4294967295U}) {
        const auto registrations = launcher::applications({0, seed, dotio::default_difficulty});
        const auto &registration = registrations.at(static_cast<std::size_t>(Variant::evo));
        for (const auto &[row, start] :
             {std::pair{EvoHabitat::one_line, evo::Region::meadow},
              std::pair{EvoHabitat::maze, evo::Region::maze}, std::pair{EvoHabitat::rift, evo::Region::rift},
              std::pair{EvoHabitat::river, evo::Region::river}}) {
            CAPTURE(seed);
            CAPTURE(evo::region_name(start));
            runtime.camera.position = {40, -7};
            auto session = registration.create(runtime.camera, static_cast<std::size_t>(row));
            CHECK(session->title() == "Evo");
            CHECK_MESSAGE((runtime.camera.position.x == 0 && runtime.camera.position.y == 0),
                          "the start kept the camera of what ran before");
            auto *started = dynamic_cast<evo::Session *>(session.get());
            REQUIRE_MESSAGE(started, "the card did not start Evo's world at once");
            auto &application = started->application();
            const auto &world = application.world();
            CHECK(application.seed() == seed);
            CHECK(application.one_line());
            CHECK(world.settings().habitat == evo::Habitat::regions);
            CHECK(world.settings().start == start);
            CHECK(world.settings().settling);
            CHECK_FALSE(world.settings().tools);
            CHECK(world.settings().experience_rate == 0.f);
            CHECK(world.ticks() == 0);
            REQUIRE(world.creatures().size() == 1);
            const auto at = world.creatures().front().position;
            CHECK(kinetra::Aabb{at, at}.overlaps(world.bounds()));
            CHECK(world.bounds().center() == evo::region_place(start).start);
            const evo::World measured(evo::regions_settings(start), seed, founders);
            CHECK(world.fingerprint() == measured.fingerprint());
            const evo::World other(evo::regions_settings(start), seed + 1, founders);
            CHECK(world.fingerprint() != other.fingerprint());
            SyntheticInput input;
            session->advance(0, input.next_frame(), runtime.camera);
            session->render(runtime);
        }
        CHECK_THROWS_AS(registration.create(runtime.camera, launcher::evo_habitat_count), std::out_of_range);
    }
}

TEST_CASE("an Evo card offers a pack of hunters in LAB, from the hunter of the stored open world") {
    Runtime runtime("Launcher integration", 160, 120);
    runtime.poll(false);
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    const auto &registration = registrations.at(static_cast<std::size_t>(Variant::evo));
    for (std::size_t card = 0; card < launcher::evo_habitat_count; ++card) {
        CAPTURE(card);
        auto session = registration.create(runtime.camera, card);
        auto &application = dynamic_cast<evo::Session &>(*session).application();
        REQUIRE(application.hunter_founder().has_value());
        CHECK(application.hunter_founder()->brain.genome() == evo::stored_open_world_hunter().brain.genome());
        CHECK_FALSE(application.tool_available(evo::HandTool::hunters));
        application.set_view(evo::View::lab);
        REQUIRE(application.tool_available(evo::HandTool::hunters));
        const auto grazer = application.world().creatures().front().position;
        application.touch(evo::HandTool::hunters, grazer + kinetra::Vec2{2, 0});
        CHECK(evo::census(application.world()).hunters == 3);
    }
}

TEST_CASE(
    "a card aged by --after keeps its place, its seed and the hunters of LAB, at first and after RESTART") {
    Runtime runtime("Launcher integration", 160, 120);
    runtime.poll(false);
    for (std::size_t card = 0; card < launcher::evo_habitat_count; ++card) {
        CAPTURE(card);
        launcher::Options options{0, 7, dotio::default_difficulty};
        options.evo_habitat = static_cast<launcher::EvoHabitat>(card);
        options.evo_after = 1;
        const auto registrations = launcher::applications(options);
        auto session = registrations.at(static_cast<std::size_t>(Variant::evo)).create(runtime.camera, card);
        auto &application = dynamic_cast<evo::Session &>(*session).application();
        const auto start = evo::all_regions.at(card);
        const auto check = [&] {
            CHECK(application.seed() == 7);
            CHECK(application.one_line());
            CHECK(application.world().settings().habitat == evo::Habitat::regions);
            CHECK(application.world().settings().start == start);
            CHECK(application.world().ticks() ==
                  static_cast<std::uint64_t>(evo::ticks_per_second(application.world().settings())));
            application.set_view(evo::View::lab);
            CHECK(application.tool_available(evo::HandTool::hunters));
        };
        check();
        application.restart();
        check();
    }
}

TEST_CASE("an Evo card started again, after the others, starts the world it started the first time") {
    Runtime runtime("Launcher integration", 160, 120);
    runtime.poll(false);
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    const auto &registration = registrations.at(static_cast<std::size_t>(Variant::evo));
    const auto run = [&](std::size_t card) {
        return evo_status_after(registration.create(runtime.camera, card), 3, runtime.camera);
    };
    std::vector<std::string> first;
    for (std::size_t card = 0; card < launcher::evo_habitat_count; ++card)
        first.push_back(run(card));
    for (std::size_t card = launcher::evo_habitat_count; card-- > 0;) {
        CAPTURE(card);
        CHECK(run(card) == first[card]);
    }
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
        session->advance(0, debug_keys(input), runtime.camera);
        CHECK_MESSAGE(status(*session).find("DEBUG") != std::string::npos,
                      "the debug shortcut did not switch Debug Mode on");
        CHECK_MESSAGE(!paused(*session), "the debug shortcut opened the settings panel");
        session->advance(0, menu_click(input, runtime, *session, "RUNNING"), runtime.camera);
        CHECK_MESSAGE(paused(*session), "RUNNING did not pause Dotio");
        session->advance(0, menu_click(input, runtime, *session, "RUNNING"), runtime.camera);
        CHECK_MESSAGE(!paused(*session), "RUNNING did not resume Dotio");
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
        session->advance(0, menu_click(input, runtime, *session, "SIMULATION"), runtime.camera);
        const float zoom = runtime.camera.pixels_per_unit;
        session->advance(0,
                         menu_click(input, runtime, *session, "ZOOM",
                                    DebugMenu::decrease_left + DebugMenu::stepper_width / 2),
                         runtime.camera);
        CHECK_MESSAGE(runtime.camera.pixels_per_unit < zoom, "the ZOOM row did not zoom out");
        session->advance(0, menu_click(input, runtime, *session, "GHOST CAMERA"), runtime.camera);
        CHECK_MESSAGE(status(*session).find("GHOST") != std::string::npos, "GHOST CAMERA did not detach");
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
        session->advance(0, settings_key(input), runtime.camera);
        PanelLayout layout(sim_lines, runtime.camera.viewport, variant);
        if (variant == Variant::demo)
            session->advance(0, layout.click_row(input, "DEBUG MODE"), runtime.camera);
        session->render(runtime);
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
            session->advance(0, first_blueprint(*session, input, runtime.camera), runtime.camera);
            session->advance(0, input.tap(Key::enter).next_frame(), runtime.camera);
        }
        auto rows = lab_session.debug_rows();
        REQUIRE(rows.size() > 9);
        CHECK((rows[0].label == "SIMULATION" && rows[0].depth == 0));
        CHECK((rows[1].label == "RUNNING" && rows[1].depth == 1));
        const std::size_t restart = variant == Variant::i4sim ? 1 : 0;
        if (restart == 1)
            CHECK((rows[3].label == "RESTART FLOOR" && rows[3].depth == 1));
        CHECK((rows[3 + restart].label == "UPS" && rows[4 + restart].label == "FPS"));
        CHECK((rows[6 + restart].label == "ZOOM" && rows[6 + restart].depth == 1));
        CHECK(rows[8 + restart].label == "LAYERS");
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
struct RefusingFiles final : kinetra_lab::PageFiles {
    bool download(std::string_view, std::string_view, std::string_view) override { return false; }
    void choose(const kinetra_lab::FileWanted &) override {}
    kinetra_lab::TakenIn chosen() override { return {kinetra_lab::TakenIn::State::cancelled}; }
    void restart() override {}
};

std::optional<ui::Rect> panel_rect(const kinetra_lab::Session &lab, std::string_view card) {
    for (const auto &entry : lab.explained().entries())
        if (std::string_view(entry.card).ends_with(card))
            return entry.rect;
    return std::nullopt;
}
}

TEST_CASE(
    "THIS BROWSER stands on its own in every lab's settings panel, and its notice fits, on a phone and on "
    "a desktop's page (#475)") {
    using kinetra_lab::Keeping;
    namespace testing = kinetra_lab::testing;
    for (const Vec2 size : {Vec2{430, 932}, Vec2{932, 430}, Vec2{1280, 800}}) {
        Runtime runtime("This browser", int(size.x), int(size.y));
        runtime.reader().read_back(true);
        runtime.poll(false);
        const auto answer = std::make_shared<testing::KeepAnswer>();
        launcher::Options options{12, 42, 0};
        options.store = std::make_shared<kinetra_lab::WebStore>(std::make_unique<testing::FakePageStorage>(
            std::make_shared<testing::FakePageStorage::Keys>(), std::size_t{4} << 20U, answer));
        REQUIRE(options.store->write("test/one.txt", std::string(std::size_t{14} << 10U, 'x')));
        options.page_files = std::make_shared<RefusingFiles>();
        options.my_data = true;
        const auto registrations = launcher::applications(options);
        for (const auto variant : {Variant::demo, Variant::dotio, Variant::i4sim, Variant::evo,
                                   Variant::reversi, Variant::skatepark})
            for (const auto keeping : {Keeping::may_clear, Keeping::kept}) {
                CAPTURE(size.x);
                CAPTURE(static_cast<int>(variant));
                CAPTURE(static_cast<int>(keeping));
                answer->keeping = keeping;
                runtime.camera = {};
                runtime.camera.viewport = size;
                auto session = registrations.at(static_cast<std::size_t>(variant))
                                   .create(runtime.camera, variant == Variant::i4sim ? 1 : 0);
                auto &with = dynamic_cast<launcher::WithMyData &>(*session);
                const auto &lab = dynamic_cast<const kinetra_lab::Session &>(with.lab());
                SyntheticInput input;
                const auto show = [&](const Input &now) {
                    session->advance(1.0 / 60, now, runtime.camera);
                    session->render(runtime);
                };
                show(input.tap(Key::control).next_frame());
                show(input.move_to({1, size.y - 1}).next_frame());
                const auto panel = panel_rect(lab, ".settings.panel");
                const auto row = panel_rect(lab, ".settings.this_browser");
                const auto next =
                    panel_rect(lab, variant == Variant::dotio ? ".settings.reset_hud"
                                    : variant == Variant::reversi || variant == Variant::skatepark
                                        ? ".settings.controls"
                                        : ".settings.sim_controls");
                REQUIRE(panel);
                REQUIRE(row);
                REQUIRE(next);
                CHECK(panel->left() >= 0);
                CHECK(panel->right() <= size.x);
                CHECK(panel->top() >= 0);
                CHECK(panel->bottom() <= size.y);
                CHECK(row->bottom() <= next->top() + 0.1f);
                const float scale = SettingsOverlay::scale(size);
                const float info_top = row->top() + 18 * scale;
                const auto dim = runtime.theme().colors.dim;
                const int text = inked(runtime,
                                       Aabb{{panel->left() + 12 * scale, info_top},
                                            {panel->right() - 12 * scale, row->bottom()}},
                                       dim);
                CHECK_MESSAGE(text > 20, "the browser's answer is drawn under its button");
                for (const auto &edge : {Aabb{{panel->left() + 2 * scale, info_top},
                                              {panel->left() + 11 * scale, row->bottom()}},
                                         Aabb{{panel->right() - 11 * scale, info_top},
                                              {panel->right() - 2 * scale, row->bottom()}}})
                    CHECK_MESSAGE(inked(runtime, edge, dim) == 0,
                                  "the text stays between the panel's margins");

                show(input
                         .move_to({panel->left() + (SettingsOverlay::action_left + 4) * scale,
                                   row->top() + 9 * scale})
                         .click()
                         .next_frame());
                auto *notice = dynamic_cast<launcher::Notice *>(with.notice());
                REQUIRE(notice);
                CHECK(notice->heading() == "THIS BROWSER");
                const auto corner = pixel(runtime, {1, 1});
                bool clear = true;
                for (const auto &edge : {Aabb{{0, 0}, {size.x, 2}}, Aabb{{0, size.y - 2}, size},
                                         Aabb{{0, 0}, {2, size.y}}, Aabb{{size.x - 2, 0}, size}}) {
                    const auto channels = pixels(runtime, edge);
                    for (std::size_t i = 0; i < channels.size(); ++i)
                        clear = clear && channels[i] == corner[i % 3];
                }
                CHECK_MESSAGE(clear, "the notice stays inside the window");
                CHECK((notice->text().find("has agreed") != std::string::npos) == (keeping == Keeping::kept));
            }
    }
}

TEST_CASE("calm set inside a lab reaches the launcher and the lab's theme on the next frame") {
    Runtime runtime("Launcher calm", 160, 120);
    launcher::Options options;
    options.settings = std::make_shared<kinetra_lab::RunSettings>(options.store);
    struct CalmSession final : kinetra_lab::Session {
        std::shared_ptr<Accessibility> accessibility;
        std::vector<ui::Motion> &seen;
        int frame{};
        CalmSession(std::shared_ptr<Accessibility> a, std::vector<ui::Motion> &s)
            : accessibility(std::move(a)), seen(s) {}
        void advance(double, const Input &, Camera2D &) override {
            if (++frame == 2)
                accessibility->calm = true;
        }
        void render(Runtime &r) override {
            seen.push_back(r.theme().motion);
            r.begin();
            r.end();
        }
        std::string title() override { return "CALM TEST"; }
        std::string status() override { return {}; }
    };
    std::vector<ui::Motion> seen;
    const int frames =
        run_launcher(runtime,
                     {{{"REGISTERED", "TEST", {}, 0},
                       [&](Camera2D &, std::size_t) {
                           return std::make_unique<CalmSession>(options.settings->accessibility(), seen);
                       }}},
                     LaunchSelection{}, 3, launcher::launcher_bindings(options));
    CHECK(frames == 3);
    REQUIRE(seen.size() == 3);
    CHECK(seen[0].transition_scale > 0);
    CHECK(seen[1].transition_scale > 0);
    CHECK(seen[2].transition_scale == ui::calm_motion.transition_scale);
    CHECK(seen[2].shake_scale == ui::calm_motion.shake_scale);
    CHECK(seen[2].particle_scale == ui::calm_motion.particle_scale);
    CHECK(seen[2].flashes == ui::calm_motion.flashes);
}

namespace {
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
        : lab_(std::move(lab)), variant_(variant), asked_(asked), layout_(sim_lines, viewport, variant) {}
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
}

TEST_CASE("each lab started alone opens its own menu instead of ending the program") {
    Runtime runtime("Alone", 640, 480);
    runtime.poll(false);
    struct Lab {
        Variant variant;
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

namespace {
struct LeftLab {
    SessionHost host;
    LaunchMenu menu;
    SyntheticInput input;
    LeftLab(Variant variant, Camera2D &camera, bool exits, std::unique_ptr<Session> first,
            std::size_t configuration)
        : host(launcher::alone(variant, {0, 42, dotio::default_difficulty}, std::move(first)), exits),
          menu(host.choices()) {
        host.start({0, configuration}, camera);
    }
    LeftLab(Variant variant, Camera2D &camera, bool exits)
        : LeftLab(variant, camera, exits, start(variant, camera),
                  launcher::selection(variant, {0, 42, dotio::default_difficulty}).configuration) {}
    SessionStep step(const Input &frame, Camera2D &camera) { return host.step(0, frame, camera, menu); }
};
int unlike_its_corner(const Runtime &runtime, ui::Rect rect) {
    const auto channels = pixels(runtime, Aabb{rect.corner, rect.corner + rect.size});
    int count = 0;
    for (std::size_t i = 0; i + 2 < channels.size(); i += 3)
        count += !std::equal(channels.begin() + std::ptrdiff_t(i), channels.begin() + std::ptrdiff_t(i) + 3,
                             channels.begin());
    return count;
}
}

TEST_CASE("on a page that cannot end the program, the launcher menu shows no EXIT") {
    Runtime runtime("Web launcher", 640, 480);
    runtime.reader().read_back(true);
    CHECK_MESSAGE(launcher::bindings.exits == program_exits, "the launcher leaves EXIT to the platform");
    const launcher::Options options{0, 42, dotio::default_difficulty};
    const auto layout = MenuLayout(runtime.camera.viewport, launcher::applications(options).size());
    for (const bool exits : {true, false}) {
        CAPTURE(exits);
        auto bindings = launcher::bindings;
        bindings.exits = exits;
        CHECK(run_launcher(runtime, launcher::applications(options), std::nullopt, 1, bindings) == 1);
        CHECK_MESSAGE((unlike_its_corner(runtime, layout.exit_button) > 0) == exits,
                      "EXIT is drawn on the desktop only");
        CHECK_MESSAGE(unlike_its_corner(runtime, layout.top_bar) > 0, "the heading and the title stay");
    }
}

TEST_CASE("on a page that cannot end the program, a lab's settings EXIT lands in the launcher menu") {
    Runtime runtime("Web settings exit", 640, 480);
    runtime.poll(false);
    struct Lab {
        Variant variant;
        std::size_t sim_lines;
    };
    for (const auto &[variant, sim_lines] :
         {Lab{Variant::demo, 4}, Lab{Variant::dotio, 3}, Lab{Variant::evo, 8}}) {
        CAPTURE(static_cast<int>(variant));
        LeftLab lab(variant, runtime.camera, false);
        PanelLayout layout(sim_lines, runtime.camera.viewport, variant);
        CHECK(lab.step(lab.input.next_frame(), runtime.camera) == SessionStep::running);
        CHECK(lab.step(settings_key(lab.input), runtime.camera) == SessionStep::running);
        auto step = SessionStep::running;
        for (int frame = 0; frame < 4 && step == SessionStep::running; ++frame)
            step = lab.step(layout.click_action(lab.input, SettingsOverlay::exit_x), runtime.camera);
        CHECK(step == SessionStep::menu);
        CHECK_FALSE(lab.host.session());
    }
}

TEST_CASE("on a page that cannot end the program, i4sim's own EXIT lands in the launcher menu") {
    Runtime runtime("Web i4sim exit", 640, 480);
    runtime.poll(false);
    const auto exit_button =
        MenuLayout(runtime.camera.viewport, i4sim::catalog_cards(i4sim::default_blueprint_directory()).size())
            .exit_button.center();
    for (const bool exits : {true, false}) {
        CAPTURE(exits);
        const launcher::Options options{0, 42, dotio::default_difficulty};
        constexpr auto i4sim = std::size_t(Variant::i4sim);
        LeftLab lab(Variant::i4sim, runtime.camera, exits,
                    launcher::applications(options).at(i4sim).create(runtime.camera, 0), 0);
        CHECK(lab.step(lab.input.next_frame(), runtime.camera) == SessionStep::running);
        REQUIRE(status(*lab.host.session()) == "Loadscreen");
        lab.host.session()->render(runtime);
        CHECK(lab.step(click_at(lab.input, exit_button), runtime.camera) ==
              (exits ? SessionStep::exit : SessionStep::menu));
        CHECK(static_cast<bool>(lab.host.session()) == exits);
    }
}

TEST_CASE("on a page that cannot end the program, Escape in Evo lands in the launcher menu") {
    Runtime runtime("Web Evo escape", 640, 480);
    runtime.poll(false);
    for (const bool exits : {true, false}) {
        CAPTURE(exits);
        LeftLab lab(Variant::evo, runtime.camera, exits);
        for (int frame = 0; frame < 3; ++frame)
            CHECK(lab.step(lab.input.next_frame(), runtime.camera) == SessionStep::running);
        REQUIRE(lab.host.session()->close_on_escape());
        CHECK_MESSAGE(lab.step(lab.input.tap(Key::escape).next_frame(), runtime.camera) ==
                          (exits ? SessionStep::running : SessionStep::menu),
                      "on the desktop Escape is the window's, which closes before the step");
        CHECK(static_cast<bool>(lab.host.session()) == exits);
    }
}

TEST_CASE("on a page that cannot end the program, Escape that cancels Evo's name draft keeps Evo running") {
    Runtime runtime("Web Evo name draft", 1280, 800);
    runtime.poll(false);
    evo::WorldSettings settings;
    settings.half_extents = {12, 10};
    settings.rocks = 0;
    settings.food_at_start = 0;
    settings.food_per_second = 0;
    settings.founders = 1;
    settings.hunters = 0;
    settings.mutate_founders = false;
    settings.rescue_below = settings.hunter_rescue_below = 0;
    auto first = evo::create_session(4, {{evo::Brain{}, 0}}, settings);
    auto &application = first->application();
    application.statistics = false;
    application.debug = true;
    LeftLab lab(Variant::evo, runtime.camera, false, std::move(first),
                launcher::selection(Variant::evo, {0, 42, dotio::default_difficulty}).configuration);
    const auto frame = [&](const Input &input) {
        const auto step = lab.step(input, runtime.camera);
        if (lab.host.session())
            lab.host.session()->render(runtime);
        return step;
    };
    REQUIRE(frame(lab.input.next_frame()) == SessionStep::running);
    const auto target = application.world().creatures().front().position;
    REQUIRE(frame(click_at(lab.input, runtime.camera.world_to_screen(target))) == SessionStep::running);
    REQUIRE(application.selected() != nullptr);
    REQUIRE(frame(click_at(lab.input, evo::brain_panel(runtime.camera.viewport).name_button.center())) ==
            SessionStep::running);
    REQUIRE_FALSE(lab.host.session()->close_on_escape());
    CHECK_MESSAGE(frame(lab.input.tap(Key::escape).next_frame()) == SessionStep::running,
                  "on the desktop this Escape only closes the draft, so on the web it must too");
    REQUIRE(lab.host.session());
    CHECK(lab.host.session()->close_on_escape());
    CHECK_MESSAGE(frame(lab.input.tap(Key::escape).next_frame()) == SessionStep::menu,
                  "the next Escape, with no draft open, leaves Evo");
}

TEST_CASE(
    "on a page that cannot end the program, a finger's tap on a lab's settings EXIT lands in the menu") {
    Runtime runtime("Web settings tap", 640, 480);
    runtime.poll(false);
    struct Lab {
        Variant variant;
        std::size_t sim_lines;
    };
    for (const auto &[variant, sim_lines] :
         {Lab{Variant::demo, 4}, Lab{Variant::dotio, 3}, Lab{Variant::evo, 8}}) {
        CAPTURE(static_cast<int>(variant));
        LeftLab lab(variant, runtime.camera, false);
        PanelLayout layout(sim_lines, runtime.camera.viewport, variant);
        CHECK(lab.step(lab.input.next_frame(), runtime.camera) == SessionStep::running);
        CHECK(lab.step(settings_key(lab.input), runtime.camera) == SessionStep::running);
        const auto exit = layout.overlay.screen_point(
            runtime.camera.viewport, {SettingsOverlay::exit_x, layout.overlay.actions_y() + 3});
        auto step = SessionStep::running;
        for (std::int64_t finger = 1; finger < 5 && step == SessionStep::running; ++finger) {
            layout.overlay.update(layout.mirror_input.touch_tap(finger, exit).next_frame(), layout.camera);
            step = lab.step(lab.input.touch_tap(finger, exit).next_frame(), runtime.camera);
        }
        CHECK(step == SessionStep::menu);
        CHECK_FALSE(lab.host.session());
    }
}

TEST_CASE("on a page that cannot end the program, a lab left through EXIT starts again from the menu") {
    Runtime runtime("Web exit again", 640, 480);
    runtime.poll(false);
    struct Lab {
        Variant variant;
        std::size_t sim_lines;
    };
    for (const auto &[variant, sim_lines] :
         {Lab{Variant::demo, 4}, Lab{Variant::dotio, 3}, Lab{Variant::evo, 8}}) {
        CAPTURE(static_cast<int>(variant));
        LeftLab lab(variant, runtime.camera, false);
        const auto selection = launcher::selection(variant, {0, 42, dotio::default_difficulty});
        for (int round = 0; round < 2; ++round) {
            CAPTURE(round);
            if (round > 0)
                lab.host.start({0, selection.configuration}, runtime.camera);
            REQUIRE(lab.host.session());
            PanelLayout layout(sim_lines, runtime.camera.viewport, variant);
            CHECK(lab.step(lab.input.next_frame(), runtime.camera) == SessionStep::running);
            CHECK(lab.step(settings_key(lab.input), runtime.camera) == SessionStep::running);
            auto step = SessionStep::running;
            for (int frame = 0; frame < 4 && step == SessionStep::running; ++frame)
                step = lab.step(layout.click_action(lab.input, SettingsOverlay::exit_x), runtime.camera);
            CHECK(step == SessionStep::menu);
            CHECK_FALSE(lab.host.session());
            CHECK_FALSE_MESSAGE(lab.menu.exit_requested(), "the menu never asks to end the program");
        }
    }
}

TEST_CASE("a lab started alone is the only entry of its menu, and starts fresh from it") {
    Runtime runtime("Alone registration", 160, 120);
    for (const auto variant : {Variant::demo, Variant::dotio, Variant::i4sim, Variant::evo, Variant::reversi,
                               Variant::skatepark}) {
        CAPTURE(static_cast<int>(variant));
        const launcher::Options options{0, 42, dotio::default_difficulty};
        const auto all = launcher::applications(options);
        auto &camera = runtime.camera;
        auto first = start(variant, camera);
        const auto *const handed = first.get();
        auto alone = launcher::alone(variant, options, std::move(first));
        REQUIRE(alone.size() == 1);
        CHECK(alone[0].choice.name == all.at(static_cast<std::size_t>(variant)).choice.name);
        CHECK(alone[0].create(camera, 0).get() == handed);
        if (variant != Variant::evo)
            CHECK(alone[0].create(camera, 0).get() != nullptr);
    }
    CHECK_THROWS_AS(launcher::alone(Variant::demo, {}, nullptr), std::invalid_argument);
}

TEST_CASE("every start of a lab started alone shares the executable's helper memory") {
    Runtime runtime("Alone guide", 160, 120);
    const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    const launcher::Options options{.seed = 42,
                                    .dotio_difficulty = dotio::default_difficulty,
                                    .demo_scenario = static_cast<std::size_t>(demo::Scenario::terrain),
                                    .guide = guide};
    auto alone =
        launcher::alone(Variant::demo, options, demo::create_session(0, 42, demo::Scenario::terrain, guide));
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
    auto session = registrations.at(static_cast<std::size_t>(Variant::demo)).create(runtime.camera, 1);
    session->advance(1.0 / 60.0, input.next_frame(), runtime.camera);
    session->render(runtime);
    CHECK(runtime.audio().settings().volume == 0.3f);
}

TEST_CASE("every attract scene draws above its caption, on a desktop and a phone, without a sound") {
    for (const auto &[width, height] : {std::pair{1280, 720}, std::pair{390, 844}}) {
        CAPTURE(width);
        Runtime runtime("Launcher attract", width, height);
        runtime.reader().read_back(true);
        runtime.poll(false);
        runtime.audio().apply({.on = true, .volume = 0.5f});
        const launcher::Options options{demo::default_agent_count, 42, dotio::default_difficulty};
        auto settings = launcher::attract(options, launcher::applications(options));
        const std::size_t scenes = settings.scenes.size();
        settings.idle_seconds = 0.5;
        settings.scene_seconds = 0.5;
        AttractMode attract(std::move(settings));
        const Vec2 viewport = runtime.camera.viewport;
        const AttractLayout layout(viewport);
        const Color bar = runtime.theme().colors.title_bar, text = runtime.theme().colors.bright;
        attract.step(0, {}, viewport);
        std::vector<std::size_t> drawn;
        for (int frame = 0; frame < 200 && drawn.size() < scenes; ++frame) {
            const auto step = attract.step(1.0 / 30, {}, viewport);
            if (!attract.session())
                continue;
            attract.draw(runtime);
            if (step != AttractStep::started && step != AttractStep::changed)
                continue;
            drawn.push_back(attract.scene().value());
            CAPTURE(drawn.back());
            runtime.poll(false);
            attract.draw(runtime);
            const Aabb strip{{0, layout.bar.top() + 1}, {viewport.x, viewport.y - 1}};
            CHECK_MESSAGE(inked(runtime, strip, text) > 100, "the caption is in the bar");
            const Aabb left{strip.min, {4, strip.max.y}}, right{{viewport.x - 4, strip.min.y}, strip.max};
            CHECK_MESSAGE(inked(runtime, left, text) + inked(runtime, right, text) == 0,
                          "and fits between its edges");
            const Aabb picture{{0, 0}, layout.picture.size};
            const auto channels = pixels(runtime, picture);
            CHECK_MESSAGE(inked(runtime, picture, bar, 0) < int(channels.size() / 3), "the scene is drawn");
        }
        CHECK(drawn == std::vector<std::size_t>{0, 1, 2, 3});
        CHECK(runtime.audio().settings().volume == 0.5f);
        CHECK_FALSE(runtime.audio().available());
        CHECK(glGetError() == GL_NO_ERROR);
    }
}

TEST_CASE("no attract scene stands still for four seconds, on a desktop and a phone") {
    for (const auto &[width, height] : {std::pair{1280, 720}, std::pair{390, 844}}) {
        CAPTURE(width);
        Runtime runtime("Launcher attract motion", width, height);
        runtime.reader().read_back(true);
        runtime.poll(false);
        const launcher::Options options{demo::default_agent_count, 42, dotio::default_difficulty};
        const auto settings = launcher::attract(options, launcher::applications(options));
        const AttractLayout layout(runtime.camera.viewport);
        const Vec2 size = layout.picture.size;
        const Aabb middle{{size.x * 0.2f, size.y * 0.25f}, {size.x * 0.8f, size.y * 0.75f}};
        for (std::size_t lab = 0; lab < settings.scenes.size(); ++lab) {
            CAPTURE(lab);
            Camera2D camera;
            camera.viewport = size;
            const auto scene = settings.scenes[lab].create(camera);
            REQUIRE(scene);
            scene->advance(0, {}, camera);
            std::vector<std::uint8_t> last;
            int still = 0;
            for (int second = 0; second <= int(settings.scene_seconds); ++second) {
                CAPTURE(second);
                for (int frame = 0; second > 0 && frame < 15; ++frame)
                    scene->advance(1.0 / 15, {}, camera);
                runtime.poll(false);
                runtime.begin();
                runtime.draw_into(layout.picture, camera, [&] { scene->render(runtime); });
                runtime.end();
                const auto now = pixels(runtime, middle);
                if (!last.empty()) {
                    REQUIRE(now.size() == last.size());
                    int changed = 0;
                    for (std::size_t i = 0; i < now.size(); i += 3)
                        changed += std::abs(int(now[i]) - int(last[i])) +
                                       std::abs(int(now[i + 1]) - int(last[i + 1])) +
                                       std::abs(int(now[i + 2]) - int(last[i + 2])) >
                                   60;
                    still = changed > 50 ? 0 : still + 1;
                    CHECK(still < 4);
                }
                last = now;
            }
        }
    }
}

TEST_CASE("CALM MODE set in the menu reaches every attract scene, the ones not started yet too") {
    Runtime runtime("Launcher attract calm", 640, 480);
    launcher::Options options{demo::default_agent_count, 42, dotio::default_difficulty};
    options.settings = std::make_shared<kinetra_lab::RunSettings>(options.store);
    const auto settings = launcher::attract(options, launcher::applications(options));
    for (const bool calm : {false, true}) {
        CAPTURE(calm);
        options.settings->accessibility()->calm = calm;
        for (std::size_t lab = 0; lab < settings.scenes.size(); ++lab) {
            CAPTURE(lab);
            runtime.poll(false);
            const auto scene = settings.scenes[lab].create(runtime.camera);
            REQUIRE(scene);
            scene->advance(0, {}, runtime.camera);
            scene->render(runtime);
            CHECK((runtime.theme().motion.flashes == ui::calm_motion.flashes) == calm);
        }
    }
}

TEST_CASE("the Enter that stops an attract scene starts no lab, and the menu is back") {
    Runtime runtime("Launcher attract stop", 640, 480);
    launcher::Options options{demo::default_agent_count, 42, dotio::default_difficulty};
    auto registrations = launcher::applications(options);
    auto bindings = launcher::launcher_bindings(options);
    bindings.attract = launcher::attract(options, registrations);
    bindings.attract.idle_seconds = 1e-9;
    bindings.attract.scene_seconds = 1e9;
    int scenes = 0, labs = 0;
    for (auto &scene : bindings.attract.scenes)
        scene.create = [&scenes, create = std::move(scene.create)](Camera2D &camera) {
            ++scenes;
            SDL_Event enter{};
            enter.type = SDL_KEYDOWN;
            enter.key.keysym.sym = SDLK_RETURN;
            REQUIRE(SDL_PushEvent(&enter) == 1);
            enter.type = SDL_KEYUP;
            REQUIRE(SDL_PushEvent(&enter) == 1);
            return create(camera);
        };
    for (auto &registration : registrations)
        registration.create = [&labs, create = std::move(registration.create)](Camera2D &camera,
                                                                               std::size_t configuration) {
            ++labs;
            return create(camera, configuration);
        };
    CHECK(run_launcher(runtime, std::move(registrations), std::nullopt, 12, std::move(bindings)) == 12);
    CHECK(scenes >= 2);
    CHECK_MESSAGE(labs == 0, "the press that stops a scene does not reach the menu");
}

namespace {
struct GifFolder {
    std::filesystem::path path =
        std::filesystem::temp_directory_path() /
        ("kinetra-lab-gif-window-" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    GifFolder() { std::filesystem::create_directories(path); }
    GifFolder(const GifFolder &) = delete;
    GifFolder &operator=(const GifFolder &) = delete;
    ~GifFolder() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    [[nodiscard]] std::vector<std::string> gifs() const {
        std::vector<std::string> names;
        if (std::filesystem::is_directory(path / "gifs"))
            for (const auto &entry : std::filesystem::directory_iterator(path / "gifs"))
                names.push_back(entry.path().filename().string());
        std::ranges::sort(names);
        return names;
    }
};

struct GifRun {
    static constexpr double tick = 0.04;
    Runtime &runtime;
    launcher::Options options;
    std::unique_ptr<Session> session;
    SyntheticInput device{};

    GifRun(Runtime &window, const GifFolder &folder, Variant variant)
        : GifRun(window, std::make_shared<kinetra_lab::FolderStore>(folder.path), variant) {}
    GifRun(Runtime &window, std::shared_ptr<kinetra_lab::Store> store, Variant variant)
        : runtime(window), options{.seed = 42,
                                   .dotio_difficulty = dotio::default_difficulty,
                                   .store = std::move(store),
                                   .gif = std::make_shared<kinetra_lab::GifPress>()} {
        const auto selection = launcher::selection(variant, options);
        session = launcher::applications(options)
                      .at(selection.application)
                      .create(runtime.camera, selection.configuration);
        dynamic_cast<kinetra_lab::Session &>(wrapper().lab()).run_every_due_tick();
    }
    void step(const Input &input) {
        session->advance(tick, input, runtime.camera);
        session->render(runtime);
        glFinish();
    }
    void steps(int count) {
        for (int frame = 0; frame < count; ++frame)
            step(device.next_frame());
    }
    void open_blueprint(Variant variant) {
        if (variant != Variant::i4sim)
            return;
        step(first_blueprint(*session, device, runtime.camera));
        step(device.tap(Key::enter).next_frame());
    }
    [[nodiscard]] launcher::WithGif &wrapper() const { return dynamic_cast<launcher::WithGif &>(*session); }
    [[nodiscard]] std::optional<launcher::GifNote::Kind> note() const {
        const auto &shown = wrapper().note();
        return shown ? std::optional(shown->kind) : std::nullopt;
    }
};

constexpr std::array gif_labs{std::pair{Variant::demo, std::string_view("-demo.gif")},
                              std::pair{Variant::dotio, std::string_view("-dotio.gif")},
                              std::pair{Variant::i4sim, std::string_view("-i4sim.gif")},
                              std::pair{Variant::evo, std::string_view("-evo.gif")},
                              std::pair{Variant::reversi, std::string_view("-reversi.gif")},
                              std::pair{Variant::skatepark, std::string_view("-skatepark.gif")}};
const Vec2 gif_place = SettingsOverlay::gif_cell(GifButton::shown).center();
}

TEST_CASE("the GIF button in every lab saves one GIF and leaves the run and the kept frames as they were "
          "(#498)") {
    using Kind = launcher::GifNote::Kind;
    Runtime runtime("GIF button", 640, 480);
    runtime.pacer().fix_frame_times(GifRun::tick);
    runtime.pacer().limit_frames(false);
    runtime.poll(false);
    for (int frame = 0; frame < 2; ++frame) {
        runtime.begin({0, 0, 0, 1});
        runtime.end();
    }
    for (const auto &[variant, ending] : gif_labs) {
        CAPTURE(ending);
        const auto play = [&](bool pressed, const GifFolder &folder) {
            const Camera2D before = runtime.camera;
            GifRun run(runtime, folder, variant);
            run.open_blueprint(variant);
            if (variant != Variant::i4sim && variant != Variant::reversi)
                run.step(run.device.tap(Key::space).next_frame());
            run.device.move_to(gif_place);
            run.steps(12);
            if (pressed)
                run.device.click();
            run.steps(1);
            CHECK(run.note() == (pressed ? std::optional(Kind::saving) : std::nullopt));
            run.steps(23);
            CHECK(run.note() == (pressed ? std::optional(Kind::saved) : std::nullopt));
            auto kept = runtime.history().frames();
            CHECK(runtime.history().keeping());
            run.session.reset();
            CHECK_FALSE_MESSAGE(runtime.history().keeping(), "a lab that was left still keeps its frames");
            runtime.camera = before;
            return kept;
        };
        const GifFolder pressed_folder, quiet_folder;
        const auto pressed = play(true, pressed_folder), quiet = play(false, quiet_folder);
        const auto gifs = pressed_folder.gifs();
        REQUIRE(gifs.size() == 1);
        CHECK(gifs.front().ends_with(ending));
        CHECK(quiet_folder.gifs().empty());
        REQUIRE_FALSE(pressed.empty());
        REQUIRE(pressed.size() == quiet.size());
        for (std::size_t frame = 0; frame < pressed.size(); ++frame) {
            CAPTURE(frame);
            CHECK_MESSAGE((pressed[frame]->rgba() == quiet[frame]->rgba()),
                          "the note is in a kept frame, or the press changed the run");
        }
    }
}

TEST_CASE("F9 saves a GIF in every lab, also with the settings panel open, and a lab that is left finishes "
          "its GIF (#498)") {
    Runtime runtime("GIF key", 640, 480);
    runtime.pacer().fix_frame_times(GifRun::tick);
    runtime.pacer().limit_frames(false);
    runtime.poll(false);
    for (const auto &[variant, ending] : gif_labs) {
        CAPTURE(ending);
        const GifFolder folder;
        GifRun run(runtime, folder, variant);
        run.steps(12);
        run.step(click_at(run.device, SettingsOverlay::toolbar_cell(0, 64).center()));
        run.steps(1);
        run.device.tap(Key::f9);
        run.steps(1);
        CHECK(run.note() == launcher::GifNote::Kind::saving);
        CHECK(folder.gifs().empty());
        run.session.reset();
        REQUIRE(folder.gifs().size() == 1);
        CHECK(folder.gifs().front().ends_with(ending));
    }
}

TEST_CASE("the frames Skatepark keeps for a GIF show its 3D ride while it moves (#1521)") {
    Runtime runtime("GIF of a ride", 640, 480);
    runtime.pacer().fix_frame_times(GifRun::tick);
    runtime.pacer().limit_frames(false);
    runtime.poll(false);
    const GifFolder folder;
    GifRun run(runtime, folder, Variant::skatepark);
    run.device.press(Key::w);
    run.steps(30);
    const auto kept = runtime.history().frames();
    REQUIRE(kept.size() >= 10);
    const auto pixels = [](const auto &frame) {
        const auto bytes = frame->rgba();
        std::vector<std::array<int, 3>> colors;
        for (std::size_t at = 0; at + 3 < bytes.size(); at += 4)
            colors.push_back({int(bytes[at]), int(bytes[at + 1]), int(bytes[at + 2])});
        return colors;
    };
    const auto first = pixels(kept.front()), last = pixels(kept.back());
    REQUIRE(first.size() == last.size());
    CHECK(std::set(last.begin(), last.end()).size() > 100);
    std::size_t moved = 0;
    for (std::size_t at = 0; at < last.size(); ++at)
        moved += first[at] != last[at];
    CHECK(moved > last.size() / 10);
}

TEST_CASE("the GIF note is drawn over the lab and goes away by itself (#498)") {
    Runtime runtime("GIF note", 640, 480);
    runtime.reader().read_back(true);
    runtime.pacer().fix_frame_times(GifRun::tick);
    runtime.pacer().limit_frames(false);
    runtime.poll(false);
    const GifFolder folder;
    GifRun run(runtime, folder, Variant::reversi);
    run.steps(12);
    run.device.tap(Key::f9);
    run.steps(20);
    REQUIRE(run.wrapper().note());
    const auto note = launcher::gif_note_layout(kinetra::ui::overlay_theme(runtime), runtime.camera.viewport,
                                                *run.wrapper().note());
    const Aabb mark{note.mark.corner, note.mark.corner + note.mark.size};
    const auto green = kinetra::ui::overlay_theme(runtime).colors.on;
    CHECK(inked(runtime, mark, green) > 20);
    run.steps(int(launcher::WithGif::note_seconds / GifRun::tick) + 2);
    CHECK_FALSE(run.wrapper().note());
    CHECK(inked(runtime, mark, green) == 0);
}

TEST_CASE("the panel of an i4sim floor is in the GIF, and the GIF note is drawn over it (#492)") {
    Runtime runtime("GIF of a panel", 640, 480);
    runtime.reader().read_back(true);
    runtime.pacer().fix_frame_times(GifRun::tick);
    runtime.pacer().limit_frames(false);
    runtime.poll(false);
    const GifFolder folder;
    GifRun run(runtime, folder, Variant::i4sim);
    run.steps(12);
    const auto kept_pixel = [&](Vec2 point) {
        const auto frame = runtime.history().frames().back();
        const Vec2 place = point * (float(frame->width()) / runtime.camera.viewport.x);
        const auto rgba = frame->rgba();
        const auto at = (std::size_t(place.y) * std::size_t(frame->width()) + std::size_t(place.x)) * 4;
        return std::array{int(rgba.at(at)), int(rgba.at(at + 1)), int(rgba.at(at + 2))};
    };
    const auto shown_pixel = [&](Vec2 point) {
        const auto pixel = runtime.reader().frame().pixel(int(point.x), int(point.y));
        return std::array{int(pixel[0]), int(pixel[1]), int(pixel[2])};
    };
    const auto row = i4sim::FloorPanelLayout(runtime.camera.viewport, 2).rows.front();
    const Vec2 in_row{row.right() - 20, row.center().y};
    const auto without = shown_pixel(in_row);
    run.step(first_blueprint(*run.session, run.device, runtime.camera));
    run.steps(12);
    CHECK(shown_pixel(in_row) != without);
    CHECK_MESSAGE(kept_pixel(in_row) == shown_pixel(in_row), "the panel is not in the kept frames");
    const auto green = kinetra::ui::overlay_theme(runtime).colors.on;
    run.device.tap(Key::f9);
    run.steps(20);
    REQUIRE(run.wrapper().note());
    const auto note = launcher::gif_note_layout(kinetra::ui::overlay_theme(runtime), runtime.camera.viewport,
                                                *run.wrapper().note());
    CHECK_MESSAGE(inked(runtime, {note.mark.corner, note.mark.corner + note.mark.size}, green) > 20,
                  "the panel hides the GIF note");
    CHECK(kept_pixel(in_row) == shown_pixel(in_row));
}

TEST_CASE("F9 on a phone's size leaves an i4sim floor's panel open under the note and saves one GIF (#492)") {
    Runtime runtime("GIF of a panel on a phone", 390, 844);
    runtime.reader().read_back(true);
    runtime.pacer().fix_frame_times(GifRun::tick);
    runtime.pacer().limit_frames(false);
    runtime.poll(false);
    const GifFolder folder;
    GifRun run(runtime, folder, Variant::i4sim);
    run.steps(2);
    run.step(first_blueprint(*run.session, run.device, runtime.camera));
    run.steps(12);
    const auto rows = i4sim::FloorPanelLayout(runtime.camera.viewport, 2).rows;
    const auto rows_shown = [&] {
        std::vector<std::array<std::uint8_t, 4>> pixels;
        for (const auto &row : rows)
            for (float x = row.left() + 1; x < row.right() - 1; ++x)
                pixels.push_back(runtime.reader().frame().pixel(int(x), int(row.center().y)));
        return pixels;
    };
    const auto green = kinetra::ui::overlay_theme(runtime).colors.on;
    const auto before = rows_shown();
    run.device.tap(Key::f9);
    run.steps(20);
    REQUIRE(run.wrapper().note());
    const auto note = launcher::gif_note_layout(kinetra::ui::overlay_theme(runtime), runtime.camera.viewport,
                                                *run.wrapper().note());
    const Aabb mark{note.mark.corner, note.mark.corner + note.mark.size};
    CHECK(inked(runtime, mark, green) > 20);
    run.steps(int(launcher::WithGif::note_seconds / GifRun::tick) + 2);
    CHECK_FALSE(run.wrapper().note());
    CHECK(inked(runtime, mark, green) == 0);
    CHECK(rows_shown() == before);
    CHECK(folder.gifs().size() == 1);
}

TEST_CASE("a run that keeps nothing keeps no frames either, and F9 says so in every lab (#498)") {
    Runtime runtime("GIF without data", 640, 480);
    runtime.pacer().fix_frame_times(GifRun::tick);
    runtime.pacer().limit_frames(false);
    runtime.poll(false);
    for (const auto &[variant, ending] : gif_labs) {
        CAPTURE(ending);
        GifRun run(runtime, std::make_shared<kinetra_lab::MemoryStore>(), variant);
        run.steps(6);
        CHECK_FALSE(runtime.history().keeping());
        CHECK_FALSE(run.note());
        run.device.tap(Key::f9);
        run.steps(1);
        CHECK(run.note() == launcher::GifNote::Kind::refused);
        run.steps(6);
        CHECK(run.note() == launcher::GifNote::Kind::refused);
        CHECK_FALSE(runtime.history().keeping());
    }
}

TEST_CASE("two GIFs after each other are two whole files, and the second has the later frames (#498)") {
    Runtime runtime("Two GIFs", 640, 480);
    runtime.pacer().fix_frame_times(GifRun::tick);
    runtime.pacer().limit_frames(false);
    runtime.poll(false);
    const GifFolder folder;
    GifRun run(runtime, folder, Variant::demo);
    const auto save = [&] {
        run.steps(12);
        run.device.tap(Key::f9);
        run.steps(1);
        CHECK(run.note() == launcher::GifNote::Kind::saving);
        run.steps(40);
        CHECK(run.note() == launcher::GifNote::Kind::saved);
        return folder.gifs();
    };
    const auto size = [&](const std::string &name) {
        return std::filesystem::file_size(folder.path / "gifs" / name);
    };
    const auto first = save();
    REQUIRE(first.size() == 1);
    const auto first_size = size(first.front());
    const auto both = save();
    REQUIRE(both.size() == 2);
    const auto second = both.front() == first.front() ? both.back() : both.front();
    CHECK(size(first.front()) == first_size);
    CHECK_MESSAGE(size(second) > first_size, "the second GIF has no more frames than the first");
}

namespace {
constexpr double i4sim_ticks_per_second = 200;

struct TickedLab {
    Variant variant;
    std::string_view name;
    double ticks_per_second;
};
constexpr std::array ticked_labs{
    TickedLab{Variant::demo, "demo", double(demo::real_time_ups)},
    TickedLab{Variant::dotio, "dotio", double(dotio::Application::real_time_ups)},
    TickedLab{Variant::i4sim, "i4sim", i4sim_ticks_per_second},
    TickedLab{Variant::evo, "evo", double(evo::Application::real_time_ups)},
    TickedLab{Variant::skatepark, "skatepark", double(skatepark::feel::ticks_per_second)}};

struct LoggedTicks {
    GifRun &run;
    kinetra::Log log{};
    explicit LoggedTicks(GifRun &played) : run(played) { lab().attach_log(&log); }
    LoggedTicks(const LoggedTicks &) = delete;
    LoggedTicks &operator=(const LoggedTicks &) = delete;
    ~LoggedTicks() { lab().attach_log(nullptr); }
    [[nodiscard]] kinetra_lab::Session &lab() const {
        return dynamic_cast<kinetra_lab::Session &>(run.wrapper().lab());
    }
    [[nodiscard]] std::uint64_t now() {
        run.session->advance(0, run.device.next_frame(), run.runtime.camera);
        return log.time().tick;
    }
};
}

TEST_CASE("a GIF run plays every tick a long frame owes, in each lab that otherwise drops ticks (#1644)") {
    constexpr double long_frame = 2;
    Runtime runtime("GIF run ticks", 640, 480);
    runtime.pacer().fix_frame_times(GifRun::tick);
    runtime.pacer().limit_frames(false);
    runtime.poll(false);
    for (const auto &[variant, name, ticks_per_second] : ticked_labs) {
        CAPTURE(name);
        const Camera2D before = runtime.camera;
        {
            GifRun run(runtime, std::make_shared<kinetra_lab::MemoryStore>(), variant);
            run.open_blueprint(variant);
            if (variant == Variant::i4sim)
                run.session->advance(0, run.device.tap(Key::space).next_frame(), runtime.camera);
            LoggedTicks ticks(run);
            const auto start = ticks.now();
            const auto owed = std::uint64_t(std::llround(long_frame * ticks_per_second));
            for (std::uint64_t frame = 1; frame <= 2; ++frame) {
                CAPTURE(frame);
                run.session->advance(long_frame, run.device.next_frame(), runtime.camera);
                CHECK(ticks.now() - start == frame * owed);
            }
        }
        runtime.camera = before;
    }
}

TEST_CASE("the GIF button leaves a running Demo and a running i4sim factory as they were, tick for tick and "
          "frame for frame (#1644)") {
    using Kind = launcher::GifNote::Kind;
    Runtime runtime("GIF button in a running lab", 640, 480);
    runtime.pacer().fix_frame_times(GifRun::tick);
    runtime.pacer().limit_frames(false);
    runtime.poll(false);
    for (int frame = 0; frame < 2; ++frame) {
        runtime.begin({0, 0, 0, 1});
        runtime.end();
    }
    struct Played {
        std::uint64_t ticks{};
        KeptFrames kept{};
    };
    for (const Variant variant : {Variant::demo, Variant::i4sim}) {
        CAPTURE(int(variant));
        const auto play = [&](bool pressed) {
            const Camera2D before = runtime.camera;
            const GifFolder folder;
            Played played;
            {
                GifRun run(runtime, folder, variant);
                run.open_blueprint(variant);
                if (variant == Variant::i4sim)
                    run.step(run.device.tap(Key::space).next_frame());
                LoggedTicks ticks(run);
                const auto start = ticks.now();
                run.device.move_to(gif_place);
                run.steps(12);
                if (pressed)
                    run.device.click();
                run.steps(24);
                CHECK(run.note() == (pressed ? std::optional(Kind::saved) : std::nullopt));
                CHECK_FALSE(paused(ticks.lab()));
                played = {ticks.now() - start, runtime.history().frames()};
            }
            runtime.camera = before;
            return played;
        };
        const auto pressed = play(true), quiet = play(false);
        CHECK(quiet.ticks > 0);
        CHECK(pressed.ticks == quiet.ticks);
        REQUIRE_FALSE(quiet.kept.empty());
        REQUIRE(pressed.kept.size() == quiet.kept.size());
        CHECK_MESSAGE((quiet.kept.front()->rgba() != quiet.kept.back()->rgba()), "the lab stood still");
        for (std::size_t frame = 0; frame < quiet.kept.size(); ++frame) {
            CAPTURE(frame);
            CHECK_MESSAGE((pressed.kept[frame]->rgba() == quiet.kept[frame]->rgba()),
                          "the press changed this frame");
        }
    }
}
