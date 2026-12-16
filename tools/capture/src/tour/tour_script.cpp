// What the tour shows and tells, in order: the launcher, Demo's Terrain and its other
// scenarios, Dotio, i4sim, Evo, how the project is made, and EXIT. Every part is written in the verbs
// of Tour: a chapter for the video's chapter list, a line for the voice, a caption for each
// thing a viewer should notice, and the input a person would give.
// Captions, term lines, slides and chapter titles use only the characters of the engine's
// bitmap font: letters, digits and `/ + [ ] : - _ . , * ( ) ' " ;`.
#include "capture/dotio_player.h"
#include "capture/scenes/showcase.h"
#include "capture/tour/tour.h"

#include "demo/application.h"
#include "demo/presentation/session.h"
#include "dotio/presentation/presentation.h"
#include "dotio/presentation/session.h"
#include "evo/application.h"
#include "evo/presentation/session.h"
#include "evo/school/dotio_teacher.h"
#include "evo/school/i4sim_teacher.h"
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/view.h"
#include "kinetra_lab/settings.h"
#include "launcher/applications.h"

#include <kinetra/runtime/debug_menu.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace capture {
namespace {
using kinetra::Key;
using kinetra::SettingsOverlay;
using kinetra::Vec2;

/// Help lines of each application's SIM CONTROLS and DEBUG CONTROLS sections, which place the
/// rows of an open panel: SIM CONTROLS ends with the time keys every application shares
/// (kinetra_lab::time_controls_help), DEBUG CONTROLS with the two lines every one shares. The
/// panel stands in the middle of the window, so a wrong count moves every row of an open section
/// and the next click misses (the demo part's LAYERS click found SIM CONTROLS still open).
const std::size_t time_lines = kinetra_lab::time_controls_help.size();
const std::size_t demo_sim_lines = 5 + time_lines, demo_debug_lines = 3,
                  dotio_sim_lines =
                      3 + (dotio::map_style.placement != dotio::MapPlacement::corner ? 1 : 0) + time_lines,
                  dotio_debug_lines = 4, i4sim_sim_lines = 5 + time_lines, i4sim_debug_lines = 5,
                  evo_sim_lines = 5 + time_lines, evo_debug_lines = 2;
/// Rows of the launcher's menu (the four labs and MY DATA), of Dotio's difficulty page and of
/// Evo's pages.
constexpr std::size_t launcher_rows = 5, difficulty_rows = launcher::dotio_page_rows,
                      evo_page_rows = launcher::evo_page_rows, play_rows = launcher::evo_habitat_count,
                      school_rows = launcher::evo_school_rows;
/// The launcher's rows, from the top.
constexpr std::size_t demo_row = 0, dotio_row = 1, i4sim_row = 2, evo_row = 3;
/// The two showcase scenes and the floor the tour loads, as file names in the catalog.
constexpr std::string_view showcase_scene = "h-crossing.json", yield_scene = "make-way.json",
                           floor_blueprint = "4320x2400.json";

/// A point at a fraction of the window.
Vec2 at(const Tour &tour, float x, float y) {
    return {tour.viewport().x * x, tour.viewport().y * y};
}

/// Clicks the row `label` again `times` times where the pointer already is.
void click_again(Tour &tour, int times) {
    for (int i = 0; i < times; ++i) {
        tour.wait(0.28);
        tour.click();
    }
}

/// Clicks every row of `labels` in turn, as someone who goes down a list.
void click_rows(Tour &tour, std::initializer_list<std::string_view> labels) {
    for (const auto label : labels) {
        tour.click_row(label);
        tour.pause(0.12, 0.26);
    }
}

/// World units around a clicked point that hold no agent when the click is planned, and when it
/// lands. A click within one unit of an agent selects it instead of reaching the ground, and
/// the agents walk on while the pointer travels.
constexpr float ground_planned_clear = 3.f, ground_clear = 1.5f;
/// Pixels between the rings of points tried around a place that holds an agent.
constexpr float ground_ring = 70.f;
constexpr int ground_rings = 3, ground_directions = 8;

/// Whether no awake Demo agent is within `units` of what screen point `point` shows.
bool demo_ground_clear(Tour &tour, Vec2 point, float units) {
    const auto &camera = tour.camera();
    const Vec2 agent = nearest_demo_agent(tour, point);
    return agent != point &&
           kinetra::length(camera.screen_to_world(agent) - camera.screen_to_world(point)) > units;
}

/// The screen point nearest to `near`, on rings around it, with no awake Demo agent within
/// ground_planned_clear; `near` itself when every point tried holds one.
Vec2 demo_ground_point(Tour &tour, Vec2 near) {
    if (demo_ground_clear(tour, near, ground_planned_clear))
        return near;
    for (int ring = 1; ring <= ground_rings; ++ring)
        for (int direction = 0; direction < ground_directions; ++direction) {
            const float angle = 2 * std::numbers::pi_v<float> * float(direction) / float(ground_directions);
            const Vec2 point = near + Vec2{std::cos(angle), std::sin(angle)} * (ground_ring * float(ring));
            if (demo_ground_clear(tour, point, ground_planned_clear))
                return point;
        }
    return near;
}

/// Clicks free ground near one of `fractions` of the window, so Demo's player walks there: the
/// next one when no route reaches a point. The pointer picks another point when an agent walks
/// onto the one it is heading for.
void demo_walk_click(Tour &tour, std::initializer_list<Vec2> fractions) {
    for (const Vec2 fraction : fractions) {
        Vec2 point = demo_ground_point(tour, at(tour, fraction.x, fraction.y));
        tour.click_on([&] {
            if (!demo_ground_clear(tour, point, ground_clear))
                point = demo_ground_point(tour, point);
            return point;
        });
        tour.wait(0.3);
        if (demo_application(tour).last_action() == demo::ActionResult::walking)
            return;
    }
}

// Every part below starts on the launcher's menu and returns to it, so each plays on its own.
// A chapter starts in plain language; what is for programmers is a chapter of its own, marked.
// The voice's text spells numbers and names out as they are spoken ("i four sim", "A star").

/// Clicks row `row` of the launcher page that shows, a list of `rows` rows of which a screen
/// holds kinetra::MenuLayout::page_size: first NEXT or PREVIOUS until the row is on screen.
void click_listed_row(Tour &tour, std::size_t row, std::size_t rows) {
    constexpr auto screen = kinetra::MenuLayout::page_size;
    while (tour.menu().selected() / screen != row / screen) {
        tour.click_menu_footer(row / screen > tour.menu().selected() / screen
                                   ? kinetra::FooterButton::next
                                   : kinetra::FooterButton::previous,
                               rows);
        tour.pause(0.3, 0.5);
    }
    tour.click_menu_page_row(row % screen, rows);
}

/// Opens the settings panel of a Demo session and leaves through SCENARIOS, to the page of the
/// scene's section.
void demo_to_scenarios(Tour &tour) {
    tour.open_settings(demo_sim_lines, demo_debug_lines);
    tour.pause(0.4, 0.6);
    tour.click_settings_action(SettingsOverlay::leave_x);
    tour.wait(0.7);
}

// The opening, on the launcher.

void opening_part(Tour &tour) {
    tour.chapter("Kinetra-Lab: four worlds on one engine", "What this tour shows, and for whom.");
    tour.fade_in(0.7);
    tour.say("This is Kinetra Lab: four small worlds built on one engine, called Kinetra.");
    tour.wait(3.6);
    tour.caption("FOUR APPLICATIONS IN ONE LAUNCHER");
    tour.say("A crowd demo, a survival game, a factory simulation, and Evo, in which creatures learn "
             "and evolve. All four start from this launcher.");
    const auto layout = tour.menu_layout(launcher_rows);
    for (const std::size_t row : {demo_row, dotio_row, i4sim_row, evo_row}) {
        tour.move_to(layout.row_center(row) + Vec2{60, 4});
        tour.pause(0.8, 1.0);
    }
    tour.say("In about fifteen minutes you see all four, the tools that let you look inside them while "
             "they run, and how the project is made.");
    tour.say("Every part starts in plain language. The parts for programmers are marked, so you can "
             "skip them.");
    tour.term("FOR PROGRAMMERS: MARKED IN THE CORNER AND IN THE CHAPTER LIST");
    tour.listen();
    tour.caption("THE LAUNCHER STARTS EVERY APPLICATION");
    tour.say("Everything starts in the launcher. It lists the applications, each with a picture and "
             "a line about what it is.");
    for (const std::size_t row : {dotio_row, demo_row}) {
        tour.move_to(layout.row_center(row) + Vec2{60, 4});
        tour.pause(1.2, 1.5);
    }
    tour.listen();
}

// Demo's Terrain.

void demo_part(Tour &tour) {
    tour.caption("DEMO: TERRAIN, NAVIGATION, STEERING AND PHYSICS");
    tour.say("We start with Demo, and the first of its scenarios, Terrain.");
    tour.click_menu_page_row(demo_row, launcher_rows);
    tour.caption("LEARN FROM ITS SCENES, OR PLAY IN TERRAIN");
    tour.listen();
    const auto terrain = launcher::demo_scene_row(demo::Scenario::terrain);
    tour.click_menu_page_row(static_cast<std::size_t>(terrain.section), launcher::demo_page_rows);
    tour.pause(0.4, 0.6);
    tour.click_menu_page_row(terrain.row, terrain.rows);

    tour.chapter("Demo: a world that walks",
                 "Terrain, Demo's first scenario: an endless world made from a seed, a player that "
                 "walks to a click, and a crowd of agents that wander around their homes.");
    tour.caption("TERRAIN: AN ENDLESS WORLD MADE FROM A SEED");
    tour.say("Demo shows what the engine can do. This is Terrain: an endless world of obstacles, "
             "made from a seed.");
    tour.wait(2.0);
    tour.term("SEED: A NUMBER THAT DECIDES EVERYTHING THAT LOOKS RANDOM");
    tour.say("A seed is a number that decides everything that looks random. The same seed always "
             "gives the same world.");
    tour.listen();
    tour.caption("CTRL OPENS THE SETTINGS PANEL");
    tour.say("The Control key opens the settings panel. Here we switch Debug Mode off for a moment, "
             "to see the scene as it is.");
    tour.open_settings(demo_sim_lines, demo_debug_lines);
    tour.pause(0.7, 1.0);
    tour.click_setting("SIM CONTROLS");
    tour.wait(1.6);
    tour.click_setting("SIM CONTROLS");
    tour.caption("DEBUG MODE OFF: THE PLAIN SCENE");
    tour.click_setting("DEBUG MODE");
    tour.pause(0.4, 0.6);
    tour.click_settings_action(SettingsOverlay::resume_x);
    tour.listen();

    tour.caption("W A S D MOVES THE PLAYER, Q AND E TURN IT");
    tour.say("The green box is the player, and the keys move it. The small shapes around it are "
             "agents. They wander on their own, each around the place where it started.");
    tour.hold({Key::d}, 1.1);
    tour.hold({Key::w}, 0.8);
    tour.hold({Key::q}, 0.6);
    tour.hold({Key::a}, 0.9);
    tour.hold({Key::e}, 0.6);
    tour.hold({Key::s}, 0.7);
    tour.listen();
    tour.caption("A CLICK SENDS THE PLAYER THERE, AROUND THE OBSTACLES");
    tour.say("A click sends the player to that point. It plans a route around the obstacles, and "
             "walks it.");
    demo_walk_click(tour, {{.70f, .34f}, {.66f, .62f}, {.34f, .36f}});
    tour.wait(3.2);

    tour.chapter("Demo: looking inside",
                 "Debug Mode draws what the simulation knows: velocities, routes and home ranges, and "
                 "for a selected agent the inspector and what its steering looked at.");
    tour.caption("SHIFT + CTRL SWITCHES DEBUG MODE ON AND OPENS THE MENU");
    tour.say("Shift and Control together switch Debug Mode on and open its menu. Now the picture "
             "shows what the simulation knows. Every arrow is a velocity: where a body is going, and "
             "how fast.");
    tour.toggle_debug_menu();
    tour.wait(1.8);
    tour.listen();
    tour.caption("A CLICK PLANS A ROUTE AND THE PLAYER WALKS IT");
    tour.say("Click again, and the route the player plans shows as a line.");
    demo_walk_click(tour, {{.36f, .60f}, {.32f, .38f}, {.64f, .66f}});
    tour.wait(2.6);

    tour.caption("LAYERS: WHAT DEBUG MODE DRAWS, EACH IN ITS COLOR");
    tour.say("The Layers section chooses what is drawn, each layer in its own color.");
    tour.click_row("LAYERS");
    tour.pause();
    // FORCES, COLLISION SHAPES and ACTIVE AGENTS start off: all five layers on for a look, FORCES
    // with its parts, then three off, so HOME RANGE shows on PATHS and ACTIVE AGENTS, as before.
    click_rows(tour, {"FORCES", "COLLISION SHAPES", "ACTIVE AGENTS"});
    tour.wait(0.8);
    click_rows(tour, {"FORCES", "VELOCITY", "COLLISION SHAPES"});
    tour.wait(0.8);
    tour.caption("HOME RANGE: AGENTS STAY AROUND THE PLACE THEY STARTED");
    tour.say("Home Range draws a line from every agent to the place where it started. That is the "
             "place it stays around.");
    tour.click_row("HOME RANGE");
    tour.wait(1.2);
    tour.listen();
    tour.caption("A CLICK ON AN AGENT SELECTS IT AND OPENS THE INSPECTOR");
    tour.say("A click on an agent selects it. The inspector in the corner then lists what it is "
             "doing, how fast it goes, and where it wants to be.");
    tour.click_on([&] { return nearest_demo_agent(tour, at(tour, .58f, .52f)); });
    tour.term("INSPECTOR: THE LIVE STATE OF ONE SELECTED BODY");
    tour.wait(3.0);
    tour.listen();
    tour.caption("AIDS: WHAT THE SELECTED AGENT'S STEERING LOOKED AT");
    tour.say("Aids go one step further. They draw what the selected agent's steering looked at in "
             "its last step: its trail, the velocity it wants, and the neighbors it reacts to.");
    tour.click_row("AIDS");
    tour.wait(5.0);
    tour.listen();
    tour.click_row("AIDS");

    tour.chapter("Demo: steering, routes and avoidance",
                 "Wander by steering or by A* routes, reciprocal avoidance (velocity obstacles, each agent "
                 "takes half), and a fixed tick of 1/120 s, so a seed repeats exactly. Baseline: 1.3 ms per "
                 "tick at 48 agents, and under a quarter of that since.",
                 Audience::programmers);
    tour.caption("AGENTS: THE HOME RANGE CHANGES WHILE THEY WALK");
    tour.say("For programmers. An agent wanders by steering: it aims at a point ahead whose "
             "direction drifts by seeded noise, and it turns back when it leaves its home range.");
    tour.click_row("AGENTS");
    tour.pause();
    tour.listen();
    tour.say("Shrink the home range while they walk, and every agent turns back at once. The values "
             "the simulation runs with change between two ticks.");
    tour.step_row("HOME RANGE", false, 4);
    tour.wait(4.0);
    tour.step_row("HOME RANGE", true, 5);
    tour.listen();
    tour.caption("WANDER BY PLANNED ROUTES INSTEAD OF BY STEERING");
    tour.say("The other way to wander is along planned routes: A star on a grid laid over the "
             "obstacles, with short goals a few units away.");
    tour.click_row("WANDER");
    tour.click_row("ROUTE");
    tour.term("A STAR: A SEARCH FOR THE SHORTEST ROUTE OVER A GRID");
    tour.wait(4.2);
    tour.listen();
    tour.say("Travel to a clicked goal always plans a route, because that goal can lie behind an "
             "obstacle.");
    tour.click_row("WANDER");
    tour.click_row("STEERING");
    tour.listen();

    tour.caption("MOTION: LEGACY STEERING AGAINST RECIPROCAL AVOIDANCE");
    tour.say("Avoidance is reciprocal: each agent treats the others as velocity obstacles and takes "
             "half of the turn, so two agents that meet both give way.");
    tour.click_row("MOTION");
    tour.pause();
    tour.term("RECIPROCAL AVOIDANCE: BOTH AGENTS GIVE WAY, EACH HALF");
    tour.step_row("MAX SPEED", true, 3);
    tour.listen();
    tour.say("The model it replaced probes for obstacles and pushes neighbors apart. It is still "
             "here, as Legacy, to compare the two in the same crowd. Both live in the engine; Demo "
             "only chooses the values.");
    tour.click_row("AVOIDANCE");
    tour.click_row("LEGACY");
    tour.wait(3.6);
    tour.click_row("AVOIDANCE");
    tour.click_row("RECIPROCAL");
    tour.listen();

    tour.caption("SIMULATION: SLOW MOTION, PAUSE AND SINGLE TICKS");
    tour.say("The simulation runs in fixed ticks, a hundred and twenty per second, apart from the "
             "frames that draw it. So it can run in slow motion, pause, and advance one tick at a "
             "time.");
    tour.click_row("SIMULATION");
    tour.pause();
    tour.term("TICK: ONE FIXED STEP OF THE SIMULATION, 1/120 S");
    tour.step_row("UPS", false, 2);
    tour.wait(3.4);
    tour.step_row("UPS", true, 2);
    tour.click_row("RUNNING");
    tour.wait(0.9);
    tour.click_row("SINGLE TICK");
    click_again(tour, 5);
    tour.wait(0.5);
    tour.click_row("RUNNING");
    tour.listen();
    tour.say("Every random draw comes from the seed, so the same seed and the same input repeat "
             "exactly. The tests rely on that, and so does this video.");
    tour.listen();
    tour.term("MEASURED: 1.3 MS PER TICK AT 48 AGENTS, UNDER A QUARTER SINCE");
    tour.say("Speed is measured, not guessed. In the baseline, a tick with forty-eight agents took "
             "one point three milliseconds, most of it in a physics grid that was rebuilt from "
             "every body. Rebuilding only the bodies that move cut the tick to under a quarter.");
    tour.listen();
    tour.caption("RESET PARAMETERS RESTORES EVERY DEFAULT");
    tour.say("Reset Parameters puts every value back to its default.");
    tour.click_row("RESET PARAMETERS");
    tour.wait(1.2);
    tour.listen();

    // Commanded agents keep their goal for twenty seconds, so this comes last: the zoomed-out
    // view below shows the whole crowd on its way, and nothing after it needs a calm scene.
    tour.chapter("Demo: the whole crowd",
                 "One click sends every agent to the same point; zoom and the ghost camera show the "
                 "crowd from afar, and a click in the ghost view teleports the player.");
    tour.caption("CLICK SETS GOAL: ONE CLICK SENDS EVERY AGENT THERE");
    tour.say("Back to plain language. With Click Sets Goal, one click sends every agent to the same "
             "point.");
    tour.click_row("AGENTS");
    tour.pause();
    tour.click_row("CLICK SETS GOAL");
    tour.click_at(at(tour, .62f, .64f));
    tour.wait(3.5);
    tour.click_row("CLICK SETS GOAL");
    tour.listen();

    tour.caption("ZOOM IS A DEBUG TOOL: ITS ROW, AND THE WHEEL");
    tour.say("Zoom out, with its row or the wheel, to watch the whole crowd on its way.");
    tour.click_row("SIMULATION");
    tour.step_row("ZOOM", false, 5);
    tour.wait(0.8);
    tour.move_to(at(tour, .60f, .50f));
    tour.scroll(-4);
    tour.wait(1.2);
    tour.listen();
    tour.caption("GHOST CAMERA: THE VIEW LEAVES THE PLAYER");
    tour.say("The ghost camera lets the view leave the player. A click in that view teleports the "
             "player there.");
    tour.click_row("GHOST CAMERA");
    tour.toggle_debug_menu();
    tour.hold({Key::right}, 1.5);
    tour.hold({Key::up}, 1.0);
    tour.caption("A CLICK IN THE GHOST VIEW TELEPORTS THE PLAYER");
    // A blocked teleport does nothing, so try a few places until one takes the player.
    for (const Vec2 fraction : {Vec2{.50f, .50f}, Vec2{.42f, .44f}, Vec2{.58f, .58f}, Vec2{.36f, .62f}}) {
        tour.click_at(at(tour, fraction.x, fraction.y));
        tour.wait(0.5);
        if (demo_application(tour).last_action() == demo::ActionResult::teleported)
            break;
    }
    tour.wait(1.2);
    tour.toggle_debug_menu();
    tour.click_row("GHOST CAMERA");
    tour.step_row("ZOOM", true, 9);
    tour.toggle_debug_menu();
    tour.wait(0.8);
    tour.listen();

    tour.caption("SETTINGS: STATISTICS, FRAME TIMES AND THE CONTROLS");
    tour.say("The settings panel also holds the statistics line and a list of the controls. Its "
             "Scenarios button leads back to Demo's list of scenarios.");
    tour.open_settings(demo_sim_lines, demo_debug_lines);
    tour.pause(0.5, 0.8);
    tour.click_setting("STATISTICS");
    tour.pause(0.5, 0.8);
    tour.click_setting("STATISTICS");
    tour.click_setting("DEBUG CONTROLS");
    tour.wait(1.8);
    tour.click_setting("DEBUG CONTROLS");
    tour.caption("SCENARIOS RETURNS TO THE SCENE'S PAGE, BACK AND LAUNCHER TO THE MENU");
    tour.pause(0.5, 0.8);
    tour.click_settings_action(SettingsOverlay::leave_x);
    tour.wait(0.9);
    tour.click_menu_footer(kinetra::FooterButton::launcher,
                           launcher::demo_scene_row(demo::Scenario::terrain).rows);
    tour.pause(0.4, 0.6);
    tour.click_menu_footer(kinetra::FooterButton::launcher, launcher::demo_page_rows);
    tour.wait(0.9);
    tour.listen();
}

// Demo's other scenarios.

/// One of Demo's scenarios after Terrain, as the tour shows it.
struct ScenarioStop {
    /// The scenario's label on Demo's LEARN page.
    std::string_view label;
    /// The caption while it plays, what the voice says about it, and the seconds it plays at least.
    std::string_view caption, line;
    double seconds;
};

constexpr ScenarioStop scenario_stops[]{
    {"GRAVITY", "GRAVITY: SHAPES FALL ONTO TWO RAMPS AND COME TO REST",
     "Gravity. Shapes fall onto two ramps, slide, and come to rest. This is the physics on its own.", 6.5},
    {"MAZE", "MAZE: SIX AGENTS FOLLOW PLANNED ROUTES THROUGH A LABYRINTH",
     "Maze. Six agents shuttle through a labyrinth, each along a planned route.", 6.0},
    {"DOORWAY", "DOORWAY: TWO GROUPS PASS THROUGH ONE OPENING",
     "Doorway. Two groups have to pass through one opening, and give way to each other.", 6.5},
    {"CORRIDOR", "CORRIDOR: TWO GROUPS SWAP ENDS AND FORM LANES",
     "Corridor. Two groups swap ends, and form lanes as they pass.", 7.0},
    {"CROSSING", "CROSSING: TWO STREAMS CROSS AT RIGHT ANGLES",
     "Crossing. Two streams cross at right angles.", 6.5},
    {"CIRCLE", "CIRCLE: SIXTEEN AGENTS HEAD FOR THE OPPOSITE SIDE",
     "Circle. Sixteen agents each head for the opposite side, and turn around one another in the middle.",
     7.0},
    {"BOTTLENECK", "BOTTLENECK: A ROOM EMPTIES THROUGH ONE NARROW EXIT",
     "Bottleneck. A room empties through one narrow exit.", 7.5},
    {"CHAOS", "CHAOS: FORTY AGENTS TRAVEL TO RANDOM POINTS",
     "Chaos. Forty agents travel to random points between the pillars.", 6.5},
    {"FLEET", "FLEET: TWO FORMATIONS MEET HEAD-ON",
     "Fleet. Two formations travel one oval in opposite directions, and meet head-on.", 8.0},
    {"SWARM", "SWARM: THIRTY AGENTS FOLLOW ONE LURE ALONG A FIGURE EIGHT",
     "Swarm. Thirty agents follow one lure along a figure eight.", 7.0},
    {"RALLY", "RALLY: FORTY AGENTS CROSS TO A BLOCK OF PLACES AND BACK",
     "Rally. Forty agents cross between the pillars to a block of places, and go back home.", 7.5}};

/// Where Demo's scenario `label` is listed. Throws std::runtime_error when Demo has no such
/// scenario.
launcher::DemoRow scenario_row(std::string_view label) {
    const auto labels = demo::scenario_labels();
    const auto found = std::ranges::find(labels, label);
    if (found == labels.end())
        throw std::runtime_error("Demo has no scenario " + std::string(label));
    return launcher::demo_scene_row(static_cast<std::size_t>(found - labels.begin()));
}

/// Wheel notches that bring a scenario's arena from the size a session starts at to most of the
/// window.
constexpr int scenario_zoom = 4;

void scenarios_part(Tour &tour) {
    const auto learn = launcher::demo_scene_row(demo::Scenario::gravity);
    tour.caption("DEMO HAS TWELVE SCENARIOS");
    tour.click_menu_page_row(demo_row, launcher_rows);
    tour.pause(0.4, 0.6);
    tour.click_menu_page_row(static_cast<std::size_t>(learn.section), launcher::demo_page_rows);
    tour.chapter("Demo: eleven more scenarios",
                 "Gravity, Maze, Doorway, Corridor, Crossing, Circle, Bottleneck, Chaos, Fleet, "
                 "Swarm and Rally: each shows one mechanism from its start and repeats on its own.");
    tour.say("Terrain is one of twelve scenarios. The other eleven each show one thing, and repeat "
             "on their own.");
    tour.listen();
    for (const auto &stop : scenario_stops) {
        click_listed_row(tour, scenario_row(stop.label).row, learn.rows);
        tour.caption(std::string(stop.caption));
        tour.say(std::string(stop.line));
        tour.scroll(scenario_zoom);
        tour.wait(stop.seconds);
        tour.listen();
        demo_to_scenarios(tour);
    }
    tour.click_menu_footer(kinetra::FooterButton::launcher, learn.rows);
    tour.pause(0.4, 0.6);
    tour.click_menu_footer(kinetra::FooterButton::launcher, launcher::demo_page_rows);
    tour.wait(0.9);
}

// Dotio. The player is steered by what the world shows, so it reacts to the enemies it meets.

dotio::Application &dotio_application(Tour &tour) {
    return dynamic_cast<dotio::Session &>(tour.session()).application();
}

/// The four directions the player moves in, in turn.
constexpr Key dotio_route[]{Key::d, Key::s, Key::a, Key::w};

/// Whether Dotio's debug menu takes a press at `point`: Debug Mode is on and the point lies on
/// the panel, where a press clicks a row instead of shooting.
bool dotio_menu_takes(Tour &tour, Vec2 point) {
    if (!dotio_application(tour).debug)
        return false;
    kinetra::DebugMenu menu;
    menu.screen_origin = SettingsOverlay::debug_menu_origin;
    const Vec2 viewport = tour.viewport();
    const Vec2 from = menu.origin(viewport);
    const Vec2 to =
        menu.screen_point(viewport, {kinetra::DebugMenu::panel_width,
                                     kinetra::DebugMenu::height(tour.session().debug_rows().size())});
    return point.x >= from.x && point.x <= to.x && point.y >= from.y && point.y <= to.y;
}

/// Plays `seconds` of Dotio: the pointer tracks the enemy the scripted player would shoot
/// and fires in bursts; with `roam` the player also walks a square through the corridors,
/// one second per side. An enemy behind the open debug menu is tracked but not shot at: the
/// press would open or close a section, and the next click on a row would miss it. Leaves keys
/// and button released.
void dotio_fight(Tour &tour, double seconds, bool roam) {
    tour.play(seconds, [&](int frame) {
        if (roam)
            tour.set_held({dotio_route[(frame / tour_frames_per_second) % 4]});
        if (const auto aim = dotio_aim(dotio_application(tour), tour.camera())) {
            tour.aim_at(*aim);
            // Bursts leave mana for the next enemy and show the bolts in flight.
            tour.press_mouse(frame % tour_frames_per_second < 34 && !dotio_menu_takes(tour, tour.pointer()));
        } else
            tour.press_mouse(false);
    });
    tour.set_held({});
    tour.press_mouse(false);
    tour.frame();
}

/// Plays Dotio as dotio_fight() does until the voice has finished its line, and `seconds` at least.
void dotio_fight_through(Tour &tour, double seconds, bool roam) {
    dotio_fight(tour, seconds, roam);
    while (tour.speaking())
        dotio_fight(tour, 0.5, roam);
}

void dotio_part(Tour &tour) {
    tour.caption("DOTIO: A SURVIVAL GAME AND AI EXPERIMENT");
    tour.say("The second world is a game, Dotio.");
    tour.click_menu_page_row(dotio_row, launcher_rows);
    tour.pause(0.6, 0.9);
    const auto difficulties = tour.menu_layout(difficulty_rows);
    tour.move_to(difficulties.row_center(0) + Vec2{50, 2});
    tour.pause(0.3, 0.5);
    tour.move_to(difficulties.row_center(2) + Vec2{50, 2});
    tour.pause(0.3, 0.5);
    tour.click_menu_page_row(1, difficulty_rows);

    tour.chapter("Dotio: a survival game",
                 "You walk a seeded, endless maze and shoot at the enemies that come for you, on "
                 "Easy, Medium or Hard.");
    tour.caption("W A S D MOVES, THE MOUSE AIMS, HOLD THE BUTTON TO SHOOT");
    tour.say("You walk an endless maze, and shoot at the enemies that come for you. The keys move "
             "the player, the mouse aims, and holding the button shoots.");
    dotio_fight_through(tour, 7, true);
    tour.say("The bars show your health, and the mana that every shot costs. In this video a script "
             "plays: it aims at the nearest enemy it can see.");
    dotio_fight_through(tour, 6, true);

    tour.chapter("Dotio: what the enemies think",
                 "Debug Mode colors every enemy by its state (wander, attack, pursue, recover, "
                 "kamikaze) and draws the routes it plans and the forces that steer it.");
    tour.caption("SHIFT + CTRL SWITCHES DEBUG MODE ON AND OPENS THE MENU");
    tour.say("Debug Mode shows what the enemies think.");
    tour.toggle_debug_menu();
    tour.pause(0.6, 0.9);
    // The tour has to survive its own demonstration.
    tour.click_row("INVULNERABLE");
    tour.caption("LAYERS: PATHS HAS A PART FOR EVERY AI STATE, IN ITS COLOR");
    tour.click_row("LAYERS");
    tour.pause();
    click_rows(tour, {"VELOCITY", "FORCES", "PATHS", "WANDER", "PURSUE", "KAMIKAZE", "RECOVERY",
                      "COLLISION SHAPES", "ACTIVE AGENTS", "AI STATES", "HIDING HITS"});
    tour.caption("ZOOMED OUT: WANDER, ATTACK, PURSUE, RECOVER AND KAMIKAZE");
    tour.click_row("SIMULATION");
    tour.step_row("ZOOM", false, 9);
    tour.say("Each enemy carries the name of its state: it wanders, attacks, pursues, runs for "
             "shelter to reload, or, with one hit left, charges as a kamikaze.");
    tour.term("STATE: WHAT AN ENEMY IS DOING NOW, ONE OF FIVE");
    dotio_fight_through(tour, 9, false);
    tour.say("The lines are the routes they plan through the maze, and the arrows are the forces "
             "that steer them.");
    dotio_fight_through(tour, 5, false);

    tour.chapter("Dotio: a state machine with fuzzy rules",
                 "Five states in a state machine, a fuzzy rule for the kamikaze turn and the spawn rate, "
                 "decisions at 20 Hz, and A* on the maze's grid. About 0.055 ms per update.",
                 Audience::programmers);
    tour.caption("ENEMIES: WANDER ALONG A PLANNED PATH INSTEAD OF BY STEERING");
    tour.say("For programmers. Every enemy is a small state machine with five states. Each state "
             "accelerates the enemy on every update, and decides twenty times a second whether to "
             "leave for another.");
    tour.click_row("ENEMIES");
    tour.click_row("WANDER");
    tour.click_row("PATH");
    dotio_fight_through(tour, 5, false);
    tour.say("Routes are A star on the maze's grid of cells. A fuzzy rule weighs when an enemy with "
             "one hit left turns kamikaze, and another one sets how fast new enemies spawn.");
    tour.term("FUZZY RULE: A DECISION BY DEGREE INSTEAD OF BY ONE THRESHOLD");
    tour.click_row("WANDER");
    tour.click_row("STEERING");
    dotio_fight_through(tour, 4, false);
    tour.caption("MOVE SPEED, FIRE INTERVAL AND THE FORCE OF EVERY STATE");
    tour.say("The balance is a difficulty preset, and the menu changes the running copy: how fast "
             "the enemies move and fire, how many there are, and how soon they come.");
    tour.step_row("MOVE SPEED", true, 3);
    tour.step_row("FIRE INTERVAL", false, 2);
    dotio_fight(tour, 3, false);
    tour.caption("SPAWNING: MORE ENEMIES, SOONER");
    tour.click_row("SPAWNING");
    tour.step_row("ACTIVE LIMIT", true, 8);
    tour.step_row("SPAWN RATE", true, 6);
    dotio_fight_through(tour, 7, false);

    tour.caption("SIMULATION: DOUBLE THE UPS, THEN TICK BY TICK");
    tour.say("One update takes about fifty-five microseconds, measured over thirty-six scripted "
             "games. Here it runs at twice its rate, and then one update at a time.");
    tour.click_row("SIMULATION");
    tour.step_row("UPS", true, 1);
    dotio_fight(tour, 3, false);
    tour.step_row("UPS", false, 1);
    tour.click_row("SINGLE TICK");
    click_again(tour, 7);
    tour.wait(0.5);
    tour.click_row("RUNNING");
    tour.listen();

    tour.caption("RESET PARAMETERS RESTORES THE DIFFICULTY PRESET");
    tour.say("Reset Parameters restores the preset, and the game goes on.");
    tour.click_row("RESET PARAMETERS");
    tour.step_row("ZOOM", true, 9);
    tour.toggle_debug_menu();
    dotio_fight_through(tour, 3, true);

    tour.caption("DIFFICULTY, THEN BACK TO THE LAUNCHER");
    tour.open_settings(dotio_sim_lines, dotio_debug_lines);
    tour.pause(0.5, 0.8);
    tour.click_settings_action(SettingsOverlay::leave_x);
    tour.wait(0.9);
    tour.click_menu_footer(kinetra::FooterButton::launcher, difficulty_rows);
    tour.wait(0.9);
}

// i4sim.

/// Row of `file` on a page that lists `files` after `rows_before` other rows. Throws
/// std::runtime_error when the catalog has no such file.
std::size_t row_of(const std::vector<std::filesystem::path> &files, std::string_view file,
                   std::size_t rows_before) {
    const auto found = std::find_if(files.begin(), files.end(),
                                    [&](const auto &path) { return path.filename().string() == file; });
    if (found == files.end())
        throw std::runtime_error("The i4sim catalog has no " + std::string(file));
    return rows_before + static_cast<std::size_t>(found - files.begin());
}

/// Plays until the showcase scene `scene`, which loaded at tour frame `loaded`, has run one whole
/// cycle, so the viewer sees it to the point where it starts over. A tour frame is one of the
/// steps showcase_cycle_steps() counts.
void finish_showcase_cycle(Tour &tour, const std::filesystem::path &scene, long loaded) {
    const long left = loaded + showcase_cycle_steps(scene) - tour.frames();
    if (left > 0)
        tour.wait(double(left) / tour_frames_per_second);
}

/// Leaves the running i4sim blueprint through BLUEPRINTS in the settings panel, to the catalog.
void i4sim_to_catalog(Tour &tour) {
    tour.open_settings(i4sim_sim_lines, i4sim_debug_lines);
    tour.pause(0.6, 0.9);
    tour.click_settings_action(SettingsOverlay::leave_x);
    tour.wait(1.2);
}

void i4sim_part(Tour &tour) {
    const auto directory = i4sim::default_blueprint_directory();
    const auto floors = i4sim::discover_blueprints(directory);
    const auto scenes = i4sim::discover_blueprints(directory / "showcase");
    // The loadscreen lists SHOWCASE first, then the floors.
    const std::size_t catalog_rows = floors.size() + 1;

    tour.caption("I4SIM: A FACTORY FLOOR WITH MOVERS AND PRODUCERS");
    tour.say("The third world is a factory, i four sim.");
    tour.click_menu_page_row(i4sim_row, launcher_rows);
    tour.wait(1.4);
    tour.chapter("i4sim: a factory floor",
                 "Movers carry products between the stations of a floor read from a blueprint. Two "
                 "showcase scenes, then a floor of 29 movers and 18 producers, inspected and started.");
    tour.caption("SHOWCASE: SMALL SCENES WITH THEIR OWN SETUP");
    tour.say("Its showcase scenes are small floors that each show one rule at work.");
    tour.click_menu_page_row(0, catalog_rows);
    tour.pause(0.7, 1.0);
    tour.click_menu_page_row(row_of(scenes, showcase_scene, 0), scenes.size());
    // A scene loads running.
    const long crossing_loaded = tour.frames();
    tour.wait(1.2);
    tour.caption("H CROSSING: FOUR MOVERS SWAP CORNERS WITHOUT PATH PLANNING");
    tour.term("MOVER: A VEHICLE THAT CARRIES PRODUCTS ACROSS THE FLOOR");
    tour.say("Here four movers, the vehicles of the factory, swap corners. Nobody planned a route: "
             "they steer around each other and along the walls.");
    finish_showcase_cycle(tour, directory / "showcase" / showcase_scene, crossing_loaded);
    tour.listen();
    tour.caption("BLUEPRINTS IN THE SETTINGS RETURNS TO THE CATALOG");
    i4sim_to_catalog(tour);
    tour.click_menu_page_row(0, catalog_rows);
    tour.pause(0.7, 1.0);
    tour.click_menu_page_row(row_of(scenes, yield_scene, 0), scenes.size());
    const long yield_loaded = tour.frames();
    tour.wait(1.0);
    tour.caption("MAKE WAY: A PARKED MOVER YIELDS AND PARKS AGAIN");
    tour.say("In this one a parked mover stands in the only lane. The simulation notices that the "
             "other one is stuck, and the parked mover makes way, then parks again.");
    finish_showcase_cycle(tour, directory / "showcase" / yield_scene, yield_loaded);
    tour.listen();
    i4sim_to_catalog(tour);

    tour.caption("A FLOOR OF 4320 BY 2400 MM: 29 MOVERS, 18 PRODUCERS");
    tour.term("BLUEPRINT: A FILE THAT DESCRIBES A FACTORY FLOOR");
    tour.say("A real floor is read from a blueprint: a file that lists its size, its movers and its "
             "producers, the stations that work on a product. This floor has twenty-nine movers and "
             "eighteen producers.");
    tour.click_menu_page_row(row_of(floors, floor_blueprint, 1), catalog_rows);
    tour.wait(1.2);
    // The floor's MOTION and SIMULATION rows come later; BLUEPRINTS is no longer in the debug
    // menu, so the menu is opened here.
    tour.toggle_debug_menu();
    tour.wait(0.6);
    tour.listen();
    tour.caption("A CLICK INSPECTS A MOVER, SHIFT + CLICK GIVES IT A GOAL");
    tour.say("A click inspects a mover: its state, its route and what it waits for. Shift and a "
             "click send it somewhere by hand.");
    // The floor loads paused behind its RUN button, so its movers still stand where the
    // blueprint puts them.
    const auto blueprint = i4sim::load_blueprint(directory / floor_blueprint);
    if (blueprint.movers.empty())
        throw std::runtime_error("The tour's i4sim floor has no movers");
    // A point inside the footprint, whose top-left corner the blueprint gives in millimeters.
    const Vec2 inside_footprint{120, 120};
    // The mover farthest to the lower right: the debug menu covers the upper left.
    Vec2 mover{};
    for (const auto &definition : blueprint.movers) {
        const Vec2 point =
            tour.camera().world_to_screen(kinetra::flip_y(definition.position + inside_footprint));
        if (point.x + point.y > mover.x + mover.y)
            mover = point;
    }
    tour.click_at(mover);
    tour.wait(1.6);
    tour.set_held({Key::shift});
    tour.click_at(at(tour, .44f, .62f));
    tour.set_held({});
    tour.wait(0.8);
    tour.listen();
    tour.caption("SPACE STARTS THE FLOOR");
    tour.say("Space starts the floor. Products now travel from station to station, each one "
             "carried by one mover until it is finished.");
    tour.tap({Key::space});
    tour.wait(6.0);
    tour.listen();

    tour.chapter("i4sim: profiles, planners and traffic",
                 "A steering profile per fleet (here reciprocal avoidance), A* with or without heatmap "
                 "costs, rules in seconds so the update rate only sets the pace, and traffic policies on "
                 "top. Baseline: 0.25 ms per tick with 106 movers, and less since.",
                 Audience::programmers);
    tour.caption("MOTION: THE STEERING PROFILE AND THE PLANNER");
    tour.say("For programmers. How a mover avoids the others is its steering profile. This one is "
             "Reciprocal: the engine's reciprocal avoidance, as in Demo, on a floor measured in "
             "millimeters.");
    tour.click_row("MOTION");
    tour.click_row("PROFILE");
    tour.click_row("RECIPROCAL");
    tour.listen();
    tour.say("Routes are A star on the floor's grid. The default planner also makes crowded cells "
             "dearer, by a heatmap, so that routes spread over the floor.");
    tour.click_row("PLANNER");
    tour.click_row("A*");
    tour.term("HEATMAP: HOW BUSY EVERY CELL OF THE FLOOR HAS BEEN");
    tour.wait(4.0);
    tour.step_row("SPEED", true, 2);
    tour.wait(3.0);
    tour.listen();
    tour.caption("SIMULATION: FOUR TIMES THE UPDATE RATE");
    tour.say("Every rule is written in seconds and millimeters, never in ticks. So the update rate "
             "only sets the pace: here the same factory runs four times as fast.");
    tour.click_row("SIMULATION");
    tour.step_row("UPS", true, 2);
    tour.wait(5.0);
    tour.listen();
    tour.step_row("UPS", false, 2);
    tour.caption("LAYERS: ROUTES, FORCES, BORDERS AND DETECTION, PART BY PART");
    tour.say("The layers split what moves a mover into parts: its route, its velocity, the forces "
             "on it, and the range in which it detects the others.");
    tour.click_row("LAYERS");
    tour.pause();
    // HEATMAP starts off, so hiding DETECTION, VELOCITY and FORCES leaves routes and borders.
    click_rows(tour, {"DETECTION", "VELOCITY", "FORCES"});
    tour.wait(2.2);
    click_rows(tour, {"FORCES", "VELOCITY", "DETECTION"});
    tour.wait(1.0);
    tour.listen();
    tour.caption("TRAFFIC: JUNCTIONS AND CORRIDORS ADMIT ONE MOVER AT A TIME");
    tour.say("Traffic policies are rules on top of steering. Junction and corridor traffic admit "
             "one mover at a time, first come, first served. On the largest floor, with a hundred "
             "and six movers, a tick took a quarter of a millisecond in the baseline measurement, "
             "and less since.");
    tour.click_row("TRAFFIC");
    click_rows(tour, {"JUNCTION TRAFFIC", "CORRIDOR TRAFFIC"});
    tour.wait(5.0);
    tour.listen();

    tour.chapter("i4sim: the operator's view",
                 "Zoom and pan over the running floor, and the same floor with Debug Mode off, as an "
                 "operator sees it.");
    tour.caption("THE WHEEL ZOOMS, W A S D MOVES THE VIEW");
    tour.say("Back to plain language. The wheel zooms and the keys move the view. Frame Scene fits "
             "the floor in the window again.");
    tour.move_to(at(tour, .56f, .52f));
    tour.scroll(9);
    tour.hold({Key::d}, 1.2);
    tour.hold({Key::s}, 0.8);
    tour.wait(2.0);
    tour.caption("FRAME SCENE FITS THE FLOOR IN THE WINDOW AGAIN");
    tour.click_row("SIMULATION");
    tour.click_row("FRAME SCENE");
    tour.wait(1.6);
    tour.toggle_debug_menu();
    tour.listen();

    tour.caption("DEBUG MODE OFF: THE FLOOR AS AN OPERATOR SEES IT");
    tour.say("With Debug Mode off, this is the floor as an operator sees it: movers, stations, and "
             "the products on their way. The inspector stays open on the mover we picked.");
    tour.open_settings(i4sim_sim_lines, i4sim_debug_lines);
    tour.pause(0.5, 0.8);
    tour.click_setting("DEBUG MODE");
    tour.pause(0.4, 0.6);
    tour.click_settings_action(SettingsOverlay::resume_x);
    tour.wait(5.5);
    tour.listen();

    tour.caption("BLUEPRINTS, THEN BACK TO THE LAUNCHER");
    tour.open_settings(i4sim_sim_lines, i4sim_debug_lines);
    tour.pause(0.5, 0.8);
    tour.click_settings_action(SettingsOverlay::leave_x);
    tour.wait(1.0);
    tour.click_menu_footer(kinetra::FooterButton::launcher, catalog_rows);
    tour.wait(1.0);
    tour.caption("");
}

// Evo.

/// The worlds of Evo that the tour starts or points at, as rows of its PLAY page.
constexpr auto evo_meadow = launcher::evo_play_row(launcher::EvoHabitat::meadow),
               evo_hunted_maze = launcher::evo_play_row(launcher::EvoHabitat::maze_with_hunters),
               evo_camps = launcher::evo_play_row(launcher::EvoHabitat::meadow_with_camps),
               evo_settlers = launcher::evo_play_row(launcher::EvoHabitat::settlers);
constexpr auto evo_play_section = static_cast<std::size_t>(launcher::EvoPage::play),
               evo_learn_section = static_cast<std::size_t>(launcher::EvoPage::learn);
/// Rows of Evo's LEARN page the pointer rests on: Demo's school, and the meadow's
/// (evo::school_summaries()).
constexpr std::size_t evo_lab_school_row = 0, evo_habitat_school_row = 3;
/// Clicks on UPS's [+] that make a meadow run eight times as fast, each doubling it.
constexpr int evo_fast = 3;
/// One click more, sixteen times as fast: seven minutes of a settling meadow in half a minute.
constexpr int evo_faster = evo_fast + 1;
/// Pixels at the window's right edge that Evo's population graph takes, below the meadow.
constexpr float evo_graph_room = 320;
/// Seconds the brain panel is on screen in the tour, with room to spare: from the choice of a
/// creature, through the three lines that explain its brain, to the click on HABITATS. The
/// creature the tour selects lives at least this long (lasting_evo_creature).
constexpr float evo_brain_seconds = 60;
/// Clicks the tour gives a creature before it stops: a click selects the creature nearest to
/// it, which for a moment can be one that passes over the one the pointer follows.
constexpr int evo_select_tries = 3;
/// Notches of the wheel that bring the selected creature close: from the whole meadow to
/// about 34 by 19 units, in which the circle of its sight is a third of the window's height.
constexpr int evo_close_notches = 9;
/// Seconds the pointer follows a hunter of the maze.
constexpr double evo_hunter_seconds = 4;

/// Screen position of the living creature of `role` that `rank` puts highest, or nothing when
/// `rank` returns nothing for all of them.
std::optional<Vec2>
evo_creature_point(Tour &tour, evo::Role role,
                   const std::function<std::optional<float>(const evo::Creature &)> &rank) {
    const evo::Creature *best = nullptr;
    float best_rank = 0;
    for (const auto &creature : evo_application(tour).world().creatures()) {
        if (creature.role != role)
            continue;
        if (const auto value = rank(creature); value && (!best || *value > best_rank)) {
            best = &creature;
            best_rank = *value;
        }
    }
    return best ? std::optional(tour.camera().world_to_screen(best->position)) : std::nullopt;
}

/// Screen position of the grazer of `tribe` nearest to screen point `near`, or `near` itself
/// when the tribe has no grazer left.
Vec2 evo_tribe_point(Tour &tour, std::uint8_t tribe, Vec2 near) {
    return evo_creature_point(tour, evo::Role::grazer,
                              [&](const evo::Creature &creature) -> std::optional<float> {
                                  if (creature.tribe != tribe)
                                      return std::nullopt;
                                  return -kinetra::length(tour.camera().world_to_screen(creature.position) -
                                                          near);
                              })
        .value_or(near);
}

/// The creature `id` of the running habitat, or null when it lives no more.
const evo::Creature *evo_creature(Tour &tour, std::uint32_t id) {
    const auto creatures = evo_application(tour).world().creatures();
    const auto found = std::ranges::find(creatures, id, &evo::Creature::id);
    return found == creatures.end() ? nullptr : &*found;
}

/// The grazer whose brain the tour explains: the best fed one in the middle of the window,
/// away from the panels at its edges, that lives for evo_brain_seconds more. Throws
/// std::runtime_error when the meadow holds none.
std::uint32_t evo_subject(Tour &tour) {
    const Vec2 viewport = tour.viewport();
    const auto subject = lasting_evo_creature(
        evo_application(tour).world(), evo_brain_seconds,
        [&](const evo::Creature &creature) -> std::optional<float> {
            const Vec2 screen = tour.camera().world_to_screen(creature.position);
            const bool central = screen.x > .25f * viewport.x && screen.x < .75f * viewport.x &&
                                 screen.y > .25f * viewport.y && screen.y < .7f * viewport.y;
            return creature.role == evo::Role::grazer && central ? std::optional(creature.energy)
                                                                 : std::nullopt;
        });
    if (!subject)
        throw std::runtime_error("Evo's meadow holds no grazer in the middle of the window that lives long "
                                 "enough for the tour to explain its brain: " +
                                 evo_application(tour).status());
    return *subject;
}

/// Stops the tour unless the brain panel shows creature `id`: the voice explains that brain, so
/// it has to be on screen. `when` names the moment for the message.
void require_evo_brain(Tour &tour, std::uint32_t id, std::string_view when) {
    const auto *selected = evo_application(tour).selected();
    if (selected && selected->id == id)
        return;
    throw std::runtime_error("The tour explains the brain of creature " + std::to_string(id) + ", and " +
                             std::string(when) + " the panel shows " +
                             (selected ? "creature " + std::to_string(selected->id) : "no brain") + ": " +
                             evo_application(tour).status());
}

/// Clicks on creature `id` until Evo has selected it, which opens its brain panel and locks
/// the camera on it. Throws std::runtime_error when the creature is gone, or when
/// evo_select_tries clicks each selected another one.
void select_evo_creature(Tour &tour, std::uint32_t id) {
    for (int tries = 0; tries < evo_select_tries; ++tries) {
        tour.click_on([&] {
            const auto *creature = evo_creature(tour, id);
            if (!creature)
                throw std::runtime_error("The tour was about to click creature " + std::to_string(id) +
                                         " of Evo, and it died: " + evo_application(tour).status());
            return tour.camera().world_to_screen(creature->position);
        });
        if (const auto *selected = evo_application(tour).selected(); selected && selected->id == id)
            return;
    }
    require_evo_brain(tour, id, "after " + std::to_string(evo_select_tries) + " clicks on it");
}

/// Screen position of what `pick` chooses at a camp of the settling meadow, taken from the
/// first camp it returns a point for. Throws std::runtime_error with `what` when no camp has it.
Vec2 evo_camp_point(Tour &tour, const std::function<std::optional<Vec2>(const evo::Camp &)> &pick,
                    const char *what) {
    for (const auto &camp : evo_application(tour).world().camps())
        if (const auto point = pick(camp))
            return tour.camera().world_to_screen(*point);
    throw std::runtime_error(
        std::string("The tour shows ") + what +
        " in Evo's settling meadow, and no camp has one: " + evo_application(tour).status());
}

/// Leaves the running habitat through HABITATS in the settings panel, to Evo's page of the
/// launcher. Every habitat's panel has the same rows; the hand's tools are on its toolbar.
void evo_to_habitats(Tour &tour) {
    tour.open_settings(evo_sim_lines, evo_debug_lines);
    tour.pause(0.5, 0.8);
    tour.click_settings_action(SettingsOverlay::leave_x);
    tour.wait(0.9);
}

void evo_part(Tour &tour) {
    tour.caption("EVO: CREATURES THAT LEARN FROM THE OTHER THREE, THEN EVOLVE");
    tour.say("The fourth world is Evo.");
    tour.click_menu_page_row(evo_row, launcher_rows);
    tour.pause(0.6, 0.9);
    // Evo's page: LEARN and PLAY; PLAY has its worlds, the film's settlers among the first.
    tour.click_menu_page_row(evo_play_section, evo_page_rows);
    tour.pause(0.5, 0.8);
    const auto worlds = tour.menu_layout(play_rows);
    tour.move_to(worlds.row_center(evo_settlers) + Vec2{50, 2});
    tour.pause(0.3, 0.5);
    // The graph of the meadow that starts takes the corner the chapter's name is in.
    tour.keep_corner_free(evo_graph_room);
    click_listed_row(tour, evo_meadow, play_rows);

    tour.chapter("Evo: creatures that learn, then evolve",
                 "Creatures with a small neural network as their brain go to school with the AI of Demo, "
                 "Dotio and i4sim, then eat, breed with mutations and die in a meadow. Sped up, one tribe "
                 "takes it over.");
    tour.caption("EVO: EVERY CREATURE HAS A SMALL NEURAL NETWORK AS ITS BRAIN");
    tour.say("Nobody programmed what these creatures do. Each has a small neural network as its "
             "brain, and decides with it where to go.");
    tour.term("NEURAL NETWORK: NUMBERS GO IN, A DECISION COMES OUT, AND THE WEIGHTS BETWEEN CAN CHANGE");
    tour.listen();

    tour.caption("THREE TRIBES: PUPILS OF DEMO IN ORANGE, OF DOTIO IN SKY BLUE, OF I4SIM IN GREEN");
    tour.say("First they went to school. One watched the agents of Demo, one the enemies of Dotio "
             "and one the movers of i four sim, and learned to do as its teacher did. Their copies "
             "are three tribes: orange, sky blue and green.");
    for (const std::uint8_t tribe :
         {evo::school::demo_tribe, evo::school::dotio_tribe, evo::school::i4sim_tribe}) {
        tour.move_to(evo_tribe_point(tour, tribe, at(tour, .5f, .45f)));
        tour.wait(1.8);
    }
    tour.listen();

    tour.caption("FOOD IS GREEN: ENOUGH OF IT GIVES A CHILD, NONE OF IT IS THE END");
    tour.say("Then they live in this meadow. A creature that eats enough has a child, which gets "
             "its brain with small random changes. One that runs out of energy is gone. Nothing "
             "else scores them.");
    tour.term("MUTATION: A CHILD GETS ITS PARENT'S BRAIN WITH SMALL RANDOM CHANGES");
    tour.listen();

    tour.caption("UPS: EIGHT TIMES AS FAST, SO GENERATIONS FLY BY");
    tour.toggle_debug_menu();
    tour.pause(0.5, 0.8);
    tour.step_row("UPS", true, evo_fast);
    tour.say("Sped up, generations fly by. The census at the lower left counts the living of each "
             "tribe, and the graph at the lower right counts them all. In this run the pupils of "
             "Demo, in orange, take over the meadow.");
    tour.wait(7);
    tour.caption("LOWER LEFT: THE CENSUS, A ROW PER TRIBE: DEMO, DOTIO, I4SIM");
    tour.wait(17);
    tour.listen();
    // The voice said who wins; a tour whose meadow went otherwise stops here.
    if (const auto count = evo::census(evo_application(tour).world());
        count.tribes.empty() || 10 * count.tribes[evo::school::demo_tribe] < 9 * count.population)
        throw std::runtime_error("The tour says Demo's tribe takes over Evo's meadow, and it did not: " +
                                 evo_application(tour).status());

    tour.chapter("Evo: senses, a network and a genome",
                 "A click shows a brain at work: 32 senses, 12 hidden units and 3 outputs. Its 435 weights "
                 "are the genome, and a child gets each changed with a chance of 8 percent. School is "
                 "gradient descent on what a teacher sensed and did.",
                 Audience::programmers);
    tour.step_row("UPS", false, evo_fast);
    tour.toggle_debug_menu();
    tour.caption("A CLICK SHOWS WHAT A CREATURE SENSES AND ITS BRAIN AT WORK");
    tour.say("For programmers. A click shows a brain at work. Thirty-two senses go in: the "
             "direction of its food, its speed and its hunger, and how near bodies, walls and "
             "hunters are in eight sectors around it.");
    // The voice explains the brain in the panel for three lines; a tour in which the panel
    // closed, or shows another creature, stops at the end of the line.
    const auto subject = evo_subject(tour);
    select_evo_creature(tour, subject);
    // The click locked the camera on the creature. The tour keeps the lock and comes closer,
    // so the creature stays in the middle with what it senses around it.
    tour.pause(0.4, 0.7);
    tour.scroll(evo_close_notches);
    tour.listen();
    require_evo_brain(tour, subject, "after the line about its senses");
    tour.caption("32 SENSES, 12 HIDDEN UNITS, 3 OUTPUTS: FORWARD, LEFT AND CALL");
    tour.say("Twelve hidden units lead to three outputs: forward, left, and a call. The four "
             "hundred and thirty-five weights are the genome. A child gets them, each changed "
             "with a chance of eight percent.");
    tour.term("GENOME: THE 435 WEIGHTS OF A BRAIN, WHICH A CHILD INHERITS");
    tour.listen();
    require_evo_brain(tour, subject, "after the line about its outputs and genome");
    tour.caption("SCHOOL: GRADIENT DESCENT ON WHAT A TEACHER SENSED AND DID");
    tour.say("School is gradient descent on lessons: what a teacher sensed, and what it did next. "
             "No teacher ever saw food. They headed for a waypoint, and in the meadow food takes "
             "the waypoint's place.");
    tour.listen();
    require_evo_brain(tour, subject, "after the line about school");
    tour.caption("HABITATS IN THE SETTINGS LEADS TO EVO'S OTHER HABITATS");
    evo_to_habitats(tour);
    click_listed_row(tour, evo_hunted_maze, play_rows);

    tour.chapter(
        "Evo: hunters, calls and duels",
        "A maze with hunters: pupils of Demo that chase grazers as they learned to walk to a waypoint. Calls "
        "that have no meaning yet. Creatures as codes that duel, and imitation within a lifetime.");
    tour.caption("A MAZE WITH HUNTERS: THE RINGS CATCH THE DISCS");
    tour.say("Back to plain language. This is a maze, with hunters: the rings. They went to school "
             "too, and what they learned as walking to a waypoint is now chasing prey.");
    // The pointer follows a hunter and leaves it unclicked: a click locks the camera on it, and
    // the maze, which fits the window, would slide out of it and stay there.
    tour.play(evo_hunter_seconds, [&](int) {
        tour.aim_at(evo_creature_point(tour, evo::Role::hunter, [&](const evo::Creature &hunter) {
                        return std::optional(-kinetra::length(tour.camera().world_to_screen(hunter.position) -
                                                              tour.pointer()));
                    }).value_or(tour.pointer()));
    });
    tour.listen();
    tour.say("No teacher ever met a hunter, so no pupil knows how to flee. If fleeing comes, it "
             "comes from evolution.");
    tour.move_to(at(tour, .5f, .04f));
    tour.listen();
    tour.caption("PALE CIRCLES: CREATURES THAT CALL");
    tour.say("The pale circles are calls. No teacher calls either, so what a call means is left to "
             "evolution. So far it means nothing: over thirty simulated minutes, a meadow that "
             "hears did no better than a deaf one.");
    tour.listen();
    tour.caption("ALSO IN EVO: CREATURES AS CODES, DUELS, AND IMITATION WITHIN A LIFETIME");
    tour.say("A creature can be shared as a line of text, and two of them can duel, to see whose "
             "children outlive the other's. And with imitation on, a creature also learns from "
             "its best fed neighbor while it lives.");
    tour.listen();
    tour.caption("HABITATS, THEN THE FIRST PAGE: A MEADOW WITH CAMPS");
    evo_to_habitats(tour);
    click_listed_row(tour, evo_camps, play_rows);

    tour.chapter("Evo: camps, fire and a village",
                 "Grazers carry wood and stone to camps and find fire, then huts, fields and carts. "
                 "Know-how is taught; how much they work is inherited, and evolves.");
    tour.caption("WOOD AND STONE LIE IN THE MEADOW, AND FED GRAZERS CARRY THEM TO A CAMP");
    tour.say("This meadow has hunters too, and something new: wood and stone. A grazer that has eaten "
             "enough picks them up and carries them to a camp of its tribe.");
    tour.listen();
    tour.caption("A CAMP TRIES TO LIGHT A FIRE: ONE TRY IN TWENTY CATCHES");
    tour.toggle_debug_menu();
    tour.pause(0.5, 0.8);
    tour.step_row("UPS", true, evo_faster);
    tour.say("At a camp they try to light a fire, and mostly fail. When a try catches, that creature "
             "knows fire. Its children are taught it, and others of its tribe learn it in the fire's "
             "light. No gene holds it: it is knowledge, and it can be lost.");
    tour.term("KNOW-HOW: FOUND BY TRYING, TAUGHT TO CHILDREN, SEEN AT A FIRE, NOT INHERITED");
    tour.listen();
    tour.caption("IN A FIRE'S LIGHT NO HUNTER CATCHES A GRAZER");
    tour.say("In the light of a fire no hunter smells or catches a grazer. Measured on eight seeds, "
             "a meadow with fire held almost half as many grazers again as one without.");
    tour.move_to(evo_camp_point(
        tour, [](const evo::Camp &camp) { return camp.fire ? std::optional(camp.center) : std::nullopt; },
        "a fire"));
    tour.listen();
    tour.caption("BY ITS FIRE A CAMP FINDS THE NEXT CRAFTS: HUTS, FIELDS, CARTS");
    tour.say("By its fire a camp finds the next crafts, one after the other. Huts, where a grazer is "
             "safe without a fire. Fields, which a grazer sows and which then grow food. And the "
             "wheel: carts that carry more, from farther away.");
    tour.listen();
    tour.step_row("UPS", false, evo_faster);
    tour.toggle_debug_menu();
    // The voice named what stands in a camp; a tour whose meadow went otherwise stops here.
    tour.caption("A HUT: SHELTER WITHOUT A FIRE");
    tour.move_to(evo_camp_point(
        tour,
        [](const evo::Camp &camp) { return camp.hut_count > 0 ? std::optional(camp.huts[0]) : std::nullopt; },
        "a hut"));
    tour.wait(2.2);
    tour.caption("A FIELD: SOWN SEEDS RIPEN INTO FOOD");
    tour.move_to(evo_camp_point(
        tour,
        [](const evo::Camp &camp) { return camp.field ? std::optional(camp.field->center) : std::nullopt; },
        "a field"));
    tour.wait(2.2);
    if (evo_application(tour).world().tally().carts == 0)
        throw std::runtime_error(
            "The tour says the camps make carts in Evo's settling meadow, and none did: " +
            evo_application(tour).status());
    tour.caption("LOWER LEFT: DILIGENCE, HOW MUCH A LINE WORKS, IS INHERITED AND EVOLVES");
    tour.say("How much a creature works is inherited, as its brain is. Over many runs it falls. A "
             "tribe does better when all work, but inside a tribe the one that works less has more "
             "children. Nobody wrote that rule. Evolution found it.");
    tour.term("DILIGENCE: A CHILD GETS ITS PARENT'S WITH A SMALL RANDOM CHANGE");
    tour.listen();
    tour.caption("HABITATS, BACK, AND LEARN: WHERE EVO'S CREATURES LEARNED");
    evo_to_habitats(tour);
    tour.click_menu_footer(kinetra::FooterButton::launcher, play_rows);
    tour.pause(0.5, 0.8);
    tour.click_menu_page_row(evo_learn_section, evo_page_rows);
    if (!tour.in_menu() || tour.menu().page_title() != "LEARN")
        throw std::runtime_error("BACK and LEARN did not open Evo's page of schools");
    tour.say("Under learn, Evo shows where its creatures learned: from the other three labs, and "
             "in each habitat, whose best creatures found the open world.");
    const auto schools = tour.menu_layout(school_rows);
    for (const auto school : {evo_lab_school_row, evo_habitat_school_row}) {
        tour.move_to(schools.row_center(school) + Vec2{40, 2});
        tour.pause(2.4, 3.0);
    }
    tour.listen();
    tour.caption("BACK, THEN THE LAUNCHER");
    tour.click_menu_footer(kinetra::FooterButton::launcher, school_rows);
    tour.pause(0.4, 0.6);
    tour.click_menu_footer(kinetra::FooterButton::launcher, evo_page_rows);
    tour.wait(0.9);
    tour.caption("");
    tour.keep_corner_free(0);
}

// How the project is made, and the end.

void closing_part(Tour &tour) {
    tour.caption("");
    tour.chapter("How Kinetra-Lab is made",
                 "An AI coding agent writes the code and one person directs: an issue, a plan in a pull "
                 "request, tests, the agent's own review, checks on Linux and Windows, and the plan as a "
                 "wiki page after the merge.");
    tour.slide("HOW KINETRA-LAB IS MADE");
    tour.say("One more thing: how this is made. The code is written by an AI coding agent, directed "
             "by one person.");
    tour.slide_line("AN AI CODING AGENT WRITES THE CODE, ONE PERSON DIRECTS");
    tour.listen();
    tour.say("Every change starts as an issue: the idea, and the decisions the two took together.");
    tour.slide_line("1  AN ISSUE: THE IDEA AND ITS DECISIONS");
    tour.listen();
    tour.say("A change with a design choice gets a written plan in a pull request, before any code.");
    tour.slide_line("2  A PLAN IN A PULL REQUEST, BEFORE THE CODE");
    tour.listen();
    tour.say("Tests come with the change. The agent reviews its own work, and the checks build and "
             "test it on Linux and on Windows.");
    tour.slide_line("3  TESTS, THE AGENT'S OWN REVIEW, CHECKS ON LINUX AND WINDOWS");
    tour.listen();
    tour.say("After the merge, the plan becomes a page in the project's wiki, so the reason for a "
             "change can be read later.");
    tour.slide_line("4  AFTER THE MERGE, THE PLAN IS A PAGE IN THE WIKI");
    tour.listen();
    tour.say("This video is made the same way. A script plays the applications with a fixed seed, so "
             "the tour can be made again whenever they change.");
    tour.slide_line("5  THIS VIDEO: A SCRIPT PLAYS THE APPLICATIONS, THE SAME EVERY TIME");
    tour.listen();
    tour.wait(1.0);
    tour.end_slide();

    tour.chapter("Where to find it", "Kinetra and Kinetra-Lab are open source under the MIT license. The "
                                     "links and a Windows download are below.");
    tour.caption("GITHUB.COM/SMB-M87/KINETRA-LAB");
    tour.say("Kinetra and Kinetra Lab are open source. The links are in the description, with a "
             "Windows download that needs no installation.");
    tour.wait(2.0);
    tour.say("Thank you for watching.");
    tour.move_to(
        tour.menu_layout(launcher_rows).footer_center(*tour.menu().footer_x(kinetra::FooterButton::exit)) +
        Vec2{0, 2});
    tour.listen();
    tour.pause(0.5, 0.8);
    tour.click();
}

/// The tour's parts in the order they play.
struct Part {
    std::string_view name;
    void (*play)(Tour &);
};
constexpr Part parts[]{{"opening", opening_part}, {"demo", demo_part},   {"scenarios", scenarios_part},
                       {"dotio", dotio_part},     {"i4sim", i4sim_part}, {"evo", evo_part},
                       {"closing", closing_part}};
constexpr auto part_names = [] {
    std::array<std::string_view, std::size(parts)> names{};
    for (std::size_t i = 0; i < names.size(); ++i)
        names[i] = parts[i].name;
    return names;
}();
} // namespace

