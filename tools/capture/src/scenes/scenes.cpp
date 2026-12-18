#include "capture/scenes/scenes.h"

#include "capture/dotio_player.h"
#include "capture/scenes/busy_stretch.h"
#include "capture/scenes/launcher_cards.h"
#include "capture/scenes/shorts.h"
#include "capture/scenes/showcase.h"
#include "capture/scenes/style.h"
#include "capture/scenes/ui_clips.h"
#include "capture/stage.h"

#include "demo/application.h"
#include "demo/scenario.h"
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

/// Window size of a screenshot, and of a clip: clips are rendered at their final size, so
/// small text stays legible in the GIF.
constexpr int shot_width = 1920, shot_height = 1080, clip_width = 960, clip_height = 540;
/// Length of a clip in frames: four seconds at 15 frames per second.
constexpr int clip_frames = 60;
/// Lengths of the Demo scenario clips from their start: Gravity until its shapes rest (8 s),
/// Maze until the player has walked the route and stands at its goal (32 s). A scenario whose
/// groups turn together lasts its first leg and the pause, until the groups turn back, so
/// the GIF loops as the scenario repeats: Doorway 8 s, Corridor 13.6 s, Crossing 11 s, Circle
/// 9.6 s, Bottleneck 13.6 s. Chaos, Fleet and Swarm run 12 s: Fleet's formations meet once
/// and Swarm's lure crosses its pillar.
constexpr int demo_gravity_frames = 120, demo_maze_frames = 480, demo_doorway_frames = 120,
              demo_corridor_frames = 204, demo_crossing_frames = 165, demo_circle_frames = 144,
              demo_bottleneck_frames = 204, demo_free_frames = 180;
/// Length of the Dotio debug clip and the i4sim clips: twelve seconds. Long enough for a
/// Dotio enemy to run for shelter, reload and come back, and for an i4sim mover to cross
/// its floor at the session's own speed.
constexpr int long_clip_frames = 180;
/// Clip frames per second.
constexpr int clip_fps = Stage::clip_fps;
/// Seconds a session runs before it is captured, so agents and enemies are under way. Dotio's
/// enemies first have to find the player.
constexpr double warm_up_seconds = 2, dotio_warm_up_seconds = 8;
/// Steps of session time per second.
constexpr int steps_per_second = clip_fps * Stage::steps_per_frame;
/// Steps a long clip records.
constexpr int long_clip_steps = long_clip_frames * Stage::steps_per_frame;
/// Seconds of the captured i4sim floor that are searched for its busiest stretch. The floor
/// needs about a minute before most movers have work.
constexpr int i4sim_search_seconds = 150;
/// Wheel notches the Dotio debug scenes zoom out: the screenshot for a wider view of the
/// agents, the clip far enough to show the whole area the enemies spawn in.
constexpr float dotio_debug_zoom_out = -3, dotio_debug_clip_zoom_out = -9;
/// Longest a Dotio screenshot waits for an enemy in sight with a bolt on its way, in seconds.
constexpr int dotio_fight_wait_seconds = 20;
/// Longest the Dotio debug clip waits for an enemy to recover before it records anyway, in
/// seconds. A recovery needs nine shots at the player; it usually comes within twenty.
constexpr int dotio_recovery_wait_seconds = 60;
/// How far inside the window that enemy has to be, as a share of the window's height from
/// every edge: it runs for shelter, and from the edge it would leave the clip at once.
constexpr float dotio_recovery_margin = 0.2f;

/// dotio-end-screen-clip: the player's health after the warm-up, one arrow's worth (an arrow takes
/// 10), the longest it waits for the death, and the seconds the clip shows before and after it:
/// 1.3 s of slow-down and freeze, the fade, and the card.
constexpr float dotio_end_health = 10;
constexpr int dotio_end_wait_seconds = 60;
constexpr double dotio_end_lead_seconds = 1.5;
constexpr double dotio_end_after_seconds = 4;

/// A point at a fraction of the window, for clicks and aiming.
Vec2 at(const Stage &stage, float x, float y) {
    return {stage.viewport().x * x, stage.viewport().y * y};
}

// Launcher pages.

