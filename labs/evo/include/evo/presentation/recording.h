#pragma once

#include "evo/presentation/session.h"

#include <kinetra/runtime/engine.h>

#include <cstddef>
#include <ostream>

namespace evo {

/// How a run is filmed.
struct Recording {
    /// Simulated seconds to film, positive.
    double seconds{120};
    /// Simulated seconds per second of film, 1 to 1000: 4 shows a minute in fifteen seconds.
    int speed{4};
    /// Frames per second of film, 1 to 100.
    int frames_per_second{20};
    /// The film's pixels are the window's divided by this, 1 to 8.
    int shrink{2};
    /// Keep a creature selected, so the film shows a brain at work: whenever none is, the
    /// one with the most children.
    bool brain{};
};

/// Films `session` in `runtime`'s window as an animated GIF written to `out`: every frame
/// advances the meadow by `speed / frames_per_second` simulated seconds, running every tick
/// that makes due, draws it as the window shows it and adds the picture to the film. Stops
/// early when the window is closed. Returns the frames written. Throws std::invalid_argument
/// for a value outside the ranges of Recording.
///
/// The same session and recording give the same film on one machine; across machines the
/// pixels are the graphics driver's.
std::size_t record(kinetra::Runtime &runtime, Session &session, const Recording &recording,
                   std::ostream &out);

} // namespace evo
