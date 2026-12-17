#pragma once
// The Demo's debug menu without a window: its rows over the menu's choices
// (demo/debug/choices.h) and the application, as Dotio's dotio/debug/menu.h. The session
// (src/presentation/session.cpp) adds the menu widget, the settings panel and the drawing.

#include "demo/application.h"
#include "demo/debug/choices.h"

#include <kinetra/view/debug_menu.h>

#include <vector>

namespace demo {
/// Limits of the tuning rows, as {minimum, maximum, step, whether the step is a factor}.
/// They keep every value valid for demo::validate() and for the steering code.
namespace tuning_step {
inline constexpr kinetra::DebugStep max_speed{0.5f, 16, 1.25f, true}, max_acceleration{1, 64, 1.25f, true},
    response_time{0.05f, 2, 1.25f, true}, lookahead{0, 3, 0.1f}, clearance{0, 1, 0.05f},
    separation_radius{0, 4, 0.2f}, separation_weight{0, 2, 0.05f}, horizon{0.25f, 4, 0.25f},
    passing_bias{0, 0.5f, 0.05f}, home_range{2, 64, 1.25f, true}, wander_reach{1, 8, 0.5f},
    wander_jitter{0, 12, 1};
} // namespace tuning_step

/// The rows of the Demo's debug menu in display order, over `choices` and `application`: the
/// headings SIMULATION, LAYERS, MOTION, AGENTS and SYSTEMS, each followed by its rows while it
/// is open (DebugChoices::folds), then, below a rule, RESET PARAMETERS. SIMULATION ends with
/// ZOOM and GHOST CAMERA. At most one section is open; SIMULATION is at the start. SCENARIOS
/// is the settings panel's, not a row here.
///
/// SIMULATION holds RUNNING, SINGLE TICK, UPS, FPS and GRAVITY (Application::gravity). LAYERS
/// switches DebugChoices::layers; a layer lists its parts while it is on, and SEPARATION only
/// under legacy steering. MOTION lists the rows of the chosen avoidance model only: HORIZON and
/// PASSING BIAS for RECIPROCAL, LOOKAHEAD, SEPARATION and SEP WEIGHT for LEGACY. AGENTS lists
/// WANDER REACH and WANDER JITTER only while agents wander by steering, and ends with CLICK
/// SETS GOAL and PASSING. SYSTEMS has a check per system of tick_systems with a row, in tick
/// order, which switches it off and on (Application::tick_pipeline()). RESET PARAMETERS
/// restores the application's tuning and DebugChoices::reset_parameters(), and switches every
/// system of tick_systems on again.
///
/// One frame is: debug_menu() for the menu's update, DebugChoices::apply() on the frame's
/// commands, Application::advance(), DebugChoices::zoom's observe(), and debug_menu() again for
/// drawing. The rows follow the contract of kinetra::DebugEntry: they refer to `application`
/// and `choices`, which must both outlive them.
std::vector<kinetra::DebugEntry> debug_menu(Application &application, DebugChoices &choices);
} // namespace demo
