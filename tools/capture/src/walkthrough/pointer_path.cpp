#include "capture/walkthrough/pointer_path.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>

namespace capture {
namespace {
using kinetra::Vec2;

constexpr double reaction = 0.2, per_doubling = 0.11, unit_distance = 24;
}

double minimum_jerk(double u) {
    const double t = std::clamp(u, 0.0, 1.0);
    return t * t * t * (10 + t * (6 * t - 15));
}

Vec2 PointerPath::at(double time) const {
    if (duration <= 0 || time >= duration)
        return to;
    if (time <= 0)
        return from;
    const auto s = static_cast<float>(minimum_jerk(time / duration));
    return from * ((1 - s) * (1 - s)) + control * (2 * s * (1 - s)) + to * (s * s);
}

PointerPath plan_pointer_path(Vec2 from, Vec2 to, std::mt19937 &random) {
    const Vec2 way = to - from;
    const float distance = kinetra::length(way);
    const float bend = kinetra::uniform_signed_unit(random) * largest_bend;
    if (distance == 0)
        return {from, to, from, 0};
    const Vec2 sideways = kinetra::perpendicular(way / distance) * (distance * bend);
    const double seconds =
        reaction + per_doubling * std::log2(static_cast<double>(distance) / unit_distance + 1);
    return {from, to, (from + to) / 2 + sideways, std::clamp(seconds, shortest_move, longest_move)};
}
}
