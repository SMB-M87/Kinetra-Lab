#include "capture/scenes/shorts.h"

#include "capture/scenes/showcase.h"
#include "capture/stage.h"

#include "demo/application.h"
#include "demo/scenario.h"
#include "i4sim/blueprint/blueprint.h"
#include "launcher/applications.h"

#include <array>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace capture {
namespace {
using launcher::Variant;

/// Debug-menu rows, by label, clicked in this order.
using Clicks = std::span<const std::string_view>;

/// Length of a Demo pair: thirty seconds, as long as a comparison short, so the two clips
/// never stand still under its voice.
constexpr int demo_frames = 450;

/// Window size of every shorts clip: the gallery clips', so a short crops them alike.
constexpr int width = 960, height = 540;

/// Clicks `layers` and then `labels` in the debug menu, opened and closed around them, as the
/// first steps of a session. Both clips of a pair click as many rows, so they record from the same step; the
/// clip that keeps the rule clicks the section twice (open, close) or chooses the value the
/// row already has.
void menu(Stage &stage, Clicks layers, Clicks labels) {
    stage.toggle_debug_menu();
    for (const auto label : layers)
        stage.click_debug_label(label);
    for (const auto label : labels)
        stage.click_debug_label(label);
    stage.toggle_debug_menu();
}

/// No layer changed: the showcase's own debug view.
constexpr std::array<std::string_view, 0> own_layers{};
/// The AIDS layer for every body, without SENSING, whose squares would cover a small floor:
/// whom each one answers (ENCOUNTER), the velocity it wants (WANTED) and its trail. The
/// section is closed again, so the rows after it are where they were.
constexpr std::array<std::string_view, 5> aids{"LAYERS", "AIDS", "SENSING", "ALL BODIES", "LAYERS"};

/// Records `frames` of Demo's showcase `scenario` after `layers` and `labels` in the debug
/// menu. A showcase starts in Debug Mode, with its route lines, as the gallery's clips show it.
void demo_clip(Stage &stage, demo::Scenario scenario, int frames, Clicks layers, Clicks labels) {
    stage.start(Variant::demo, static_cast<std::size_t>(scenario));
    menu(stage, layers, labels);
    stage.record(frames, [](int) {});
}

/// Demo with reciprocal avoidance, the default, and with legacy steering instead.
constexpr std::array<std::string_view, 3> reciprocal{"MOTION", "AVOIDANCE", "RECIPROCAL"};
constexpr std::array<std::string_view, 3> legacy{"MOTION", "AVOIDANCE", "LEGACY"};
/// i4sim: the TRAFFIC section opened and closed, or one of its rules switched off; and the
/// profile chosen again, or the original one.
constexpr std::array<std::string_view, 2> traffic{"TRAFFIC", "TRAFFIC"};
constexpr std::array<std::string_view, 2> no_junction{"TRAFFIC", "JUNCTION TRAFFIC"};
constexpr std::array<std::string_view, 2> no_corridor{"TRAFFIC", "CORRIDOR TRAFFIC"};
constexpr std::array<std::string_view, 2> no_predictive{"TRAFFIC", "PREDICTIVE PASS"};
constexpr std::array<std::string_view, 2> no_make_way{"TRAFFIC", "MAKE WAY"};
constexpr std::array<std::string_view, 3> improved{"MOTION", "PROFILE", "IMPROVED"};
constexpr std::array<std::string_view, 3> original{"MOTION", "PROFILE", "ORIGINAL"};

/// Records `cycles` cycles of i4sim's showcase scene `scene` after `layers` and `labels` in
/// the debug menu. The length is that of the scene as authored, so both clips of a pair last
/// as long.
void i4sim_clip(Stage &stage, std::string_view scene, int cycles, Clicks layers, Clicks labels) {
    const auto file = std::filesystem::path("showcase") / (std::string(scene) + ".json");
    stage.start_i4sim(file.string());
    const int frames =
        cycles * showcase_cycle_steps(i4sim::default_blueprint_directory() / file) / Stage::steps_per_frame;
    menu(stage, layers, labels);
    stage.record(frames, [](int) {});
}

Scene clip(std::string_view name, void (*script)(Stage &)) {
    return {name, SceneKind::clip, width, height, script, Gallery::shorts};
}
} // namespace

