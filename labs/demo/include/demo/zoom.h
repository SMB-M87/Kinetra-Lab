#pragma once

#include <kinetra/view/camera.h>

namespace demo {
inline constexpr kinetra::ZoomLimits zoom_limits{17, 100};
inline constexpr kinetra::ZoomLimits debug_zoom_limits{5, 100};
inline constexpr float initial_zoom = zoom_limits.minimum;
}
