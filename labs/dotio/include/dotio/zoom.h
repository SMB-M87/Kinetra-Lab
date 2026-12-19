#pragma once

#include <kinetra/view/camera.h>

namespace dotio {
inline constexpr kinetra::ZoomLimits zoom_limits{25, 50};
inline constexpr kinetra::ZoomLimits debug_zoom_limits{2.5f, 50};
inline constexpr float initial_zoom = zoom_limits.minimum;
}
