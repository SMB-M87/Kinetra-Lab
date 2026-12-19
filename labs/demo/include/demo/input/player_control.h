#pragma once

#include <kinetra/simulation/math.h>

namespace demo {

struct PlayerControl {
    kinetra::Vec2 direction{};
    bool turn_left{}, turn_right{};
};

}
