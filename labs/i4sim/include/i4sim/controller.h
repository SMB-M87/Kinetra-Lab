#pragma once
// The headless half of an i4sim session: it orders a frame over the loaded blueprint, the
// view and the debug menu, and turns input into commands. It needs no window, so every rule
// of the session's behavior is testable from plain input values. The graphical session
// (src/presentation/session.cpp) adds the panels and the drawing.
#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/controller_menu.h"
#include "i4sim/control/view_control.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/view.h"

#include <kinetra/view/actions.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/debug_menu.h>
#include <kinetra/view/frame_rate.h>
#include <kinetra/view/input.h>
#include <kinetra/view/time_control.h>
#include <kinetra/view/trail.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim {
/// i4sim's own actions, beyond the Lab's move, which pans the camera. Their keys are in
/// bindings(); the controller reads them through FactoryActions.
enum class FactoryAction {
    /// R, or the `R` button on a touch screen: restart the blueprint.
    restart,
    /// G: switch the workload on or off.
    workload,
    /// F: fit the camera to the floor.
    fit,
    /// Q and E: halve and double the update rate.
    slower,
    faster,
    /// Shift: a click with it inspects or sends the selected mover.
    shift,
    /// The right mouse button: a click with it holds or blocks what it selects.
    hold,
    /// 1 to 6: the layers grid, heatmap, paths, forces, borders and detection.
    grid,
    heatmap,
    paths,
    forces,
    borders,
    detection,
    count
};
using FactoryActions = kinetra::Actions<FactoryAction>;
/// i4sim's bindings: the Lab's move (WASD or the arrow keys, kinetra_lab::bindings()) and the
/// keys of FactoryAction, written out so they do not follow Kinetra's defaults.
const kinetra::Bindings<FactoryAction> &bindings();

/// What the panels in front of the world did with a frame's input.
struct PanelState {
    /// The pointer is on a panel or its button, so clicks and the wheel are not for the world.
    bool pointer_captured{};
    /// Debug mode is on; only then does the wheel zoom.
    bool debug_mode{true};
};

/// The RUN button that a blueprint shows while it awaits its start
/// (FactoryController::awaiting_start()): a box in screen pixels, 200 by 40, centered in
/// `viewport` both across and down, and narrower when the viewport leaves less than 16 pixels
/// on each side. It covers the middle of the fitted floor; a click or tap on it only starts,
/// and reaches no mover below it.
kinetra::Aabb start_button(Vec2 viewport);

/// The operator's message for a refused manual goal, such as "GOAL REJECTED: MOVER HELD":
/// one specific reason, so the operator knows whether to release the mover, wait for its
/// product or pick another place.
std::string goal_rejection_message(GoalRejection rejection);

/// Orders a frame of the i4sim session and turns the operator's input into commands: it owns
/// the loaded blueprint (BlueprintSession), the view (ViewControl) and the debug menu
/// (ControllerMenu), maps keys and clicks to them, and forgets the view's selection whenever
/// the simulation it indexes is replaced or closed. Its other functions pass on to those
/// parts, so the session and the tools need only this class.
///
/// A controller starts without a blueprint. load() gives it one; close_later(), which the
/// settings panel's BLUEPRINTS calls, or a scene that cannot be replayed, takes it away again. Every call
/// that reads or commands the simulation requires loaded(); without a blueprint such a call is a precondition
/// violation. One frame of a loaded blueprint is, in this order: begin_frame(), suspend(), the actions of
/// clicked menu() entries, handle_input(), and update_camera() before drawing.
///
/// Positions are factory millimeters with Y down; the camera's world has Y up (kinetra::flip_y).
/// Not thread-safe. Not copyable or movable, because menu entries refer to the controller.
/// The entries follow the contract of kinetra::DebugEntry: call their functions only while
/// the controller is alive, and ask for new entries after any of them ran.
class FactoryController {
  public:
    /// `seed` seeds every simulation the controller builds. `running` starts every loaded
    /// blueprint unpaused; without it only a blueprint with a scenario section (a showcase
    /// scene) starts so. `updates_per_second` is the tick rate of a loaded blueprint.
    /// Throws std::invalid_argument for a rate outside 1..1,000,000 (kinetra_lab::fastest_ups).
    FactoryController(std::uint32_t seed, bool running, unsigned updates_per_second);
    FactoryController(const FactoryController &) = delete;
    FactoryController &operator=(const FactoryController &) = delete;

