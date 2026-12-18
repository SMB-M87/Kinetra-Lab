#pragma once

#include "demo/debug/layers.h"
#include "demo/input/commands.h"

#include <kinetra/view/debug_menu.h>
#include <kinetra/view/frame_rate.h>
#include <kinetra/view/zoom_control.h>

#include <cstdint>

namespace demo {
struct DebugChoices {
    kinetra::DebugFolds folds{"SIMULATION"};
    Layers layers{starting_layers};
    bool ghost{}, click_sets_goal{};
    bool reciprocal_avoidance{true};
    bool passing{};
    std::uint64_t ups{real_time_ups};
    kinetra::FrameRateSetting frame_rate;
    kinetra::ZoomControl zoom;
    Layers drawn_layers(bool debug_mode) const { return debug_mode ? layers : Layers{}; }

    void apply(FrameCommands &commands, bool debug_mode, bool pointer_captured, float wheel);

    void reset_parameters();
};
}
