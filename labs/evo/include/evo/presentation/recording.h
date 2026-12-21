#pragma once

#include "evo/presentation/session.h"

#include <kinetra/runtime/engine.h>

#include <cstddef>
#include <ostream>

namespace evo {

struct Recording {
    double seconds{120};
    int speed{4};
    int frames_per_second{20};
    int shrink{2};
    bool brain{};
};

std::size_t record(kinetra::Runtime &runtime, Session &session, const Recording &recording,
                   std::ostream &out);

}
