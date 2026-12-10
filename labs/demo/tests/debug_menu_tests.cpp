// Window-free tests for the Demo's debug menu (demo/debug/menu.h, demo/debug/choices.h):
// which rows it lists, what they change in the application's tuning and in the choices, and
// which commands a frame gets from them.
#include "../src/cards.h"
#include "demo/debug/menu.h"
#include "kinetra_lab/inspector_trace.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using demo::Application;
using demo::FrameCommands;
using demo::Layer;
using kinetra::DebugEntryKind;

/// An application with a few agents, the debug menu's choices and a camera at the Demo's zoom.
struct Fixture {
    Application application{8, 42};
    demo::DebugChoices choices;
    kinetra::Camera2D camera;

    Fixture() {
        camera.pixels_per_unit = demo::initial_zoom;
        advance();
    }
    /// One frame as the session runs it, in debug mode, with `commands` as the frame's input.
    void advance(FrameCommands commands = {}, double elapsed = 0) {
        choices.apply(commands, true, false, 0);
        application.advance(elapsed, commands, camera);
        choices.zoom.observe(camera);
    }
    std::vector<std::string> labels() {
        std::vector<std::string> result;
        for (const auto &row : demo::debug_menu(application, choices))
            result.push_back(row.label);
        return result;
    }
    /// The row `label` of the menu as it stands.
    kinetra::DebugEntry row(std::string_view label) {
        for (auto &candidate : demo::debug_menu(application, choices))
            if (candidate.label == label)
                return candidate;
        FAIL("The debug menu has no row " << label);
        return {};
    }
    /// Opens the section `label`, unless it is open already.
    void open(std::string_view label) {
        const auto heading = row(label);
        REQUIRE(heading.kind == DebugEntryKind::group);
        if (!heading.active())
            heading.action();
    }
};

/// The commands the choices make of a frame without input.
FrameCommands applied(demo::DebugChoices &choices, bool debug_mode = true, bool pointer_captured = false,
                      float wheel = 0) {
    FrameCommands commands;
    choices.apply(commands, debug_mode, pointer_captured, wheel);
    return commands;
}
} // namespace

TEST_CASE("the menu starts with the simulation section open and ends with zoom ghost camera and reset") {
    Fixture f;
    CHECK(f.labels() == std::vector<std::string>{"SIMULATION", "RUNNING", "SINGLE TICK", "UPS", "FPS",
                                                 "GRAVITY", "LAYERS", "MOTION", "AGENTS", "SYSTEMS", "ZOOM",
                                                 "GHOST CAMERA", "RESET PARAMETERS"});
    const auto menu = demo::debug_menu(f.application, f.choices);
    CHECK((menu[0].kind == DebugEntryKind::group && menu[0].active() && menu[0].depth == 0));
    CHECK(menu[1].depth == 1);
    CHECK_MESSAGE((menu[10].rule_above && menu[10].depth == 0), "a rule sets the commands apart");
    CHECK((menu[11].kind == DebugEntryKind::check && menu[11].depth == 0 && !menu[11].active()));
}

TEST_CASE("a section heading opens its rows and closes the open section") {
    Fixture f;
    f.row("LAYERS").action();
    CHECK(f.labels() == std::vector<std::string>{"SIMULATION", "LAYERS", "VELOCITY", "FORCES", "AIDS",
                                                 "PATHS", "COLLISION SHAPES", "ACTIVE AGENTS", "HOME RANGE",
                                                 "MOTION", "AGENTS", "SYSTEMS", "ZOOM", "GHOST CAMERA",
                                                 "RESET PARAMETERS"});
    f.row("LAYERS").action();
    CHECK(f.labels() == std::vector<std::string>{"SIMULATION", "LAYERS", "MOTION", "AGENTS", "SYSTEMS",
                                                 "ZOOM", "GHOST CAMERA", "RESET PARAMETERS"});
}

TEST_CASE("the layer rows carry their colors and start as the session shows them") {
    Fixture f;
    f.open("LAYERS");
    // A scenario opens with VELOCITY and PATHS only.
    for (const char *label : {"VELOCITY", "PATHS", "COLLISION SHAPES", "ACTIVE AGENTS"}) {
        CAPTURE(label);
        const auto row = f.row(label);
        const bool on = std::string(label) == "VELOCITY" || std::string(label) == "PATHS";
        CHECK((row.kind == DebugEntryKind::check && row.depth == 1 && row.active() == on));
        CHECK(row.swatch);
    }
    CHECK_FALSE(f.row("HOME RANGE").active());
    // FORCES is drawn in the colors of its parts, so its own row has none.
    CHECK((f.row("FORCES").depth == 1 && !f.row("FORCES").active() && !f.row("FORCES").swatch));
    CHECK(f.choices.drawn_layers(true) == demo::starting_layers);
    const auto paths = f.row("PATHS");
    REQUIRE(paths.swatch);
    CHECK(paths.swatch->b == demo::layer_color::paths.b);
    f.row("HOME RANGE").action();
    f.row("VELOCITY").action();
    const auto layers = f.choices.drawn_layers(true);
    CHECK(layers.selected(Layer::home_range));
    CHECK_FALSE(layers.selected(Layer::velocity));
    CHECK_MESSAGE(f.choices.drawn_layers(false) == demo::Layers{}, "outside debug mode no layer is drawn");
}