    /// Loads the blueprint at `path` with its scenario section, if it has one, and replaces
    /// the loaded blueprint. The new simulation runs when the controller was built running or
    /// the blueprint has a scenario, and otherwise is paused and awaits its start; the
    /// selection and the message are cleared, a camera fit is pending and
    /// a close that close_later() requested for the old blueprint is dropped.
    /// On failure nothing changes except the message: report_error() gets the path and the
    /// cause, and the function returns false.
    bool load(const std::filesystem::path &path);
    /// Whether a blueprint is loaded.
    bool loaded() const { return blueprint_.loaded(); }
    /// The simulation of the loaded blueprint. The reference is valid until the next
    /// load(), begin_frame() or handle_input().
    const Simulation &simulation() const { return blueprint_.simulation(); }
    /// Starts or stops the event log of the loaded blueprint's simulation
    /// (Simulation::record_events), for a session that writes the events to the run's log. A
    /// blueprint loaded or restarted anew starts without, so call it every frame. Requires a
    /// loaded blueprint.
    void record_events(bool on) { blueprint_.simulation().record_events(on); }
    /// Drops the events the loaded blueprint's simulation recorded (Simulation::clear_events),
    /// once a session wrote them. Requires a loaded blueprint.
    void clear_events() { blueprint_.simulation().clear_events(); }
    /// The scenario's description line; empty without a scenario or a description.
    std::string_view description() const { return blueprint_.description(); }
    /// Whether the blueprint waits for its first run: a load() or an R restart left it paused
    /// and it has not run since. The session shows start_button() while it does; a left
    /// click on the button, and running time() by Space, the toolbar's play button or the
    /// RUNNING entry, end the wait.
    /// A finished simulation, which nothing starts again, does not wait.
    bool awaiting_start() const { return blueprint_.awaiting_start(); }

    /// Which debug layers are selected.
    const ViewLayers &layers() const { return view_.layers(); }
    /// The mover that is inspected, by index into Simulation::fleet().movers.
    std::optional<std::size_t> selected_mover() const { return view_.selected_mover(); }
    /// Close the inspector and forget the mover targeted by the next Shift+click.
    void clear_selected_mover() { view_.clear_selected_mover(); }
    /// The inspector's check LOCKED, for the session: while it is on and a mover is selected,
    /// each frame centers the camera on where that mover is drawn. Panning by hand, F and
    /// FRAME SCENE clear it.
    bool camera_locked() const { return view_.camera_locked(); }
    /// Turns LOCKED over, as a click on the inspector's check does.
    void toggle_camera_lock() { view_.toggle_camera_lock(); }
    /// How long a trail of the AIDS layer is, in simulated seconds.
    static constexpr double trail_seconds = ViewControl::trail_seconds;
    /// Where mover `index` was drawn in the last trail_seconds of simulated time, while the
    /// AIDS layer keeps its trail in debug mode: the selected mover's, or with ALL BODIES every
    /// mover's. Null for another mover. Valid until the next handle_input().
    const kinetra::Trail *trail(std::size_t index) const { return view_.trail(index); }
    /// The producer that is inspected, by index into Simulation::production().producers().
    std::optional<std::size_t> selected_producer() const { return view_.selected_producer(); }

    /// The message for the operator; empty for none. A rejected command sets one that
    /// expires after four seconds of begin_frame() time.
    const std::string &message() const { return blueprint_.message(); }
    /// Shows `message` until a load, a restart or a command replaces or clears it, and
    /// writes it to standard error.
    void report_error(const std::string &message) { blueprint_.report_error(message); }
    /// Removes the message.
    void clear_message() { blueprint_.clear_message(); }

