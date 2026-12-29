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
    {"GET TO KNOW", 6, false},
    {"GROW FOOD", 7},
    {"WORK CAMPS", 8},
    {"DECAY CARCASSES", 9, false},
    {"WEAR GROUND", 10, false},
    {"GROW MATERIALS", 11},
    {"RESCUE", 12},
    {"COUNT DROUGHT", 13},
    {"COUNT FLOOD", 14},
    {"ADVANCE CLOCK", 15, false},
    {"TURN NIGHT", 16},
}};

}
