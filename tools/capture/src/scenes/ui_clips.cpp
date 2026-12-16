#include "capture/scenes/ui_clips.h"

#include "capture/stage.h"
#include "capture/tour/clip_recorder.h"
#include "capture/tour/tour.h"

#include "demo/application.h"
#include "demo/presentation/session.h"
#include "demo/scenario.h"
#include "demo/world/inspector.h"
#include "kinetra_lab/session.h"
#include "launcher/applications.h"

#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/inspector_view.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/settings_view.h>

#include <cstddef>
#include <functional>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>

namespace capture {
namespace {
using kinetra::SettingsOverlay;
using kinetra::Vec2;

/// Cards of the launcher's list: DEMO, DOTIO, I4SIM, EVO and MY DATA.
constexpr std::size_t launcher_cards = 5;
/// Help lines of Demo's SIM CONTROLS and DEBUG CONTROLS sections, the latter with the two
/// lines every application shares; they place the rows of an open settings panel.
constexpr std::size_t demo_sim_lines = 4, demo_debug_lines = 3;
/// Tour frames per clip frame: the tour plays at 60 frames per second, the clips at 15.
constexpr int keep_every = tour_frames_per_second / Stage::clip_fps;
static_assert(keep_every * Stage::clip_fps == tour_frames_per_second);
/// Where a clip's pointer rests when nothing is clicked, as a fraction of the window: low on
/// the right, away from the menus and the inspector.
constexpr float rest_x = .8f, rest_y = .78f;
/// Distance from the inspector's top-right corner to the middle of its X button, in logical
/// pixels: the button's margin and half its side (Kinetra's inspector_view.cpp).
constexpr float inspector_close_inset = 12;
/// The layers the layers clip toggles and toggles back, in the menu's order: VELOCITY and PATHS
/// start on, the others off. HOME RANGE, which starts off too, comes after them.
constexpr std::string_view demo_layers[]{"VELOCITY", "FORCES", "PATHS", "COLLISION SHAPES", "ACTIVE AGENTS"};

/// A point at a fraction of the window.
Vec2 at(const Tour &tour, float x, float y) {
    return {tour.viewport().x * x, tour.viewport().y * y};
}

/// Plays `script` in a Tour on the stage's window and records it as the stage's clip, from
/// the moment the script calls ClipRecorder::start().
void record_ui_clip(Stage &stage, const std::function<void(Tour &, ClipRecorder &)> &script) {
    ClipRecorder recorder(stage.clip_directory(), keep_every, Stage::clip_fps);
    Tour tour(stage.runtime(), [&](const Canvas &frame) { recorder.record(frame); });
    script(tour, recorder);
    if (recorder.written() < 2)
        throw std::runtime_error("The clip " + stage.clip_directory().filename().string() +
                                 " recorded fewer than two frames");
}

/// Goes through the launcher to Demo's `scenario`, as a person would: DEMO, then the scene's card
/// on its page. Throws std::runtime_error when a menu page, another application
/// or another scenario runs instead.
void start_demo(Tour &tour, demo::Scenario scenario) {
    tour.click_menu_card(0, launcher_cards);
    tour.click_listed_card(launcher::demo_card(scenario), demo::scenario_labels().size());
    tour.wait(0.2);
    const auto *running = tour.in_menu() ? nullptr : dynamic_cast<demo::Session *>(&tour.session());
    if (!running || running->application().simulation().scenario() != scenario)
        throw std::runtime_error(
            "The clip did not start Demo " + std::string(demo::scenario_label(scenario)) + " but " +
            (tour.in_menu()
                 ? "stayed in the menu at " + std::string(tour.menu().row_name(tour.menu().selected()))
                 : tour.session().title()));
}

/// Throws std::runtime_error with `what` unless Demo has an agent selected (`selected`) or
/// none: a click that missed would otherwise leave a GIF that shows something else.
void require_selection(Tour &tour, bool selected, std::string_view what) {
    if (bool(demo_application(tour).simulation().selection().home()) != selected)
        throw std::runtime_error("The inspector clip " + std::string(what));
}

/// Moves the pointer to where it rests between actions.
void rest(Tour &tour) {
    tour.move_to(at(tour, rest_x, rest_y));
}

/// Screen position of the X button of Demo's inspector while it shows the selected agent,
/// with the debug menu hidden and the frame-time graph shown or not.
Vec2 inspector_close_button(Tour &tour, bool frame_times) {
    const auto snapshot = demo::inspect_agent(demo_application(tour).simulation());
    if (!snapshot)
        throw std::runtime_error("The inspector clip has no selected agent to close");
    const auto area = kinetra::inspector_area(kinetra::DebugMenu{}, tour.viewport(), frame_times,
                                              kinetra_lab::statistics_space);
    const auto bounds = kinetra::InspectorView{}.bounds(*snapshot, area);
    return {bounds.max.x - inspector_close_inset, bounds.min.y + inspector_close_inset};
}

/// Clicks every row of `labels` in turn.
void click_rows(Tour &tour, std::initializer_list<std::string_view> labels) {
    for (const auto label : labels) {
        tour.click_row(label);
        tour.pause(0.1, 0.2);
    }
}
} // namespace

void ui_launcher(Stage &stage) {
    record_ui_clip(stage, [](Tour &tour, ClipRecorder &recorder) {
        recorder.start();
        tour.wait(0.5);
        // Hover preselects an entry without starting it.
        // Hover shows a card's overlay without starting it.
        const auto menu = tour.menu_layout(launcher_cards);
        for (const std::size_t card : {std::size_t{3}, std::size_t{2}, std::size_t{1}, std::size_t{0}}) {
            tour.move_to(menu.card(card).center());
            tour.pause(0.3, 0.45);
        }
        tour.click();
        tour.wait(0.5);
        // Demo's page opens on Terrain's card, the last: `<` to the first page, then the pointer
        // over its first scenes.
        const auto demo_cards = demo::scenario_labels().size();
        constexpr auto page_size = kinetra::MenuLayout::page_size;
        while (tour.menu().page() != 0) {
            tour.click_menu_page(false, demo_cards);
            tour.pause(0.3, 0.45);
        }
        const auto scenes = tour.menu_layout(demo_cards);
        for (const auto scenario : {demo::Scenario::gravity, demo::Scenario::maze}) {
            const auto card = launcher::demo_card(scenario);
            // From the window's top edge, past the overlay of the card hovered before.
            const auto point = scenes.card(card % page_size).center();
            tour.move_to({point.x, 1});
            tour.move_to(point);
            if (tour.menu().row_name(tour.menu().selected()) != demo::scenario_label(scenario))
                throw std::runtime_error("The clip's pointer is not on " +
                                         std::string(demo::scenario_label(scenario)));
            tour.pause(0.3, 0.45);
        }
        tour.click_listed_card(launcher::demo_card(demo::Scenario::doorway), demo_cards);
        tour.wait(1.6);
        // SCENARIOS in the settings panel returns to Demo's page, DOORWAY selected; the page's
        // LAUNCHER returns to the list.
        tour.open_settings(demo_sim_lines, demo_debug_lines);
        tour.pause(0.4, 0.6);
        tour.click_settings_action(SettingsOverlay::leave_x);
        const auto &page = tour.menu();
        if (!tour.in_menu() || !page.configuring() ||
            page.row_name(page.selected()) != demo::scenario_label(demo::Scenario::doorway))
            throw std::runtime_error("SCENARIOS did not return to Demo's page with DOORWAY selected");
        tour.wait(1.0);
        tour.click_menu_button(kinetra::FooterButton::launcher, demo_cards);
        if (!tour.in_menu() || page.configuring())
            throw std::runtime_error("LAUNCHER did not return to the launcher's list");
        tour.wait(1.0);
    });
}

void ui_settings(Stage &stage) {
    record_ui_clip(stage, [](Tour &tour, ClipRecorder &recorder) {
        start_demo(tour, demo::Scenario::doorway);
        rest(tour);
        recorder.start();
        tour.wait(0.6);
        tour.open_settings(demo_sim_lines, demo_debug_lines);
        tour.pause(0.4, 0.6);
        tour.click_setting("STATISTICS");
        tour.wait(0.6);
        tour.click_setting("STATISTICS");
        tour.pause();
        for (const auto section : {"SIM CONTROLS", "DEBUG CONTROLS"}) {
            tour.click_setting(section);
            tour.wait(1.1);
            tour.click_setting(section);
            tour.pause();
        }
        tour.click_settings_action(SettingsOverlay::resume_x);
        tour.wait(0.8);
    });
}

void ui_debug_menu(Stage &stage) {
    record_ui_clip(stage, [](Tour &tour, ClipRecorder &recorder) {
        start_demo(tour, demo::Scenario::doorway);
        rest(tour);
        recorder.start();
        tour.wait(0.5);
        tour.toggle_debug_menu();
        tour.pause(0.4, 0.6);
        tour.step_row("UPS", true);
        tour.wait(0.8);
        tour.click_row("MOTION");
        tour.pause();
        tour.step_row("MAX SPEED", true, 3);
        tour.wait(0.6);
        click_rows(tour, {"AVOIDANCE", "LEGACY"});
        tour.wait(1.0);
        click_rows(tour, {"AVOIDANCE", "RECIPROCAL"});
        tour.click_row("LAYERS");
        tour.wait(0.8);
        rest(tour);
        tour.toggle_debug_menu();
        tour.wait(0.8);
    });
}

void ui_inspector(Stage &stage) {
    record_ui_clip(stage, [](Tour &tour, ClipRecorder &recorder) {
        start_demo(tour, demo::Scenario::doorway);
        tour.wait(0.6);
        rest(tour);
        recorder.start();
        tour.wait(0.4);
        tour.click_on([&] { return nearest_demo_agent(tour, at(tour, .4f, .45f)); });
        require_selection(tour, true, "selected no agent");
        tour.wait(1.4);
        tour.open_settings(demo_sim_lines, demo_debug_lines);
        tour.pause();
        tour.click_setting("FRAME TIMES");
        tour.pause();
        tour.click_settings_action(SettingsOverlay::resume_x);
        tour.wait(1.4);
        tour.click_on([&] { return nearest_demo_agent(tour, at(tour, .62f, .55f)); });
        tour.wait(1.6);
        tour.click_at(inspector_close_button(tour, true));
        require_selection(tour, false, "did not close the inspector with its X");
        tour.wait(0.8);
    });
}

void ui_debug_layers(Stage &stage) {
    record_ui_clip(stage, [](Tour &tour, ClipRecorder &recorder) {
        start_demo(tour, demo::Scenario::terrain);
        tour.toggle_debug_menu();
        // Agents that wander by planned routes, so PATHS has routes to draw. The player stays
        // where it is, so the camera does not move and the GIF stores little per frame.
        click_rows(tour, {"AGENTS", "WANDER", "ROUTE", "LAYERS"});
        tour.wait(1.5);
        recorder.start();
        tour.wait(0.3);
        for (const auto layer : demo_layers) {
            tour.click_row(layer);
            tour.pause(0.15, 0.25);
        }
        tour.wait(0.4);
        for (const auto layer : demo_layers) {
            tour.click_row(layer);
            tour.pause(0.1, 0.15);
        }
        tour.click_row("HOME RANGE");
        tour.wait(0.6);
        // Zooming out shows the streamed terrain around the player; the GIF's loop zooms back.
        rest(tour);
        tour.scroll(-4);
        tour.wait(0.6);
    });
}
} // namespace capture