    /// Starts a frame: closes the blueprint on request and ages any transient message by
    /// `elapsed` seconds. Returns whether a blueprint remains loaded for simulation input.
    bool begin_frame(double elapsed);
    /// Closes the blueprint at the next begin_frame(), so the frame that asked still
    /// finishes with its simulation. The settings panel's BLUEPRINTS asks for it. Without a
    /// blueprint, or when a load() comes first, nothing closes.
    void close_later() { blueprint_.close_later(); }
    /// Pauses time() while a modal panel is `open` and restores the pause it had when the
    /// panel closes (kinetra::ModalPause). Call once per frame.
    void suspend(bool open) { blueprint_.suspend(open); }
    /// The run's time: the pause, a queued single tick and the slow-motion speed (a factor on
    /// the UPS), which the shared time keys (in debug mode), the debug menu's
    /// RUNNING and SINGLE TICK rows, the RUN button and suspend() write. Every loaded
    /// simulation follows it at the next handle_input(). It outlives every loaded blueprint.
    kinetra::TimeControl &time() { return blueprint_.time(); }
    const kinetra::TimeControl &time() const { return blueprint_.time(); }
    /// The rows of the debug menu, in display order: the headings SIMULATION, LAYERS, MOTION
    /// and TRAFFIC, each followed by its rows while it is open; SIMULATION ends with ZOOM
    /// and FRAME SCENE. At most one section is open; SIMULATION is open at the
    /// start. A click on a heading opens that section and closes the other, or closes it
    /// when it was open (kinetra::DebugFolds). PROFILE and PLANNER open a list of their
    /// values below them; choosing a value closes the list. A layer row gets the swatch
    /// `colors` gives for its layer; without `colors` no row has one.
    std::vector<kinetra::DebugEntry> menu(const LayerColors &colors = {});
    /// The most ticks the next handle_input() may run; a longer backlog is dropped. The
    /// session sets it from its kinetra::TickBudget; default_tick_limit until then.
    void limit_ticks(std::uint64_t ticks) { blueprint_.limit_ticks(ticks); }
    /// The FPS row's setting, in the SIMULATION section after UPS; the session applies it to
    /// the runtime once per drawn frame. It outlives every loaded blueprint.
    kinetra::FrameRateSetting &frame_rate() { return menu_.frame_rate(); }
    /// Applies a frame of input and then advances the simulation by `elapsed` seconds.
    ///
    /// Pausing, a single tick and slow motion are time()'s, which the frame's ticks follow
    /// (the shared time keys are read by the Input overload). R restarts the blueprint with the current tick
    /// rate, motion settings and motion systems switched off: a blueprint with a scenario replays its goals
    /// and runs, any other waits paused for its start. G toggles the workload, F fits the camera, and 1 to 6
    /// toggle grid, heatmap, paths, forces, borders and detection. Q and E halve and double the update rate
    /// within 1..1,000,000. The simulation runs at most the ticks that limit_ticks() allowed, at the update
    /// rate times time()'s speed. The camera pans with WASD or the arrows, and zooms with the wheel as
    /// `panels` allows and by the steps the menu's ZOOM row collected. While the blueprint awaits its start,
    /// a click on start_button() is the button's: a left click runs the blueprint and neither click reaches
    /// the floor. Otherwise a click selects the mover or producer under it. On empty ground, a left click
    /// clears only the producer selection. Right-click also holds or blocks the target; with Shift held it
    /// selects as a left click does, holding and blocking nothing. Shift+left-click sends the selected mover
    /// there. Pointer commands are skipped while `panels.pointer_captured`.
    ///
    /// A scene with `ScenarioRepeat::restart` replays once its movers have stood still for the
    /// pause (RestartTimer) and keeps its run state. If either restart fails to replay a
    /// scenario, the blueprint closes and displays the cause, and the frame ends there: it
    /// reads nothing of the closed simulation, and loaded() is false on return. Throws
    /// std::invalid_argument for a negative or non-finite `elapsed`, before any input is applied.
    ///
    /// The keys and buttons named here are those of bindings(); the pointer's click is
    /// FactoryActions::point, a left click or a tap, and the right click is FactoryAction::hold
    /// at FactoryActions::mouse. The camera pans by FactoryActions::move and zooms by
    /// FactoryActions::zoom, the wheel or a pinch.
    void handle_input(double elapsed, const FactoryActions &actions, kinetra::Camera2D &camera,
                      PanelState panels);
    /// handle_input() over the actions of `input` alone, read through bindings(), after the
    /// shared time keys of `input` (Space, T and V: kinetra_lab::read_time_keys()) acted on
    /// time() while `panels.debug_mode` is on.
    void handle_input(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera,
                      PanelState panels);
    /// Fits the camera to the floor when a fit is pending: after a load and after the
    /// FRAME SCENE entry.
    void update_camera(kinetra::Camera2D &camera);
    /// One frame of a loaded blueprint with no panel in front of it, in the order above:
    /// begin_frame(`elapsed`), suspend(false), then handle_input() with `input`, `camera` and
    /// `panels`. For headless drivers, such as tests and the capture tool's measurements,
    /// that must step the controller as the session does; the session orders its own frame
    /// around its panels and menu clicks. Returns false, and applies no input, when
    /// begin_frame() closed the blueprint; a scene whose replay fails inside handle_input()
    /// closes after a true return, so check loaded() before reading the simulation. Throws
    /// as handle_input() does.
    bool run_frame(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera,
                   PanelState panels = {});

  private:
    /// Tests reach the BlueprintSession to plant a scene that cannot be replayed.
    friend struct test::SessionAccess;

    void handle_keys(const FactoryActions &actions, kinetra::Camera2D &camera);
    void handle_pointer(const FactoryActions &actions, const kinetra::Camera2D &camera);
    void pick(Vec2 point, bool toggle);

    /// The loaded blueprint, its simulation's run and the operator's message.
    BlueprintSession blueprint_;
    /// The layers, the selection, the camera's fit, zoom row and lock, and the trails.
    ViewControl view_;
    /// The debug menu's rows over both, its open sections and the FPS setting. Declared
    /// after the two it refers to.
    ControllerMenu menu_{blueprint_, view_};
};
} // namespace i4sim
