#pragma once
// The Demo's debug menu without a window: its rows over the menu's choices
// (demo/debug/choices.h) and the application. The session (src/session.cpp) adds the menu
// widget, the settings panel and the drawing.

#include "demo/application.h"
#include "demo/debug/choices.h"
#include "demo/debug/layers.h"

#include "kinetra_lab/debug.h"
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

/// The rows of the Demo's debug menu, over the choices they change and the application.
///
/// One frame is: entries() for the menu's update, DebugChoices::apply() on the frame's
/// commands, Application::advance(), DebugChoices::zoom's observe(), and entries() again for
/// drawing. The rows follow the contract of kinetra::DebugEntry: they refer to the choices and
/// to the application, which must both outlive them. Not copyable.
class DebugPanel {
  public:
    /// `application` and `choices` are borrowed and must outlive the panel.
    DebugPanel(Application &application, DebugChoices &choices)
        : application_(application), choices_(choices) {}
    DebugPanel(const DebugPanel &) = delete;
    DebugPanel &operator=(const DebugPanel &) = delete;

    /// The rows in display order: the headings SIMULATION, LAYERS, MOTION and AGENTS, each
    /// followed by its rows while it is open, then, below a rule, ZOOM, GHOST CAMERA and RESET
    /// PARAMETERS. At most one section is open; SIMULATION is at the start. SCENARIOS is the
    /// settings panel's, not a row here.
    ///
    /// MOTION lists the rows of the chosen avoidance model only: HORIZON and PASSING BIAS
    /// for RECIPROCAL, LOOKAHEAD, SEPARATION and SEP WEIGHT for LEGACY. AGENTS lists WANDER
    /// REACH and WANDER JITTER only while agents wander by steering, and ends with CLICK SETS
    /// GOAL and PASSING. RESET PARAMETERS restores the application's tuning and
    /// DebugChoices::reset_parameters().
    std::vector<kinetra::DebugEntry> entries();

  private:
    void add_simulation_entries(std::vector<kinetra::DebugEntry> &entries);
    void add_layer_entries(std::vector<kinetra::DebugEntry> &entries);
    void add_motion_entries(std::vector<kinetra::DebugEntry> &entries);
    void add_agent_entries(std::vector<kinetra::DebugEntry> &entries);
    void reset_parameters();

    Application &application_;
    DebugChoices &choices_;
};
} // namespace demo