/// The launcher's menu after `cards`: each the card that Right focuses and Enter starts, from
/// the application list down, so {3} is Evo's page of worlds.
void launcher_menu(Stage &stage, std::initializer_list<std::size_t> cards = {}) {
    kinetra::LaunchMenu menu(launcher_choices());
    kinetra::SyntheticInput input;
    input.move_to(stage.viewport() - Vec2{2, 2});
    menu.update(input.next_frame(), stage.viewport());
    for (const auto card : cards) {
        while (menu.selected() != card)
            menu.update(input.tap(Key::right).next_frame(), stage.viewport());
        menu.update(input.tap(Key::enter).next_frame(), stage.viewport());
    }
    menu.draw(stage.runtime());
    stage.write_frame();
}

/// A variant's value is its row.
constexpr std::size_t row(Variant variant) {
    return static_cast<std::size_t>(variant);
}

void launcher_page(Stage &stage) {
    // The pointer rests on DEMO: its overlay grows over the card with the card's still.
    kinetra::LaunchMenu menu(launcher_choices());
    kinetra::SyntheticInput input;
    input.move_to(menu.layout(stage.viewport()).card(row(Variant::demo)).center());
    for (int frame = 0; frame < clip_fps; ++frame)
        menu.update(input.next_frame(), stage.viewport());
    menu.draw(stage.runtime());
    stage.write_frame();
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

// Demo: starts in Debug Mode with its default layers on; the normal view turns it off.

/// The player walks to a point on the right, then to one on the lower left: the button
/// goes down there for one frame.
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
    // The debug menu with its MOTION section: the values that can be tuned while it runs.
    stage.toggle_debug_menu();
    stage.click_debug_label(demo_motion_click);
    stage.point_at(stage.viewport() - Vec2{2, 2});
    stage.shot();
}

/// Wheel notches the aids screenshots zoom in, so one body and its neighbors fill the view.
constexpr float aids_zoom_in = 6;
/// Longest the aids screenshots run for an encounter, in steps: a minute.
constexpr int aids_step_limit = 3600;

/// Demo's AIDS for the agent nearest the middle of the view: its encounter, the velocity it
/// wants, its trail and what it senses, with the inspector on the right and LAYERS open.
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
    // Three seconds for a whole trail, then the first moment the agent answers a neighbor.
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

/// Where the Maze clip clicks, in world units: a cell across the labyrinth from the player,
/// so the route winds through it.
constexpr Vec2 demo_maze_goal{16, 8};

/// Records `frames` of Demo's `scenario` from its start, in Debug Mode as it starts. The
/// Maze clip clicks demo_maze_goal in its first frame, so the player walks the route, and
/// throws std::runtime_error when the click set no goal or the clip ended before the player
/// arrived: a missed click or a slower walk would otherwise leave a clip that stops halfway.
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

// Dotio: debug is opt-in; the debug view turns on Debug Mode and every visual row. The player
// is scripted against the world of the running session (dotio_player.h) instead of along a
// fixed timeline, so it reacts to the enemies it meets without knowing their moves ahead.

/// Aims the pointer at the enemy the scripted player would shoot (dotio_aim) and holds the
/// fire button for the first half of every second, so mana lasts and bolts are in the air.
/// Without an enemy in sight the pointer rests and the player holds fire.
void dotio_shoot(Stage &stage, int frame) {
    const auto aim = dotio_aim(stage.dotio(), stage.runtime().camera);
    if (aim)
        stage.aim(*aim);
    stage.hold_button(aim && frame % clip_fps < clip_fps / 2);
}

/// The four directions the scripted player moves in, in turn.
constexpr Key dotio_route[]{Key::d, Key::s, Key::a, Key::w};

/// The player runs a square through the corridors, one second per side, and shoots at the
/// enemies it sees.
void dotio_play(Stage &stage, int frame) {
    stage.hold({dotio_route[(frame / clip_fps) % 4]});
    dotio_shoot(stage, frame);
}

/// The player of the debug clip holds its ground, so paths and sight lines stay readable:
/// every two seconds it sidesteps for half a second, in turn right, down, left and up.
void dotio_sidestep(Stage &stage, int frame) {
    constexpr int period = 2 * clip_fps, step = clip_fps / 2;
    if (frame % period < step)
        stage.hold({dotio_route[(frame / period) % 4]});
    else
        stage.hold({});
}

/// Turns on Debug Mode with Shift+Ctrl and clicks dotio_debug_clicks: INVULNERABLE and every
/// layer of the debug menu. Then zooms `notches` wheel notches (negative zooms out). Leaves
/// the menu open on its LAYERS section and the pointer in the field.
void dotio_debug_view(Stage &stage, float notches) {
    stage.toggle_debug_menu();
    for (const auto label : dotio_debug_clicks)
        stage.click_debug_label(label);
    stage.point_at(at(stage, .7f, .5f));
    stage.scroll(notches);
}