std::vector<Scene> short_scenes() {
    using demo::Scenario;
    return {
        clip("short-demo-doorway-on-clip",
             [](Stage &s) { demo_clip(s, Scenario::doorway, demo_frames, aids, reciprocal); }),
        clip("short-demo-doorway-off-clip",
             [](Stage &s) { demo_clip(s, Scenario::doorway, demo_frames, aids, legacy); }),
        clip("short-demo-corridor-on-clip",
             [](Stage &s) { demo_clip(s, Scenario::corridor, demo_frames, aids, reciprocal); }),
        clip("short-demo-corridor-off-clip",
             [](Stage &s) { demo_clip(s, Scenario::corridor, demo_frames, aids, legacy); }),
        clip("short-demo-crossing-on-clip",
             [](Stage &s) { demo_clip(s, Scenario::crossing, demo_frames, aids, reciprocal); }),
        clip("short-demo-crossing-off-clip",
             [](Stage &s) { demo_clip(s, Scenario::crossing, demo_frames, aids, legacy); }),
        clip("short-demo-circle-on-clip",
             [](Stage &s) { demo_clip(s, Scenario::circle, demo_frames, own_layers, reciprocal); }),
        clip("short-demo-circle-off-clip",
             [](Stage &s) { demo_clip(s, Scenario::circle, demo_frames, own_layers, legacy); }),
        clip("short-demo-bottleneck-on-clip",
             [](Stage &s) { demo_clip(s, Scenario::bottleneck, demo_frames, own_layers, reciprocal); }),
        clip("short-demo-bottleneck-off-clip",
             [](Stage &s) { demo_clip(s, Scenario::bottleneck, demo_frames, own_layers, legacy); }),
        clip("short-demo-fleet-on-clip",
             [](Stage &s) { demo_clip(s, Scenario::fleet, demo_frames, own_layers, reciprocal); }),
        clip("short-demo-fleet-off-clip",
             [](Stage &s) { demo_clip(s, Scenario::fleet, demo_frames, own_layers, legacy); }),
        clip("short-demo-swarm-on-clip",
             [](Stage &s) { demo_clip(s, Scenario::swarm, demo_frames, own_layers, reciprocal); }),
        clip("short-demo-swarm-off-clip",
             [](Stage &s) { demo_clip(s, Scenario::swarm, demo_frames, own_layers, legacy); }),
        clip("short-demo-rally-on-clip",
             [](Stage &s) { demo_clip(s, Scenario::rally, demo_frames, own_layers, reciprocal); }),
        clip("short-demo-rally-off-clip",
             [](Stage &s) { demo_clip(s, Scenario::rally, demo_frames, own_layers, legacy); }),
        // i4sim, all with the AIDS layer: the scene's traffic rule off, for 25 to 35 seconds of
        // whole cycles; H crossing, steered alone, on the original profile.
        clip("short-i4sim-junction-crossing-on-clip",
             [](Stage &s) { i4sim_clip(s, "junction-crossing", 3, aids, traffic); }),
        clip("short-i4sim-junction-crossing-off-clip",
             [](Stage &s) { i4sim_clip(s, "junction-crossing", 3, aids, no_junction); }),
        clip("short-i4sim-corridor-passing-on-clip",
             [](Stage &s) { i4sim_clip(s, "corridor-passing", 1, aids, traffic); }),
        clip("short-i4sim-corridor-passing-off-clip",
             [](Stage &s) { i4sim_clip(s, "corridor-passing", 1, aids, no_corridor); }),
        clip("short-i4sim-corridor-recovery-on-clip",
             [](Stage &s) { i4sim_clip(s, "corridor-recovery", 2, aids, traffic); }),
        clip("short-i4sim-corridor-recovery-off-clip",
             [](Stage &s) { i4sim_clip(s, "corridor-recovery", 2, aids, no_corridor); }),
        clip("short-i4sim-predictive-passing-on-clip",
             [](Stage &s) { i4sim_clip(s, "predictive-passing", 2, aids, traffic); }),
        clip("short-i4sim-predictive-passing-off-clip",
             [](Stage &s) { i4sim_clip(s, "predictive-passing", 2, aids, no_predictive); }),
        clip("short-i4sim-make-way-on-clip", [](Stage &s) { i4sim_clip(s, "make-way", 2, aids, traffic); }),
        clip("short-i4sim-make-way-off-clip",
             [](Stage &s) { i4sim_clip(s, "make-way", 2, aids, no_make_way); }),
        clip("short-i4sim-h-crossing-on-clip",
             [](Stage &s) { i4sim_clip(s, "h-crossing", 2, aids, improved); }),
        clip("short-i4sim-h-crossing-off-clip",
             [](Stage &s) { i4sim_clip(s, "h-crossing", 2, aids, original); }),
    };
}
} // namespace capture