TEST_CASE("the layers section lists every layer and part in its order and depth when all are on") {
    Fixture f;
    f.open("MOTION");
    f.row("AVOIDANCE").action();
    f.row("LEGACY").action();
    f.open("LAYERS");
    f.row("FORCES").action();
    f.row("AIDS").action();
    // Label, depth and whether the row shows a swatch, in the menu's order.
    struct Expected {
        std::string_view label;
        int depth;
        bool swatch;
    };
    const Expected expected[]{
        {"VELOCITY", 1, true},  {"FORCES", 1, false},          {"SEEK", 2, true},
        {"AVOIDANCE", 2, true}, {"SEPARATION", 2, true},       {"RESULT", 2, true},
        {"AIDS", 1, false},     {"ENCOUNTER", 2, true},        {"WANTED", 2, true},
        {"TRAIL", 2, true},     {"SENSING", 2, true},          {"ALL BODIES", 2, false},
        {"PATHS", 1, true},     {"COLLISION SHAPES", 1, true}, {"ACTIVE AGENTS", 1, true},
        {"HOME RANGE", 1, true}};
    const auto layer_rows = [&f] {
        std::vector<kinetra::DebugEntry> rows;
        bool in_layers = false;
        for (auto &row : demo::debug_menu(f.application, f.choices)) {
            if (row.depth == 0 || row.kind == DebugEntryKind::group)
                in_layers = row.label == "LAYERS";
            else if (in_layers)
                rows.push_back(std::move(row));
        }
        return rows;
    };
    auto rows = layer_rows();
    REQUIRE(rows.size() == std::size(expected));
    for (std::size_t i = 0; i < rows.size(); ++i) {
        CAPTURE(expected[i].label);
        CHECK(rows[i].label == expected[i].label);
        CHECK(rows[i].kind == DebugEntryKind::check);
        CHECK(rows[i].depth == expected[i].depth);
        CHECK(rows[i].swatch.has_value() == expected[i].swatch);
    }
    // A click on a row switches that row's layer alone; a second click switches it back.
    const auto checks = [&] {
        std::vector<bool> result;
        for (const auto &row : layer_rows())
            result.push_back(row.active());
        return result;
    };
    const auto before = checks();
    // The parents are left out: switching one off hides its parts.
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (expected[i].label == "FORCES" || expected[i].label == "AIDS")
            continue;
        CAPTURE(expected[i].label);
        layer_rows()[i].action();
        auto changed = before;
        changed[i] = !changed[i];
        CHECK(checks() == changed);
        layer_rows()[i].action();
        CHECK(checks() == before);
    }
}

TEST_CASE("a layer that is switched off keeps the selection of its parts") {
    Fixture f;
    f.open("LAYERS");
    f.row("FORCES").action();
    f.row("AIDS").action();
    f.row("RESULT").action();
    f.row("ALL BODIES").action();
    f.row("FORCES").action();
    f.row("AIDS").action();
    CHECK(applied(f.choices).aids == kinetra::AidedBodies::none);
    CHECK_FALSE(applied(f.choices).forces);
    f.row("FORCES").action();
    f.row("AIDS").action();
    CHECK_FALSE(f.row("RESULT").active());
    CHECK(f.row("SEEK").active());
    CHECK(f.row("ALL BODIES").active());
    CHECK(f.row("TRAIL").active());
    CHECK(applied(f.choices).aids == kinetra::AidedBodies::all);
    CHECK(applied(f.choices).forces);
}

