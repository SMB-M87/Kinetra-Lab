#pragma once
#include "i4sim/simulation/detail/motion_tick.h"

namespace i4sim::detail {
struct Accelerate {
    void run(MoverStep &step) const;
};

struct Advance {
    void run(MoverStep &step) const;
};

struct TrackProgress {
    void run(MoverStep &step) const;
};

struct Arrive {
    void run(MoverStep &step) const;
};
}
