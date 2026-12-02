#pragma once
// What the Demo's debug menu has chosen, and the part of a frame's commands that follows from
// it. The menu's rows (demo/debug_panel.h) change these choices; the session reads them.

#include "demo/debug/layers.h"
#include "demo/input/commands.h"

#include <kinetra/view/debug_menu.h>
#include <kinetra/view/frame_rate.h>
#include <kinetra/view/zoom_control.h>

#include <cstdint>

namespace demo {
/// The one store of what the Demo's debug menu has chosen: its open section, the layers, the
/// ghost camera, CLICK SETS GOAL, the avoidance model, PASSING, the UPS, the FPS setting, the
/// ZOOM row, and a pause or single tick a row asked for. Gravity and the tuning are the
/// application's (Application::gravity, Application::tuning); the rows change them there.
///
/// A plain store without invariants between its members: the menu's rows bind to them and
/// keep each within its row's limits. Not copyable, because the rows refer to it, as they do
/// to the kinetra::DebugFolds and kinetra::ZoomControl it holds.
struct DebugChoices {
    /// Which section of the menu is open, and which list of values; SIMULATION at the start.
    kinetra::DebugFolds folds{"SIMULATION"};
    /// The selected debug layers; drawn_layers() gives what a frame draws.
    Layers layers{starting_layers};
    /// GHOST CAMERA, which apply() switches off outside Debug Mode; CLICK SETS GOAL.
    bool ghost{}, click_sets_goal{};
    /// AVOIDANCE: the reciprocal model (the default) rather than legacy steering.
    bool reciprocal_avoidance{true};
    /// PASSING: agents on commanded travel pass each other in agreed lanes.
    bool passing{};
    /// Ticks per second, as the UPS row set it; at least one.
    std::uint64_t ups{real_time_ups};
    /// The FPS row's setting; the session applies it to the runtime once per drawn frame.
    kinetra::FrameRateSetting frame_rate;
    /// The ZOOM row: the camera's zoom it shows (observe() after the application advanced) and
    /// the steps its buttons asked for, which apply() takes.
    kinetra::ZoomControl zoom;
    /// Set by the RUNNING and SINGLE TICK rows; the next apply() turns them into commands and
    /// clears them.
    bool pause_requested{}, step_requested{};

    /// The layers to draw: the selected ones in `debug_mode`, none outside it.
    Layers drawn_layers(bool debug_mode) const { return debug_mode ? layers : Layers{}; }

    /// Completes `commands`, which hold the frame's keyboard and pointer intent and its
    /// pause request, with what the choices decide: debug mode, what the simulation records
    /// for the layers, ghost camera, avoidance model, PASSING, time scale, a pause or single
    /// tick asked for by a row, and the zoom steps of `wheel` and of the ZOOM row.
    ///
    /// Outside `debug_mode` no layer shows, the ghost camera is switched off and the wheel
    /// does not zoom; the application then turns gravity off outside Gravity
    /// (Application::gravity). While `pointer_captured` (the pointer is on a panel) the wheel
    /// does not zoom either and the frame's pointer command is dropped. With CLICK SETS GOAL
    /// on, a walk click in debug mode becomes a goal for every awake agent.
    void apply(FrameCommands &commands, bool debug_mode, bool pointer_captured, float wheel);

    /// What RESET PARAMETERS restores of the choices: the reciprocal avoidance model, PASSING
    /// off and the real-time UPS. The layers, the ghost camera, CLICK SETS GOAL, the FPS
    /// setting, the zoom and the open section stay.
    void reset_parameters();
};
} // namespace demo