TEST_CASE("gravity starts on in Gravity alone and stays there outside debug mode") {
    // Terrain: the row starts off; on in debug mode, off outside it.
    Fixture f;
    CHECK_FALSE(f.row("GRAVITY").active());
    CHECK(f.application.simulation().bodies().world().gravity == kinetra::Vec2{});
    f.row("GRAVITY").action();
    CHECK(f.row("GRAVITY").active());
    f.advance();
    CHECK(f.application.simulation().bodies().world().gravity == kinetra::Vec2{0, -9.81f});
    FrameCommands outside;
    f.choices.apply(outside, false, false, 0);
    f.application.advance(0, outside, f.camera);
    CHECK(f.application.simulation().bodies().world().gravity == kinetra::Vec2{});
    CHECK_MESSAGE(f.row("GRAVITY").active(), "leaving debug mode keeps the row's choice");

    // Gravity: the row starts on, and its choice holds also outside debug mode.
    Application application(0, 42, demo::Scenario::gravity);
    demo::DebugChoices choices;
    kinetra::Camera2D camera;
    CHECK(application.simulation().bodies().world().gravity == kinetra::Vec2{0, -9.81f});
    const auto gravity_row = [&application, &choices] {
        for (auto &row : demo::debug_menu(application, choices))
            if (row.label == "GRAVITY")
                return row;
        FAIL("The debug menu has no row GRAVITY");
        return kinetra::DebugEntry{};
    };
    const auto frame = [&](bool debug_mode) {
        FrameCommands commands;
        choices.apply(commands, debug_mode, false, 0);
        application.advance(0, commands, camera);
        return application.simulation().bodies().world().gravity;
    };
    CHECK(gravity_row().active());
    CHECK(frame(false) == kinetra::Vec2{0, -9.81f});
    CHECK(frame(true) == kinetra::Vec2{0, -9.81f});
    gravity_row().action();
    CHECK_FALSE(gravity_row().active());
    CHECK(frame(true) == kinetra::Vec2{});
    CHECK(frame(false) == kinetra::Vec2{});
    gravity_row().action();
    CHECK(frame(false) == kinetra::Vec2{0, -9.81f});
}

TEST_CASE("FORCES lists its parts while it is on and makes the scene record the forces") {
    Fixture f;
    f.open("LAYERS");
    CHECK_FALSE(f.application.simulation().record().records_forces());
    f.row("FORCES").action();
    // Reciprocal avoidance, the default, has no separation to show.
    CHECK(f.labels() == std::vector<std::string>{"SIMULATION", "LAYERS", "VELOCITY", "FORCES", "SEEK",
                                                 "AVOIDANCE", "RESULT", "AIDS", "PATHS", "COLLISION SHAPES",
                                                 "ACTIVE AGENTS", "HOME RANGE", "MOTION", "AGENTS", "SYSTEMS",
                                                 "ZOOM", "GHOST CAMERA", "RESET PARAMETERS"});
    // RESULT, the acceleration that is applied, is a part like the others and starts on.
    for (const auto &[label, color] : {std::pair{"SEEK", demo::layer_color::seek_force},
                                       std::pair{"AVOIDANCE", demo::layer_color::avoidance_force},
                                       std::pair{"RESULT", demo::layer_color::result_force}}) {
        CAPTURE(label);
        const auto row = f.row(label);
        CHECK((row.depth == 2 && row.active() && row.swatch && row.swatch->r == color.r &&
               row.swatch->g == color.g && row.swatch->b == color.b));
    }
    FrameCommands commands;
    f.choices.apply(commands, true, false, 0);
    CHECK(commands.forces);
    f.application.advance(1.0 / 60, commands, f.camera);
    CHECK(f.application.simulation().record().records_forces());
    // Outside Debug Mode nothing is drawn, so nothing is recorded.
    f.choices.apply(commands, false, false, 0);
    CHECK_FALSE(commands.forces);
    f.application.advance(1.0 / 60, commands, f.camera);
    CHECK_FALSE(f.application.simulation().record().records_forces());

    f.open("MOTION");
    f.row("AVOIDANCE").action();
    f.row("LEGACY").action();
    f.open("LAYERS");
    CHECK(f.row("SEPARATION").depth == 2);
    // A part's row switches that part alone.
    CHECK(f.choices.drawn_layers(true).shows(Layer::result));
    f.row("RESULT").action();
    CHECK_FALSE(f.choices.drawn_layers(true).selected(Layer::result));
    CHECK(f.choices.drawn_layers(true).shows(Layer::seek));
    f.row("FORCES").action();
    CHECK_FALSE(f.choices.drawn_layers(true).selected(Layer::forces));
    CHECK_FALSE(f.choices.drawn_layers(true).shows(Layer::seek));
    for (const char *part : {"SEEK", "AVOIDANCE", "SEPARATION", "RESULT"})
        for (const auto &row : demo::debug_menu(f.application, f.choices))
            CHECK_MESSAGE(row.label != part, "a part is listed while FORCES is off");
}

