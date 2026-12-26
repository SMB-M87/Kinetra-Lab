#pragma once

#include "evo/presentation/session.h"
#include "evo/scene_run.h"

#include <kinetra/runtime/engine.h>

#include <cstddef>
#include <functional>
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

std::size_t film_scene(kinetra::Runtime &runtime, Session &session, const ListedScene &listed,
                       int frames_per_second, const std::function<void()> &picture);

struct SceneRecording {
    int frames_per_second{20};
    int shrink{2};
};
std::size_t record_scene(kinetra::Runtime &runtime, Session &session, const ListedScene &listed,
                         const SceneRecording &recording, std::ostream &out);

}
