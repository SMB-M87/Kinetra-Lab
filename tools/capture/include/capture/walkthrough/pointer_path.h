#pragma once
#include <kinetra/simulation/math.h>

#include <random>

namespace capture {
double minimum_jerk(double u);

struct PointerPath {
    kinetra::Vec2 from, to, control;
    double duration{};
    kinetra::Vec2 at(double time) const;
};

inline constexpr float largest_bend = 0.12f;
inline constexpr double shortest_move = 0.18, longest_move = 1.3;

PointerPath plan_pointer_path(kinetra::Vec2 from, kinetra::Vec2 to, std::mt19937 &random);
}
