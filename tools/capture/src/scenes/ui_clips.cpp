#include "capture/scenes/ui_clips.h"

#include "capture/stage.h"
#include "capture/walkthrough/clip_recorder.h"
#include "capture/walkthrough/walkthrough.h"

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
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace capture {
namespace {
using kinetra::SettingsOverlay;
using kinetra::Vec2;

constexpr std::size_t demo_sim_lines = 4, demo_debug_lines = 3;
constexpr int keep_every = walkthrough_frames_per_second / Stage::clip_fps;
static_assert(keep_every * Stage::clip_fps == walkthrough_frames_per_second);
constexpr float rest_x = .8f, rest_y = .78f;
constexpr float inspector_close_inset = 12;
constexpr std::string_view demo_layers[]{"VELOCITY", "FORCES", "PATHS", "COLLISION SHAPES", "ACTIVE AGENTS"};

Vec2 at(const Walkthrough &walk, float x, float y) {
    return {walk.viewport().x * x, walk.viewport().y * y};
}

void record_ui_clip(Stage &stage, const std::function<void(Walkthrough &, ClipRecorder &)> &script) {
    ClipRecorder recorder(stage.clip_directory(), keep_every, Stage::clip_fps);
    Walkthrough walk(stage.runtime(), [&](const Canvas &frame) { recorder.record(frame); });
    script(walk, recorder);
    if (recorder.written() < 2)
        throw std::runtime_error("The clip " + stage.clip_directory().filename().string() +
                                 " recorded fewer than two frames");
}

void start_demo(Walkthrough &walk, demo::Scenario scenario) {
    walk.click_menu_card(0);
    walk.click_listed_card(launcher::demo_card(scenario));
    walk.wait(0.2);
    const auto *running = walk.in_menu() ? nullptr : dynamic_cast<demo::Session *>(&walk.session());
    if (!running || running->application().simulation().scenario() != scenario)
        throw std::runtime_error(
            "The clip did not start Demo " + std::string(demo::scenario_label(scenario)) + " but " +
            (walk.in_menu()
                 ? "stayed in the menu at " + std::string(walk.menu().row_name(walk.menu().selected()))
                 : walk.session().title()));
}

const demo::Application &demo_application(Walkthrough &walk) {
    return dynamic_cast<demo::Session &>(walk.session()).application();
}

Vec2 nearest_demo_agent(Walkthrough &walk, Vec2 near) {
    const auto &scene = demo_application(walk).simulation();
    std::optional<Vec2> best;
    for (const auto &agent : scene.population().agents()) {
        if (!agent.active())
            continue;
        const Vec2 point = walk.camera().world_to_screen(scene.bodies().world().body(agent.body()).position);
        if (!best || kinetra::length(point - near) < kinetra::length(*best - near))
            best = point;
    }
    return best.value_or(near);
}

void require_selection(Walkthrough &walk, bool selected, std::string_view what) {
    if (bool(demo_application(walk).simulation().selection().home()) != selected)
        throw std::runtime_error("The inspector clip " + std::string(what));
}

void rest(Walkthrough &walk) {
    walk.move_to(at(walk, rest_x, rest_y));
}

Vec2 inspector_close_button(Walkthrough &walk, bool frame_times) {
    const auto snapshot = demo::inspect_agent(demo_application(walk).simulation());
    if (!snapshot)
        throw std::runtime_error("The inspector clip has no selected agent to close");
    const auto area = kinetra::inspector_area(kinetra::DebugMenu{}, walk.viewport(), frame_times,
                                              kinetra_lab::statistics_space);
    const auto bounds = kinetra::InspectorView{}.bounds(*snapshot, area);
    return {bounds.max.x - inspector_close_inset, bounds.min.y + inspector_close_inset};
}

void click_rows(Walkthrough &walk, std::initializer_list<std::string_view> labels) {
    for (const auto label : labels) {
        walk.click_row(label);
        walk.pause(0.1, 0.2);
    }
}
}

void ui_launcher(Stage &stage) {
    record_ui_clip(stage, [](Walkthrough &walk, ClipRecorder &recorder) {
        recorder.start();
        walk.wait(0.5);
        const auto menu = walk.menu_layout();
        for (const std::size_t card : {std::size_t{3}, std::size_t{2}, std::size_t{1}, std::size_t{0}}) {
            walk.move_to(menu.card(card).center());
            walk.pause(0.3, 0.45);
        }
        walk.click();
        walk.wait(0.5);
        constexpr auto page_size = kinetra::MenuLayout::page_size;
        while (walk.menu().page() != 0) {
            walk.click_menu_page(false);
            walk.pause(0.3, 0.45);
        }
        const auto scenes = walk.menu_layout();
        for (const auto scenario : {demo::Scenario::gravity, demo::Scenario::maze}) {
            const auto card = launcher::demo_card(scenario);
            const auto point = scenes.card(card % page_size).center();
            walk.move_to({point.x, 1});
            walk.move_to(point);
            if (walk.menu().row_name(walk.menu().selected()) != demo::scenario_label(scenario))
                throw std::runtime_error("The clip's pointer is not on " +
                                         std::string(demo::scenario_label(scenario)));
            walk.pause(0.3, 0.45);
        }
        walk.click_listed_card(launcher::demo_card(demo::Scenario::doorway));
        walk.wait(1.6);
        walk.open_settings(demo_sim_lines, demo_debug_lines);
        walk.pause(0.4, 0.6);
        walk.click_settings_action(SettingsOverlay::leave_x);
        const auto &page = walk.menu();
        if (!walk.in_menu() || !page.configuring() ||
            page.row_name(page.selected()) != demo::scenario_label(demo::Scenario::doorway))
            throw std::runtime_error("SCENARIOS did not return to Demo's page with DOORWAY selected");
        walk.wait(1.0);
        walk.click_menu_button(kinetra::FooterButton::launcher);
        if (!walk.in_menu() || page.configuring())
            throw std::runtime_error("LAUNCHER did not return to the launcher's list");
        walk.wait(1.0);
    });
}

void ui_settings(Stage &stage) {
    record_ui_clip(stage, [](Walkthrough &walk, ClipRecorder &recorder) {
        start_demo(walk, demo::Scenario::doorway);
        rest(walk);
        recorder.start();
        walk.wait(0.6);
        walk.open_settings(demo_sim_lines, demo_debug_lines);
        walk.pause(0.4, 0.6);
        walk.click_setting("STATISTICS");
        walk.wait(0.6);
        walk.click_setting("STATISTICS");
        walk.pause();
        for (const auto section : {"SIM CONTROLS", "DEBUG CONTROLS"}) {
            walk.click_setting(section);
            walk.wait(1.1);
            walk.click_setting(section);
            walk.pause();
        }
        walk.click_settings_action(SettingsOverlay::resume_x);
        walk.wait(0.8);
    });
}

void ui_debug_menu(Stage &stage) {
    record_ui_clip(stage, [](Walkthrough &walk, ClipRecorder &recorder) {
        start_demo(walk, demo::Scenario::doorway);
        rest(walk);
        recorder.start();
        walk.wait(0.5);
        walk.toggle_debug_menu();
        walk.pause(0.4, 0.6);
        walk.step_row("UPS", true);
        walk.wait(0.8);
        walk.click_row("MOTION");
        walk.pause();
        walk.step_row("MAX SPEED", true, 3);
        walk.wait(0.6);
        click_rows(walk, {"AVOIDANCE", "LEGACY"});
        walk.wait(1.0);
        click_rows(walk, {"AVOIDANCE", "RECIPROCAL"});
        walk.click_row("LAYERS");
        walk.wait(0.8);
        rest(walk);
        walk.toggle_debug_menu();
        walk.wait(0.8);
    });
}

void ui_inspector(Stage &stage) {
    record_ui_clip(stage, [](Walkthrough &walk, ClipRecorder &recorder) {
        start_demo(walk, demo::Scenario::doorway);
        walk.wait(0.6);
        rest(walk);
        recorder.start();
        walk.wait(0.4);
        walk.click_on([&] { return nearest_demo_agent(walk, at(walk, .4f, .45f)); });
        require_selection(walk, true, "selected no agent");
        walk.wait(1.4);
        walk.open_settings(demo_sim_lines, demo_debug_lines);
        walk.pause();
        walk.click_setting("FRAME TIMES");
        walk.pause();
        walk.click_settings_action(SettingsOverlay::resume_x);
        walk.wait(1.4);
        walk.click_on([&] { return nearest_demo_agent(walk, at(walk, .62f, .55f)); });
        walk.wait(1.6);
        walk.click_at(inspector_close_button(walk, true));
        require_selection(walk, false, "did not close the inspector with its X");
        walk.wait(0.8);
    });
}

void ui_debug_layers(Stage &stage) {
    record_ui_clip(stage, [](Walkthrough &walk, ClipRecorder &recorder) {
        start_demo(walk, demo::Scenario::terrain);
        walk.toggle_debug_menu();
        click_rows(walk, {"AGENTS", "WANDER", "ROUTE", "LAYERS"});
        walk.wait(1.5);
        recorder.start();
        walk.wait(0.3);
        for (const auto layer : demo_layers) {
            walk.click_row(layer);
            walk.pause(0.15, 0.25);
        }
        walk.wait(0.4);
        for (const auto layer : demo_layers) {
            walk.click_row(layer);
            walk.pause(0.1, 0.15);
        }
        walk.click_row("HOME RANGE");
        walk.wait(0.6);
        rest(walk);
        walk.scroll(-4);
        walk.wait(0.6);
    });
}
}