const demo::Application &demo_application(Tour &tour) {
    return dynamic_cast<demo::Session &>(tour.session()).application();
}

Vec2 nearest_demo_agent(Tour &tour, Vec2 near) {
    const auto &scene = demo_application(tour).simulation();
    std::optional<Vec2> best;
    for (const auto &agent : scene.population().agents()) {
        if (!agent.active())
            continue;
        const Vec2 point = tour.camera().world_to_screen(scene.bodies().world().body(agent.body()).position);
        if (!best || kinetra::length(point - near) < kinetra::length(*best - near))
            best = point;
    }
    return best.value_or(near);
}

const evo::Application &evo_application(Tour &tour) {
    return dynamic_cast<evo::Session &>(tour.session()).application();
}

std::optional<std::uint32_t>
lasting_evo_creature(const evo::World &world, float seconds,
                     const std::function<std::optional<float>(const evo::Creature &)> &rank) {
    if (!(seconds >= 0))
        throw std::invalid_argument("lasting_evo_creature needs a time of zero seconds or more");
    // The world draws from generators it holds, so a copy that runs on is its future.
    evo::World later = world;
    for (auto ticks = static_cast<long>(seconds / world.settings().tick_seconds); ticks > 0; --ticks)
        later.tick();
    std::optional<std::uint32_t> best;
    float best_rank = 0;
    for (const auto &creature : world.creatures()) {
        if (std::ranges::find(later.creatures(), creature.id, &evo::Creature::id) == later.creatures().end())
            continue;
        if (const auto value = rank(creature); value && (!best || *value > best_rank)) {
            best = creature.id;
            best_rank = *value;
        }
    }
    return best;
}

std::span<const std::string_view> tour_parts() {
    return part_names;
}

void require_tour_parts(std::span<const std::string> names) {
    for (const auto &name : names)
        if (std::ranges::find(part_names, name) == part_names.end())
            throw std::invalid_argument("The tour has no part " + name);
}

void play_tour(Tour &tour, std::span<const std::string> selected) {
    require_tour_parts(selected);
    for (const auto &part : parts)
        if (selected.empty() || std::ranges::find(selected, part.name) != selected.end())
            part.play(tour);
    tour.listen();
    tour.fade_out(1.2);
}
} // namespace capture
