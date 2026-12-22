#pragma once

#include "evo/world.h"

#include <kinetra/view/debug_steer.h>

#include <array>

namespace evo {

inline constexpr std::array<kinetra::SystemSwitch, World::TickPipeline::size> tick_systems{{
    {"DECIDE", 0},
    {"PREPARE TICK", 1, false},
    {"MOVE AND EAT", 2},
    {"PART BODIES", 3},
    {"OPEN RIFT", 4},
    {"BREED AND DIE", 5},
    {"GROW FOOD", 6},
    {"WORK CAMPS", 7},
    {"GROW MATERIALS", 8},
    {"RESCUE", 9},
    {"COUNT DROUGHT", 10},
    {"ADVANCE CLOCK", 11, false},
    {"TURN NIGHT", 12},
}};

}
