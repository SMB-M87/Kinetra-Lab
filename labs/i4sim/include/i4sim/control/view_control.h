#pragma once
// What the i4sim session shows and from where: the debug layers, the selection, the camera
// with its fit, zoom row and lock, and the trails of the AIDS layer. Headless, so the rules
// of the view are tested without a window.
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/view.h"

#include <kinetra/simulation/diagnostic_record.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/trail.h>
#include <kinetra/view/zoom_control.h>

#include <cstddef>
#include <optional>
#include <vector>

namespace i4sim {
/// The view's choices for one session: which layers are selected, which mover or producer
/// is inspected, where the camera looks and whether it follows the selected mover, and the
/// trails the AIDS layer draws.
///
/// It reads a simulation where a function takes one and never changes it; the controller
/// turns the operator's input into these choices (FactoryController). A selection is an index
/// into the simulation it was made in: forget_selection() whenever that simulation is
/// replaced. Positions are factory millimeters with Y down; the camera's world has Y up
/// (kinetra::flip_y). Not thread-safe. Not copyable or movable, because the ZOOM row refers
/// to it (zoom()).
class ViewControl {
  public:
    ViewControl() = default;
    ViewControl(const ViewControl &) = delete;
    ViewControl &operator=(const ViewControl &) = delete;

    /// Which debug layers are selected: every layer and part but the heatmap, the contact
    /// shapes, AIDS and ALL BODIES at the start.
    const ViewLayers &layers() const { return layers_; }
    /// Turns `layer` on or off, as its key or its menu row does.
    void toggle_layer(Layer layer) { layers_.toggle(layer); }

    /// The mover that is inspected, by index into Simulation::fleet().movers.
    std::optional<std::size_t> selected_mover() const { return selected_mover_; }
    /// The producer that is inspected, by index into Simulation::production().producers().
    std::optional<std::size_t> selected_producer() const { return selected_producer_; }
    /// Inspects mover `index` and no producer.
    void select_mover(std::size_t index) {
        selected_mover_ = index;
        selected_producer_.reset();
    }
    /// Inspects producer `index`; the mover selection stays, for the next Shift+click.
    void select_producer(std::size_t index) { selected_producer_ = index; }
    /// Closes the inspector and forgets the mover targeted by the next Shift+click.
    void clear_selected_mover() { selected_mover_.reset(); }
    /// Stops inspecting the producer.
    void clear_selected_producer() { selected_producer_.reset(); }
    /// Forgets both selections, for a simulation that replaced or closed the one they index.
    void forget_selection() {
        selected_mover_.reset();
        selected_producer_.reset();
    }

    /// The inspector's check LOCKED: while it is on and a mover is selected, follow_selected()
    /// centers the camera on where that mover is drawn. Panning by hand, F and FRAME SCENE
    /// clear it.
    bool camera_locked() const { return camera_locked_; }
    /// Turns LOCKED over, as a click on the inspector's check does.
    void toggle_camera_lock() { camera_locked_ = !camera_locked_; }

    /// Asks for a camera fit at the next update_camera(), as a load does.
    void fit_later() { fit_pending_ = true; }
    /// The FRAME SCENE entry: a fit at the next update_camera(), and LOCKED off.
    void frame_scene() {
        fit_later();
        camera_locked_ = false;
    }
    /// The F key: fits `camera` to a floor of `floor` millimeters now, and LOCKED off.
    void frame_scene_now(kinetra::Camera2D &camera, Vec2 floor);
    /// Fits `camera` to a floor of `floor` millimeters when a fit is pending: the floor fills
    /// 90% of the viewport below the 120 pixels kept for the toolbar and the HUD, centered,
    /// and never below the zoom limits' minimum.
    void update_camera(kinetra::Camera2D &camera, Vec2 floor);
    /// Zooms `camera` by `wheel_steps` and by the steps the ZOOM row collected, within the
    /// zoom limits (zero steps still clamp), then pans it in direction `pan` at 400 screen
    /// pixels per second for `elapsed` seconds, capped at 0.1 s. A pan clears LOCKED.
    void move_camera(kinetra::Camera2D &camera, float wheel_steps, Vec2 pan, double elapsed);
    /// While LOCKED and a mover of `simulation` is selected, centers `camera` on where that
    /// mover is drawn between its last two ticks.
    void follow_selected(kinetra::Camera2D &camera, const Simulation &simulation) const;
    /// The ZOOM row's state: the zoom it shows and the steps its buttons asked for.
    kinetra::ZoomControl &zoom() { return zoom_; }

    /// Which movers the AIDS layer shows in `debug_mode`: none outside debug mode or without
    /// AIDS, every mover with ALL BODIES, and otherwise the selected one.
    kinetra::AidedBodies aided_movers(bool debug_mode) const;
    /// How long a trail of the AIDS layer is, in simulated seconds.
    static constexpr double trail_seconds = 3;
    /// Where mover `index` was drawn in the last trail_seconds of simulated time, while the
    /// AIDS layer keeps its trail in debug mode: the selected mover's, or with ALL BODIES every
    /// mover's. Null for another mover. Valid until the next update_trails().
    const kinetra::Trail *trail(std::size_t index) const {
        return index < trails_.size() && trails_[index] ? &*trails_[index] : nullptr;
    }
    /// Adds where the movers of `simulation` whose aids show in `debug_mode` are drawn now to
    /// their trails, and forgets the others; with TRAIL off, forgets every trail.
    void update_trails(const Simulation &simulation, bool debug_mode);

  private:
    ViewLayers layers_;
    std::optional<std::size_t> selected_mover_, selected_producer_;
    bool camera_locked_{};
    bool fit_pending_{};
    /// The menu's ZOOM row and the steps its buttons asked for.
    kinetra::ZoomControl zoom_;
    /// Per mover, its trail while the AIDS layer keeps one (trail()).
    std::vector<std::optional<kinetra::Trail>> trails_;
};
} // namespace i4sim