TEST_CASE("the motion section lists the rows of the chosen avoidance model") {
    Fixture f;
    f.open("MOTION");
    CHECK(f.labels() == std::vector<std::string>{"SIMULATION", "LAYERS", "MOTION", "AVOIDANCE", "MAX SPEED",
                                                 "ACCELERATION", "RESPONSE", "CLEARANCE", "HORIZON",
                                                 "PASSING BIAS", "AGENTS", "SYSTEMS", "ZOOM", "GHOST CAMERA",
                                                 "RESET PARAMETERS"});
    CHECK(f.row("AVOIDANCE").value() == "RECIPROCAL");
    CHECK(applied(f.choices).reciprocal_avoidance);
    f.row("AVOIDANCE").action();
    const auto legacy = f.row("LEGACY");
    CHECK((legacy.kind == DebugEntryKind::choice && legacy.depth == 2 && !legacy.active()));
    CHECK(f.row("RECIPROCAL").active());
    legacy.action();
    CHECK(f.row("AVOIDANCE").value() == "LEGACY");
    CHECK_FALSE(applied(f.choices).reciprocal_avoidance);
    CHECK(f.labels() == std::vector<std::string>{"SIMULATION", "LAYERS", "MOTION", "AVOIDANCE", "MAX SPEED",
                                                 "ACCELERATION", "RESPONSE", "CLEARANCE", "LOOKAHEAD",
                                                 "SEPARATION", "SEP WEIGHT", "AGENTS", "SYSTEMS", "ZOOM",
                                                 "GHOST CAMERA", "RESET PARAMETERS"});
}

TEST_CASE("the agents section chooses the wander mode and lists the steering rows only for steering") {
    Fixture f;
    f.open("AGENTS");
    CHECK(f.labels() == std::vector<std::string>{"SIMULATION", "LAYERS", "MOTION", "AGENTS", "WANDER",
                                                 "HOME RANGE", "WANDER REACH", "WANDER JITTER",
                                                 "CLICK SETS GOAL", "PASSING", "SYSTEMS", "ZOOM",
                                                 "GHOST CAMERA", "RESET PARAMETERS"});
    CHECK(f.row("WANDER").value() == "STEERING");
    f.row("WANDER").action();
    f.row("ROUTE").action();
    CHECK(f.application.tuning().wander.mode == demo::WanderMode::route);
    CHECK(f.row("WANDER").value() == "ROUTE");
    CHECK(f.labels() == std::vector<std::string>{"SIMULATION", "LAYERS", "MOTION", "AGENTS", "WANDER",
                                                 "HOME RANGE", "CLICK SETS GOAL", "PASSING", "SYSTEMS",
                                                 "ZOOM", "GHOST CAMERA", "RESET PARAMETERS"});
}

TEST_CASE("PASSING starts off, reaches the scene through the commands and is reset by RESET PARAMETERS") {
    Fixture f;
    f.open("AGENTS");
    const auto passing = f.row("PASSING");
    CHECK((passing.kind == DebugEntryKind::check && passing.depth == 1 && !passing.active()));
    CHECK_FALSE(applied(f.choices).passing);
    passing.action();
    CHECK(f.choices.passing);
    const auto commands = applied(f.choices);
    CHECK(commands.passing);
    kinetra::Camera2D camera;
    f.application.advance(0, commands, camera);
    CHECK(f.application.simulation().passing().on());
    f.row("RESET PARAMETERS").action();
    CHECK_FALSE(f.choices.passing);
    CHECK_FALSE(applied(f.choices).passing);
}

TEST_CASE("every tuning row changes its value and stops at a value the scene can run with") {
    Fixture f;
    f.open("MOTION");
    f.row("MAX SPEED").increase();
    CHECK(f.application.tuning().motion.max_speed == 5);
    CHECK(f.row("MAX SPEED").value() == "5");
    f.row("CLEARANCE").decrease();
    CHECK(f.application.tuning().motion.clearance == 0);
    // However often a row is clicked, the tuning stays valid and the scene keeps running.
    const auto exhaust = [&](std::initializer_list<const char *> labels) {
        for (const char *label : labels)
            for (const bool up : {true, false}) {
                for (int click = 0; click < 200; ++click)
                    up ? f.row(label).increase() : f.row(label).decrease();
                CAPTURE(label);
                CAPTURE(up);
                CHECK_NOTHROW(demo::validate(f.application.tuning()));
                CHECK_NOTHROW(f.advance({}, 1.0 / 60));
            }
    };
    exhaust({"MAX SPEED", "ACCELERATION", "RESPONSE", "CLEARANCE", "HORIZON", "PASSING BIAS"});
    f.row("AVOIDANCE").action();
    f.row("LEGACY").action();
    exhaust({"LOOKAHEAD", "SEPARATION", "SEP WEIGHT"});
    f.open("AGENTS");
    exhaust({"HOME RANGE", "WANDER REACH", "WANDER JITTER"});
    CHECK(f.application.tuning().wander.range == demo::tuning_step::home_range.minimum);
}

