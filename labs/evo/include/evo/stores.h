#pragma once

#include <kinetra/simulation/math.h>

namespace evo {

struct StoreSettings {
    bool on{};
    int wood{48}, stone{24};
    int cost_wood{4}, huts{2};
    float haul_reach{48};

    bool operator==(const StoreSettings &) const = default;
};

void validate(const StoreSettings &settings);

struct Haul {
    kinetra::Vec2 from, to;

    bool operator==(const Haul &) const = default;
};

}