/// Frames the Dotio warm-up plays; a scene that plays on continues the count from here.
constexpr int dotio_warm_up_frames = static_cast<int>(dotio_warm_up_seconds * clip_fps);

void dotio_start(Stage &stage, bool debug) {
    stage.start_dotio();
    if (debug)
        dotio_debug_view(stage, dotio_debug_zoom_out);
    stage.point_at(at(stage, .7f, .45f));
    stage.play(dotio_warm_up_frames, [&](int frame) { dotio_play(stage, frame); });
}

/// Whether the player has an enemy in sight and a bolt on its way to it.
bool dotio_fight_in_view(Stage &stage) {
    if (!dotio_target(stage.dotio(), stage.runtime().camera))
        return false;
    for (auto &bolt : stage.dotio().simulation().get_bolts())
        if (bolt.is_active)
            return true;
    return false;
}

/// Takes the screenshot of a started Dotio scene at a moment that shows the game: the player
/// plays on until it shoots at an enemy in sight. The pointer then leaves the spot the
/// player aimed at, because over the open debug menu it would highlight a row.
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

/// Dotio's AIDS for the awake enemy nearest the player, with LOCKED on, so the camera follows
/// it: the velocity it wants, its trail, the neighbor cells it searches and the enemies it
/// touches, with the inspector on the right and LAYERS open.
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
    // Three seconds for a whole trail; the player stands still, so the fight stays readable.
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

/// The center of the screen element with `card` in the Lab session's last frame. Throws
/// std::runtime_error naming `scene` when none shows it.
Vec2 shown_center(const Stage &stage, std::string_view card, std::string_view scene) {
    for (const auto &entry : stage.explained().entries())
        if (!entry.world && entry.card == card)
            return entry.rect.center();
    throw std::runtime_error("Scene " + std::string(scene) + " found no " + std::string(card));
}

