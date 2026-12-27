#pragma once

#include "demo/world/tuning.h"

namespace demo::testing {

inline constexpr PathSettings smoothed_paths{
    .smoothing = kinetra::PathSmoothing::funnel_catmull_rom, .pursuit = true, .slot_assignment = true};

}