TEST_CASE("reset parameters restores the tuning, the avoidance model and the time scale") {
    Fixture f;
    f.open("MOTION");
    f.row("MAX SPEED").increase();
    f.row("AVOIDANCE").action();
    f.row("LEGACY").action();
    f.open("AGENTS");
    f.row("HOME RANGE").increase();
    f.row("WANDER").action();
    f.row("ROUTE").action();
    f.open("SIMULATION");
    f.row("UPS").increase();
    REQUIRE(f.choices.ups == 2 * demo::real_time_ups);
    f.row("RESET PARAMETERS").action();
    const demo::Tuning defaults;
    const auto &tuning = f.application.tuning();
    CHECK(tuning.motion.max_speed == defaults.motion.max_speed);
    CHECK(tuning.wander.range == defaults.wander.range);
    CHECK(tuning.wander.mode == defaults.wander.mode);
    CHECK(f.choices.reciprocal_avoidance);
    CHECK(f.choices.ups == demo::real_time_ups);
    CHECK(applied(f.choices).ups == demo::real_time_ups);
}

TEST_CASE(
    "reset parameters keeps the layers, the ghost camera, click sets goal, gravity and the open section") {
    Fixture f;
    f.open("LAYERS");
    f.row("FORCES").action();
    f.row("VELOCITY").action();
    f.row("GHOST CAMERA").action();
    f.open("AGENTS");
    f.row("CLICK SETS GOAL").action();
    f.open("SIMULATION");
    f.row("GRAVITY").action();
    const auto layers = f.choices.drawn_layers(true);
    REQUIRE(layers != demo::starting_layers);
    f.row("RESET PARAMETERS").action();
    CHECK(f.choices.drawn_layers(true) == layers);
    CHECK(f.row("GHOST CAMERA").active());
    CHECK(f.row("GRAVITY").active());
    CHECK_MESSAGE(f.row("SIMULATION").active(), "the open section stays open");
    f.open("AGENTS");
    CHECK(f.row("CLICK SETS GOAL").active());
    FrameCommands click;
    click.pointer = demo::PointerCommand{demo::PointerAction::walk, {100, 100}};
    f.choices.apply(click, true, false, 0);
    REQUIRE(click.pointer);
    CHECK(click.pointer->action == demo::PointerAction::target_agents);
    CHECK(click.ghost);
}

TEST_CASE("running pauses and resumes the scene and a single tick runs exactly one") {
    Fixture f;
    CHECK(f.row("RUNNING").active());
    f.row("RUNNING").action();
    CHECK_MESSAGE(!f.application.paused(), "a row acts with the frame's commands, not at once");
    f.advance();
    CHECK(f.application.paused());
    CHECK_FALSE(f.row("RUNNING").active());
    f.advance();
    CHECK_MESSAGE(f.application.paused(), "one click toggles once");
    f.row("RUNNING").action();
    f.advance();
    CHECK_FALSE(f.application.paused());

    // A single tick pauses a running scene and moves it by one tick, whatever time passes.
    FrameCommands walk;
    walk.player.direction = {1, 0};
    const auto &player =
        f.application.simulation().bodies().world().body(f.application.simulation().bodies().player());
    f.row("SINGLE TICK").action();
    const float before = player.position.x;
    f.advance(walk, 1.0);
    CHECK(f.application.paused());
    const float after_tick = player.position.x;
    CHECK(after_tick > before);
    f.advance(walk, 1.0);
    CHECK_MESSAGE(player.position.x == after_tick, "a paused scene moved without a single tick");
    f.row("SINGLE TICK").action();
    f.advance(walk, 1.0);
    CHECK(player.position.x > after_tick);
    CHECK(f.application.paused());
}

TEST_CASE("the UPS row sets the ticks per second of the frame's commands") {
    Fixture f;
    CHECK(applied(f.choices).ups == demo::real_time_ups);
    f.row("UPS").decrease();
    f.row("UPS").decrease();
    CHECK(applied(f.choices).ups == 30);
    CHECK(f.row("UPS").value() == "30");
    f.row("UPS").set(250000);
    CHECK(applied(f.choices).ups == 250000);
    CHECK_MESSAGE(applied(f.choices, false).ups == 250000, "the UPS holds outside debug mode");
}

