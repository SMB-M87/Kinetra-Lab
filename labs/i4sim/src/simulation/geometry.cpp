#include "i4sim/simulation/detail/geometry.h"

#include <algorithm>
#include <cmath>

namespace i4sim::detail {
using namespace kinetra;
Segment stop_before(const Body &body, Aabb area) {
    const Vec2 center = area.center();
    const Vec2 half = area.half_extents();
    const Vec2 offset = body.position - center;
    const Vec2 gap{std::abs(offset.x) - half.x - body.half_extents.x,
                   std::abs(offset.y) - half.y - body.half_extents.y};
    Vec2 start = area.min, end = area.max;
    if (gap.x >= gap.y)
        start.x = end.x = offset.x > 0 ? std::min(area.max.x, body.position.x - body.half_extents.x)
                                       : std::max(area.min.x, body.position.x + body.half_extents.x);
    else
        start.y = end.y = offset.y > 0 ? std::min(area.max.y, body.position.y - body.half_extents.y)
                                       : std::max(area.min.y, body.position.y + body.half_extents.y);
    return {start, end};
}
}
