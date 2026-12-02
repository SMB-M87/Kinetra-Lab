#pragma once
// The Demo's debug menu without a window: its rows, what they have set, and the part of a
// frame's commands they decide. The session (src/session.cpp) adds the menu widget, the
// settings panel and the drawing.

#include "demo/application.h"
#include "demo/debug/layers.h"

#include "kinetra_lab/debug.h"
#include <kinetra/view/debug_menu.h>
#include <kinetra/view/frame_rate.h>

#include <cstdint>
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

/// The Demo's debug menu and the state its rows change.
///
/// One frame is: entries() for the menu's update, apply() on the frame's commands,
/// Application::advance(), observe(), and entries() again for drawing. The rows
/// follow the contract of kinetra::DebugEntry: they refer to the panel and to the
/// application, which must both outlive them. Not copyable.
class DebugPanel {
  public:
    /// `application` is borrowed and must outlive the panel.
    explicit DebugPanel(Application &application) : application_(application) {}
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
    /// GOAL and PASSING.
    std::vector<kinetra::DebugEntry> entries();

    /// Completes `commands`, which hold the frame's keyboard and pointer intent and its
    /// pause request, with what the menu decides: debug mode, what the simulation records for the
    /// layers, ghost camera, avoidance model, time scale, a pause or single tick asked for by
    /// a row, and the zoom steps of `wheel` and of the ZOOM row.
    ///
    /// Outside `debug_mode` no layer shows, the ghost camera is off and the wheel does not
    /// zoom; the application then turns gravity off outside Gravity (Application::gravity).
    /// While `pointer_captured` (the pointer is on a panel) the wheel does not zoom either and
    /// the frame's pointer command is dropped. With CLICK SETS GOAL on, a walk click in debug
    /// mode becomes a goal for every awake agent.
    void apply(FrameCommands &commands, bool debug_mode, bool pointer_captured, float wheel);

    /// Remembers the camera's zoom for the ZOOM row; call after the application advanced.
    void observe(const kinetra::Camera2D &camera) { zoom_.observe(camera); }

    /// The layers to draw: the selected ones in `debug_mode`, none outside it.
    Layers layers(bool debug_mode) const { return debug_mode ? layers_ : Layers{}; }
    /// Whether the reciprocal avoidance model is chosen (the default) rather than legacy
    /// steering.
    bool reciprocal_avoidance() const { return reciprocal_; }
    /// Whether PASSING is on: agents on commanded travel pass each other in agreed lanes.
    bool passing() const { return passing_; }
    /// Ticks per second, as the UPS row set it.
    std::uint64_t ups() const { return ups_; }
    /// The FPS row's setting; the session applies it to the runtime once per drawn frame.
    kinetra::FrameRateSetting &frame_rate() { return frame_rate_; }
    const kinetra::FrameRateSetting &frame_rate() const { return frame_rate_; }

  private:
    void add_simulation_entries(std::vector<kinetra::DebugEntry> &entries);
    void add_layer_entries(std::vector<kinetra::DebugEntry> &entries);
    void add_motion_entries(std::vector<kinetra::DebugEntry> &entries);
    void add_agent_entries(std::vector<kinetra::DebugEntry> &entries);
    void reset_parameters();

    Application &application_;
    kinetra::DebugFolds folds_{"SIMULATION"};
    kinetra::ZoomControl zoom_;
    Layers layers_{starting_layers};
    bool ghost_{}, click_sets_goal_{}, reciprocal_{true}, passing_{};
    std::uint64_t ups_{real_time_ups};
    kinetra::FrameRateSetting frame_rate_;
    /// Set by the RUNNING and SINGLE TICK rows; the next apply() turns them into commands.
    bool pause_requested_{}, step_requested_{};
};
} // namespace demo