TEST_CASE("the FPS row follows the UPS row and changes only the frame-rate setting") {
    Fixture f;
    const auto entries = demo::debug_menu(f.application, f.choices);
    const auto ups =
        std::find_if(entries.begin(), entries.end(), [](const auto &e) { return e.label == "UPS"; });
    REQUIRE(ups != entries.end());
    REQUIRE(ups + 1 != entries.end());
    CHECK((ups + 1)->label == "FPS");
    f.row("FPS").set(30);
    CHECK(f.choices.frame_rate.mode() == kinetra::FrameRateMode::limit);
    CHECK(f.choices.frame_rate.limit() == 30);
    f.row("RESET PARAMETERS").action();
    CHECK_MESSAGE(f.choices.frame_rate.limit() == 30, "the frame rate is a view setting, not a parameter");
}

TEST_CASE("layers gravity and the ghost camera reach the commands only in debug mode") {
    Fixture f;
    f.row("GRAVITY").action();
    f.row("GHOST CAMERA").action();
    f.advance();
    CHECK(f.application.simulation().bodies().world().gravity.y != 0);
    CHECK_FALSE(f.application.simulation().following());
    CHECK(f.choices.drawn_layers(true).shows(Layer::velocity));
    // Leaving debug mode: no layers, no gravity, and the camera returns to the player.
    FrameCommands commands;
    f.choices.apply(commands, false, false, 0);
    CHECK_FALSE(commands.ghost);
    CHECK_FALSE(commands.forces);
    f.application.advance(0, commands, f.camera);
    CHECK(f.application.simulation().bodies().world().gravity.y == 0);
    CHECK(f.application.simulation().following());
    CHECK_FALSE(f.choices.drawn_layers(false).shows(Layer::velocity));
    CHECK_FALSE(f.choices.drawn_layers(false).shows(Layer::paths));
    CHECK_MESSAGE(!f.row("GHOST CAMERA").active(), "the ghost camera is switched off, not only hidden");
    // Back in debug mode the layers and gravity return; the ghost camera stays off.
    f.advance();
    CHECK(f.choices.drawn_layers(true).shows(Layer::velocity));
    CHECK(f.application.simulation().bodies().world().gravity.y != 0);
    CHECK(f.application.simulation().following());
}

TEST_CASE("the wheel and the zoom row zoom in debug mode and not over a panel") {
    Fixture f;
    CHECK(applied(f.choices, true, false, 2).zoom_steps == 2);
    CHECK_MESSAGE(applied(f.choices, false, false, 2).zoom_steps == 0, "the wheel zooms only in debug mode");
    CHECK_MESSAGE(applied(f.choices, true, true, 2).zoom_steps == 0, "the wheel does not zoom over a panel");
    CHECK(f.row("ZOOM").value() == "17");
    f.row("ZOOM").increase();
    f.row("ZOOM").increase();
    CHECK_MESSAGE(applied(f.choices, true, true, 1).zoom_steps == 2, "the row's steps count over the panel");
    CHECK_MESSAGE(applied(f.choices).zoom_steps == 0, "steps are used once");
    f.row("ZOOM").decrease();
    f.advance();
    CHECK(f.camera.pixels_per_unit == doctest::Approx(demo::initial_zoom / kinetra::zoom_factor));
    CHECK(f.row("ZOOM").value() == kinetra::debug_number_text(f.camera.pixels_per_unit));
}

TEST_CASE("a captured pointer is dropped and click sets goal turns a walk into goals for the agents") {
    Fixture f;
    FrameCommands click;
    click.pointer = demo::PointerCommand{demo::PointerAction::walk, {100, 100}};
    FrameCommands captured = click;
    f.choices.apply(captured, true, true, 0);
    CHECK_FALSE(captured.pointer);
    FrameCommands walk = click;
    f.choices.apply(walk, true, false, 0);
    REQUIRE(walk.pointer);
    CHECK(walk.pointer->action == demo::PointerAction::walk);
    f.open("AGENTS");
    f.row("CLICK SETS GOAL").action();
    FrameCommands goal = click;
    f.choices.apply(goal, true, false, 0);
    REQUIRE(goal.pointer);
    CHECK(goal.pointer->action == demo::PointerAction::target_agents);
    FrameCommands outside = click;
    f.choices.apply(outside, false, false, 0);
    REQUIRE(outside.pointer);
    CHECK_MESSAGE(outside.pointer->action == demo::PointerAction::walk,
                  "outside debug mode a click walks the player");
    FrameCommands clear;
    clear.pointer = demo::PointerCommand{demo::PointerAction::clear_selection, {100, 100}};
    f.choices.apply(clear, true, false, 0);
    CHECK_MESSAGE(clear.pointer->action == demo::PointerAction::clear_selection,
                  "a right click still clears the selection");
}

