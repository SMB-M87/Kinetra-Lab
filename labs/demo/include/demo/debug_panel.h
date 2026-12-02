#pragma once
// The Demo's debug menu without a window: its rows, what they have set, and the part of a
// frame's commands they decide. The session (src/session.cpp) adds the menu widget, the
// settings panel and the drawing.

#include "demo/application.h"

#include "kinetra_lab/debug.h"
#include <kinetra/view/debug_menu.h>
#include <kinetra/view/frame_rate.h>
#include <kinetra/view/layer_set.h>

#include <cstddef>
#include <vector>

namespace demo {
/// The colors of the Demo's debug layers: what the renderer draws them in and what their
/// menu rows show as swatches.
namespace layer_color {
inline constexpr kinetra::Color vectors{0.8f, 0.95f, 0.4f}, paths{0.3f, 0.7f, 1}, collisions{1, 0.4f, 0.4f},
    active_agents{1, 1, 0}, home_range{0.75f, 0.5f, 1};
/// The parts of FORCES, as i4sim draws its seek and collision forces: seek green, avoidance
/// red; separation violet; the result of them white, as in every lab.
inline constexpr kinetra::Color seek_force{0, 1, 0}, avoidance_force{1, 0.15f, 0.15f},
    separation_force{0.85f, 0.35f, 1}, result_force{1, 1, 1};
/// The parts of AIDS: the predicted encounter pink, the wanted velocity teal, the trail
/// light gray and the sensing range pale amber, apart from every other layer's color.
inline constexpr kinetra::Color encounter{1, 0.25f, 0.6f}, wanted{0.2f, 0.95f, 0.8f}, trail{0.8f, 0.8f, 0.8f},
    sensing{1, 0.85f, 0.5f};
} // namespace layer_color

/// The Demo's debug layers and their parts, in the order of the LAYERS rows.
enum class Layer {
    /// VELOCITY: the velocity arrow of every mover, as long as its share of MAX SPEED.
    velocity,
    /// FORCES: the steering forces of every steered body, in the parts that are shown, each
    /// as long as its share of ACCELERATION.
    forces,
    /// The parts of FORCES: seek toward the target, avoidance of neighbors and obstacles,
    /// separation (legacy steering only), and the result, the acceleration that is applied
    /// after all of them and the limit.
    seek,
    avoidance,
    separation,
    result,
    /// AIDS: the motion aids of the selected agent, or with ALL BODIES of every steered body.
    aids,
    /// The parts of AIDS: the neighbor behind a predicted encounter, the velocity the body
    /// wants as long as its share of MAX SPEED, its trail, its sensing range with the
    /// neighbors it took, and ALL BODIES, which aids every steered body instead of the
    /// selected agent.
    encounter,
    wanted,
    trail,
    sensing,
    all_bodies,
    /// PATHS: the planned routes of the player and of agents that follow one.
    paths,
    /// COLLISION SHAPES: outlines of the collision shapes.
    collision_shapes,
    /// ACTIVE AGENTS: a dot on every agent that is awake.
    active_agents,
    /// HOME RANGE: a line from every awake agent to its home, and the home range of the
    /// selected agent.
    home_range,
};
/// The number of values of Layer.
inline constexpr std::size_t layer_count = 16;

/// The layer `layer` is a part of: FORCES for its four parts, AIDS for its five, and the
/// layer itself for every other.
constexpr Layer parent_layer(Layer layer) {
    switch (layer) {
    case Layer::seek:
    case Layer::avoidance:
    case Layer::separation:
    case Layer::result:
        return Layer::forces;
    case Layer::encounter:
    case Layer::wanted:
    case Layer::trail:
    case Layer::sensing:
    case Layer::all_bodies:
        return Layer::aids;
    default:
        return layer;
    }
}

/// Which debug layers the Demo draws: the debug menu's one store of them. A part shows only
/// while it and its layer are selected (`shows`).
using Layers = kinetra::LayerSet<Layer, layer_count, parent_layer>;

/// What a session starts with: VELOCITY and PATHS, so a scenario opens on motion and routes
/// without the clutter of the other layers, and every part of FORCES and AIDS except ALL
/// BODIES, so a layer switched on shows all of its parts.
inline constexpr Layers starting_layers{
    Layer::velocity,  Layer::seek,   Layer::avoidance, Layer::separation, Layer::result,
    Layer::encounter, Layer::wanted, Layer::trail,     Layer::sensing,    Layer::paths};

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
