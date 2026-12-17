#pragma once
// The rows of the i4sim session's debug menu, built over the loaded blueprint and the view.
// Headless, so every row is tested without a window.
#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/view_control.h"

#include <kinetra/view/debug_menu.h>
#include <kinetra/view/frame_rate.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <vector>

namespace i4sim {
/// Gives the color a debug layer is drawn in, for the swatch of its menu row; empty for a
/// layer without one color. The drawing code owns the colors (layer_color in world_view.h).
using LayerColors = std::function<std::optional<kinetra::Color>(Layer)>;

/// The debug menu: its rows over a BlueprintSession and a ViewControl, which section and
/// which list are open, and the FPS row's setting.
///
/// The rows read and command the blueprint's simulation, so entries() requires a loaded
/// blueprint. The menu refers to the session and the view it was built with, which must
/// outlive it. Not thread-safe. Not copyable or movable, because the entries refer to it.
/// The entries follow the contract of kinetra::DebugEntry: call their functions only while
/// the menu, the session and the view are alive, and ask for new entries after any of them
/// ran.
class ControllerMenu {
  public:
    ControllerMenu(BlueprintSession &blueprint, ViewControl &view);
    ControllerMenu(const ControllerMenu &) = delete;
    ControllerMenu &operator=(const ControllerMenu &) = delete;

    /// The rows of the debug menu, in display order: the headings SIMULATION, LAYERS, MOTION,
    /// TRAFFIC and SYSTEMS, each followed by its rows while it is open; SIMULATION ends with ZOOM
    /// and FRAME SCENE. SYSTEMS holds a check per motion system with a row in
    /// `detail::motion_systems`, in tick order, on while it runs, a debug function. At most one
    /// section is open; SIMULATION is open at the start. A click on a heading opens that section
    /// and closes the other, or closes it when it was open (kinetra::DebugFolds). PROFILE and
    /// PLANNER open a list of their values below them; choosing a value closes the list. RESET
    /// PARAMETERS also switches every motion system on again. A layer row gets the swatch `colors`
    /// gives for its layer; without `colors` no row has one.
    std::vector<kinetra::DebugEntry> entries(const LayerColors &colors = {});
    /// The FPS row's setting, in the SIMULATION section after UPS; the session applies it to
    /// the runtime once per drawn frame. It outlives every loaded blueprint.
    kinetra::FrameRateSetting &frame_rate() { return frame_rate_; }

  private:
    void add_simulation_entries(std::vector<kinetra::DebugEntry> &entries);
    void add_layer_entries(std::vector<kinetra::DebugEntry> &entries, const LayerColors &colors);
    void add_motion_entries(std::vector<kinetra::DebugEntry> &entries);
    void add_traffic_entries(std::vector<kinetra::DebugEntry> &entries);
    void add_system_entries(std::vector<kinetra::DebugEntry> &entries);

    /// The switches of the motion tick as kinetra_lab::add_system_rows reads and clicks them.
    /// It asks the session for its simulation at every read and click, so the rows follow a
    /// restart or a replay that replaced the simulation.
    struct MotionSwitches {
        BlueprintSession &blueprint;
        bool enabled(std::size_t index) const { return blueprint.simulation().system_on(index); }
        void enable(std::size_t index) { blueprint.simulation().switch_system(index, true); }
        void disable(std::size_t index) { blueprint.simulation().switch_system(index, false); }
    };

    BlueprintSession &blueprint_;
    ViewControl &view_;
    MotionSwitches switches_{blueprint_};
    kinetra::FrameRateSetting frame_rate_;
    /// Which section and which list of the debug menu are open.
    kinetra::DebugFolds folds_{"SIMULATION"};
};
} // namespace i4sim