TEST_CASE("AIDS lists its parts while it is on and asks the scene to aid the selected agent or every body") {
    Fixture f;
    f.open("LAYERS");
    CHECK(applied(f.choices).aids == kinetra::AidedBodies::none);
    f.row("AIDS").action();
    CHECK(f.labels() ==
          std::vector<std::string>{"SIMULATION",    "LAYERS",     "VELOCITY",     "FORCES",
                                   "AIDS",          "ENCOUNTER",  "WANTED",       "TRAIL",
                                   "SENSING",       "ALL BODIES", "PATHS",        "COLLISION SHAPES",
                                   "ACTIVE AGENTS", "HOME RANGE", "MOTION",       "AGENTS",
                                   "SYSTEMS",       "ZOOM",       "GHOST CAMERA", "RESET PARAMETERS"});
    // The four aids start on with their colors; ALL BODIES starts off and has none.
    for (const auto &[label, color] :
         {std::pair{"ENCOUNTER", demo::layer_color::encounter},
          std::pair{"WANTED", demo::layer_color::wanted}, std::pair{"TRAIL", demo::layer_color::trail},
          std::pair{"SENSING", demo::layer_color::sensing}}) {
        CAPTURE(label);
        const auto row = f.row(label);
        CHECK((row.depth == 2 && row.active() && row.swatch && row.swatch->r == color.r &&
               row.swatch->g == color.g && row.swatch->b == color.b));
    }
    const auto all = f.row("ALL BODIES");
    CHECK((all.depth == 2 && !all.active() && !all.swatch));
    auto commands = applied(f.choices);
    CHECK(commands.aids == kinetra::AidedBodies::selected);
    CHECK(commands.trails);
    all.action();
    CHECK(applied(f.choices).aids == kinetra::AidedBodies::all);
    f.row("TRAIL").action();
    CHECK_FALSE(applied(f.choices).trails);
    CHECK_FALSE(f.choices.drawn_layers(true).selected(Layer::trail));
    // Outside Debug Mode nothing is drawn, so nothing is recorded or kept.
    commands = applied(f.choices, false);
    CHECK(commands.aids == kinetra::AidedBodies::none);
    CHECK_FALSE(commands.trails);
    CHECK_FALSE(f.choices.drawn_layers(false).selected(Layer::aids));
    f.application.advance(0, commands, f.camera);
    CHECK(f.application.simulation().record().aided_bodies() == kinetra::AidedBodies::none);
}

TEST_CASE("the choices decide a frame's commands without a menu or an application") {
    demo::DebugChoices choices;
    auto commands = applied(choices);
    CHECK(commands.debug);
    CHECK_FALSE(commands.ghost);
    CHECK_FALSE(commands.forces);
    CHECK(commands.aids == kinetra::AidedBodies::none);
    CHECK_FALSE(commands.trails);
    CHECK(commands.reciprocal_avoidance);
    CHECK_FALSE(commands.passing);
    CHECK(commands.ups == demo::real_time_ups);
    CHECK(commands.zoom_steps == 0);
    CHECK_FALSE(commands.toggle_pause);
    CHECK_FALSE(commands.single_step);

    choices.layers = {demo::Layer::forces, demo::Layer::aids, demo::Layer::trail};
    choices.ghost = true;
    choices.reciprocal_avoidance = false;
    choices.passing = true;
    choices.ups = 30;
    choices.pause_requested = true;
    choices.step_requested = true;
    commands = applied(choices);
    CHECK(commands.ghost);
    CHECK(commands.forces);
    CHECK(commands.aids == kinetra::AidedBodies::selected);
    CHECK(commands.trails);
    CHECK_FALSE(commands.reciprocal_avoidance);
    CHECK(commands.passing);
    CHECK(commands.ups == 30);
    CHECK(commands.toggle_pause);
    CHECK(commands.single_step);
    CHECK_MESSAGE((!choices.pause_requested && !choices.step_requested), "a request is used once");
    commands = applied(choices);
    CHECK_FALSE(commands.toggle_pause);
    CHECK_FALSE(commands.single_step);

    commands = applied(choices, false);
    CHECK_FALSE(commands.ghost);
    CHECK_FALSE(choices.ghost);
    CHECK(choices.drawn_layers(false) == demo::Layers{});
    CHECK(choices.drawn_layers(true) == choices.layers);

    choices.reset_parameters();
    CHECK(choices.reciprocal_avoidance);
    CHECK_FALSE(choices.passing);
    CHECK(choices.ups == demo::real_time_ups);
    CHECK(choices.layers.selected(demo::Layer::forces));
}

