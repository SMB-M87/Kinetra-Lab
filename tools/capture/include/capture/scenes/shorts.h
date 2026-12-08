#pragma once
// The scenes only the vertical shorts film (tools/capture/shorts): Rally, which has no clip in
// docs/media, and each showcase twice, once as it runs and once with one rule of its motion
// switched off, so a short can stack the two frame for frame.
#include "capture/scenes/scenes.h"

#include <vector>

namespace capture {
/// The shorts' scenes, all clips of Gallery::shorts named `short-...-clip`, in the order the
/// help lists them. Each pair of a comparison (`-on-clip` and `-off-clip`) starts its session,
/// opens the debug menu, clicks the same number of rows and closes it again before it
/// records, so both clips start at the same step and differ only in the rule switched off.
/// Doorway, Corridor, Crossing and every i4sim pair also turn the AIDS layer on for every
/// body, which draws and changes nothing else.
std::vector<Scene> short_scenes();
} // namespace capture
