#include "capture/scenes/scenes.h"

#include "capture/scenes/busy_stretch.h"
#include "capture/scenes/film.h"
#include "capture/scenes/film_takes.h"
#include "capture/scenes/reversi.h"
#include "capture/scenes/shorts.h"
#include "capture/scenes/showcase.h"
#include "capture/scenes/style.h"
#include "capture/scenes/ui_clips.h"
#include "capture/stage.h"

#include "demo/application.h"
#include "demo/scenario.h"
#include "dotio/presentation/scripted_player.h"
#include "i4sim/blueprint/blueprint.h"
#include "launcher/applications.h"

#include <kinetra/runtime/launcher.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra_lab/debug.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>

namespace capture {
std::filesystem::path output_subdirectory(Gallery gallery) {
    return gallery == Gallery::kinetra ? "kinetra" : "";
}

void apply_menu_click(std::span<const kinetra::DebugEntry> menu, std::string_view label,
                      std::string_view application) {
    std::size_t row{};
    try {
        row = kinetra_lab::debug_row(kinetra::debug_row_labels(menu), label);
    } catch (const std::runtime_error &error) {
        throw std::runtime_error("The " + std::string(application) + " debug menu changed: " + error.what());
    }
    if (!menu[row].action)
        throw std::runtime_error("The " + std::string(application) + " debug menu changed: row '" +
                                 std::string(label) + "' has no action");
    menu[row].action();
}

namespace {
using kinetra::Key;
using kinetra::Vec2;
using launcher::Variant;

constexpr int shot_width = 1920, shot_height = 1080, clip_width = 960, clip_height = 540;
constexpr int clip_frames = 60;
constexpr int demo_gravity_frames = 120, demo_maze_frames = 480, demo_doorway_frames = 120,
              demo_corridor_frames = 204, demo_crossing_frames = 165, demo_circle_frames = 144,
              demo_bottleneck_frames = 204, demo_free_frames = 180;
constexpr int long_clip_frames = 180;
constexpr int clip_fps = Stage::clip_fps;
constexpr double warm_up_seconds = 2, dotio_warm_up_seconds = 8;
constexpr int steps_per_second = clip_fps * Stage::steps_per_frame;
constexpr int long_clip_steps = long_clip_frames * Stage::steps_per_frame;
constexpr int i4sim_search_seconds = 150;
constexpr float dotio_debug_zoom_out = -3, dotio_debug_clip_zoom_out = -9;
constexpr int dotio_fight_wait_seconds = 20;
constexpr int dotio_recovery_wait_seconds = 60;
constexpr float dotio_recovery_margin = 0.2f;

constexpr float dotio_end_health = 10;
constexpr int dotio_end_wait_seconds = 60;
constexpr double dotio_end_lead_seconds = 1.5;
constexpr double dotio_end_after_seconds = 4, dotio_film_after_seconds = 6.5;

Vec2 at(const Stage &stage, float x, float y) {
    return {stage.viewport().x * x, stage.viewport().y * y};
}

void menu_frame(Stage &stage, kinetra::LaunchMenu &menu, const kinetra::Input &input) {
    menu.update(input, stage.viewport());
    menu.advance(1.0 / clip_fps, stage.runtime().theme().motion);
}

void write_settled_menu(Stage &stage, kinetra::LaunchMenu &menu, kinetra::SyntheticInput &input) {
    for (int frame = 0; frame < clip_fps; ++frame)
        menu_frame(stage, menu, input.next_frame());
    menu.draw(stage.runtime());
    stage.write_frame();
}

void launcher_menu(Stage &stage, std::initializer_list<std::size_t> cards = {}) {
    kinetra::LaunchMenu menu(launcher_choices());
    kinetra::SyntheticInput input;
    input.move_to(stage.viewport() - Vec2{2, 2});
    menu_frame(stage, menu, input.next_frame());
    for (const auto card : cards) {
        while (menu.selected() != card)
            menu_frame(stage, menu, input.tap(Key::right).next_frame());
        menu_frame(stage, menu, input.tap(Key::enter).next_frame());
    }
    write_settled_menu(stage, menu, input);
}

constexpr std::size_t row(Variant variant) {
    return static_cast<std::size_t>(variant);
}

void launcher_page(Stage &stage) {
    kinetra::LaunchMenu menu(launcher_choices());
    kinetra::SyntheticInput input;
    input.move_to(menu.layout(stage.viewport()).card(row(Variant::demo)).center());
    write_settled_menu(stage, menu, input);
}

void launcher_demo_scenarios(Stage &stage) {
    launcher_menu(stage, {row(Variant::demo)});
}

void launcher_difficulty(Stage &stage) {
    launcher_menu(stage, {row(Variant::dotio)});
}

void launcher_evo(Stage &stage) {
    launcher_menu(stage, {row(Variant::evo)});
}

void demo_walk(Stage &stage, int frame) {
    const bool click = frame == 0 || frame == clip_frames / 2;
    if (click)
        stage.aim(frame == 0 ? at(stage, .72f, .38f) : at(stage, .32f, .66f));
    stage.hold_button(click);
}

void demo_start(Stage &stage, bool debug) {
    stage.start(Variant::demo);
    if (!debug)
        stage.toggle_setting("DEBUG MODE");
    stage.wait(warm_up_seconds);
}

void demo(Stage &stage) {
    demo_start(stage, false);
    stage.shot();
}

void demo_debug(Stage &stage) {
    demo_start(stage, true);
    stage.toggle_debug_menu();
    stage.click_debug_label(demo_motion_click);
    stage.point_at(stage.viewport() - Vec2{2, 2});
    stage.shot();
}

constexpr float aids_zoom_in = 6;
constexpr int aids_step_limit = 3600;

void demo_aids(Stage &stage) {
    demo_start(stage, true);
    stage.scroll(aids_zoom_in);
    stage.toggle_debug_menu();
    stage.click_debug_label("SIMULATION");
    stage.click_debug_label("LAYERS");
    stage.click_debug_label("AIDS");
    const auto &camera = stage.runtime().camera;
    const auto &scene = stage.demo().simulation();
    std::optional<kinetra::BodyHandle> nearest;
    for (const auto &agent : scene.population().agents())
        if (agent.active() &&
            (!nearest || distance(scene.bodies().world().body(agent.body()).position, camera.position) <
                             distance(scene.bodies().world().body(*nearest).position, camera.position)))
            nearest = agent.body();
    if (!nearest)
        throw std::runtime_error("Scene demo-aids found no awake agent");
    stage.click(camera.world_to_screen(scene.bodies().world().body(*nearest).position));
    if (!scene.selected_body())
        throw std::runtime_error("Scene demo-aids selected no agent");
    stage.wait(3);
    for (int step = 0;; ++step) {
        const auto selected = scene.selected_body();
        const auto *aids = selected ? scene.record().aids(*selected) : nullptr;
        if (aids && aids->encounter)
            break;
        if (!selected || step == aids_step_limit)
            throw std::runtime_error("Scene demo-aids saw no encounter of the selected agent");
        stage.step();
    }
    stage.point_at(stage.viewport() - Vec2{2, 2});
    stage.shot();
}

constexpr Vec2 demo_maze_goal{16, 8};

void demo_scenario_clip(Stage &stage, demo::Scenario scenario, int frames) {
    stage.start(Variant::demo, static_cast<std::size_t>(scenario));
    stage.step();
    const bool maze = scenario == demo::Scenario::maze;
    stage.record(frames, [&](int frame) {
        if (maze && frame == 0)
            stage.aim(stage.runtime().camera.world_to_screen(demo_maze_goal));
        stage.hold_button(maze && frame == 0);
        if (maze && frame == 1 && !stage.demo().simulation().walker().goal())
            throw std::runtime_error("The Maze clip's click gave the player no goal");
    });
    if (maze && stage.demo().simulation().walker().goal())
        throw std::runtime_error("The Maze clip ended before the player reached its goal");
}

void demo_clip(Stage &stage) {
    demo_start(stage, false);
    stage.record(clip_frames, [&](int frame) { demo_walk(stage, frame); });
}

void demo_debug_clip(Stage &stage) {
    demo_start(stage, true);
    stage.record(clip_frames, [&](int frame) { demo_walk(stage, frame); });
}

double clip_seconds(int frame) {
    return double(frame) / clip_fps;
}

void dotio_shoot(Stage &stage, int frame) {
    const auto aim = dotio::scripted_aim(stage.dotio(), stage.runtime().camera);
    if (aim)
        stage.aim(*aim);
    stage.hold_button(aim && dotio::scripted_fire(clip_seconds(frame)));
}

void dotio_play(Stage &stage, int frame) {
    stage.hold({dotio::scripted_walk(clip_seconds(frame))});
    dotio_shoot(stage, frame);
}

void dotio_sidestep(Stage &stage, int frame) {
    constexpr int period = 2 * clip_fps, step = clip_fps / 2;
    const int leg = frame / period;
    if (frame % period < step)
        stage.hold({dotio::scripted_walk(leg)});
    else
        stage.hold({});
}

void dotio_debug_view(Stage &stage, float notches) {
    stage.toggle_debug_menu();
    for (const auto label : dotio_debug_clicks)
        stage.click_debug_label(label);
    stage.point_at(at(stage, .7f, .5f));
    stage.scroll(notches);
}

constexpr int dotio_warm_up_frames = static_cast<int>(dotio_warm_up_seconds * clip_fps);

void dotio_start(Stage &stage, bool debug) {
    stage.start_dotio();
    if (debug)
        dotio_debug_view(stage, dotio_debug_zoom_out);
    stage.point_at(at(stage, .7f, .45f));
    stage.play(dotio_warm_up_frames, [&](int frame) { dotio_play(stage, frame); });
}

bool dotio_fight_in_view(Stage &stage) {
    if (!dotio::scripted_target(stage.dotio(), stage.runtime().camera))
        return false;
    for (auto &bolt : stage.dotio().simulation().get_bolts())
        if (bolt.is_active)
            return true;
    return false;
}

void dotio_shot(Stage &stage) {
    stage.play_until(
        dotio_fight_wait_seconds * clip_fps,
        [&](int frame) { dotio_play(stage, dotio_warm_up_frames + frame); },
        [&] { return dotio_fight_in_view(stage); });
    stage.point_at(stage.viewport() - Vec2{2, 2});
    stage.shot();
}

void dotio(Stage &stage) {
    dotio_start(stage, false);
    dotio_shot(stage);
}

void dotio_debug(Stage &stage) {
    dotio_start(stage, true);
    dotio_shot(stage);
}

void dotio_aids(Stage &stage) {
    stage.start_dotio();
    stage.toggle_debug_menu();
    stage.click_debug_label("SIMULATION");
    stage.click_debug_label("LAYERS");
    stage.click_debug_label("AIDS");
    stage.point_at(at(stage, .7f, .45f));
    stage.play(dotio_warm_up_frames, [&](int frame) { dotio_play(stage, frame); });
    auto &application = stage.dotio();
    const auto player = application.simulation().get_player().body.position;
    const dotio::Enemy *nearest = nullptr;
    for (const auto &enemy : application.simulation().get_enemies())
        if (enemy.is_active && !enemy.frozen &&
            (!nearest || distance(enemy.body.position, player) < distance(nearest->body.position, player)))
            nearest = &enemy;
    if (!nearest)
        throw std::runtime_error("Scene dotio-aids found no awake enemy");
    application.select_enemy(dotio::to_world(nearest->body.position));
    application.camera_locked = true;
    stage.wait(3);
    if (!application.selected_enemy())
        throw std::runtime_error("Scene dotio-aids lost its enemy");
    stage.point_at(stage.viewport() - Vec2{2, 2});
    stage.shot();
}

void dotio_settings(Stage &stage) {
    stage.start(Variant::dotio);
    stage.wait(warm_up_seconds);
    stage.open_settings();
    stage.click_setting("SIM CONTROLS");
    stage.point_at(stage.viewport() - Vec2{2, 2});
    stage.shot();
}

void dotio_clip(Stage &stage) {
    dotio_start(stage, false);
    stage.record(clip_frames, [&](int frame) { dotio_play(stage, dotio_warm_up_frames + frame); });
}

Vec2 shown_center(const Stage &stage, std::string_view card, std::string_view scene) {
    for (const auto &entry : stage.explained().entries())
        if (!entry.world && entry.card == card)
            return entry.rect.center();
    throw std::runtime_error("Scene " + std::string(scene) + " found no " + std::string(card));
}

void dotio_hud_grips(Stage &stage) {
    constexpr std::string_view scene = "dotio-hud-grips-clip";
    dotio_start(stage, false);
    struct Part {
        std::string_view card;
        std::optional<Vec2> to;
        int frames;
    };
    const int drag_frames = clip_fps * 3 / 2, press_frames = clip_fps * 2 / 3;
    const Part parts[]{{"", std::nullopt, clip_fps / 2},
                       {"dotio.hud.map_grip", at(stage, .08f, .55f), drag_frames},
                       {"dotio.hud.map_opacity", std::nullopt, press_frames},
                       {"dotio.hud.map_opacity", std::nullopt, press_frames},
                       {"dotio.hud.bars_grip", at(stage, .38f, .2f), drag_frames},
                       {"dotio.hud.bars_opacity", std::nullopt, press_frames},
                       {"dotio.hud.map_minimize", std::nullopt, press_frames},
                       {"", std::nullopt, clip_fps}};
    int total = 0;
    for (const auto &part : parts)
        total += part.frames;
    Vec2 from{};
    stage.record(total, [&](int frame) {
        const Part *part = parts;
        while (frame >= part->frames) {
            frame -= part->frames;
            ++part;
        }
        if (part->card.empty()) {
            stage.hold_button(false);
            return;
        }
        if (frame == 0)
            from = shown_center(stage, part->card, scene);
        if (part->to) {
            const float done = std::min(1.f, static_cast<float>(frame) / static_cast<float>(clip_fps));
            stage.aim(from + (*part->to - from) * done);
            stage.hold_button(frame < clip_fps + 2);
        } else {
            stage.aim(from);
            stage.hold_button(frame == 0);
        }
    });
}

void dotio_debug_clip(Stage &stage) {
    stage.start_dotio();
    dotio_debug_view(stage, dotio_debug_clip_zoom_out);
    stage.toggle_debug_menu();
    const int limit = dotio_recovery_wait_seconds * clip_fps;
    const float margin = stage.viewport().y * dotio_recovery_margin;
    const auto recovering = [&] {
        return dotio::recovery_in_view(stage.dotio(), stage.runtime().camera, margin);
    };
    const int waited = stage.play_until(limit, [&](int frame) { dotio_sidestep(stage, frame); }, recovering);
    if (!recovering())
        std::cerr << "kinetra_capture: no Dotio enemy recovered within " << dotio_recovery_wait_seconds
                  << " s; dotio-debug-clip shows none at its start\n";
    stage.record(long_clip_frames, [&](int frame) {
        dotio_sidestep(stage, waited + frame);
        dotio_shoot(stage, waited + frame);
    });
}

void dotio_end_screen(Stage &stage, double after_seconds) {
    const int rate = stage.frames_per_second();
    const int pictures = rate / clip_fps;
    const int warm_up = dotio_warm_up_frames * pictures;
    const auto start = [&] {
        stage.start_dotio();
        stage.dotio().simulation().set_after_death(dotio::AfterDeath::wait);
        auto &player = stage.dotio().simulation().get_player();
        player.health = std::min(player.health, dotio_end_health);
        stage.point_at(at(stage, .7f, .45f));
        stage.play(warm_up, [&](int frame) {
            if (frame % pictures == 0)
                dotio_play(stage, frame / pictures);
        });
    };
    const auto play = [&](int frame) {
        if (frame % pictures == 0)
            dotio_play(stage, dotio_warm_up_frames + (frame / pictures));
    };
    const auto over = [&stage] { return stage.dotio().simulation().round_over() != nullptr; };
    start();
    const int death = stage.play_until(dotio_end_wait_seconds * rate, play, over);
    if (!over())
        throw std::runtime_error("dotio-end-screen-clip: the player did not die within " +
                                 std::to_string(dotio_end_wait_seconds) + " s");
    start();
    const int lead = std::min(death, static_cast<int>(dotio_end_lead_seconds * rate));
    stage.play(death - lead, play);
    stage.record(lead + static_cast<int>(after_seconds * rate), [&](int frame) {
        if (frame < lead)
            play(death - lead + frame);
        else
            stage.hold({});
    });
}

enum class I4simView {
    normal,
    debug,
    debug_with_layers,
};

int i4sim_busy_start() {
    const auto driving = driving_movers(i4sim::default_blueprint_directory() / i4sim_capture_blueprint,
                                        i4sim_search_seconds * steps_per_second);
    return busiest_window_start(driving, long_clip_steps, steps_per_second);
}

void i4sim_load(Stage &stage, std::string_view blueprint, I4simView view) {
    stage.start_i4sim(blueprint);
    stage.toggle_debug_menu();
    for (const auto label : i4sim_motion_clicks)
        stage.click_debug_label(label);
    if (view == I4simView::debug_with_layers)
        stage.click_debug_label(i4sim_layers_click);
    else
        stage.toggle_debug_menu();
    stage.point_at(stage.viewport() - Vec2{2, 2});
}

void i4sim_run(Stage &stage, I4simView view) {
    stage.press(Key::space);
    if (view == I4simView::normal)
        stage.toggle_setting("DEBUG MODE");
    if (const std::string status = stage.status(); !status.ends_with("| RUNNING"))
        throw std::runtime_error("i4sim's floor does not run after Space: " + status);
}

void i4sim_start(Stage &stage, I4simView view, int into) {
    i4sim_load(stage, i4sim_capture_blueprint, view);
    i4sim_run(stage, view);
    stage.steps(i4sim_busy_start() + into);
}

constexpr int i4sim_shot_steps = long_clip_steps / 2;

void i4sim(Stage &stage) {
    i4sim_start(stage, I4simView::normal, i4sim_shot_steps);
    stage.shot();
}

void i4sim_debug(Stage &stage) {
    i4sim_start(stage, I4simView::debug_with_layers, i4sim_shot_steps);
    stage.shot();
}

void i4sim_aids(Stage &stage) {
    i4sim_start(stage, I4simView::debug_with_layers, i4sim_shot_steps);
    for (const auto label :
         {"GRID", "PATHS", "VELOCITY", "FORCES", "BORDERS", "DETECTION", "AIDS", "SENSING", "ALL BODIES"})
        stage.click_debug_label(label);
    stage.wait(3);
    stage.point_at(stage.viewport() - Vec2{2, 2});
    stage.shot();
}

void no_input(int) {
}

void i4sim_clip(Stage &stage) {
    i4sim_start(stage, I4simView::normal, 0);
    stage.record(long_clip_frames, no_input);
}

void i4sim_debug_clip(Stage &stage) {
    i4sim_start(stage, I4simView::debug, 0);
    stage.record(long_clip_frames, no_input);
}

void i4sim_showcase(Stage &stage, std::string_view scene) {
    const auto file = std::filesystem::path("showcase") / (std::string(scene) + ".json");
    stage.start_i4sim(file.string());
    const int frames =
        showcase_cycle_steps(i4sim::default_blueprint_directory() / file) / Stage::steps_per_frame;
    stage.step();
    stage.record(frames, no_input);
}

using Clicks = std::initializer_list<std::string_view>;

void study_demo(Stage &stage, Clicks clicks) {
    demo_start(stage, true);
    stage.toggle_debug_menu();
    stage.click_debug_label("SIMULATION");
    stage.click_debug_label("LAYERS");
    for (const auto label : clicks)
        stage.click_debug_label(label);
    stage.point_at(stage.viewport() - Vec2{2, 2});
    stage.shot();
}

constexpr double study_bottleneck_seconds = 5;
constexpr float study_bottleneck_zoom_in = 4;

void study_demo_bottleneck(Stage &stage) {
    stage.start(Variant::demo, static_cast<std::size_t>(demo::Scenario::bottleneck));
    stage.scroll(study_bottleneck_zoom_in);
    stage.wait(study_bottleneck_seconds);
    stage.shot();
}

void study_settings(Stage &stage) {
    stage.open_settings();
    stage.point_at(stage.viewport() - Vec2{2, 2});
    stage.shot();
}

void study_demo_settings(Stage &stage) {
    demo_start(stage, false);
    study_settings(stage);
}

void study_dotio(Stage &stage, Clicks clicks) {
    stage.start_dotio();
    stage.toggle_debug_menu();
    stage.click_debug_label("INVULNERABLE");
    stage.click_debug_label("LAYERS");
    for (const auto label : clicks)
        stage.click_debug_label(label);
    stage.point_at(at(stage, .7f, .5f));
    stage.scroll(dotio_debug_clip_zoom_out);
    stage.point_at(at(stage, .7f, .45f));
    stage.play(dotio_warm_up_frames, [&](int frame) { dotio_play(stage, frame); });
    dotio_shot(stage);
}

void study_i4sim(Stage &stage, Clicks clicks) {
    i4sim_start(stage, I4simView::debug_with_layers, i4sim_shot_steps);
    for (const auto label : clicks)
        stage.click_debug_label(label);
    stage.point_at(stage.viewport() - Vec2{2, 2});
    stage.shot();
}

void study_i4sim_settings(Stage &stage) {
    i4sim_start(stage, I4simView::normal, i4sim_shot_steps);
    study_settings(stage);
}

constexpr double study_evo_seconds = 90;

void study_evo(Stage &stage) {
    stage.start(Variant::evo, static_cast<std::size_t>(launcher::EvoHabitat::one_line));
    stage.wait(study_evo_seconds);
    stage.shot();
}

void study_evo_debug(Stage &stage) {
    stage.start(Variant::evo, static_cast<std::size_t>(launcher::EvoHabitat::one_line));
    stage.wait(study_evo_seconds);
    stage.toggle_debug_menu();
    stage.click_debug_label("LAYERS");
    stage.point_at(stage.viewport() - Vec2{2, 2});
    stage.shot();
}

Scene shot(std::string_view name, void (*script)(Stage &)) {
    return {name, SceneKind::screenshot, shot_width, shot_height, script};
}

Scene clip(std::string_view name, void (*script)(Stage &)) {
    return {name, SceneKind::clip, clip_width, clip_height, script};
}

Scene study(std::string_view name, void (*script)(Stage &)) {
    return {name, SceneKind::screenshot, shot_width, shot_height, script, Gallery::study};
}

Scene ui_clip(std::string_view name, void (*script)(Stage &)) {
    return {name, SceneKind::clip, clip_width, clip_height, script, Gallery::kinetra};
}
}

const std::vector<Scene> &scenes() {
    static const std::vector<Scene> all = [] {
        std::vector<Scene> list{
            shot("launcher", launcher_page),
            shot("launcher-demo-scenarios", launcher_demo_scenarios),
            shot("launcher-difficulty", launcher_difficulty),
            shot("launcher-evo", launcher_evo),
            shot("demo", demo),
            shot("demo-debug", demo_debug),
            shot("demo-aids", demo_aids),
            clip("demo-clip", demo_clip),
            clip("demo-debug-clip", demo_debug_clip),
            clip("demo-gravity-clip",
                 [](Stage &stage) {
                     demo_scenario_clip(stage, demo::Scenario::gravity, demo_gravity_frames);
                 }),
            clip("demo-maze-clip",
                 [](Stage &stage) { demo_scenario_clip(stage, demo::Scenario::maze, demo_maze_frames); }),
            clip("demo-doorway-clip",
                 [](Stage &stage) {
                     demo_scenario_clip(stage, demo::Scenario::doorway, demo_doorway_frames);
                 }),
            clip("demo-corridor-clip",
                 [](Stage &stage) {
                     demo_scenario_clip(stage, demo::Scenario::corridor, demo_corridor_frames);
                 }),
            clip("demo-crossing-clip",
                 [](Stage &stage) {
                     demo_scenario_clip(stage, demo::Scenario::crossing, demo_crossing_frames);
                 }),
            clip("demo-circle-clip",
                 [](Stage &stage) { demo_scenario_clip(stage, demo::Scenario::circle, demo_circle_frames); }),
            clip("demo-bottleneck-clip",
                 [](Stage &stage) {
                     demo_scenario_clip(stage, demo::Scenario::bottleneck, demo_bottleneck_frames);
                 }),
            clip("demo-chaos-clip",
                 [](Stage &stage) { demo_scenario_clip(stage, demo::Scenario::chaos, demo_free_frames); }),
            clip("demo-fleet-clip",
                 [](Stage &stage) { demo_scenario_clip(stage, demo::Scenario::fleet, demo_free_frames); }),
            clip("demo-swarm-clip",
                 [](Stage &stage) { demo_scenario_clip(stage, demo::Scenario::swarm, demo_free_frames); }),
            shot("dotio", dotio),
            shot("dotio-debug", dotio_debug),
            shot("dotio-settings", dotio_settings),
            shot("dotio-aids", dotio_aids),
            clip("dotio-clip", dotio_clip),
            clip("dotio-debug-clip", dotio_debug_clip),
            {"dotio-end-screen-clip", SceneKind::clip, clip_width, clip_height,
             [](Stage &stage) { dotio_end_screen(stage, dotio_end_after_seconds); }, Gallery::style},
            {"dotio-hud-grips-clip", SceneKind::clip, clip_width, clip_height, dotio_hud_grips,
             Gallery::style},
            shot("i4sim", i4sim),
            shot("i4sim-debug", i4sim_debug),
            shot("i4sim-aids", i4sim_aids),
            clip("i4sim-clip", i4sim_clip),
            clip("i4sim-debug-clip", i4sim_debug_clip),
            clip("i4sim-showcase-junction-crossing-clip",
                 [](Stage &stage) { i4sim_showcase(stage, "junction-crossing"); }),
            clip("i4sim-showcase-corridor-passing-clip",
                 [](Stage &stage) { i4sim_showcase(stage, "corridor-passing"); }),
            clip("i4sim-showcase-corridor-recovery-clip",
                 [](Stage &stage) { i4sim_showcase(stage, "corridor-recovery"); }),
            clip("i4sim-showcase-predictive-passing-clip",
                 [](Stage &stage) { i4sim_showcase(stage, "predictive-passing"); }),
            clip("i4sim-showcase-h-crossing-clip", [](Stage &stage) { i4sim_showcase(stage, "h-crossing"); }),
            clip("i4sim-showcase-make-way-clip", [](Stage &stage) { i4sim_showcase(stage, "make-way"); }),
            ui_clip("ui-launcher", ui_launcher),
            ui_clip("ui-settings", ui_settings),
            ui_clip("ui-debug-menu", ui_debug_menu),
            ui_clip("ui-inspector", ui_inspector),
            ui_clip("ui-debug-layers", ui_debug_layers),
        };
        const auto reversi = reversi_scenes();
        list.insert(list.end(), reversi.begin(), reversi.end());
        const auto shorts = short_scenes();
        list.insert(list.end(), shorts.begin(), shorts.end());
        const Scene study_list[]{
            study("study-demo-layers-off", [](Stage &stage) { study_demo(stage, {"VELOCITY", "PATHS"}); }),
            study("study-demo-velocity", [](Stage &stage) { study_demo(stage, {"PATHS"}); }),
            study("study-demo-forces",
                  [](Stage &stage) { study_demo(stage, {"VELOCITY", "PATHS", "FORCES"}); }),
            study("study-demo-paths", [](Stage &stage) { study_demo(stage, {"VELOCITY"}); }),
            study("study-demo-shapes",
                  [](Stage &stage) {
                      study_demo(stage,
                                 {"VELOCITY", "PATHS", "COLLISION SHAPES", "ACTIVE AGENTS", "HOME RANGE"});
                  }),
            study("study-demo-bottleneck", study_demo_bottleneck),
            study("study-demo-settings", study_demo_settings),
            study("study-dotio-velocity-forces",
                  [](Stage &stage) { study_dotio(stage, {"VELOCITY", "FORCES"}); }),
            study("study-dotio-paths",
                  [](Stage &stage) {
                      study_dotio(stage, {"PATHS", "WANDER", "PURSUE", "KAMIKAZE", "RECOVERY"});
                  }),
            study("study-dotio-states",
                  [](Stage &stage) {
                      study_dotio(stage, {"COLLISION SHAPES", "ACTIVE AGENTS", "AI STATES", "HIDING HITS"});
                  }),
            study("study-i4sim-layers-off",
                  [](Stage &stage) {
                      study_i4sim(stage, {"GRID", "PATHS", "VELOCITY", "FORCES", "BORDERS", "DETECTION"});
                  }),
            study("study-i4sim-grid-heatmap",
                  [](Stage &stage) {
                      study_i4sim(stage, {"PATHS", "VELOCITY", "FORCES", "BORDERS", "DETECTION", "HEATMAP"});
                  }),
            study("study-i4sim-paths",
                  [](Stage &stage) {
                      study_i4sim(stage, {"GRID", "VELOCITY", "FORCES", "BORDERS", "DETECTION"});
                  }),
            study("study-i4sim-forces",
                  [](Stage &stage) { study_i4sim(stage, {"GRID", "PATHS", "BORDERS", "DETECTION"}); }),
            study("study-i4sim-borders",
                  [](Stage &stage) {
                      study_i4sim(stage, {"GRID", "PATHS", "VELOCITY", "FORCES", "CONTACT SHAPES"});
                  }),
            study("study-i4sim-settings", study_i4sim_settings),
            study("study-evo", study_evo),
            study("study-evo-debug", study_evo_debug),
        };
        list.insert(list.end(), std::begin(study_list), std::end(study_list));
        const auto styles = style_scenes();
        list.insert(list.end(), styles.begin(), styles.end());
        const auto films = film_scenes();
        list.insert(list.end(), films.begin(), films.end());
        list.push_back({"film-end-screen-clip", SceneKind::clip, 1280, 720,
                        [](Stage &stage) {
                            stage.film();
                            dotio_end_screen(stage, dotio_film_after_seconds);
                        },
                        Gallery::film});
        const auto takes = film_takes();
        list.insert(list.end(), takes.begin(), takes.end());
        return list;
    }();
    return all;
}

std::vector<const Scene *> select_scenes(std::span<const std::string> names) {
    std::vector<const Scene *> selected;
    if (names.empty()) {
        for (const auto &scene : scenes())
            if (in_docs_media(scene.gallery))
                selected.push_back(&scene);
        return selected;
    }
    for (const auto &name : names) {
        const auto found = std::find_if(scenes().begin(), scenes().end(),
                                        [&](const Scene &scene) { return scene.name == name; });
        if (found == scenes().end())
            throw std::invalid_argument("Unknown scene '" + name + "'");
        selected.push_back(&*found);
    }
    return selected;
}
}