TEST_CASE("the systems section lists every system that may be switched off in tick order, all on") {
    // tick_systems names every system of the tick pipeline once, at its index.
    static_assert(demo::tick_systems.size() == demo::Simulation::TickPipeline::size);
    for (std::size_t index = 0; index < demo::tick_systems.size(); ++index)
        CHECK(demo::tick_systems[index].index == index);
    Fixture f;
    f.open("SYSTEMS");
    CHECK(f.labels() == std::vector<std::string>{"SIMULATION", "LAYERS", "MOTION", "AGENTS", "SYSTEMS",
                                                 "SHOWCASE RUNNER", "STEER AGENTS", "STEER PLAYER",
                                                 "STEP WORLD", "ZOOM", "GHOST CAMERA", "RESET PARAMETERS"});
    for (const auto *label : {"SHOWCASE RUNNER", "STEER AGENTS", "STEER PLAYER", "STEP WORLD"}) {
        CAPTURE(label);
        const auto row = f.row(label);
        CHECK((row.kind == DebugEntryKind::check && row.depth == 1 && row.active()));
    }
    CHECK(f.application.tick_pipeline().all_enabled());
    CHECK(f.application.systems_off().empty());
}

TEST_CASE("a systems row switches its system off and on, and the trace says so while it is off") {
    Fixture f;
    const auto &scene = f.application.simulation();
    const auto trace = [&f] {
        std::ostringstream record;
        kinetra_lab::write_inspector_tick(record, 1, "AGENT 0,0", nullptr, f.application.systems_off());
        return record.str();
    };
    // The largest acceleration of an awake agent after the last tick.
    const auto steered = [&scene] {
        float largest = 0;
        for (const auto &agent : scene.population().agents())
            if (agent.active())
                largest = std::max(largest, kinetra::length(scene.bodies().body(agent.body()).acceleration));
        return largest;
    };
    const auto run = [&f](int ticks) {
        for (int tick = 0; tick < ticks; ++tick)
            f.advance({}, demo::tick_seconds);
    };
    run(30);
    REQUIRE(steered() > 0);
    CHECK(trace().find("systems off") == std::string::npos);

    f.open("SYSTEMS");
    f.row("STEER AGENTS").action();
    CHECK_FALSE(f.row("STEER AGENTS").active());
    CHECK(f.application.systems_off() == std::vector<std::string_view>{"STEER AGENTS"});
    CHECK(trace().find(R"("systems off":["STEER AGENTS"])") != std::string::npos);
    run(30);
    CHECK_MESSAGE(steered() == 0, "an agent was steered with STEER AGENTS off");

    f.row("STEER AGENTS").action();
    CHECK(f.application.tick_pipeline().all_enabled());
    CHECK(trace().find("systems off") == std::string::npos);
    run(30);
    CHECK_MESSAGE(steered() > 0, "STEER AGENTS did not run again once on");
}

TEST_CASE("RESET PARAMETERS switches every system back on") {
    Fixture f;
    f.open("SYSTEMS");
    f.row("STEER AGENTS").action();
    f.row("STEP WORLD").action();
    // PASSING ADAPTER has no row; a reset switches it on as well.
    f.application.tick_pipeline().disable(3);
    REQUIRE(f.application.systems_off() ==
            std::vector<std::string_view>{"PASSING ADAPTER", "STEER AGENTS", "STEP WORLD"});
    f.row("RESET PARAMETERS").action();
    CHECK(f.application.tick_pipeline().all_enabled());
    CHECK(f.application.systems_off().empty());
    CHECK(f.row("STEP WORLD").active());
}

TEST_CASE("every row of the debug menu has an explain card") {
    const auto cards = demo::demo_cards();
    const auto check = [&cards](const std::vector<kinetra::DebugEntry> &rows) {
        for (const auto &row : rows) {
            INFO(row.label);
            CHECK(cards.contains(row.card));
        }
    };
    // Every section, every list of choices, every layer, and the rows of both avoidance
    // models and both wander modes.
    for (const bool reciprocal : {true, false})
        for (const auto wander : {demo::WanderMode::steering, demo::WanderMode::route}) {
            Fixture fixture;
            fixture.choices.reciprocal_avoidance = reciprocal;
            fixture.application.tuning().wander.mode = wander;
            fixture.choices.layers = demo::Layers::all();
            for (const std::string_view section : {"SIMULATION", "LAYERS", "MOTION", "AGENTS", "SYSTEMS"}) {
                if (!fixture.choices.folds.section_open(section))
                    for (const auto &row : demo::debug_menu(fixture.application, fixture.choices))
                        if (row.label == section && row.depth == 0)
                            row.action();
                REQUIRE(fixture.choices.folds.section_open(section));
                const auto rows = demo::debug_menu(fixture.application, fixture.choices);
                check(rows);
                for (const auto &row : rows)
                    if (row.kind == DebugEntryKind::group && row.depth > 0) {
                        row.action();
                        check(demo::debug_menu(fixture.application, fixture.choices));
                        row.action();
                    }
            }
        }
}