/// The HUD's grips in play (SMB-M87/Kinetra-Lab#943): the map's grip drags the small map to the
/// bottom left, its % button fades it to 70 and 40 percent, the bars' grip drags them to the top
/// middle, and - folds the map against the nearest side edge. The world runs on; no press
/// shoots.
void dotio_hud_grips(Stage &stage) {
    constexpr std::string_view scene = "dotio-hud-grips-clip";
    dotio_start(stage, false);
    // One clip, in parts: a drag presses on a grip, moves to `to` for a second and lets go; a
    // press clicks a button; each part ends with a rest. A part finds its element when it starts.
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

/// The debug clip shows the AI cycle from a wide view with the menu closed. The player first
/// holds fire until an enemy has spent its ammunition on it and runs for shelter (Recover),
/// because one that is shot at from the start dies long before. Then it shoots back, and
/// the clip shows the flight, the reload out of sight and the return.
void dotio_debug_clip(Stage &stage) {
    stage.start_dotio();
    dotio_debug_view(stage, dotio_debug_clip_zoom_out);
    stage.toggle_debug_menu();
    const int limit = dotio_recovery_wait_seconds * clip_fps;
    const float margin = stage.viewport().y * dotio_recovery_margin;
    const auto recovering = [&] {
        return dotio_recovery_in_view(stage.dotio(), stage.runtime().camera, margin);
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

/// The end of a Dotio round for the release video (#476, D9): the player walks its square and
/// shoots as in dotio-clip, with one hit of health left after the warm-up, until an arrow ends
/// the round in AfterDeath::wait. The clip starts dotio_end_lead_seconds before the death and
/// shows the slow-down, the freeze and the end screen. The run is played once to find the death,
/// then again from the start to record: the seed and the script make both runs alike.
void dotio_end_screen(Stage &stage) {
    const auto start = [&stage] {
        dotio_start(stage, false);
        stage.dotio().simulation().set_after_death(dotio::AfterDeath::wait);
        auto &player = stage.dotio().simulation().get_player();
        player.health = std::min(player.health, dotio_end_health);
    };
    const auto play = [&stage](int frame) { dotio_play(stage, dotio_warm_up_frames + frame); };
    const auto over = [&stage] { return stage.dotio().simulation().round_over() != nullptr; };
    start();
    const int death = stage.play_until(dotio_end_wait_seconds * clip_fps, play, over);
    if (!over())
        throw std::runtime_error("dotio-end-screen-clip: the player did not die within " +
                                 std::to_string(dotio_end_wait_seconds) + " s");
    start();
    const int lead = std::min(death, static_cast<int>(dotio_end_lead_seconds * clip_fps));
    stage.play(death - lead, play);
    // After the death the script holds nothing: the player is inert, and the card waits.
    stage.record(lead + static_cast<int>(dotio_end_after_seconds * clip_fps), [&](int frame) {
        if (frame < lead)
            play(death - lead + frame);
        else
            stage.hold({});
    });
}

// i4sim: the screenshots and clips show the captured blueprint (i4sim_capture_blueprint), with
// the Reciprocal profile and plain A*, running at the session's own rate. Debug Mode is on at the start.

/// What an i4sim capture shows around the floor.
enum class I4simView {
    /// Debug Mode off: the floor, the labels and the statistics.
    normal,
    /// Debug Mode with the default layers, the debug menu closed.
    debug,
    /// Debug Mode with the debug menu open on LAYERS: every part and its swatch.
    debug_with_layers,
};

/// The step after Space at which the busiest stretch of a long clip begins on the captured
/// floor, on a whole second: the twelve seconds in which most movers drive. Measured in a
/// headless run of the same floor (busy_stretch.h), so it follows the simulation.
int i4sim_busy_start() {
    const auto driving = driving_movers(i4sim::default_blueprint_directory() / i4sim_capture_blueprint,
                                        i4sim_search_seconds * steps_per_second);
    return busiest_window_start(driving, long_clip_steps, steps_per_second);
}

/// Loads `blueprint` paused and chooses its motion settings, in Debug Mode: the settings are
/// rows of the debug menu, which only Debug Mode shows. The normal view turns Debug Mode off
/// later, in i4sim_run(), after Space, which acts in Debug Mode only (#939).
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

/// Starts the loaded floor with Space while Debug Mode is still on, as Space is a debug control
/// (#939), then turns Debug Mode off for the normal view. Throws std::runtime_error when the
/// floor does not run: a scripted key that a session ignores fails silently otherwise.
void i4sim_run(Stage &stage, I4simView view) {
    stage.press(Key::space);
    if (view == I4simView::normal)
        stage.toggle_setting("DEBUG MODE");
    if (const std::string status = stage.status(); !status.ends_with("| RUNNING"))
        throw std::runtime_error("i4sim's floor does not run after Space: " + status);
}

/// Loads the captured blueprint with its motion settings and runs it to `into` steps into
/// its busiest stretch.
void i4sim_start(Stage &stage, I4simView view, int into) {
    i4sim_load(stage, i4sim_capture_blueprint, view);
    i4sim_run(stage, view);
    stage.steps(i4sim_busy_start() + into);
}

/// A screenshot shows the middle of the stretch the clips record.
constexpr int i4sim_shot_steps = long_clip_steps / 2;

void i4sim(Stage &stage) {
    i4sim_start(stage, I4simView::normal, i4sim_shot_steps);
    stage.shot();
}

void i4sim_debug(Stage &stage) {
    // The LAYERS section fits the screenshot's height and leaves most of the floor free.
    i4sim_start(stage, I4simView::debug_with_layers, i4sim_shot_steps);
    stage.shot();
}

/// i4sim's AIDS for every mover (ALL BODIES) in the middle of the stretch the clips record,
/// without the other layers and without SENSING, whose squares would cover the floor for a
/// whole fleet: the neighbors the movers answer, the velocities they want and their trails,
/// with the LAYERS section open.
void i4sim_aids(Stage &stage) {
    i4sim_start(stage, I4simView::debug_with_layers, i4sim_shot_steps);
    for (const auto label :
         {"GRID", "PATHS", "VELOCITY", "FORCES", "BORDERS", "DETECTION", "AIDS", "SENSING", "ALL BODIES"})
        stage.click_debug_label(label);
    // Three seconds for whole trails.
    stage.wait(3);
    stage.point_at(stage.viewport() - Vec2{2, 2});
    stage.shot();
}

/// A frame script with nothing down.
void no_input(int) {
}

void i4sim_clip(Stage &stage) {
    i4sim_start(stage, I4simView::normal, 0);
    stage.record(long_clip_frames, no_input);
}

void i4sim_debug_clip(Stage &stage) {
    // The menu stays closed: at clip size it would cover a fifth of the floor.
    i4sim_start(stage, I4simView::debug, 0);
    stage.record(long_clip_frames, no_input);
}

// i4sim showcase scenes: Debug Mode and the default layers on, as the session starts, the
// debug menu closed, at the session's own rate.

/// Records one cycle of the showcase scene in `showcase/<scene>.json`. The clip ends in the
/// last standstill before the movers set off again (showcase_cycle_steps), so the GIF loops
/// as the application repeats the scene.
void i4sim_showcase(Stage &stage, std::string_view scene) {
    const auto file = std::filesystem::path("showcase") / (std::string(scene) + ".json");
    stage.start_i4sim(file.string());
    const int frames =
        showcase_cycle_steps(i4sim::default_blueprint_directory() / file) / Stage::steps_per_frame;
    // A scene loads running; this step is the one in which the measurement starts.
    stage.step();
    stage.record(frames, no_input);
}

// The UI study (labs/evo/docs/ui-study.md): one layer group or panel of a lab at a time, in the
// same sessions and moments as the gallery's screenshots, so a study frame differs from the
// gallery's only in what it switches. Every row is clicked by its label; the comments name
// the layers each lab starts with, which the clicks switch off where a frame shows another.

/// Debug-menu rows, by label, clicked in this order.
using Clicks = std::initializer_list<std::string_view>;

/// Demo's Terrain as demo_debug shows it, but with the debug menu open on LAYERS after
/// `clicks`. Demo starts with VELOCITY and PATHS on (demo::starting_layers).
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

/// Seconds of Bottleneck the study runs: the group squeezes through the gap.
constexpr double study_bottleneck_seconds = 5;
/// Wheel notches the Bottleneck frame zooms in, so the room fills most of the window.
constexpr float study_bottleneck_zoom_in = 4;

/// Demo's Bottleneck, the most crowded of its showcases, in Debug Mode as it starts, the menu
/// closed: what the default layers show where many agents meet.
void study_demo_bottleneck(Stage &stage) {
    stage.start(Variant::demo, static_cast<std::size_t>(demo::Scenario::bottleneck));
    stage.scroll(study_bottleneck_zoom_in);
    stage.wait(study_bottleneck_seconds);
    stage.shot();
}

/// The settings panel of a started session, opened with Ctrl, the pointer away from it.
void study_settings(Stage &stage) {
    stage.open_settings();
    stage.point_at(stage.viewport() - Vec2{2, 2});
    stage.shot();
}

void study_demo_settings(Stage &stage) {
    demo_start(stage, false);
    study_settings(stage);
}

/// Dotio's fight with INVULNERABLE and only the layers `clicks` turns on, the menu open on
/// LAYERS, zoomed out as the debug clip is, so several enemies and their paths are in view.
/// Dotio starts with no layer on (dotio::starting_layers).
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

/// The captured i4sim floor as i4sim_debug shows it, after `clicks` in its LAYERS section.
/// i4sim starts with GRID, PATHS, VELOCITY, FORCES, BORDERS and DETECTION on
/// (i4sim::ViewLayers), so a frame of one group switches the others off.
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

/// Seconds the study's Evo world lives before its frame: the tribes of the meadow with camps
/// have lit fires and built, so every row of its HUD has something to say.
constexpr double study_evo_seconds = 90;

/// Evo as a newcomer meets it: the meadow with camps after study_evo_seconds, as it starts,
/// with its HUD rows and graph. The frame every pick of the study is measured against.
void study_evo(Stage &stage) {
    stage.start(Variant::evo, static_cast<std::size_t>(launcher::EvoHabitat::meadow_with_camps));
    stage.wait(study_evo_seconds);
    stage.shot();
}

/// The same world with Evo's debug menu open on LAYERS, which lists what Evo draws today.
void study_evo_debug(Stage &stage) {
    stage.start(Variant::evo, static_cast<std::size_t>(launcher::EvoHabitat::meadow_with_camps));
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

/// A screenshot of the UI study, at the gallery screenshots' size.
Scene study(std::string_view name, void (*script)(Stage &)) {
    return {name, SceneKind::screenshot, shot_width, shot_height, script, Gallery::study};
}

/// A clip of the shared UI for Kinetra's README, at the size of the other clips.
Scene ui_clip(std::string_view name, void (*script)(Stage &)) {
    return {name, SceneKind::clip, clip_width, clip_height, script, Gallery::kinetra};
}
} // namespace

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
            // For the release video only (Gallery::style): rendered by name, never in a README.
            {"dotio-end-screen-clip", SceneKind::clip, clip_width, clip_height, dotio_end_screen,
             Gallery::style},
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
        const auto cards = launcher_card_scenes();
        list.insert(list.end(), cards.begin(), cards.end());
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
} // namespace capture
