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
    {"DECAY CARCASSES", 8, false},
    {"WEAR GROUND", 9, false},
    {"GROW MATERIALS", 10},
    {"RESCUE", 11},
    {"COUNT DROUGHT", 12},
    {"ADVANCE CLOCK", 13, false},
    {"TURN NIGHT", 14},
}};

}
