#pragma once
#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/view_control.h"

#include <kinetra/view/debug_menu.h>
#include <kinetra/view/frame_rate.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <vector>

namespace i4sim {
using LayerColors = std::function<std::optional<kinetra::Color>(Layer)>;

class ControllerMenu {
  public:
    ControllerMenu(BlueprintSession &blueprint, ViewControl &view);
    ControllerMenu(const ControllerMenu &) = delete;
    ControllerMenu &operator=(const ControllerMenu &) = delete;

    std::vector<kinetra::DebugEntry> entries(const LayerColors &colors = {});
    kinetra::FrameRateSetting &frame_rate() { return frame_rate_; }

  private:
    void add_simulation_entries(std::vector<kinetra::DebugEntry> &entries);
    void add_layer_entries(std::vector<kinetra::DebugEntry> &entries, const LayerColors &colors);
    void add_motion_entries(std::vector<kinetra::DebugEntry> &entries);
    void add_traffic_entries(std::vector<kinetra::DebugEntry> &entries);
    void add_system_entries(std::vector<kinetra::DebugEntry> &entries);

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
    kinetra::DebugFolds folds_{"SIMULATION"};
};
}
